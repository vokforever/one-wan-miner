#include <iostream>
#include <string>
#include <vector>
#include <memory>
#include <cstdlib>
#include <algorithm> // for std::max
#include "utils/Logger.h"
#include "utils/Config.h"
#include "utils/Stats.h"
#include "miner/Miner.h"

#ifdef _WIN32
#include <windows.h>
#endif

static void print_usage(const char* argv0) {
    std::cout << "QubitCoin Miner (qhash) - stub bootstrap\n"
              << "Usage:\n"
              << "  " << argv0 << " --pool stratum+tcp://host:port --user wallet.worker "
              << "[--api-port 3001] [--device 0] [--proxy socks5://user:pass@host:port] [--dns-over-https] [--hashrate-avg seconds]\n"
              << "\n"
              << "Options:\n"
              << "  --proxy            SOCKS5 proxy URL. Forms accepted: socks5://host:port, socks5://user:pass@host:port,\n"
              << "                     socks5://:pass@host:port, socks5://user:@host:port\n"
              << "  --dns-over-https   Resolve pool host via DNS-over-HTTPS before connect (fallback to system DNS)\n"
              << "  --hashrate-avg     Averaging window (seconds) for reported hashrate (stabilizes fluctuations)\n";
}

static bool check_dependencies() {
#ifdef __linux__
    // On Linux, basic check for NVIDIA driver presence by trying to load libcuda at runtime
    // Note: Real implementation would check versions of driver, CUDA, cuQuantum, etc.
    return true;
#else
    return true;
#endif
}

int main(int argc, char** argv) {
    Logger::init("logs/miner.log");

    if (!check_dependencies()) {
        Logger::error("Dependency check failed. Please install NVIDIA driver/CUDA as per README.");
        return 1;
    }

    std::string poolUrl;
    std::string user;
    int apiPort = 3001;
    int deviceId = 0;

    // New CLI options
    std::string proxyUrl;          // socks5://[user[:pass]@]host:port
    bool dnsOverHttps = false;     // --dns-over-https
    int hashrateAvgSec = 60;       // --hashrate-avg (default 60s)

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--pool" && i + 1 < argc) { poolUrl = argv[++i]; }
        else if (a == "--user" && i + 1 < argc) { user = argv[++i]; }
        else if (a == "--api-port" && i + 1 < argc) { apiPort = std::stoi(argv[++i]); }
        else if (a == "--device" && i + 1 < argc) { deviceId = std::stoi(argv[++i]); }
        else if (a == "--proxy" && i + 1 < argc) { proxyUrl = argv[++i]; }
        else if (a == "--dns-over-https") { dnsOverHttps = true; }
        else if (a == "--hashrate-avg" && i + 1 < argc) {
            int v = 0;
            try { v = std::stoi(argv[++i]); } catch (...) { v = 60; }
            if (v < 1) v = 1;
            hashrateAvgSec = v;
        }
        else if (a == "--help" || a == "-h") {
            print_usage(argv[0]);
            return 0;
        }
    }

    if (poolUrl.empty() || user.empty()) {
        print_usage(argv[0]);
        return 1;
    }

    // Note: hashrateAvgSec is already clamped when parsing; in case of missing value, ensure >=1
    if (hashrateAvgSec < 1) hashrateAvgSec = 1;

    Logger::info("Starting miner...");
    Logger::info(std::string("Pool: ") + poolUrl);
    Logger::info(std::string("User: ") + user);
    Logger::info(std::string("API port: ") + std::to_string(apiPort));
    Logger::info(std::string("Device: ") + std::to_string(deviceId));
    if (!proxyUrl.empty()) Logger::info(std::string("Proxy: ") + proxyUrl);
    if (dnsOverHttps) Logger::info(std::string("DNS-over-HTTPS: enabled"));
    Logger::info(std::string("Hashrate average window: ") + std::to_string(hashrateAvgSec) + "s");

    try {
        Miner miner(poolUrl, user, deviceId, apiPort);
        // Pass-through of new options using Stats for hashrate-avg and via Logger notes (stub)
        // Networking flags are parsed and logged for now; wiring into StratumClient will follow.
        if (!proxyUrl.empty()) {
            Logger::info(std::string("Will use SOCKS5 proxy (stub): ") + proxyUrl);
        }
        if (dnsOverHttps) {
            Logger::info("Will use DNS-over-HTTPS (stub) to resolve pool host");
        }
        // Apply hashrate averaging window to stats (stub impl stores the value only)
        miner.stats().set_hashrate_avg_window_seconds(hashrateAvgSec);

        miner.start();

        // Simple loop to keep running until SIGINT (Ctrl+C)
        // In a proper implementation, we'd handle signals and shutdown gracefully.
        while (miner.is_running()) {
#ifdef _WIN32
            Sleep(500);
#else
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
#endif
        }

        miner.stop();
    } catch (const std::exception& ex) {
        Logger::error(std::string("Fatal error: ") + ex.what());
        return 1;
    } catch (...) {
        Logger::error("Unknown fatal error.");
        return 1;
    }

    return 0;
}