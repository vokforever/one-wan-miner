#include "api/ApiServer.h"
#include "miner/Miner.h"
#include "utils/Stats.h"
#include "utils/Logger.h"

using json = nlohmann::json;

// Helper to disambiguate json number construction for unsigned 64-bit
static inline json json_u64(uint64_t v) {
    return json(static_cast<unsigned long long>(v));
}

ApiServer::ApiServer(Miner& miner, int port) : miner_(miner), port_(port) {}
ApiServer::~ApiServer() { stop(); }

void ApiServer::start() {
#ifdef ENABLE_API
    server_ = std::make_unique<httplib::Server>();

    server_->Get("/", [this](const httplib::Request&, httplib::Response& res) {
        const Stats& st = miner_.stats();
        json j;
        j["uptime_s"] = json_u64(st.uptime_seconds());
        j["hashrate_total_khs"] = st.total_hashrate_khs(); // double
        j["shares_accepted"] = json_u64(st.shares_accepted());
        j["shares_rejected"] = json_u64(st.shares_rejected());

        json arr = json::array();
        for (const auto& g : st.gpus()) {
            json gj;
            gj["device_id"] = g.device_id;          // int
            gj["hashrate_khs"] = g.hashrate_khs;    // double
            gj["temperature_c"] = g.temperature_c;  // double/int
            gj["power_w"] = g.power_w;              // double/int
            arr.push_back(gj);
        }
        j["gpus"] = arr;

        res.set_content(j.dump(2), "application/json");
    });

    th_ = std::thread([this]() {
        Logger::info(std::string("API server listening on 0.0.0.0:") + std::to_string(port_));
        server_->listen("0.0.0.0", port_);
    });
#else
    (void)port_;
#endif
}

void ApiServer::stop() {
#ifdef ENABLE_API
    if (server_) server_->stop();
    if (th_.joinable()) th_.join();
    server_.reset();
#endif
}