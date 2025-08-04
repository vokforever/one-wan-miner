#pragma once
#include <string>
#include <mutex>
#include <fstream>
#include <sstream>
#include <chrono>
#include <iomanip>

class Logger {
public:
    static void init(const std::string& file_path);
    static void info(const std::string& msg);
    static void warn(const std::string& msg);
    static void error(const std::string& msg);
    static void log_gpu(int device_id, const std::string& msg);

private:
    static void write(const char* level, const std::string& msg);
    static std::string now_iso8601();

    // Use C++17 static data members with out-of-class definitions for CUDA host compiler compatibility
    static std::mutex mtx_;
    static std::ofstream ofs_;
    static bool initialized_;
};