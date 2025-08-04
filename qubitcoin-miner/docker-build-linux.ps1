# Builds a Linux ELF binary inside a CUDA-enabled Docker container on Windows
# Outputs: qubitcoin-miner\build-linux\dist\qubitcoin-miner-linux.tar.gz
# Prereqs:
#  - Docker Desktop for Windows installed
#  - (Optional but recommended) NVIDIA Container Toolkit on host for GPU access; not required for build
#  - This script must be run from repository root or it will resolve the path accordingly

param(
    [string]$CudaTag = "12.4.1-devel-ubuntu22.04", # Must match Dockerfile base
    [string]$BuildType = "Release",
    [string]$CudaArch = "61;75;86",                # e.g. "61;75;86;89"
    [switch]$StaticLibStd = $true,                 # -static-libstdc++ -static-libgcc
    [switch]$NoCache,                              # Force Docker no-cache
    [switch]$Verbose
)

$ErrorActionPreference = "Stop"

function Info($msg) { Write-Host "[INFO] $msg" -ForegroundColor Cyan }
function Warn($msg) { Write-Host "[WARN] $msg" -ForegroundColor Yellow }
function Err ($msg) { Write-Host "[ERR ] $msg" -ForegroundColor Red }

# Resolve paths
# We must run docker build from the workspace root so the Dockerfile's COPY qubitcoin-miner/ works
$WorkspaceRoot = (Get-Item "$PSScriptRoot\..").FullName
$RepoRoot = Join-Path $WorkspaceRoot "qubitcoin-miner"
if (-not (Test-Path $RepoRoot)) {
    Err "Repo root not found: $RepoRoot"
    exit 1
}
Set-Location $WorkspaceRoot

# Basic checks
Info "Checking Docker CLI ..."
try {
    $ver = (docker version --format '{{.Server.Version}}' 2>$null)
} catch {
    Err "Docker not available. Install Docker Desktop and ensure 'docker' is on PATH."
    exit 1
}
if (-not $ver) {
    Warn "Docker server version not detected. Docker Desktop may not be running."
}

# Build args
$staticFlag = if ($StaticLibStd) { "ON" } else { "OFF" }
$noCacheFlag = if ($NoCache) { "--no-cache" } else { "" }

# Tag with short hash of context to avoid collisions
$TimeTag = (Get-Date).ToString("yyyyMMddHHmmss")
$ImageTag = "qubitcoin-miner-build:$TimeTag"

Info "Building Docker image ($ImageTag) with CUDA $CudaTag, BuildType=$BuildType, Arch=$CudaArch, StaticLibStd=$staticFlag"

# Compose build args for docker (avoid ';' splitting by using a single string arg)
$buildArgs = @(
    "--build-arg", "CMAKE_BUILD_TYPE=$BuildType",
    "--build-arg", ("CMAKE_CUDA_ARCHITECTURES=" + $CudaArch),
    "--build-arg", "STATIC_LIBSTD=$staticFlag"
)

# Build docker image using Dockerfile located at qubitcoin-miner/Dockerfile
$dockerfilePath = Join-Path $RepoRoot "Dockerfile"
$contextPath = $WorkspaceRoot  # root so COPY qubitcoin-miner/ works and includes CMakeLists.txt
$cmd = @("docker", "build")
if ($NoCache) { $cmd += "--no-cache" }
$cmd += @("-t", $ImageTag, "-f", $dockerfilePath) + $buildArgs + @($contextPath)
if ($Verbose) { Write-Host ("CMD> " + ($cmd -join ' ')) }
$proc = Start-Process -FilePath $cmd[0] -ArgumentList $cmd[1..($cmd.Count-1)] -NoNewWindow -PassThru -Wait
if ($proc.ExitCode -ne 0) {
    Err "Docker build failed."
    exit $proc.ExitCode
}

# Create a temp container to extract artifact
$ContainerName = "qbminer_build_$TimeTag"
Info "Creating container to extract artifact ..."
$proc = Start-Process -FilePath "docker" -ArgumentList @("create", "--name", $ContainerName, $ImageTag) -NoNewWindow -PassThru -Wait
if ($proc.ExitCode -ne 0) {
    Err "Docker create failed."
    exit $proc.ExitCode
}

