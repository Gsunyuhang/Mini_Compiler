# Build one GPU kernel end to end and run it.
#
#   mc --emit-llvm  ->  .ll
#   llc -march=nvptx64  ->  .ptx
#   ptxas  ->  .cubin
#   gpu_host.exe / gpu_matmul.exe  ->  run on GPU
#
# Usage:
#   .\tools\build-gpu.ps1 vecadd
#   .\tools\build-gpu.ps1 matmul -Run

param(
    [Parameter(Mandatory = $true)][string]$Name,
    [switch]$Run
)

$ErrorActionPreference = "Stop"

$root    = Split-Path -Parent $PSScriptRoot
$mc      = Join-Path $root "build\Release\mc.exe"
$llvmBin = "D:\LLVM-23.1.6\llvm\bin"
if ($env:LLVM_ROOT) { $llvmBin = Join-Path $env:LLVM_ROOT "bin" }
$cudaBin = "C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v11.8\bin"
if ($env:CUDA_ROOT) { $cudaBin = Join-Path $env:CUDA_ROOT "bin" }

$src    = Join-Path $root "test\gpu\$Name.mc"
$ll     = Join-Path $env:TEMP "$Name.ll"
$ptx    = Join-Path $env:TEMP "$Name.ptx"
$cubin  = Join-Path $env:TEMP "$Name.cubin"

Write-Host "==> $Name" -ForegroundColor Cyan
Write-Host "  emit LLVM IR"
$txt = & $mc --emit-llvm $src
[System.IO.File]::WriteAllText($ll, (($txt | Out-String) -replace "`r`n", "`n"), [System.Text.Encoding]::ASCII)

Write-Host "  llc -> PTX"
& (Join-Path $llvmBin "llc.exe") -march=nvptx64 -mcpu=sm_89 $ll -o $ptx
if ($LASTEXITCODE -ne 0) { throw "llc failed" }

Write-Host "  ptxas -> cubin"
& (Join-Path $cudaBin "ptxas.exe") -arch=sm_89 $ptx -o $cubin
if ($LASTEXITCODE -ne 0) { throw "ptxas failed" }

Write-Host ("  PTX: " + $ptx) -ForegroundColor Green
Write-Host ("  cubin: " + $cubin) -ForegroundColor Green

if ($Run) {
    $hostExe = Join-Path $env:TEMP "gpu_host.exe"
    if ($Name -eq "matmul") { $hostExe = Join-Path $env:TEMP "gpu_matmul.exe" }
    if (-not (Test-Path $hostExe)) {
        throw "host launcher not built: $hostExe  (see tools\gpu_host.cpp)"
    }
    Write-Host "  run on GPU"
    & $hostExe $cubin
    if ($LASTEXITCODE -ne 0) { throw "kernel returned FAIL" }
}