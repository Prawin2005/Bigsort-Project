# R OS — E01 Reproducible Docker Runner (Windows PowerShell)
$ErrorActionPreference = "Stop"

$LabDir = Split-Path -Parent $PSScriptRoot
$ImageTag = "ros-e01-arm64:ubuntu24.04"

Write-Host "[1/3] Checking Docker daemon..."
docker info --format "Docker Server {{.ServerVersion}}" | Out-Null
if ($LASTEXITCODE -ne 0) {
    throw "Docker daemon is not running or unreachable."
}

Write-Host "[2/3] Building pinned E01 Docker image ($ImageTag)..."
docker build -t $ImageTag "$LabDir"
if ($LASTEXITCODE -ne 0) {
    throw "Docker build failed."
}

Write-Host "[3/3] Running clean build & QEMU serial capture inside container..."
docker run --rm -v "${LabDir}:/workspace" $ImageTag bash -c "sed -i 's/\r$//' scripts/build_and_capture.sh && chmod +x scripts/build_and_capture.sh && ./scripts/build_and_capture.sh"
if ($LASTEXITCODE -ne 0) {
    throw "Container build/capture run failed."
}

Write-Host "Artifacts generated in $LabDir\logs\"
