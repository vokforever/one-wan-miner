#include "miner/qhash_custatevec.h"
#include "utils/Logger.h"
#include <cstring>
#include <cmath>
#include <array>
#include <vector>
#include <algorithm>

#ifdef __CUDACC__
#include <cuda_runtime.h>
#endif

#ifdef HAVE_CUQUANTUM
#include <custatevec.h>
#endif

namespace qtc {

#ifdef HAVE_CUQUANTUM

// -------------------- Keccak-256 (legacy) host implementation --------------------
// Minimal, standalone Keccak-256 (not FIPS SHA3-256). For pool compatibility, this
// uses Keccak-f[1600] with 1088-bit rate and 512-bit capacity (same as Ethereum).
namespace {
    static inline uint64_t ROTL64(uint64_t x, unsigned n) {
        return (x << n) | (x >> (64 - n));
    }
    void keccak_f1600(uint64_t st[25]) {
        static const uint64_t RC[24] = {
            0x0000000000000001ULL,0x0000000000008082ULL,0x800000000000808aULL,0x8000000080008000ULL,
            0x000000000000808bULL,0x0000000080000001ULL,0x8000000080008081ULL,0x8000000000008009ULL,
            0x000000000000008aULL,0x0000000000000088ULL,0x0000000080008009ULL,0x000000008000000aULL,
            0x000000008000808bULL,0x800000000000008bULL,0x8000000000008089ULL,0x8000000000008003ULL,
            0x8000000000008002ULL,0x8000000000000080ULL,0x000000000000800aULL,0x800000008000000aULL,
            0x8000000080008081ULL,0x8000000000008080ULL,0x0000000080000001ULL,0x8000000080008008ULL
        };
        static const unsigned r[25] = {
             0,  1, 62, 28, 27,
             36, 44,  6, 55, 20,
              3, 10, 43, 25, 39,
             41, 45, 15, 21,  8,
             18,  2, 61, 56, 14
        };
        for (int round=0; round<24; ++round) {
            uint64_t C[5], D[5];
            for (int x=0;x<5;x++) C[x] = st[x] ^ st[x+5] ^ st[x+10] ^ st[x+15] ^ st[x+20];
            for (int x=0;x<5;x++) D[x] = C[(x+4)%5] ^ ROTL64(C[(x+1)%5], 1);
            for (int x=0;x<5;x++) for (int y=0;y<5;y++) st[x+5*y] ^= D[x];
            uint64_t B[25];
            for (int x=0;x<5;x++){
                for (int y=0;y<5;y++){
                    int X = y;
                    int Y = (2*x+3*y)%5;
                    B[X+5*Y] = ROTL64(st[x+5*y], r[x+5*y]);
                }
            }
            for (int x=0;x<5;x++){
                for (int y=0;y<5;y++){
                    st[x+5*y] = B[x+5*y] ^ ((~B[((x+1)%5)+5*y]) & B[((x+2)%5)+5*y]);
                }
            }
            st[0] ^= RC[round];
        }
    }
} // namespace

void keccak256_legacy(const uint8_t* data, size_t len, uint8_t out[32]) {
    // rate = 1088 bits = 136 bytes
    constexpr size_t rate = 136;
    uint64_t st[25]; std::memset(st, 0, sizeof(st));

    // Absorb
    size_t offset = 0;
    while (len - offset >= rate) {
        for (size_t i=0;i<rate/8;i++){
            uint64_t v = 0;
            std::memcpy(&v, data + offset + i*8, 8);
            st[i] ^= v;
        }
        keccak_f1600(st);
        offset += rate;
    }

    // Pad
    uint8_t block[rate]; std::memset(block, 0, rate);
    size_t rem = len - offset;
    if (rem) std::memcpy(block, data + offset, rem);
    // Keccak pad: 0x01 ... 0x80
    block[rem] ^= 0x01;
    block[rate-1] ^= 0x80;

    for (size_t i=0;i<rate/8;i++){
        uint64_t v = 0;
        std::memcpy(&v, block + i*8, 8);
        st[i] ^= v;
    }
    keccak_f1600(st);

    // Squeeze 32 bytes
    for (int i=0;i<4;i++){
        std::memcpy(out + i*8, &st[i], 8);
    }
}

// -------------------- cuStateVec FP64 scaffold --------------------

bool init(CuSVContext& ctx, int device_id, int n_qubits) {
#ifdef __CUDACC__
    cudaError_t ce = cudaSetDevice(device_id);
    if (ce != cudaSuccess) {
        Logger::error(std::string("cudaSetDevice failed: ") + cudaGetErrorString(ce));
        return false;
    }
#endif
    ctx.device_id = device_id;
    ctx.n_qubits = n_qubits;

#ifdef HAVE_CUQUANTUM
    if (custatevecCreate(&ctx.handle) != CUSTATEVEC_STATUS_SUCCESS) {
        Logger::error("custatevecCreate failed");
        return false;
    }

    // Allocate state vector (complex double): 2^n * 16 bytes
    size_t n_amp = size_t(1) << n_qubits;
    ctx.state_size = n_amp * sizeof(cuDoubleComplex);
#ifdef __CUDACC__
    if (cudaMalloc(&ctx.d_state, ctx.state_size) != cudaSuccess) {
        Logger::error("cudaMalloc state failed");
        return false;
    }
#else
    ctx.d_state = nullptr;
#endif

    // Workspace deferred: will be queried per operation
    ctx.d_workspace = nullptr;
    ctx.workspace_bytes = 0;

    return reset_state(ctx);
#else
    (void)ctx; (void)device_id; (void)n_qubits;
    return false;
#endif
}

void destroy(CuSVContext& ctx) {
#ifdef HAVE_CUQUANTUM
#ifdef __CUDACC__
    if (ctx.d_workspace) { cudaFree(ctx.d_workspace); ctx.d_workspace = nullptr; ctx.workspace_bytes = 0; }
    if (ctx.d_state) { cudaFree(ctx.d_state); ctx.d_state = nullptr; ctx.state_size = 0; }
#endif
    if (ctx.handle) { custatevecDestroy(ctx.handle); ctx.handle = nullptr; }
#else
    (void)ctx;
#endif
}

bool reset_state(CuSVContext& ctx) {
#ifdef HAVE_CUQUANTUM
#ifdef __CUDACC__
    if (!ctx.d_state) return false;
    // zero all then set |0...0> amplitude to 1.0 + 0.0i
    if (cudaMemset(ctx.d_state, 0, ctx.state_size) != cudaSuccess) return false;
    cuDoubleComplex one; one.x = 1.0; one.y = 0.0;
    if (cudaMemcpy(ctx.d_state, &one, sizeof(one), cudaMemcpyHostToDevice) != cudaSuccess) return false;
    return true;
#else
    return false;
#endif
#else
    (void)ctx;
    return false;
#endif
}

// Phase 1 placeholder of run_attempt_digest: does not yet apply the true qhash circuit.
// It returns a digest built from blob||nonce via Keccak-256 to unblock submission wiring.
// Phase 2 will replace with cuStateVec gate application, expectation computation, packing and XOR.
bool run_attempt_digest(CuSVContext& ctx,
                        const Job& job,
                        uint64_t nonce,
                        std::array<uint8_t,32>& out_digest) {
#ifdef HAVE_CUQUANTUM
    // For now, just build input = blob_bin || nonce_le and keccak-256 it.
    // Note: This WILL NOT FIND VALID SHARES per pool spec, but unblocks result_hex plumbing.
    std::vector<uint8_t> buf;
    buf.reserve(job.blob_bin.size() + 8);
    buf.insert(buf.end(), job.blob_bin.begin(), job.blob_bin.end());
    uint64_t nonce_le = nonce; // little-endian append
    uint8_t nbytes[8];
    std::memcpy(nbytes, &nonce_le, 8);
    buf.insert(buf.end(), nbytes, nbytes+8);

    keccak256_legacy(buf.data(), buf.size(), out_digest.data());
    return true;
#else
    (void)ctx; (void)job; (void)nonce; (void)out_digest;
    return false;
#endif
}

#endif // HAVE_CUQUANTUM

} // namespace qtc