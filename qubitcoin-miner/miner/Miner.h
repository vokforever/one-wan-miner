#pragma once
#include <string>
#include <atomic>
#include <thread>
#include <memory>
#include <mutex>
#include <vector>
#include "utils/Stats.h"
#include "stratum/StratumClient.h"

struct Job;

class StratumClient;
class QhashSolver;
class ApiServer;

class Miner {
public:
    Miner(const std::string& pool_url, const std::string& user, int device_id, int api_port);
    ~Miner();

    void start();
    void stop();
    bool is_running() const { return running_.load(std::memory_order_relaxed); }

    const Stats& stats() const { return stats_; }
    Stats& stats() { return stats_; }

private:
    void on_new_job(const Job& job);
    void mining_loop();

    // Helper to atomically swap current job
    void set_current_job(const Job& job);
    bool get_current_job(Job& out);

    std::string pool_url_;
    std::string user_;
    int device_id_;
    int api_port_;

    std::unique_ptr<StratumClient> stratum_;
    std::unique_ptr<QhashSolver> solver_;
    std::unique_ptr<ApiServer> api_;

    std::atomic<bool> running_{false};
    std::thread worker_;
    Stats stats_;

    // Current active job (protected by mutex)
    std::mutex job_mtx_;
    bool have_job_{false};
    Job current_job_{};

    // Nonce state
    std::atomic<uint64_t> next_start_nonce_{0};
};