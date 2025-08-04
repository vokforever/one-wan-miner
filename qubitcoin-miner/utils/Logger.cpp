#include "utils/Logger.h"
#include <iostream>
#include <filesystem>

// Out-of-class definitions of static data members
std::mutex Logger::mtx_;
std::ofstream Logger::ofs_;
bool Logger::initialized_ = false;

void Logger::init(const std::string& file_path) {
    std::scoped_lock lock(mtx_);
    try {
        std::filesystem::create_directories(std::filesystem::path(file_path).parent_path());
        ofs_.open(file_path, std::ios::out | std::ios::app);
        initialized_ = ofs_.is_open();
    } catch (...) {
        initialized_ = false;
    }
    if (!initialized_) {
        std::cerr << "[Logger] Failed to open log file: " << file_path << std::endl;
    }
}

void Logger::info(const std::string& msg)  { write("INFO",  msg); }
void Logger::warn(const std::string& msg)  { write("WARN",  msg); }
void Logger::error(const std::string& msg) { write("ERROR", msg); }

void Logger::log_gpu(int device_id, const std::string& msg) {
    std::ostringstream oss;
    oss << "[GPU " << device_id << "] " << msg;
    write("INFO", oss.str());
}

void Logger::write(const char* level, const std::string& msg) {
    std::scoped_lock lock(mtx_);
    std::string line = now_iso8601() + " [" + level + "] " + msg + "\n";
    if (initialized_) {
        ofs_ << line;
        ofs_.flush();
    }
    // Also mirror to stderr for visibility
    std::cerr << line;
}

std::string Logger::now_iso8601() {
    using namespace std::chrono;
    auto now = system_clock::now();
    auto itt = system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &itt);
#else
    gmtime_r(&itt, &tm);
#endif
    auto ms = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y-%m-%dT%H:%M:%S") << '.'
        << std::setw(3) << std::setfill('0') << ms.count() << "Z";
    return oss.str();
}