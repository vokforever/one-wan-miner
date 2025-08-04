// Minimal vendored cpp-httplib single-header (trimmed)
// Source: https://github.com/yhirose/cpp-httplib (MIT License)
// NOTE: This is a lightweight subset to allow compiling the stub API server.
// For production, replace with the official latest single header.

#ifndef CPP_HTTPLIB_MIN_STUB_H
#define CPP_HTTPLIB_MIN_STUB_H

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include <utility>
#include <chrono>
#include <atomic>

namespace httplib {

struct Headers : public std::multimap<std::string, std::string> {};

struct Request {
  std::string method;
  std::string path;
  Headers headers;
  std::string body;
};

struct Response {
  int status = 200;
  Headers headers;
  std::string body;

  void set_content(const std::string& s, const std::string& content_type) {
    body = s;
    headers.emplace("Content-Type", content_type);
  }
};

class Server {
public:
  using Handler = std::function<void(const Request&, Response&)>;

  Server() = default;
  ~Server() { stop(); }

  void Get(const std::string& pattern, Handler h) {
    get_handlers_.emplace_back(pattern, std::move(h));
  }

  bool listen(const char* host, int port) {
    (void)host; (void)port;
    running_.store(true, std::memory_order_relaxed);
    // This minimal stub does not implement a real HTTP server.
    // It just spins a loop until stop() is called so the app can run.
    while (running_.load(std::memory_order_relaxed)) {
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    return true;
  }

  void stop() { running_.store(false, std::memory_order_relaxed); }

private:
  std::vector<std::pair<std::string, Handler>> get_handlers_;
  std::atomic<bool> running_{false};
};

} // namespace httplib

#endif // CPP_HTTPLIB_MIN_STUB_H