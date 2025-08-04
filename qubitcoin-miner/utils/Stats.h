#pragma once
#include <atomic>
#include <cstdint>
#include <vector>
#include <string>
#include <mutex>

struct GpuStat {
    int device_id = 0;
    double hashrate_khs = 0.0;
    double temperature_c = 0.0;
    double power_w = 0.0;
};

class Stats {
public:
    void set_start_time();
    uint64_t uptime_seconds() const;

    void set_total_hashrate_khs(double v);
    double total_hashrate_khs() const;

    void inc_shares_accepted(uint64_t n = 1);
    void inc_shares_rejected(uint64_t n = 1);
    uint64_t shares_accepted() const;
    uint64_t shares_rejected() const;

    void set_gpus(std::vector<GpuStat> g);
    std::vector<GpuStat> gpus() const;

    // New: configure hashrate averaging window (seconds). Stubbed: stored only.
    void set_hashrate_avg_window_seconds(int seconds);
    int get_hashrate_avg_window_seconds() const;

private:
    std::atomic<uint64_t> start_epoch_{0};
    std::atomic<uint64_t> shares_ok_{0};
    std::atomic<uint64_t> shares_bad_{0};
    std::atomic<double> total_khs_{0.0};
    mutable std::mutex mtx_;
    std::vector<GpuStat> gpus_;
    std::atomic<int> hashrate_avg_window_sec_{60};
};