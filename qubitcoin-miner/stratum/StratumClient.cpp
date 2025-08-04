#include "stratum/StratumClient.h"
#include "utils/Logger.h"
#include "vendor/json.hpp"
#include <chrono>
#include <regex>
#include <sstream>
#include <cstring>
#include <iomanip>
#include <iomanip>
#include <cmath>

#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #pragma comment(lib, "Ws2_32.lib")
  using socket_t = SOCKET;
  static bool wsa_inited = false;
  static void ensure_wsa() {
      if (!wsa_inited) {
          WSADATA wsaData;
          if (WSAStartup(MAKEWORD(2,2), &wsaData) != 0) {
              Logger::error("WSAStartup failed");
          } else {
              wsa_inited = true;
          }
      }
  }
  static void close_socket(socket_t s){ if(s!=INVALID_SOCKET) closesocket(s); }
#else
  #include <arpa/inet.h>
  #include <netdb.h>
  #include <sys/socket.h>
  #include <unistd.h>
  using socket_t = int;
  static void close_socket(socket_t s){ if(s>=0) ::close(s); }
#endif

using json = nlohmann::json;

static bool parse_stratum_url(const std::string& url, std::string& host, uint16_t& port) {
    // Accept forms like stratum+tcp://host:port
    std::regex re(R"(^(?:stratum\+tcp://)?([^:/]+):(\d+)$)");
    std::smatch m;
    if (!std::regex_match(url, m, re)) return false;
    host = m[1];
    port = static_cast<uint16_t>(std::stoi(m[2]));
    return true;
}

StratumClient::StratumClient(const std::string& url, const std::string& user, JobCallback cb)
    : url_(url), user_(user), on_new_job_(std::move(cb)) {
    parse_stratum_url(url_, host_, port_);
}

StratumClient::~StratumClient() {
    stop();
}

void StratumClient::start() {
    if (running_.exchange(true)) return;
    io_thread_ = std::thread([this]{ this->io_loop(); });
}

void StratumClient::stop() {
    if (!running_.exchange(false)) return;
#ifdef _WIN32
    if (sock_ != INVALID_SOCKET) shutdown(sock_, SD_BOTH);
#else
    if (sock_ >= 0) ::shutdown(sock_, SHUT_RDWR);
#endif
    if (io_thread_.joinable()) io_thread_.join();
#ifdef _WIN32
    if (sock_ != INVALID_SOCKET) closesocket(sock_);
#else
    if (sock_ >= 0) ::close(sock_);
#endif
    sock_ =
#ifdef _WIN32
        INVALID_SOCKET
#else
        -1
#endif
    ;
}

void StratumClient::suggest_difficulty(uint64_t diff) {
    json j;
    j["id"] = json(static_cast<unsigned long long>(next_id_++));
    j["method"] = "mining.suggest_difficulty";
    json params = json::array();
    // Be explicit to avoid ambiguity with older nlohmann::json
    params.push_back(json(static_cast<unsigned long long>(diff)));
    j["params"] = params;
    log_tx(j.dump());
    send_json(j.dump());
}

void StratumClient::submit(const std::string& job_id, const std::string& nonce_hex, const std::string& result_hex) {
    json j;
    j["id"] = json(static_cast<unsigned long long>(next_id_++));
    j["method"] = "mining.submit";
    json params = json::array();
    params.push_back(json(user_));
    params.push_back(json(job_id));
    params.push_back(json(nonce_hex));
    params.push_back(json(result_hex));
    j["params"] = params;
    log_tx(j.dump());
    send_json(j.dump());
}

