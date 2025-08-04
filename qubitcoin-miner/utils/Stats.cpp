#include "utils/Stats.h"
#include <chrono>

// Avoid name clash with C clock_t; alias chrono clock with a distinct name
using steady_clock_t = std::chrono::steady_clock;

void Stats::set_start_time() {
    auto now = std::chrono::duration_cast<std::chrono::seconds>(
        steady_clock_t::now().time_since_epoch()).count();
    start_epoch_.store(static_cast<uint64_t>(now), std::memory_order_relaxed);
}

uint64_t Stats::uptime_seconds() const {
    auto now = std::chrono::duration_cast<std::chrono::seconds>(
        steady_clock_t::now().time_since_epoch()).count();
    auto start = start_epoch_.load(std::memory_order_relaxed);
    if (start == 0) return 0;
    return static_cast<uint64_t>(now) - start;
}

void Stats::set_total_hashrate_khs(double v) {
    total_khs_.store(v, std::memory_order_relaxed);
}

double Stats::total_hashrate_khs() const {
    return total_khs_.load(std::memory_order_relaxed);
}

void Stats::inc_shares_accepted(uint64_t n) {
    shares_ok_.fetch_add(n, std::memory_order_relaxed);
}

void Stats::inc_shares_rejected(uint64_t n) {
    shares_bad_.fetch_add(n, std::memory_order_relaxed);
}

uint64_t Stats::shares_accepted() const {
    return shares_ok_.load(std::memory_order_relaxed);
}

uint64_t Stats::shares_rejected() const {
    return shares_bad_.load(std::memory_order_relaxed);
}

void Stats::set_gpus(std::vector<GpuStat> g) {
    std::lock_guard<std::mutex> lk(mtx_);
    gpus_ = std::move(g);
}

std::vector<GpuStat> Stats::gpus() const {
    std::lock_guard<std::mutex> lk(mtx_);
    return gpus_;
}

void Stats::set_hashrate_avg_window_seconds(int seconds) {
    if (seconds < 1) seconds = 1;
    hashrate_avg_window_sec_.store(seconds, std::memory_order_relaxed);
}

int Stats::get_hashrate_avg_window_seconds() const {
    return hashrate_avg_window_sec_.load(std::memory_order_relaxed);
}