# Ensure dist directory on host (as requested: ./build-linux/dist)
$buildLinuxRoot = Join-Path $RepoRoot "build-linux"
if (-not (Test-Path $buildLinuxRoot)) { New-Item -ItemType Directory -Path $buildLinuxRoot | Out-Null }
$newDist = Join-Path $buildLinuxRoot "dist"
if (-not (Test-Path $newDist)) { New-Item -ItemType Directory -Path $newDist | Out-Null }

# Prepare artifacts directory at workspace root as requested by user: E:\VOKMINER\artifacts
$ArtifactsRoot = Join-Path $WorkspaceRoot "artifacts"
if (-not (Test-Path $ArtifactsRoot)) { New-Item -ItemType Directory -Path $ArtifactsRoot | Out-Null }

# Copy artifact from container to both build-linux/dist and top-level artifacts
$ArtifactInContainer = "/work/dist/qubitcoin-miner-linux.tar.gz"

# 1) Copy to build-linux/dist
$ArtifactOutDist = Join-Path $newDist "qubitcoin-miner-linux.tar.gz"
Info "Copying artifact to: $ArtifactOutDist"
$dockerSrc = "${ContainerName}:$ArtifactInContainer"
$proc = Start-Process -FilePath "docker" -ArgumentList @("cp", $dockerSrc, "$ArtifactOutDist") -NoNewWindow -PassThru -Wait
if ($proc.ExitCode -ne 0) {
    Err "Failed to copy artifact to build-linux/dist. Check Dockerfile output path."
    Warn "Listing /work/dist in container for debugging:"
    docker start $ContainerName | Out-Null
    docker exec $ContainerName bash -lc "ls -l /work/dist || true"
    docker stop $ContainerName | Out-Null
}

# 2) Copy directly to repository artifacts folder for immediate use
$ArtifactOutArtifacts = Join-Path $ArtifactsRoot "qubitcoin-miner-linux.tar.gz"
Info "Copying artifact to: $ArtifactOutArtifacts"
$proc2 = Start-Process -FilePath "docker" -ArgumentList @("cp", $dockerSrc, "$ArtifactOutArtifacts") -NoNewWindow -PassThru -Wait
if ($proc2.ExitCode -ne 0) {
    Warn "Failed to copy artifact to artifacts folder. Proceeding with dist copy only."
}

# Cleanup container
Info "Cleaning up container ..."
docker rm $ContainerName | Out-Null

# Return to original directory context
Set-Location $WorkspaceRoot

# Optional: remove image to save space
# docker rmi $ImageTag | Out-Null

# Success checks for both destinations
$hasDist = Test-Path (Join-Path $newDist "qubitcoin-miner-linux.tar.gz")
$hasArtifacts = Test-Path (Join-Path $ArtifactsRoot "qubitcoin-miner-linux.tar.gz")

if ($hasDist -or $hasArtifacts) {
    if ($hasDist) {
        Info "DONE. Artifact ready (dist): $(Join-Path $newDist "qubitcoin-miner-linux.tar.gz")"
        # Also unpack to a convenience folder for quick inspection/run
        $unpackDir = Join-Path $buildLinuxRoot "unpacked"
        if (Test-Path $unpackDir) { Remove-Item -Recurse -Force $unpackDir | Out-Null }
        New-Item -ItemType Directory -Path $unpackDir | Out-Null
        try {
            # Use tar in Windows 11 PowerShell (bsdtar) if available
            tar -xzf (Join-Path $newDist "qubitcoin-miner-linux.tar.gz") -C $unpackDir 2>$null
        } catch {
            Warn "Could not auto-unpack archive (tar not available). Skipping."
        }
        Write-Host "Unpacked (if tar available): $unpackDir" -ForegroundColor Green
    }
    if ($hasArtifacts) {
        Info "DONE. Artifact copied to artifacts: $(Join-Path $ArtifactsRoot "qubitcoin-miner-linux.tar.gz")"
    }
    Write-Host "Upload qubitcoin-miner-linux.tar.gz to your server and use it as HiveOS Custom Miner URL, or copy it directly to a rig." -ForegroundColor Green
} else {
    Err "Artifact copy failed for both destinations. Inspect Docker build logs."
    exit 2
}