# Qubitcoin (QTC) Miner Implementation Plan — NVIDIA qhash (CUDA)

Goal: Deliver a real, pool-compatible NVIDIA CUDA miner for Qubitcoin using the qhash algorithm. This is not a simulation: it must implement Stratum v1, produce valid shares against pool targets, respect post-fork “quality threshold” rules, and match qhash bit-level behavior documented by upstream sources.

This revised plan incorporates concrete, internet-sourced materials and similar open projects to guide implementation choices and de-risk integration.

Status summary:
- Key modules to implement or replace:
  - [qubitcoin-miner/miner/QhashSolver.cu](../miner/QhashSolver.cu)
  - [qubitcoin-miner/miner/QhashSolver.h](../miner/QhashSolver.h)
  - [qubitcoin-miner/stratum/StratumClient.cpp](../stratum/StratumClient.cpp)
  - [qubitcoin-miner/stratum/StratumClient.h](../stratum/StratumClient.h)
  - [qubitcoin-miner/miner/Miner.cpp](../miner/Miner.cpp)
  - [qubitcoin-miner/miner/Miner.h](../miner/Miner.h)
  - [qubitcoin-miner/api/ApiServer.cpp](../api/ApiServer.cpp)
  - [qubitcoin-miner/api/ApiServer.h](../api/ApiServer.h)
  - [qubitcoin-miner/CMakeLists.txt](../CMakeLists.txt), scripts and Docker

References and citations (online):
- LuckyPool “How to Mine” for QTC, Stratum endpoint and miner args:
  - https://qubitcoin.luckypool.io/how-to-mine
  - Example: `--algo qhash --wallet WALLET.WORKER --pool stratum+tcp://qubitcoin.luckypool.io:8611 --pass x`
- CPU qhash miner (reference Stratum flow and host verification path):
  - HenuZiO/qubitcoin-miner-cpu: https://github.com/HenuZiO/qubitcoin-miner-cpu
- Qubitcoin Core and miner packages, qPoW/qhash descriptions and cuQuantum integration context:
  - super-quantum/qubitcoin: https://github.com/super-quantum/qubitcoin
  - Bitcointalk ANN with qhash details (gates, statevec, SHA3 finalize, ASERT diff):
    - https://bitcointalk.org/index.php?topic=5538348.0
- Performance, ecosystem indicators and overclock presets (cross-miner behavior):
  - hashrate.no coin page: https://www.hashrate.no/coins/QTC
  - hashrate.no GPU presets (e.g., 3060 Ti): https://hashrate.no/gpus/3060ti/QTC
- NVIDIA cuQuantum/cuStateVec SDK and docs (GPU quantum simulation):
  - SDK: https://developer.nvidia.com/cuquantum-sdk
  - Docs (cuStateVec): https://docs.nvidia.com/cuda/cuquantum/latest/custatevec/index.html
  - GitHub samples: https://github.com/NVIDIA/cuQuantum

Note on closed-source GPU miners:
- OneZeroMiner and WildRig Multi publicly support QTC/qhash; OneZeroMiner changelogs reference a post-fork “quality threshold” reducing rejects. Although closed-source, behavior and flags inform expected pool semantics and tuning.

---

## 1) What makes this a REAL miner (not a simulation)

A real miner must:
1. Implement Stratum v1 fully: subscribe, authorize, vardiff handling, notify processing, extranonce handling, submit with correct encoding.
2. Compute qhash according to spec, including classical prehash, quantum circuit simulation via cuStateVec, fixed-point conversion, final SHA3, and exact endianness and padding rules.
3. Apply post-fork share “quality threshold” filtering to avoid submitting low-quality candidates that pools will reject.
4. Compare against target derived from difficulty, constructing the exact share tuple the pool expects.
5. Demonstrate low reject rate on LuckyPool with a throwaway wallet and stable hashrate for hours.

We will use the CPU miner and upstream references to derive test vectors and exact formatting, then match device results.

---

## 2) Stratum contract for LuckyPool (grounded)

Endpoint and miner args (from LuckyPool how-to):
- URL: `stratum+tcp://qubitcoin.luckypool.io:8611`
- Algo: `qhash`
- User: `WALLET.WORKER`
- Pass: `x` (or empty)

Stratum v1 messages to implement:
- mining.subscribe → returns extranonce1 and extranonce2_size.
- mining.authorize → confirm authorization.
- mining.set_difficulty → update current difficulty, recompute target.
- mining.notify → parse job data; fields may be qhash-specific rather than Bitcoin-like coinbase. We must map provided fields to qhash header/params. Clean_jobs forces job switch and nonce reset.
- mining.submit → tuple likely `[worker, job_id, extranonce2, ntime, nonce]`. Validate exact order and hex encoding. The CPU miner repo and live testing will confirm.

