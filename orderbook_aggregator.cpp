#include <iostream>
#include <vector>
#include <string>
#include <algorithm>
#include <chrono>
#include <future>
#include <mutex>
#include <thread>
#include <iomanip>
#include <sstream>
#include <curl/curl.h>
#include <nlohmann/json.hpp>

using json = nlohmann::json;
using namespace std;

// -----------------------------
// HTTP Helper
// -----------------------------

size_t WriteCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    ((string*)userp)->append((char*)contents, size * nmemb);
    return size * nmemb;
}

string http_get(const string& url) {
    CURL* curl = curl_easy_init();
    string readBuffer;

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &readBuffer);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "orderbook-aggregator");

    CURLcode res = curl_easy_perform(curl);
    if (res != CURLE_OK) {
        curl_easy_cleanup(curl);
        throw runtime_error("HTTP request failed");
    }

    curl_easy_cleanup(curl);
    return readBuffer;
}

// -----------------------------
// Rate Limiter
// -----------------------------

class RateLimiter {
private:
    chrono::milliseconds interval;
    chrono::steady_clock::time_point next_allowed;
    mutex mtx;

public:
    RateLimiter(int seconds)
        : interval(seconds * 1000),
          next_allowed(chrono::steady_clock::now()) {}

    template<typename Func>
    auto schedule(Func&& func) {
        using ReturnType = decltype(func());

        lock_guard<mutex> lock(mtx);

        auto now = chrono::steady_clock::now();

        if (now > next_allowed) {
            next_allowed = now;
        }

        auto scheduled_time = next_allowed;
        next_allowed += interval;

        return async(launch::async, [scheduled_time, func]() mutable {
            this_thread::sleep_until(scheduled_time);
            return func();
        });
    }
};

// -----------------------------
// OrderBook Type
// -----------------------------

using OrderBook = pair<
    vector<pair<double,double>>,  // bids
    vector<pair<double,double>>   // asks
>;

// -----------------------------
// Coinbase Client
// -----------------------------

class CoinbaseClient {
private:
    string url = "https://api.exchange.coinbase.com/products/BTC-USD/book?level=2";
    RateLimiter limiter;

public:
    CoinbaseClient() : limiter(2) {}

    future<OrderBook> fetch_async() {
        return limiter.schedule([this]() {

            string response = http_get(url);
            auto data = json::parse(response);

            vector<pair<double,double>> bids, asks;

            for (auto& b : data["bids"]) {
                bids.emplace_back(
                    stod(b[0].get<string>()),
                    stod(b[1].get<string>())
                );
            }

            for (auto& a : data["asks"]) {
                asks.emplace_back(
                    stod(a[0].get<string>()),
                    stod(a[1].get<string>())
                );
            }

            return OrderBook{bids, asks};
        });
    }
};

// -----------------------------
// Gemini Client
// -----------------------------

class GeminiClient {
private:
    string url = "https://api.gemini.com/v1/book/BTCUSD";
    RateLimiter limiter;

public:
    GeminiClient() : limiter(2) {}

    future<OrderBook> fetch_async() {
        return limiter.schedule([this]() {

            string response = http_get(url);
            auto data = json::parse(response);

            vector<pair<double,double>> bids, asks;

            for (auto& b : data["bids"]) {
                bids.emplace_back(
                    stod(b["price"].get<string>()),
                    stod(b["amount"].get<string>())
                );
            }

            for (auto& a : data["asks"]) {
                asks.emplace_back(
                    stod(a["price"].get<string>()),
                    stod(a["amount"].get<string>())
                );
            }

            return OrderBook{bids, asks};
        });
    }
};

// -----------------------------
// Aggregation
// -----------------------------

OrderBook aggregate(const vector<OrderBook>& books) {
    vector<pair<double,double>> bids, asks;

    for (const auto& book : books) {
        bids.insert(bids.end(), book.first.begin(), book.first.end());
        asks.insert(asks.end(), book.second.begin(), book.second.end());
    }

    sort(bids.begin(), bids.end(),
         [](auto& a, auto& b) { return a.first > b.first; });

    sort(asks.begin(), asks.end(),
         [](auto& a, auto& b) { return a.first < b.first; });

    return {bids, asks};
}

// -----------------------------
// Execution Price Calculation
// -----------------------------

double calculate_buy(const vector<pair<double,double>>& asks, double qty) {
    double remaining = qty;
    double cost = 0.0;

    for (auto& [price, amount] : asks) {
        if (remaining <= 0) break;

        double take = min(amount, remaining);
        cost += take * price;
        remaining -= take;
    }

    if (remaining > 0)
        throw runtime_error("Not enough liquidity to buy");

    return cost;
}

double calculate_sell(const vector<pair<double,double>>& bids, double qty) {
    double remaining = qty;
    double revenue = 0.0;

    for (auto& [price, amount] : bids) {
        if (remaining <= 0) break;

        double take = min(amount, remaining);
        revenue += take * price;
        remaining -= take;
    }

    if (remaining > 0)
        throw runtime_error("Not enough liquidity to sell");

    return revenue;
}

// -----------------------------
// Format Helper
// -----------------------------

string format_money(double value) {
    stringstream ss;
    ss << fixed << setprecision(2) << value;
    string s = ss.str();

    int insertPosition = s.find('.') - 3;
    while (insertPosition > 0) {
        s.insert(insertPosition, ",");
        insertPosition -= 3;
    }

    return s;
}

// -----------------------------
// Main
// -----------------------------

int main(int argc, char* argv[]) {

    double qty = 10.0;     // default value

    for (int i = 1; i < argc; ++i) {
        if (string(argv[i]) == "--qty" && i + 1 < argc) {
            qty = stod(argv[i + 1]);
        }
    }

    try {
        CoinbaseClient coinbase;
        GeminiClient gemini;

        auto f1 = coinbase.fetch_async();
        auto f2 = gemini.fetch_async();

        OrderBook book1 = f1.get();
        OrderBook book2 = f2.get();

        OrderBook combined = aggregate({book1, book2});

        double buy_price = calculate_buy(combined.second, qty);
        double sell_price = calculate_sell(combined.first, qty);

        cout << "To buy " << (double)qty << " BTC: $"
             << format_money(buy_price) << endl;

        cout << "To sell " << (double)qty << " BTC: $"
             << format_money(sell_price) << endl;
    }
    catch (const exception& e) {
        cerr << "Error: " << e.what() << endl;
        return 1;
    }

    return 0;
}
