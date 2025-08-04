QubitCoin Miner (QTC) - Scaffold
================================

This repository is an initial scaffold for a modular C++/CUDA miner targeting NVIDIA Ada Lovelace (RTX 40) with a stubbed API server and Stratum client. It compiles as a baseline and will be expanded iteratively to implement qhash, cuQuantum integration, HiveOS scripts, and full Stratum JSON-RPC.

Project layout
--------------
qubitcoin-miner/
- api/             HTTP API server (stub, uses vendored headers)
- miner/           Miner orchestration and QhashSolver (baseline CUDA stub)
- stratum/         Stratum client stub (emits dummy jobs)
- utils/           Logger, Config, Stats utilities
- vendor/          Vendored single-headers (httplib, nlohmann/json minimal stubs)
- CMakeLists.txt   Build configuration
- main.cpp         Entry point
- README.md        This file

Prerequisites
-------------
- CMake 3.20+
- NVIDIA CUDA Toolkit (for building CUDA .cu file). If you only want to check C++ compilation without CUDA, a CUDA-capable toolchain is still needed because sources include CUDA.
- Optional: cuQuantum for custatevec (not required for baseline)

Build
-----
mkdir -p build
cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
cmake --build . -j

Run
---
./qubitcoin-miner --pool stratum+tcp://example.org:3333 --user WALLET.WORKER --api-port 3001 --device 0

Notes
-----
- API server is a stub and does not actually open an HTTP port yet (vendored httplib here is a minimal placeholder). It will keep a thread alive until stop() is triggered.
- Stratum client emits a dummy job every 30s as a placeholder.
- QhashSolver launches a minimal CUDA kernel to validate toolchain integration and returns no solution.
- Replace vendor headers with official single-header files for cpp-httplib and nlohmann/json for production.

Next steps (per spec)
---------------------
1) Flesh out Stratum JSON-RPC (subscribe/authorize/new_job/submit).
2) Implement qhash pipeline: pre-hash, parameterization, cuStateVec usage, measurement, final hash.
3) Add optimized CUDA kernels for different architectures and selection logic.
4) Implement ApiServer metrics using the real server.
5) Add HiveOS scripts (stats.sh), installer, and packaging script.

License
-------
This scaffold includes minimal vendored stubs to allow local compilation. Ensure compliance with upstream licenses when replacing with official dependencies.