Target computation:
- If pool provides DIFF, compute 256-bit target as typical `target = floor(2^256 / diff)` unless LuckyPool specifies otherwise. Cross-validate using observed accepted/rejected patterns in CPU miner and known miners.

Connection policy:
- Persistent TCP with keepalive.
- Reconnect with backoff and resubscribe/reauthorize. Clear stale jobs on clean_jobs.

Action: Implement full client in [qubitcoin-miner/stratum/StratumClient.cpp](../stratum/StratumClient.cpp) per above and log exact payloads in debug to align with pool behavior.

---

## 3) qhash algorithm implementation (grounded)

From upstream materials:
- qPoW/qhash uses:
  - Classical prehashing of job payload to determine quantum circuit parameters.
  - Quantum circuit simulation using cuStateVec. Gates: Ry, Rz, CNOT with angles derived from hashed input (per ANN description).
  - Extract expectation values or amplitudes to produce a numeric value.
  - Convert to fixed-point domain and combine with classical portions.
  - Finalize with SHA3 into a 256-bit digest.
  - Target compare and—post-fork—apply “quality threshold” to filter out low-quality outputs.

We will:
- Implement a CPU reference path reproducing the above steps exactly, leveraging a known-good SHA3 implementation and a deterministic translation from circuit outputs to fixed-point.
- Mirror this on the GPU with cuStateVec, using cuStateVec APIs to initialize a 16-qubit state, apply gates per-parameters, and read out required expectation values.

Unresolved details to confirm empirically from sources and testing:
- Exact SHA3 variant and padding parameters used at finalization.
- Exact mapping from prehash to gate set and parameterization.
- Fixed-point bit widths and any rounding.
- “Quality threshold” function definition and T value.

We will extract these from super-quantum/qubitcoin sources and by reproducing outputs from HenuZiO CPU miner or upstream test vectors, then lock them into unit tests.

---

## 4) Similar GitHub projects to borrow patterns from

Directly relevant:
- HenuZiO/qubitcoin-miner-cpu
  - Stratum handling and pool CLI behaviors for QTC.
  - Helpful for unit test scaffolding, nonce/extranonce integration, and submission format.

Algorithmically or architecturally similar (for CUDA + Stratum patterns):
- WildRig Multi (closed source) and OneZeroMiner (closed source): reference flags and expected behavior.
- Open-source CUDA cryptominers to reuse Stratum and GPU work distribution patterns (not qhash-specific but proven):
  - tpruvot/ccminer (Stratum v1, device work queues, target compare on device)
  - SP-HM/ccminer (variants with optimized kernels and persistent threads)
  - Bminer-like patterns (closed) but described by community posts for persistent kernels
- Quantum simulation with cuStateVec:
  - NVIDIA/cuQuantum samples for gate application, stream usage, and state extraction

We will adapt:
- Stratum client structure and reconnect logic from ccminer-like layouts.
- GPU persistent kernel pattern and per-thread nonce stepping from ccminer lineage.
- cuStateVec kernel orchestration from NVIDIA samples.

---

## 5) CPU reference path and tests

Implementation:
- SHA3: embed a minimal, audited implementation (Keccak/sha3-256 or 512 as required by qhash).
- Prehash → circuit params: replicate deterministic mapping.
- cuStateVec emulation: for CPU tests, provide an exact functional reimplementation or a deterministic approximation that matches upstream test vectors for small cases.
- Fixed-point conversion, combination, SHA3 finalization, endianness, target compare.
- Quality threshold: reimplement function once identified from upstream or deduced via miner behavior; verify that filtering reduces rejects when tested on pool.

Tests:
- Unit tests for SHA3, endianness, fixed-point arithmetic.
- Known-good vectors: construct from CPU miner or upstream examples (or by mining locally with minimal difficulty on regtest/test mode if available in super-quantum/qubitcoin).
- GPU vs CPU cross-check on small nonce windows to ensure bit-for-bit match of candidate decisions.

---

## 6) CUDA design and cuStateVec integration

Device design:
- Constants in __constant__ memory: circuit template, fixed lookup tables.
- Job params in global memory, cached in shared memory per block.
- Result queue: lock-free ring buffer in global memory; host maps via pinned memory.
- Persistent kernel: each thread loops over nonce space with stride.
- For each nonce:
  - Patch header and prehash, derive gate params.
  - Initialize or update cuStateVec as required for this nonce scope.
  - Apply Ry/Rz/CNOT sequence efficiently; consider reusing partial states if invariant segments exist.
  - Extract expectation values, convert to fixed-point, finalize SHA3, compare to target.
  - Apply quality threshold; enqueue only candidates meeting both criteria.

