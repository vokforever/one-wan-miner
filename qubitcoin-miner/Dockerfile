# CUDA 12.4 + cuQuantum (CUDA 12) build environment for Linux ELF build of qubitcoin-miner
# This image is intended to be used on Windows via Docker Desktop with NVIDIA GPU support.
# Base matches CUDA 12.4.1 on Ubuntu 22.04 to align with cuquantum-cuda-12 packages.
# Note: If your host driver/toolkit is 12.8, you can switch to cuda-toolkit-12-8 below,
# but keeping base at 12.4.1 is fine for building as long as CUDA major is 12.
FROM nvidia/cuda:12.4.1-devel-ubuntu22.04

ENV DEBIAN_FRONTEND=noninteractive

# Install build dependencies and cuQuantum (CUDA 12)
# - Adds NVIDIA CUDA apt repo keyring
# - Installs cuquantum-cuda-12, cuda-toolkit-12 (nvcc, headers) and common build tooling
RUN apt-get update -y && \
    apt-get install -y --no-install-recommends \
      build-essential cmake ninja-build pkg-config git ca-certificates \
      libssl-dev tar wget gnupg && \
    rm -rf /var/lib/apt/lists/* && \
    wget -q https://developer.download.nvidia.com/compute/cuda/repos/ubuntu2204/x86_64/cuda-keyring_1.1-1_all.deb && \
    dpkg -i cuda-keyring_1.1-1_all.deb && \
    rm -f cuda-keyring_1.1-1_all.deb && \
    apt-get update -y && \
    # Install cuQuantum for CUDA 12 and CUDA Toolkit 12.4 (matches base 12.4.1)
    apt-get install -y --no-install-recommends \
      cuquantum-cuda-12 cuda-toolkit-12-4 && \
    rm -rf /var/lib/apt/lists/*

# Set workdir inside container
WORKDIR /work

# Build args for customization
ARG CMAKE_BUILD_TYPE=Release
# Include common architectures; extend as needed (e.g., 61;75;86;89)
ARG CMAKE_CUDA_ARCHITECTURES="61;75;86"
ARG STATIC_LIBSTD=ON

# Copy project into the container context
# Note: docker build context should be set to repository root.
# Copy only the project subtree to ensure CMakeLists.txt is present at /work
# When building from the repo root (recommended), this copies the whole repo.
# If you build from a different context, ensure CMakeLists.txt is included.
COPY qubitcoin-miner/ /work/

# Configure and build
# - Ensure CUDA language is enabled by CMakeLists
# - Link against cuStateVec provided by cuquantum-cuda-12 (libcustatevec.so)
# - Use bash for pipefail support
SHELL ["/bin/bash", "-lc"]
RUN set -euo pipefail; \
    rm -rf build CMakeFiles CMakeCache.txt || true; \
    mkdir -p build && cd build; \
    CXXFLAGS="-O3"; \
    if [[ "$STATIC_LIBSTD" == "ON" ]]; then \
      CXXFLAGS="$CXXFLAGS -static-libstdc++ -static-libgcc"; \
    fi; \
    cmake -G Ninja \
          -DCMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE}" \
          -DCMAKE_CUDA_ARCHITECTURES="${CMAKE_CUDA_ARCHITECTURES}" \
          -DCMAKE_CXX_FLAGS_RELEASE="${CXXFLAGS}" \
          ..; \
    cmake --build . -j"$(nproc)"

# Package artifacts into dist/qubitcoin-miner-linux.tar.gz
# Also include HiveOS custom miner integration from /work/hiveos/custom/one-wan-miner
RUN set -euo pipefail; \
    mkdir -p dist/qubitcoin-miner/HIVE; \
    # Try common locations for the built binary
    BIN="" ; \
    for f in "/work/build/qubitcoin-miner" "/work/build/src/qubitcoin-miner" "/work/build/bin/qubitcoin-miner" "/work/build/qubitcoin-miner/qubitcoin-miner"; do \
      if [ -f "$f" ]; then BIN="$f"; break; fi; \
    done; \
    if [ -z "$BIN" ]; then \
      # last resort search
      BIN=$(find /work/build -maxdepth 3 -type f -name qubitcoin-miner | head -n1 || true); \
    fi; \
    if [ -z "$BIN" ] || [ ! -f "$BIN" ]; then \
      echo "ERROR: Built binary not found. Adjust Dockerfile detection or CMake target name." >&2; \
      exit 1; \
    fi; \
    install -m 0755 "$BIN" "dist/qubitcoin-miner/qubitcoin-miner"; \
    # Optional assets
    if [ -f "/work/HIVE/stats.sh" ]; then install -m 0755 "/work/HIVE/stats.sh" "dist/qubitcoin-miner/HIVE/stats.sh"; fi; \
    if [ -f "/work/README.md" ]; then cp "/work/README.md" "dist/qubitcoin-miner/README.md"; fi; \
    if [ -f "/work/config.json" ]; then cp "/work/config.json" "dist/qubitcoin-miner/config.json"; fi; \
    # Include HiveOS custom integration if present in build context
    if [ -d "/work/../hiveos/custom/one-wan-miner" ]; then \
      mkdir -p "dist/qubitcoin-miner/hiveos/custom"; \
      cp -a "/work/../hiveos/custom/one-wan-miner" "dist/qubitcoin-miner/hiveos/custom/"; \
      # Normalize permissions for shell scripts
      find "dist/qubitcoin-miner/hiveos/custom/one-wan-miner" -type f -name '*.sh' -exec chmod 0755 {} \; || true; \
    fi; \
    cd dist && tar -czf qubitcoin-miner-linux.tar.gz qubitcoin-miner

# Final instruction: print location
CMD ["/bin/bash", "-lc", "ls -l dist && echo && echo 'Artifact: dist/qubitcoin-miner-linux.tar.gz' && echo 'Use: docker cp <container>:/work/dist/qubitcoin-miner-linux.tar.gz .'" ]