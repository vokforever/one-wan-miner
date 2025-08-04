#!/usr/bin/env bash
set -euo pipefail

echo "[install] Checking environment..."

# Basic CUDA check
if command -v nvidia-smi &>/dev/null; then
  echo "[install] NVIDIA driver present:"
  nvidia-smi || true
else
  echo "[install] WARNING: nvidia-smi not found. Install NVIDIA drivers."
fi

if command -v nvcc &>/dev/null; then
  echo "[install] nvcc found:"
  nvcc --version || true
else
  echo "[install] WARNING: nvcc not found. Install CUDA Toolkit."
fi

echo "[install] Creating build and building..."
bash "$(dirname "$0")/build.sh"

echo "[install] Done."