Performance:
- Start with 256–512 threads per block; tune occupancy with Nsight Compute.
- Consider precomputing midsates and reusing invariant circuit segments.
- Overlap host-device transfers with streams; keep result copies async.

Windows TDR:
- Keep per-iteration kernel loop duration under TDR limits or document using TCC/compute mode.

---

## 7) End-to-end workflow and API

Mermaid:

flowchart TD
  A[StratumClient] -- subscribe/authorize/notify --> B[Miner]
  B -- jobs --> C[QhashSolver CUDA]
  C -- candidates --> B
  B -- CPU verify & quality filter --> A
  A -- mining.submit --> P[Pool]
  B -- metrics --> D[ApiServer]

API/Stats additions:
- Connection status, difficulty, current job id
- Accepted/rejected counts, submit latency
- Per-GPU hashrate estimates and device info

---

## 8) Concrete execution plan

Phase 1: Stratum + CPU reference
1. Implement Stratum v1 client fully in [qubitcoin-miner/stratum/StratumClient.cpp](../stratum/StratumClient.cpp).
2. Add CPU qhash reference path and unit tests.
3. Live test CPU path against LuckyPool with tiny nonce windows to validate share formatting and target compare.

Phase 2: CUDA solver
4. Define solver interface in [qubitcoin-miner/miner/QhashSolver.h](../miner/QhashSolver.h); implement host wrappers and result queue.
5. Implement CUDA kernels and cuStateVec pipeline in [qubitcoin-miner/miner/QhashSolver.cu](../miner/QhashSolver.cu).
6. Cross-check GPU results vs CPU on small ranges; zero mismatches.

Phase 3: Integration and validation
7. Wire Miner loop, share submission, and stats.
8. Run on LuckyPool with throwaway wallet for several hours; confirm low rejects.

Phase 4: Performance and packaging
9. Tune for RTX 3080 and document recommended configs.
10. Update CMake, Docker, Windows/Linux scripts with CUDA + cuQuantum; update README with QTC section and flags.

---

## 9) Practical notes pulled from sources

- Pool config (LuckyPool):
  - `--algo qhash --wallet WALLET.WORKER --pool stratum+tcp://qubitcoin.luckypool.io:8611 --pass x`
- Ecosystem examples show that 20–24 kH/s on 40/70 series GPUs are typical with OneZeroMiner; use these to sanity-check early performance targets.
- cuStateVec requirements:
  - CUDA 11.x driver ≥ 450.80.02; CUDA 12.x driver ≥ 525.60.13
  - Ensure dynamic linking of cuquantum libraries in runtime images

---

## 10) Open items to finalize with research/tests

- Exact SHA3 parameters and padding used in qhash
- Exact serialize/endianness of nonce, ntime, and any qhash-specific fields for submit
- Formal definition of post-fork “quality threshold” (function and T)
- Final mapping from Stratum notify fields to qhash header and gate parameters

Resolution:
- Inspect super-quantum/qubitcoin miner and node code paths for qhash/qPoW.
- Use HenuZiO CPU miner to derive and validate vectors.
- Confirm correct submission format by getting accepted shares on LuckyPool reliably.

---

## 11) Risks and mitigations

- Spec drift → high rejects: mitigate via CPU golden vectors and incremental live testing
- cuQuantum availability: provide conda/pip or system package instructions; ship Docker
- Windows watchdog: bound kernel loops or document compute mode
- Vardiff churn: implement smoothed hashrate and backpressure on submit

---

Appendix A: File-level change map

- [qubitcoin-miner/stratum/StratumClient.cpp](../stratum/StratumClient.cpp): Full Stratum v1, reconnects, vardiff, job parsing, submit.
- [qubitcoin-miner/miner/QhashSolver.h](../miner/QhashSolver.h): Concrete job/result API.
- [qubitcoin-miner/miner/QhashSolver.cu](../miner/QhashSolver.cu): cuStateVec kernels and target compare.
- [qubitcoin-miner/miner/Miner.cpp](../miner/Miner.cpp): Orchestrate GPU work, CPU verify, submit, stats.
- [qubitcoin-miner/api/ApiServer.cpp](../api/ApiServer.cpp): Expose real metrics.
- [qubitcoin-miner/CMakeLists.txt](../CMakeLists.txt): Find and link CUDA + cuQuantum.

Appendix B: Operational example (LuckyPool)

```
./qubitcoin-miner --algo qhash --url stratum+tcp://qubitcoin.luckypool.io:8611 --user WALLET.WORKER --pass x --gpu 0 --intensity auto
```

If pool offers SSL, switch to stratum+ssl and port per pool docs.

---

Changelog
- 2025-08-03: Revised plan to include concrete GitHub projects and public docs; emphasized CPU reference and closed-source miner behaviors to ensure a real, pool-accepted implementation.
