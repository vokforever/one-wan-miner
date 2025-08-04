#include "miner/QhashSolver.h"
#include "utils/Logger.h"
#include <cstring>
#include <string>
#include <sstream>
#include <iomanip>
#include <algorithm>

#ifdef __CUDACC__
#include <cuda_runtime.h>
#endif

// If cuStateVec is available, use host-side digest generation (phase 1) and device-side nonce scanning only
#ifdef HAVE_CUQUANTUM
#include "miner/qhash_custatevec.h"
#endif

// CUDA-only placeholder nonce scanning kernel remains available for legacy path
#ifdef __CUDACC__

// Simple helpers
__device__ __forceinline__ uint32_t rotl32(uint32_t x, int r) {
    return (x << r) | (x >> (32 - r));
}

__device__ void digest_to_hex(const uint8_t d[32], char* out) {
    const char* hex = "0123456789abcdef";
    for (int i=0;i<32;i++){
        out[i*2+0] = hex[(d[i] >> 4) & 0xF];
        out[i*2+1] = hex[(d[i]     ) & 0xF];
    }
    out[64] = 0;
}

__device__ int be256_cmp(const uint8_t a[32], const uint8_t b[32]) {
    // Compare big-endian 256-bit integers: return -1 if a<b, 0 if equal, +1 if a>b
    for (int i=0;i<32;i++){
        if (a[i] < b[i]) return -1;
        if (a[i] > b[i]) return +1;
    }
    return 0;
}

// Very small sponge-like permutation over 256 bits (8x uint32_t)
__device__ void tiny_perm(uint32_t s[8]) {
    // 6 rounds of ARX mixing
    #pragma unroll
    for (int r=0;r<6;r++){
        s[0] ^= rotl32(s[1] + s[2], 7);
        s[3] ^= rotl32(s[4] + s[5], 9);
        s[6] ^= rotl32(s[7] + s[0], 13);
        s[1] ^= rotl32(s[2] + s[3], 17);
        s[4] ^= rotl32(s[5] + s[6], 3);
        s[7] ^= rotl32(s[0] + s[1], 5);
        // shuffle
        uint32_t t = s[0]; s[0]=s[2]; s[2]=s[4]; s[4]=s[6]; s[6]=t;
        t = s[1]; s[1]=s[3]; s[3]=s[5]; s[5]=s[7]; s[7]=t;
    }
}

// Simplified placeholder qhash over blob||nonce -> 32-byte digest
__device__ void qhash_placeholder(const uint8_t* blob, uint32_t blob_len, uint64_t nonce, uint8_t out_digest[32]) {
    // Absorb blob in 32-byte state with rolling xor/add/rot
    uint32_t s[8] = {0x243f6a88u,0x85a308d3u,0x13198a2eu,0x03707344u,0xa4093822u,0x299f31d0u,0x082efa98u,0xec4e6c89u};
    #pragma unroll 1
    for (uint32_t i=0;i<blob_len;i++){
        uint32_t v = (uint32_t)blob[i];
        s[i & 7] = rotl32(s[i & 7] + v + (i * 0x9e3779b1u), (i & 15));
        if ((i & 31) == 31) tiny_perm(s);
    }
    // Absorb nonce
    s[0] ^= (uint32_t)(nonce);
    s[1] ^= (uint32_t)(nonce >> 32);
    tiny_perm(s);
    // Squeeze 32 bytes (big-endian words)
    #pragma unroll
    for (int i=0;i<8;i++){
        uint32_t w = s[i];
        out_digest[i*4+0] = (uint8_t)((w >> 24) & 0xFF);
        out_digest[i*4+1] = (uint8_t)((w >> 16) & 0xFF);
        out_digest[i*4+2] = (uint8_t)((w >> 8 ) & 0xFF);
        out_digest[i*4+3] = (uint8_t)((w      ) & 0xFF);
    }
}

// Kernel: each thread checks a nonce sequence with grid-stride
__global__ void qhash_kernel(const DeviceJob* __restrict__ job,
                             uint64_t start_nonce,
                             QhashSolver::DeviceResult* __restrict__ result)
{
    const uint8_t* blob = job->blob;
    const uint32_t blob_len = job->blob_len;
    const uint8_t* target = job->target_be;

    const uint64_t stride = (uint64_t)blockDim.x * gridDim.x;
    uint64_t nonce = start_nonce + (uint64_t)threadIdx.x + (uint64_t)blockIdx.x * (uint64_t)blockDim.x;

    // If some other thread already found, early out
    if (atomicAdd(&result->found, 0) != 0) return;

    // Each thread tests multiple nonces to reduce kernel launch overhead
    for (int iter=0; iter<1024; ++iter, nonce += stride) {
        if (atomicAdd(&result->found, 0) != 0) break;

        uint8_t digest[32];
        qhash_placeholder(blob, blob_len, nonce, digest);

        // Compare digest BE to target BE: digest <= target wins
        int cmp = be256_cmp(digest, target);
        if (cmp <= 0) {
            // Try to claim the result
            if (atomicCAS(&result->found, 0, 1) == 0) {
                result->nonce = nonce;
                // copy digest
                #pragma unroll
                for (int i=0;i<32;i++) result->digest[i] = digest[i];
            }
            break;
        }
    }
}

#endif // __CUDACC__

QhashSolver::QhashSolver(int device_id) : device_id_(device_id) {
#ifdef __CUDACC__
    cudaError_t e = cudaSetDevice(device_id_);
    if (e != cudaSuccess) {
        Logger::error(std::string("cudaSetDevice failed: ") + cudaGetErrorString(e));
    }
#endif

    select_kernel();

#ifdef __CUDACC__
    // allocate result buffer once
    cudaMalloc(&d_result_, sizeof(DeviceResult));
#endif

    Logger::log_gpu(device_id_, "QhashSolver initialized (CUDA path).");
}

