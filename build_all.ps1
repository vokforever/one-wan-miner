# Requires: PowerShell on Windows, Docker Desktop with GPU enabled, Visual Studio 2022 + CUDA Toolkit 12.x
# Purpose: 
#  1) Build Linux ELF with cuQuantum inside Docker (using qubitcoin-miner/Dockerfile)
#  2) Build Windows .exe natively via CMake/VS toolchain
#  3) Collect artifacts into ./artifacts
# Usage:
#  - Open "x64 Native Tools Command Prompt for VS 2022" or ensure cmake/msbuild are on PATH
#  - Ensure Docker Desktop is running and GPU is enabled
#  - From repo root (where this script resides): powershell -ExecutionPolicy Bypass -File .\build_all.ps1
# Notes:
#  - Produces artifacts:
#       artifacts\qubitcoin-miner-linux.tar.gz
#       artifacts\qubitcoin-miner.exe

$ErrorActionPreference = "Stop"

function Write-Info($msg) {
  Write-Host "[INFO] $msg" -ForegroundColor Cyan
}
function Write-Warn($msg) {
  Write-Host "[WARN] $msg" -ForegroundColor Yellow
}
function Write-Err($msg) {
  Write-Host "[ERROR] $msg" -ForegroundColor Red
}

# Paths
$RepoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $RepoRoot

$ArtifactsDir = Join-Path $RepoRoot "artifacts"
if (-not (Test-Path $ArtifactsDir)) {
  New-Item -ItemType Directory -Path $ArtifactsDir | Out-Null
}

# 1) Docker Linux + cuQuantum build
function Build-Docker-LinuxCuQ {
  Write-Info "Building Docker image (Linux + cuQuantum CUDA 12)..."
  $dockerfile = Join-Path $RepoRoot "qubitcoin-miner\Dockerfile"
  if (-not (Test-Path $dockerfile)) {
    Write-Err "Dockerfile not found: $dockerfile"
    exit 1
  }
  $tag = "qubitcoin-miner:cuq12"

  # Build image
  docker build -f "qubitcoin-miner/Dockerfile" -t $tag . | Write-Host

  # Create a throwaway container to copy artifact
  $containerName = "qbcuq_copy_" + ([Guid]::NewGuid().ToString("N"))
  Write-Info "Creating container to extract artifact..."
  docker create --name $containerName $tag | Out-Null

  try {
    $artifactInContainer = "/work/dist/qubitcoin-miner-linux.tar.gz"
    $artifactOut = Join-Path $ArtifactsDir "qubitcoin-miner-linux.tar.gz"

    Write-Info "Copying artifact to: $artifactOut"
    if (Test-Path $artifactOut) { Remove-Item $artifactOut -Force }

    docker cp "$containerName`:$artifactInContainer" "$artifactOut"
    Write-Info "Docker Linux artifact copied: $artifactOut"
  } finally {
    Write-Info "Removing temporary container $containerName"
    docker rm $containerName | Out-Null
  }
}

# 2) Native Windows .exe build (no cuQuantum)
function Build-Windows-Exe {
  Write-Info "Building Windows .exe via CMake/VS..."

  $projDir = Join-Path $RepoRoot "qubitcoin-miner"
  $buildDir = Join-Path $projDir "build-windows"
  if (-not (Test-Path $buildDir)) {
    New-Item -ItemType Directory -Path $buildDir | Out-Null
  }

  # Configure if needed
  $sln = Join-Path $buildDir "QubitCoinMiner.sln"
  if (-not (Test-Path $sln)) {
    Write-Info "Running CMake configure for Visual Studio 17 2022 x64..."
    cmake -S $projDir -B $buildDir -G "Visual Studio 17 2022" -A x64 | Write-Host
  } else {
    Write-Info "Solution already present. Skipping configure."
  }

  # Build Release
  Write-Info "Building Release configuration..."
  cmake --build $buildDir --config Release | Write-Host

  # Copy artifact (ensure not locked)
  $exePath = Join-Path $buildDir "Release\qubitcoin-miner.exe"
  if (-not (Test-Path $exePath)) {
    Write-Err "Windows executable not found at: $exePath"
    Write-Warn "Verify the target name or check build logs."
    exit 1
  }

  $destExe = Join-Path $ArtifactsDir "qubitcoin-miner.exe"
  # Try to release lock if some previous process is holding the file (best effort)
  try {
    if (Test-Path $destExe) {
      # Attempt to rename (tests lock), if locked it will throw
      $tmpName = Join-Path $ArtifactsDir ("qubitcoin-miner.exe." + [Guid]::NewGuid().ToString("N") + ".tmp")
      Rename-Item -Path $destExe -NewName ([IO.Path]::GetFileName($tmpName))
      Remove-Item $tmpName -Force -ErrorAction SilentlyContinue
    }
  } catch {
    Write-Warn "Destination EXE appears locked; attempting to remove forcefully..."
    try { Remove-Item $destExe -Force } catch { Write-Err "Cannot remove locked file: $destExe"; throw }
  }

  Copy-Item $exePath $destExe -Force
  Write-Info "Windows .exe copied: $destExe"
}

# 3) Orchestration
try {
  Write-Info "Starting combined build..."
  Build-Docker-LinuxCuQ
  Build-Windows-Exe

  Write-Host ""
  Write-Host "Artifacts ready in: $ArtifactsDir" -ForegroundColor Green
  Get-ChildItem $ArtifactsDir | ForEach-Object {
    Write-Host (" - " + $_.FullName)
  }
  Write-Host ""
  Write-Host "Done." -ForegroundColor Green
} catch {
  Write-Err $_.Exception.Message
  exit 1
}