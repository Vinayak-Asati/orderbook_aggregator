cmake_minimum_required(VERSION 3.10)

project(OrderBookAggregator)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find required packages
find_package(CURL REQUIRED)
find_package(nlohmann_json REQUIRED)

add_executable(aggregator orderbook_aggregator.cpp)

# Link libraries
target_link_libraries(aggregator
    CURL::libcurl
    nlohmann_json::nlohmann_json
)