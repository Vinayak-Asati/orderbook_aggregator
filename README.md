# BTC-USD Order Book Aggregator (C++)

## Overview

This project implements a BTC-USD order book aggregator in modern C++ (C++17).

It fetches live order book data from:

* **Coinbase Exchange**
* **Gemini Exchange**

The program aggregates liquidity across both exchanges and calculates the total execution price for:

* Buying a specified quantity of BTC
* Selling a specified quantity of BTC

The default quantity is **10 BTC**, and it can be overridden via a CLI argument.

---

## Features

* Fetches live order books from Coinbase and Gemini
* Aggregates bids and asks into a unified order book
* Enforces per-exchange rate limiting (1 call / 2 seconds)
* Asynchronous, thread-safe design
* Calculates execution prices using pooled liquidity
* Supports `--qty` CLI argument
* Includes error handling and CMake build support

---

## Exchange Endpoints Used

### Coinbase

```
https://api.exchange.coinbase.com/products/BTC-USD/book?level=2
```

### Gemini

```
https://api.gemini.com/v1/book/BTCUSD
```

---

# Design Overview

## Internal Order Book Structure

Both exchanges are normalized into a common internal structure:

```
OrderBook = {
    bids: vector<pair<price, quantity>>,
    asks: vector<pair<price, quantity>>
}
```

After aggregation:

* Bids are sorted in descending order (highest price first)
* Asks are sorted in ascending order (lowest price first)

This ensures correct best-execution price calculation.

---

## Execution Logic

### Buy Logic

To buy BTC:

* Iterate through asks (lowest price first)
* Consume liquidity until requested quantity is fulfilled
* Accumulate total cost

### Sell Logic

To sell BTC:

* Iterate through bids (highest price first)
* Consume liquidity until requested quantity is fulfilled
* Accumulate total revenue

Liquidity from **both exchanges** is pooled before execution.

---


# Project Structure

```
orderbook/
│
├── CMakeLists.txt
├── README.md
└── orderbook_aggregator.cpp
```

---

# Dependencies

This project requires:

* C++17 compatible compiler
* CMake (>= 3.10)
* libcurl
* nlohmann/json

---

## Install Dependencies

```bash
sudo apt update
sudo apt install cmake libcurl4-openssl-dev nlohmann-json3-dev
```

---

# Build Instructions (Using CMake)

## Step 1: Create Build Directory

From project root:

```bash
mkdir build
cd build
```

---

## Step 2: Generate Build Files

```bash
cmake ..
```

CMake will:

* Detect your compiler
* Locate libcurl
* Locate nlohmann_json
* Generate Makefiles

---

## Step 3: Compile

```bash
make
```

The executable `aggregator` will be created inside the `build/` directory.

---

# Running the Program

From inside the `build/` directory:

### Default (10 BTC)

```bash
./aggregator
```

### Custom Quantity

```bash
./aggregator --qty 5
```

---

# Example Output

```
To buy 10 BTC: $673,501.73
To sell 10 BTC: $673,106.78
```

Prices reflect live market data and will vary between executions.

---