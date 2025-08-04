#pragma once
#include <string>
#include <functional>
#include <atomic>
#include <thread>
#include <vector>
#include <mutex>
#include <cstdint>
#include <condition_variable>
#include <array>

struct Job {
    std::string job_id;

    // From simplified pool notify used in this miner
    std::string blob_hex;              // compact 32B blob in hex, used by current implementation

    // BTC-like fields (reserved if pool switches to BTC-style notify)
    std::string prevhash_hex;
    std::string coinbase1_hex;
    std::string coinbase2_hex;
    std::vector<std::string> merkle_branches_hex;
    std::string version_hex;
    std::string nbits_hex;
    std::string ntime_hex;
    bool clean = true;

    // Derived buffers
    std::vector<uint8_t> blob_bin;     // decoded blob_hex bytes (what kernels currently use)

    // Additional derived binary buffers (for BTC-like path; currently unused)
    std::vector<uint8_t> coinbase1;
    std::vector<uint8_t> coinbase2;
    std::vector<std::array<uint8_t,32>> merkle_branches;
    std::array<uint8_t,4> version{};
    std::array<uint8_t,4> nbits{};
    std::array<uint8_t,4> ntime{};

    // Extranonce/target
    std::string extranonce1_hex;       // from subscribe result (if any)
    size_t extranonce2_size{4};        // from subscribe result (if any)
    double difficulty{0.0};
    std::array<uint8_t, 32> target_be{}; // 256-bit big-endian target for comparison
};

class StratumClient {
public:
    using JobCallback = std::function<void(const Job&)>;
    StratumClient(const std::string& url, const std::string& user, JobCallback cb);
    ~StratumClient();

    void start();
    void stop();

    // Submit share to pool (current pool expects: user, job_id, nonce_hex, result_hex)
    void submit(const std::string& job_id,
                const std::string& nonce_hex,
                const std::string& result_hex);

    // (Reserved) BTC-like submit variant: worker, job_id, extranonce2, ntime, nonce
    void submit_btc_style(const std::string& job_id,
                          const std::string& extranonce2_hex,
                          const std::string& ntime_hex,
                          const std::string& nonce_hex);

    // Optional: suggest difficulty to the pool after auth
    void suggest_difficulty(uint64_t diff);

    // Accessors
    double current_difficulty() const { return current_diff_.load(std::memory_order_relaxed); }

private:
    void io_loop();
    void recv_loop(int sock);
    void handle_json_line(const std::string& line);
    void send_json(const std::string& json);

    // Target helpers
    static std::array<uint8_t,32> nbits_to_target_be(const std::string& nbits_hex);
    static std::array<uint8_t,32> diff_to_target_be(double diff); // fallback

    // Declared helpers implemented in .cpp
    static std::string diff_to_target_hex(double diff);
    static std::array<uint8_t,32> target_hex_to_be(const std::string& hex);

    // Hex utils
    static bool hex_to_bytes(const std::string& hex, std::vector<uint8_t>& out);
    static std::array<uint8_t,32> hex_to_32bytes(const std::string& hex);

    // connection params
    std::string url_;
    std::string user_;
    std::string host_;
    uint16_t port_{0};

    JobCallback on_new_job_;

    // state
    std::atomic<bool> running_{false};
    std::thread io_thread_;
    std::mutex send_mtx_;
    int sock_{-1};

    std::atomic<double> current_diff_{0.0};

    // subscribe state
    std::string extranonce1_;
    size_t extranonce2_size_{4};

    // ids
    std::atomic<uint64_t> next_id_{1};

    // logging
    void log_tx(const std::string& s);
    void log_rx(const std::string& s);
};