QhashSolver::~QhashSolver() {
#ifdef __CUDACC__
    if (d_blob_) { cudaFree(d_blob_); d_blob_ = nullptr; d_blob_len_ = 0; }
    if (d_job_ptr_) { cudaFree(d_job_ptr_); d_job_ptr_ = nullptr; }
    if (d_result_) { cudaFree(d_result_); d_result_ = nullptr; }
#endif
}

void QhashSolver::upload_job_(const Job& job) {
#ifdef __CUDACC__
    // Upload blob to device
    const uint32_t need = static_cast<uint32_t>(job.blob_bin.size());
    if (need != d_blob_len_) {
        if (d_blob_) cudaFree(d_blob_);
        cudaMalloc(&d_blob_, need);
        d_blob_len_ = need;
    }
    if (need) {
        cudaMemcpy(d_blob_, job.blob_bin.data(), need, cudaMemcpyHostToDevice);
    }

    // Prepare host DeviceJob
    std::memset(&d_job_, 0, sizeof(d_job_));
    d_job_.blob = d_blob_;
    d_job_.blob_len = d_blob_len_;
    // target (already big-endian in Job)
    std::memcpy(d_job_.target_be, job.target_be.data(), 32);
    d_job_.quality_thr = 0;

    // Upload DeviceJob
    if (!d_job_ptr_) cudaMalloc(&d_job_ptr_, sizeof(DeviceJob));
    cudaMemcpy(d_job_ptr_, &d_job_, sizeof(DeviceJob), cudaMemcpyHostToDevice);

    // Reset result buffer
    QhashSolver::DeviceResult zero{};
    zero.found = 0;
    zero.nonce = 0;
    cudaMemcpy(d_result_, &zero, sizeof(DeviceResult), cudaMemcpyHostToDevice);
#else
    (void)job;
#endif
}

bool QhashSolver::solve(const Job& job, uint64_t start_nonce, uint64_t& out_nonce, std::string* out_digest_hex) {
#ifdef __CUDACC__
    upload_job_(job);

#ifdef HAVE_CUQUANTUM
    // Phase 1: perform a host-side single attempt per launched window start to obtain digest_hex
    // Strategy: use device to search window quickly in future; for phase 1, try only the start_nonce on host
    qtc::CuSVContext ctx;
    if (!qtc::init(ctx, device_id_, 25)) {
        Logger::warn("cuStateVec init failed; falling back to placeholder kernel");
    } else {
        std::array<uint8_t,32> digest{};
        if (qtc::run_attempt_digest(ctx, job, start_nonce, digest)) {
            // Compare against target (big-endian) on host
            int cmp = 0;
            for (int i=0;i<32;i++){
                if (digest[i] < job.target_be[i]) { cmp = -1; break; }
                if (digest[i] > job.target_be[i]) { cmp = +1; break; }
            }
            if (cmp <= 0) {
                out_nonce = start_nonce;
                if (out_digest_hex) {
                    std::ostringstream oss;
                    oss << std::hex << std::nouppercase << std::setfill('0');
                    for (int i=0;i<32;i++) oss << std::setw(2) << (int)digest[i];
                    *out_digest_hex = oss.str();
                }
                qtc::destroy(ctx);
                return true;
            }
        }
        qtc::destroy(ctx);
    }
#endif // HAVE_CUQUANTUM

    // If not found via host attempt or cuStateVec unavailable, run legacy placeholder scan
    // Choose launch dims based on arch
    int blocks = 144;
    int threads = 256;
    if (arch_type_ == GpuArchType::NARROW_BUS) {
        blocks = 96; threads = 256;
    } else if (arch_type_ == GpuArchType::LARGE_VRAM) {
        blocks = 192; threads = 256;
    }

    qhash_kernel<<<blocks, threads>>>(d_job_ptr_, start_nonce, d_result_);
    cudaDeviceSynchronize();

    cudaMemcpy(&h_result_, d_result_, sizeof(DeviceResult), cudaMemcpyDeviceToHost);
    if (h_result_.found) {
        out_nonce = h_result_.nonce;
        if (out_digest_hex) {
            std::ostringstream oss;
            oss << std::hex << std::nouppercase << std::setfill('0');
            for (int i=0;i<32;i++) oss << std::setw(2) << (int)h_result_.digest[i];
            *out_digest_hex = oss.str();
        }
        return true;
    }
    return false;
#else
    (void)job; (void)start_nonce; (void)out_nonce; (void)out_digest_hex;
    return false;
#endif
}

void QhashSolver::select_kernel() {
#ifdef __CUDACC__
    cudaDeviceProp prop{};
    if (cudaGetDeviceProperties(&prop, device_id_) == cudaSuccess) {
        std::string name(prop.name);
        if (name.find("RTX 4060") != std::string::npos) {
            arch_type_ = GpuArchType::NARROW_BUS;
            if (prop.totalGlobalMem > 10ull * 1024 * 1024 * 1024) {
                arch_type_ = GpuArchType::LARGE_VRAM;
            }
        } else if (name.find("RTX 4070") != std::string::npos) {
            arch_type_ = GpuArchType::WIDE_BUS;
        } else {
            arch_type_ = GpuArchType::WIDE_BUS;
        }
        Logger::log_gpu(device_id_, std::string("Selected arch type for '") + name + "'");
    } else {
        arch_type_ = GpuArchType::WIDE_BUS;
    }
#else
    arch_type_ = GpuArchType::WIDE_BUS;
#endif
}