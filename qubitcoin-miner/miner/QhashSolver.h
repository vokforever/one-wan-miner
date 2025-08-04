#pragma once
#include "stratum/StratumClient.h"
#include <cstdint>
#include <string>
#include <vector>
#include <array>

#ifdef __CUDACC__
#include <cuda_runtime.h>
#endif

// CUDA-only QHASH path (no cuQuantum dependency at this stage)

enum class GpuArchType {
    NARROW_BUS, // RTX 4060/4060 Ti (128-bit)
    WIDE_BUS,   // RTX 4070+ (192-bit)
    LARGE_VRAM  // RTX 4060 Ti 16GB
};

// Compact device job buffer prepared from Stratum Job
struct DeviceJob {
    // Header/blob prefix without nonce (as bytes to hash)
    const uint8_t* blob;    // device pointer
    uint32_t blob_len;

    // 256-bit big-endian target (as bytes)
    uint8_t target_be[32];

    // Quality threshold (heuristic placeholder, 0 disables)
    uint32_t quality_thr;
};

class QhashSolver {
public:
    explicit QhashSolver(int device_id);
    ~QhashSolver();

    // Attempt to solve given job starting from start_nonce through a fixed window.
    // Returns true if a valid nonce was found and writes it to out_nonce. Also writes
    // result digest hex into out_digest_hex if provided.
    bool solve(const Job& job, uint64_t start_nonce, uint64_t& out_nonce, std::string* out_digest_hex = nullptr);

private:
    void select_kernel();

    // Prepare and upload device job buffers
    void upload_job_(const Job& job);

    int device_id_{0};
    GpuArchType arch_type_{GpuArchType::WIDE_BUS};

    // Device-side job buffers
    uint8_t* d_blob_{nullptr};
    uint32_t d_blob_len_{0};
    DeviceJob d_job_{};
    DeviceJob* d_job_ptr_{nullptr};

    // Result buffers (must be public to allow usage in device kernels across translation units)
public:
    struct DeviceResult {
        uint64_t nonce;
        uint8_t digest[32];
        int found; // 0/1
    };

private:
    DeviceResult* d_result_{nullptr};

    // Host mirror for result
    DeviceResult h_result_{};
};