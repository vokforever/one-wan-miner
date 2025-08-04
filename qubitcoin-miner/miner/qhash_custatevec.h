#pragma once
#include <cstdint>
#include <array>
#include <vector>
#include <string>

#include "stratum/StratumClient.h"

#ifdef HAVE_CUQUANTUM
#include <custatevec.h>
#endif

// This module provides a cuStateVec FP64 scaffold for QTC qhash.
// Phase 1: scaffolding + interfaces. Exact gate schedule/angles will be filled in phase 2.

namespace qtc {

struct CuSVContext {
#ifdef HAVE_CUQUANTUM
    custatevecHandle_t handle {nullptr};
#endif
    int device_id {0};
    int n_qubits {25}; // default placeholder, will be aligned with spec in phase 2
    size_t state_size {0}; // 2^n * sizeof(cuDoubleComplex)
    void* d_state {nullptr}; // device pointer to state vector (FP64 complex)
    void* d_workspace {nullptr};
    size_t workspace_bytes {0};

    CuSVContext() = default;
};

#ifdef HAVE_CUQUANTUM
// Initialize cuStateVec handle and allocate state vector for n_qubits (FP64)
bool init(CuSVContext& ctx, int device_id, int n_qubits);

// Destroy resources
void destroy(CuSVContext& ctx);

// Reset state to |0...0>
bool reset_state(CuSVContext& ctx);

// Apply one mining attempt:
// - parameterize gates using job.blob_bin and nonce (phase 2 will implement exact mapping)
// - run circuit on ctx.d_state
// - compute per-qubit Z-expectation (<Z>)
// - convert to 256-bit vector, XOR with input hash per spec (phase 2 detail)
// - compute Keccak-256 (legacy) and return digest bytes
bool run_attempt_digest(CuSVContext& ctx,
                        const Job& job,
                        uint64_t nonce,
                        std::array<uint8_t,32>& out_digest);

// Utility: compute legacy Keccak-256 on host
void keccak256_legacy(const uint8_t* data, size_t len, uint8_t out[32]);

#endif // HAVE_CUQUANTUM

} // namespace qtc