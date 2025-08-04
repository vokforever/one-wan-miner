#include "miner/Miner.h"
#include "utils/Logger.h"
#include "utils/Stats.h"
#include "stratum/StratumClient.h"
#include "miner/QhashSolver.h"
#ifdef ENABLE_API
#include "api/ApiServer.h"
#endif
#include <chrono>

Miner::Miner(const std::string& pool_url, const std::string& user, int device_id, int api_port)
    : pool_url_(pool_url), user_(user), device_id_(device_id), api_port_(api_port) {
    stats_.set_start_time();
}

Miner::~Miner() {
    stop();
}

void Miner::start() {
    if (running_.exchange(true)) return;

    // Create solver
    solver_ = std::make_unique<QhashSolver>(device_id_);

    // Create stratum client
    stratum_ = std::make_unique<StratumClient>(pool_url_, user_,
        [this](const Job& job){ this->on_new_job(job); });

#ifdef ENABLE_API
    // Lazy init API after we have miner ready
    api_ = std::make_unique<ApiServer>(*this, api_port_);
    api_->start();
#endif

    stratum_->start();

    // Mining worker loop
    worker_ = std::thread([this]{ this->mining_loop(); });

    Logger::info("Miner started.");
}

void Miner::stop() {
    if (!running_.exchange(false)) return;

    if (stratum_) stratum_->stop();
#ifdef ENABLE_API
    if (api_) api_->stop();
#endif

    if (worker_.joinable()) worker_.join();

    solver_.reset();
    stratum_.reset();
#ifdef ENABLE_API
    api_.reset();
#endif
    Logger::info("Miner stopped.");
}

void Miner::set_current_job(const Job& job) {
    std::lock_guard<std::mutex> lk(job_mtx_);
    current_job_ = job;
    have_job_ = true;
    // reset nonce sweep if clean job
    if (job.clean) {
        next_start_nonce_.store(0, std::memory_order_relaxed);
    }
}

bool Miner::get_current_job(Job& out) {
    std::lock_guard<std::mutex> lk(job_mtx_);
    if (!have_job_) return false;
    out = current_job_;
    return true;
}

void Miner::on_new_job(const Job& job) {
    size_t blobBytes = 0;
    #if 1
    // Prefer compact blob if provided by pool
    blobBytes = job.blob_hex.empty() ? 0 : (job.blob_hex.size() / 2);
    #endif
    Logger::info(std::string("New job: id=") + job.job_id +
                 " diff=" + std::to_string(job.difficulty) +
                 " blobBytes=" + std::to_string(blobBytes));
    set_current_job(job);
}

void Miner::mining_loop() {
    using namespace std::chrono;
    const uint64_t nonce_stride = 1ULL << 24; // step window per attempt (tunable)
    auto last_hashrate_update = steady_clock::now();
    uint64_t hashes_done_window = 0;

    while (running_.load(std::memory_order_relaxed)) {
        Job job;
        if (!get_current_job(job)) {
            std::this_thread::sleep_for(milliseconds(100));
            continue;
        }

        // Obtain a nonce window
        uint64_t start_nonce = next_start_nonce_.fetch_add(nonce_stride, std::memory_order_relaxed);
        uint64_t found_nonce = 0;
        std::string digest_hex;
        bool found = solver_->solve(job, start_nonce, found_nonce, &digest_hex);
        hashes_done_window += nonce_stride;

        // Update hashrate every second
        auto now = steady_clock::now();
        if (now - last_hashrate_update >= seconds(1)) {
            double khs = (double)hashes_done_window / 1000.0 / duration_cast<seconds>(now - last_hashrate_update).count();
            stats_.set_total_hashrate_khs(khs);
            hashes_done_window = 0;
            last_hashrate_update = now;
        }

        if (found) {
            // Submit nonce + digest hex (now produced by solver in phase 1 via cuStateVec/Keccak placeholder)
            char nonce_hex[17];
            std::snprintf(nonce_hex, sizeof(nonce_hex), "%016llx", (unsigned long long)found_nonce);

            const std::string result_hex = digest_hex; // hex string of 32 bytes

            // This miner/pool uses mining.submit(user, job_id, nonce, result)
            // The StratumClient currently exposes submit(...) in cpp but not in header; use the same signature here.
            stratum_->submit(job.job_id, nonce_hex, result_hex);

            Logger::info(std::string("Submitted share nonce=") + nonce_hex +
                         " result=" + (result_hex.size()>=16 ? result_hex.substr(0,16) : result_hex) + "..." +
                         " job=" + job.job_id);
            // Stats will be updated upon stratum accepted/rejected responses.
        }

        // Small backoff to avoid tight spin if kernel is extremely fast in stub
        if (!found) {
            std::this_thread::sleep_for(milliseconds(1));
        }
    }
}