#pragma once
#include <thread>
#include <memory>
#include <string>

// Vendor single-headers are expected at vendor/httplib.h and vendor/json.hpp
#include "vendor/httplib.h"
#include "vendor/json.hpp"

class Miner;

class ApiServer {
public:
    ApiServer(Miner& miner, int port);
    ~ApiServer();

    void start();
    void stop();

private:
    Miner& miner_;
    int port_{3001};
    std::unique_ptr<httplib::Server> server_;
    std::thread th_;
};