## Low-Latency-Trading-Engine

Limit order book and execution engine built for algorithmic trading.
It has a strict focus on memory layout and zero allocation.

## Architecture

- **Execution Engine in C++:** does order matching, book updates and execution
- **Trading Strategies in Python:** runs a simple trained XGBoost model and processes data

The code uses an SPSC queue and shared memory for efficient communication between C++ and Python programs.

## Optimizations

- **No STL:** custom data structures (`fibmap` and `flatmap`) to omit heap allocations
- **Pre-allocated memory pools:** `OrderPool` and `PriceLevelPool` eliminate dynamic alloc latency during execution
- **Prefetching in add order:** `__builtin_prefetch` is used to pull cache lines, so it reduces RAM latency
- **Optimization with `__builtin_expect`**
- **Hardware TSC for measuring time:** `__rdtsc()` bypasses OS overhead
- **Profiling and Benchmarking:** performance validated using Google Benchmark and Linux `perf`

## Benchmark

Performance was tested on a single core using more than 9.4 million Binance order snapshots of L1...L5.

- **Median latency:** `10 ns` (production) / `30 ns` (strict barrier)
- **Mean latency:** `~34 ns`
- **99th percentile latency:** `250 ns`
- **99.9th percentile latency:** `1.97 µs`
- **99.99th percentile latency:** `8.22 µs`
- **Instructions Per Cycle (IPC):**
  - `~2.4 IPC` (overlapping operations).
  - `~2.1 IPC` (strict barrier).
- **Total time for 9.4 million orders:** `586 ms`

## Build and Run
*Note: First run `live_data_sniper.py` and write the data to `binance_top5_data.csv`. If you have your own L1...L5 data in the form of
`timestamp L1_bid_price, L1_bid_vol, ..., L5_bid_price, L5_bid_vol, L1_ask_price, L1_ask_vol, ..., L5_ask_price, L5_ask_vol`*

*then save the data in the `/ml` directory*

Run the main execution engine:
```bash
g++ -O3 -std=c++20 -march=native src/main.cpp -o matching_engine
taskset -c 2 ./matching_engine
```

Run the Google Benchmark test with:
```bash
g++ -O3 -std=c++20 -march=native -I./include src/lob_bench.cpp -o lob_bench -lbenchmark -lpthread
perf stat setarch $(uname -m) -R ./lob_bench
```