void StratumClient::io_loop() {
#ifdef _WIN32
    ensure_wsa();
#endif
    while (running_.load(std::memory_order_relaxed)) {
        // Resolve
        addrinfo hints{};
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_family = AF_UNSPEC;
        addrinfo* res = nullptr;
        std::string port_str = std::to_string(port_);
        int rc = getaddrinfo(host_.c_str(), port_str.c_str(), &hints, &res);
        if (rc != 0 || !res) {
#ifdef _WIN32
            Logger::error("Stratum DNS resolve failed");
#else
            Logger::error("Stratum DNS resolve failed: " + std::string(gai_strerror(rc)));
#endif
            std::this_thread::sleep_for(std::chrono::seconds(3));
            continue;
        }

        // Connect
        socket_t s =
#ifdef _WIN32
            INVALID_SOCKET
#else
            -1
#endif
        ;
        for (addrinfo* p = res; p; p = p->ai_next) {
            s = (socket_t)socket(p->ai_family, p->ai_socktype, p->ai_protocol);
#ifdef _WIN32
            if (s == INVALID_SOCKET) continue;
            if (connect(s, p->ai_addr, (int)p->ai_addrlen) == 0) break;
            closesocket(s); s = INVALID_SOCKET;
#else
            if (s < 0) continue;
            if (connect(s, p->ai_addr, p->ai_addrlen) == 0) break;
            ::close(s); s = -1;
#endif
        }
        freeaddrinfo(res);

#ifdef _WIN32
        if (s == INVALID_SOCKET) {
#else
        if (s < 0) {
#endif
            Logger::error("Stratum connect failed");
            std::this_thread::sleep_for(std::chrono::seconds(3));
            continue;
        }

        sock_ = s;
        Logger::info(std::string("[qhash] Connected to: ") + url_);

        // Send subscribe
        {
            json j;
            j["id"] = json(static_cast<unsigned long long>(next_id_++));
            j["method"] = "mining.subscribe";
            json params = json::array();
            params.push_back(json("qubitcoin-miner/0.1"));
            j["params"] = params;
            log_tx(j.dump());
            send_json(j.dump());
        }
        // Send authorize
        {
            json j;
            j["id"] = json(static_cast<unsigned long long>(next_id_++));
            j["method"] = "mining.authorize";
            json params = json::array();
            params.push_back(json(user_));
            params.push_back(json("x"));
            j["params"] = params;
            log_tx(j.dump());
            send_json(j.dump());
        }

        // Start recv loop
        recv_loop(s);

        // Close and retry
        close_socket(s);
        sock_ =
#ifdef _WIN32
            INVALID_SOCKET
#else
            -1
#endif
        ;
        if (running_.load()) {
            Logger::warn("Stratum disconnected, retrying in 3s...");
            std::this_thread::sleep_for(std::chrono::seconds(3));
        }
    }
}

void StratumClient::recv_loop(int sraw) {
    std::string buf;
    buf.reserve(8192);
    char tmp[4096];
    while (running_.load(std::memory_order_relaxed)) {
#ifdef _WIN32
        int n = recv(sraw, tmp, sizeof(tmp), 0);
        if (n == SOCKET_ERROR || n == 0) break;
#else
        int n = (int)::recv(sraw, tmp, sizeof(tmp), 0);
        if (n <= 0) break;
#endif
        buf.append(tmp, tmp + n);
        // messages are delimited by '\n'
        size_t pos;
        while ((pos = buf.find('\n')) != std::string::npos) {
            std::string line = buf.substr(0, pos);
            buf.erase(0, pos + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            log_rx(line);
            handle_json_line(line);
        }
    }
}

void StratumClient::handle_json_line(const std::string& line) {
    // Robust parsing for very old vendor/json.hpp that lacks stream >> and many helpers.
    // We will parse minimally using nlohmann::json::parser callback if available is unknown,
    // so instead do a hand-rolled extraction of fields we care about using regex and fallback.

    // Fast-path: detect method with regex first to branch behavior.
    std::smatch m;
    std::regex method_re(R"raw("method"\s*:\s*"([^"]+)")raw");
    std::string method;
    if (std::regex_search(line, m, method_re) && m.size() > 1) {
        method = m[1].str();
    }

    // Determine if this is a response vs notification by checking for "id":null
    bool id_is_null = false;
    {
        std::regex idnull_re(R"raw("id"\s*:\s*null)raw");
        id_is_null = std::regex_search(line, idnull_re);
    }
    // If "id" key absent, treat as notification as well:
    bool has_id = false;
    {
        std::regex idkey_re(R"raw("id"\s*:)raw");
        has_id = std::regex_search(line, idkey_re);
    }
    bool is_notification = (!has_id) || id_is_null;

    // Handle difficulty set: {"method":"mining.set_difficulty","params":[<number>], ...}
    if (is_notification && method == "mining.set_difficulty") {
        std::regex diff_re(R"raw("params"\s*:\s*\[\s*([0-9]+(?:\.[0-9]+)?)\s*\])raw");
        if (std::regex_search(line, m, diff_re) && m.size() > 1) {
            double diff = 0.0;
            try { diff = std::stod(m[1].str()); } catch (...) { diff = 0.0; }
            if (diff > 0.0) {
                current_diff_.store(diff, std::memory_order_relaxed);
                Logger::info(std::string("[qhash] Difficulty set to ") + std::to_string(diff));
            }
        }
        return;
    }

    // Handle notify: expect params like ["jobid","blobhex",diff?,...,clean?]
    if (is_notification && (method == "mining.notify" || method == "mining.notify_job" || method == "mining.notifyq")) {
        Job job;
        job.difficulty = current_diff_.load(std::memory_order_relaxed);
        job.clean = true;

        // Extract params array as a substring to perform simple parsing
        std::regex params_re(R"raw("params"\s*:\s*(\[[^\]]*\]))raw");
        if (std::regex_search(line, m, params_re) && m.size() > 1) {
            std::string params = m[1].str();

            // param[0]: job_id (string)
            std::regex p0_re(R"raw(\[\s*"([^"]*)")raw");
            if (std::regex_search(params, m, p0_re) && m.size() > 1) {
                job.job_id = m[1].str();
            }

            // param[1]: blob_hex (string) - after job_id and comma(s)
            std::regex p1_re(R"raw(\[\s*"[^"]*"\s*,\s*"([^"]*)")raw");
            if (std::regex_search(params, m, p1_re) && m.size() > 1) {
                job.blob_hex = m[1].str();
            }

            // param[2]: difficulty (number, optional)
            std::regex p2_re(R"raw(\[\s*"[^"]*"\s*,\s*"[^"]*"\s*,\s*([0-9]+(?:\.[0-9]+)?))raw");
            if (std::regex_search(params, m, p2_re) && m.size() > 1) {
                try {
                    double maybe = std::stod(m[1].str());
                    if (maybe > 0.0) job.difficulty = maybe;
                } catch (...) {}
            }

            // param[4]: clean (bool, optional) - naive capture of the 5th item
            std::regex p4_re(R"raw(\[\s*"[^"]*"\s*,\s*"[^"]*"(?:\s*,\s*[^,\]]+){2}\s*,\s*(true|false))raw");
            if (std::regex_search(params, m, p4_re) && m.size() > 1) {
                std::string v = m[1].str();
                job.clean = (v == "true");
            }
        }

        // compute target from difficulty
        std::string target_hex = StratumClient::diff_to_target_hex(job.difficulty);
        job.target_be = StratumClient::target_hex_to_be(target_hex);

        // decode blob hex -> bin
        job.blob_bin.clear();
        job.blob_bin.reserve(job.blob_hex.size() / 2);
        for (size_t i = 0; i + 1 < job.blob_hex.size(); i += 2) {
            uint8_t byte = 0;
            try { byte = (uint8_t)std::stoul(job.blob_hex.substr(i, 2), nullptr, 16); } catch (...) { byte = 0; }
            job.blob_bin.push_back(byte);
        }

        if (on_new_job_) on_new_job_(job);
        Logger::info(std::string("[qhash] New job ") + job.job_id + " diff " + std::to_string(job.difficulty));
        return;
    }

    // Response path: parse submit result/accepted-rejected and errors
    if (has_id) {
        // Basic error surface
        std::regex err_re(R"raw("error"\s*:\s*(null|[^,}]+))raw");
        if (std::regex_search(line, m, err_re) && m.size() > 1) {
            std::string err = m[1].str();
            if (err != "null") {
                Logger::warn(std::string("Stratum error: ") + err);
            }
        }
        // Detect boolean result true/false for submit
        std::regex res_re(R"raw("result"\s*:\s*(true|false))raw");
        if (std::regex_search(line, m, res_re) && m.size() > 1) {
            bool ok = (m[1].str() == "true");
            if (ok) {
                Logger::info("[qhash] Share accepted");
            } else {
                Logger::warn("[qhash] Share rejected");
            }
        }
    }
}

void StratumClient::send_json(const std::string& s) {
    std::lock_guard<std::mutex> lk(send_mtx_);
    if (
#ifdef _WIN32
        sock_ == INVALID_SOCKET
#else
        sock_ < 0
#endif
    ) return;
    std::string line = s;
    line.push_back('\n');
#ifdef _WIN32
    send(sock_, line.data(), (int)line.size(), 0);
#else
    ::send(sock_, line.data(), line.size(), 0);
#endif
}

std::string StratumClient::diff_to_target_hex(double diff) {
    // Robust, portable computation of target = floor(2^256 / diff) using 256-bit integer via limbs.
    if (diff <= 0.0) diff = 1.0;

    // Represent the quotient Q as 32-byte big-endian buffer by doing division of a big integer by double.
    // We approximate using scaled power-of-two: target ≈ 2^(256 - log2(diff))
    // Let e = floor(256 - log2(diff)); place a single 1-bit at position e and fill lower bits to approximate fractional.
    long double ld = (long double)diff;
    // Avoid libm long-double funcs on musl/old libstdc++; use double math safely
    long double log2d = std::log((double)ld) / std::log(2.0);
    long double p = 256.0L - log2d; // desired bit position (fractional)
    if (p < 0.0L) p = 0.0L;
    if (p > 256.0L) p = 256.0L;
    int e = (int)std::floor((double)p);            // integer bit index
    long double frac = p - (long double)e;

    // Initialize zero target
    std::array<uint8_t,32> T{};

    // Place the highest bit at position e (0 = MSB of 256-bit number)
    if (e >= 0 && e < 256) {
        int byte_index = e / 8;           // 0..31 (0 = MSB byte)
        int bit_in_byte = 7 - (e % 8);    // MSB-first
        T[byte_index] |= (uint8_t)(1u << bit_in_byte);
    }

    // Add a fractional component by setting following bits proportional to frac (heuristic)
    // We set k subsequent bits based on frac to approximate magnitude between 2^e and 2^(e+1).
    int k = 8; // add up to 8 bits of precision
    for (int i = 1; i <= k; ++i) {
        long double threshold = (long double)i / (long double)(k + 1); // 1/9,2/9,...,8/9
        if (frac >= threshold) {
            int pos = e + i;
            if (pos >= 0 && pos < 256) {
                int byte_index = pos / 8;
                int bit_in_byte = 7 - (pos % 8);
                T[byte_index] |= (uint8_t)(1u << bit_in_byte);
            }
        } else {
            break;
        }
    }

    // Convert to hex
    std::ostringstream oss;
    oss << std::hex << std::nouppercase << std::setfill('0');
    for (int i=0;i<32;i++){
        oss << std::setw(2) << (int)T[i];
    }
    return oss.str();
}

std::array<uint8_t,32> StratumClient::target_hex_to_be(const std::string& hex) {
    std::array<uint8_t,32> r{};
    size_t n = std::min<size_t>(hex.size()/2, 32);
    // fill from left (big-endian)
    size_t start = 32 - n;
    for (size_t i=0;i<n;i++){
        uint8_t byte = 0;
        try {
            byte = static_cast<uint8_t>(std::stoul(hex.substr(2*i,2), nullptr, 16));
        } catch (...) {
            byte = 0;
        }
        r[start + i] = byte;
    }
    return r;
}

void StratumClient::log_tx(const std::string& s) {
    Logger::info(std::string("[stratum][tx] ") + s);
}
void StratumClient::log_rx(const std::string& s) {
    Logger::info(std::string("[stratum][rx] ") + s);
}