#include <benchmark/benchmark.h>
#include <vector>
#include <string>
#include <fstream>
#include <iostream>
#include <sstream>
#include <memory>
#include <pthread.h>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <x86intrin.h> 
#include "../include/LOB.hpp"

struct OrderMsg {
    uint64_t id;
    uint64_t price;
    uint64_t size;
    Side side;
};

std::vector<OrderMsg> warmup_orders;

void pin_to_core(int core_id) {
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(core_id, &cpuset);
    pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);
}

void load_data_once() {
    if (!warmup_orders.empty()) return;

    warmup_orders.reserve(10000000);

    std::ifstream file("ml/binance_top5_data.csv");
    if (!file.is_open()) {
        std::cerr << "binance_top5_data.csv not found" << std::endl;
        exit(1);
    }

    std::string line;
    uint64_t order_id = 1;
    std::string segment;
    double val;

    while (std::getline(file, line)) {
        std::stringstream ss(line);
        std::getline(ss, segment, ',');

        for (int i = 0; i < 5; i++) {
            if (!std::getline(ss, segment, ',')) break;
            val = std::stod(segment);
            uint64_t p = (static_cast<uint64_t>(val * 100.0) % 99999) + 1;

            if (!std::getline(ss, segment, ',')) break;
            val = std::stod(segment);
            uint64_t s = static_cast<uint64_t>(val * 10000.0);

            warmup_orders.push_back({order_id++, p, s, Side::BID});
        }

        for (int i = 0; i < 5; i++) {
            if (!std::getline(ss, segment, ',')) break;
            val = std::stod(segment);
            uint64_t p = (static_cast<uint64_t>(val * 100.0) % 99999) + 1;

            if (!std::getline(ss, segment, ',')) break;
            val = std::stod(segment);
            uint64_t s = static_cast<uint64_t>(val * 10000.0);

            warmup_orders.push_back({order_id++, p, s, Side::ASK});
        }
    }
    std::cout << "[Loader] Wczytano " << warmup_orders.size() << " zlecen." << std::endl;
}

static void BM_PureLOB_AddOrder(benchmark::State& state) {
    pin_to_core(2);
    size_t total_orders = warmup_orders.size();

    size_t prewarm_count = 100000;
    if (prewarm_count > total_orders) prewarm_count = total_orders / 2;

    size_t hot_loop_count = total_orders - prewarm_count;

    std::vector<uint64_t> cycles_vec;
    cycles_vec.resize(hot_loop_count);

    for (auto _ : state) {
        state.PauseTiming();
        auto lob = std::make_unique<LimitOrderBook>();

        uint64_t* cycles_ptr = cycles_vec.data();

        for (size_t i = 0; i < prewarm_count; ++i) {
            lob->add_order(warmup_orders[i].id, warmup_orders[i].price,
                           warmup_orders[i].size, warmup_orders[i].side);
        }

        state.ResumeTiming();

        unsigned int aux;
        size_t ptr_idx = 0;

        for (size_t i = prewarm_count; i < total_orders; ++i) {
            _mm_lfence();
            uint64_t start_cycles = __rdtsc();
            _mm_lfence();

            lob->add_order(warmup_orders[i].id, warmup_orders[i].price,
                           warmup_orders[i].size, warmup_orders[i].side);

            uint64_t end_cycles = __rdtscp(&aux);
            _mm_lfence();

            cycles_ptr[ptr_idx++] = end_cycles - start_cycles;
        }

        benchmark::ClobberMemory();
    }

    state.PauseTiming();

    std::sort(cycles_vec.begin(), cycles_vec.end());

    double p50 = static_cast<double>(cycles_vec[cycles_vec.size() / 2]);
    double p99 = static_cast<double>(cycles_vec[cycles_vec.size() * 99 / 100]);
    double p99_99 = static_cast<double>(cycles_vec[cycles_vec.size() * 9999 / 10000]);
    double p99_9 = static_cast<double>(cycles_vec[cycles_vec.size() * 999 / 1000]);

    double sum = std::accumulate(cycles_vec.begin(), cycles_vec.end(), 0.0);
    double mean = sum / cycles_vec.size();

    double sq_sum = std::inner_product(cycles_vec.begin(), cycles_vec.end(), cycles_vec.begin(), 0.0);
    double variance = (sq_sum / cycles_vec.size()) - (mean * mean);
    double std_dev = std::sqrt(variance);

    const double CPU_GHZ = 3.27;

    state.counters["P50_Cyc"] = p50;
    state.counters["P99_Cyc"] = p99;
    state.counters["P99.99_Cyc"] = p99_99;
    state.counters["STD_Cyc"] = std_dev;

    state.counters["P50_ns"] = p50 / CPU_GHZ;
    state.counters["P99_ns"] = p99 / CPU_GHZ;
    state.counters["P99.99_ns"] = p99_99 / CPU_GHZ;
    state.counters["P99.9_ns"] = p99_9 / CPU_GHZ;

    state.SetItemsProcessed(state.iterations() * hot_loop_count);
    state.ResumeTiming();
}

BENCHMARK(BM_PureLOB_AddOrder)->Unit(benchmark::kNanosecond)->Iterations(1);

int main(int argc, char** argv) {
    load_data_once();

    ::benchmark::Initialize(&argc, argv);
    if (::benchmark::ReportUnrecognizedArguments(argc, argv)) return 1;
    ::benchmark::RunSpecifiedBenchmarks();
    ::benchmark::Shutdown();
    return 0;
}
