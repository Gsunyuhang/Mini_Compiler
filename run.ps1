# run.ps1 -- build mini-compiler, dump the sample token stream, run all suites
#
# Usage:
#   .\run.ps1
#
# Keep this file pure ASCII (PowerShell 5.1 reads no-BOM UTF-8 as ANSI).

$ErrorActionPreference = "Continue"
Set-Location -LiteralPath $PSScriptRoot

# MSBuild/cl emit UTF-8, but the default console code page on a Chinese
# Windows is GBK, which garbles the compiler error messages. Force UTF-8.
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch { }

function Normalize([string]$s) {
    return ($s -replace "`r`n", "`n").TrimEnd()
}

function Run-Suite {
    param([string]$Dir, [string]$Mode, [string]$Label)

    Write-Host ""
    Write-Host ("==> " + $Label) -ForegroundColor Cyan

    $ok = 0
    $bad = 0

    foreach ($f in (Get-ChildItem $Dir -Filter *.mc | Sort-Object Name)) {
        $name = $f.BaseName
        $expPath = Join-Path $f.DirectoryName ($name + ".expected")
        if (-not (Test-Path $expPath)) {
            Write-Host ("  [SKIP] " + $name + " (no .expected)") -ForegroundColor Yellow
            continue
        }

        if ($Mode -ne "") {
            $actual = (& $script:exe $Mode $f.FullName 2>&1) -join "`n"
        } else {
            $actual = (& $script:exe $f.FullName 2>&1) -join "`n"
        }
        $expected = Get-Content $expPath -Raw

        $a = Normalize $actual
        $e = Normalize $expected

        if ($a -eq $e) {
            Write-Host ("  [PASS] " + $name) -ForegroundColor Green
            $ok++
        } else {
            Write-Host ("  [FAIL] " + $name) -ForegroundColor Red
            $al = $a -split "`n"
            $el = $e -split "`n"
            $max = [Math]::Max($al.Count, $el.Count)
            for ($i = 0; $i -lt $max; $i++) {
                $x = if ($i -lt $el.Count) { $el[$i] } else { "<nothing>" }
                $y = if ($i -lt $al.Count) { $al[$i] } else { "<nothing>" }
                if ($x -ne $y) {
                    Write-Host ("         first diff at line " + ($i + 1))
                    Write-Host ("           expected: " + $x)
                    Write-Host ("           actual  : " + $y)
                    break
                }
            }
            $bad++
        }
    }

    return @($ok, $bad)
}

function Run-Sema {
    param([string]$Dir)

    Write-Host ""
    Write-Host "==> W3 semantic analysis" -ForegroundColor Cyan

    $ok = 0
    $bad = 0

    # ok_*.mc : must pass
    foreach ($f in (Get-ChildItem (Join-Path $Dir "ok") -Filter *.mc | Sort-Object Name)) {
        $out = (& $script:exe --check $f.FullName 2>&1) -join "`n"
        if ($LASTEXITCODE -eq 0) {
            Write-Host ("  [PASS] " + $f.BaseName) -ForegroundColor Green
            $ok++
        } else {
            Write-Host ("  [FAIL] " + $f.BaseName + "  (should pass)") -ForegroundColor Red
            Write-Host ("         " + (Normalize $out).Split("`n")[0])
            $bad++
        }
    }

    # err_*.mc : must fail, and the message must contain the keyword given
    # on the first line as:  // expect-error: <keyword>
    foreach ($f in (Get-ChildItem (Join-Path $Dir "err") -Filter *.mc | Sort-Object Name)) {
        # First line must be: // expect-error: <keyword>
        # -Encoding UTF8 is required: source files are UTF-8 and PS 5.1 reads
        # no-BOM files as ANSI otherwise, which garbles the Chinese text.
        $first = Get-Content $f.FullName -TotalCount 1 -Encoding UTF8
        $expect = ""
        if ($first -match 'expect-error:\s*(.*)$') { $expect = $Matches[1].Trim() }

        $out = (& $script:exe --check $f.FullName 2>&1) -join "`n"
        $text = Normalize $out

        if ($LASTEXITCODE -eq 0) {
            Write-Host ("  [FAIL] " + $f.BaseName + "  (should fail, but passed)") -ForegroundColor Red
            $bad++
        } elseif ($expect -ne "" -and -not $text.Contains($expect)) {
            Write-Host ("  [FAIL] " + $f.BaseName + "  (error text lacks '" + $expect + "')") -ForegroundColor Red
            Write-Host ("         actual: " + $text.Split("`n")[0])
            $bad++
        } else {
            Write-Host ("  [PASS] " + $f.BaseName) -ForegroundColor Green
            $ok++
        }
    }

    return @($ok, $bad)
}

function Run-Programs {
    param([string]$Dir, [string]$Mode = "--run", [string]$Label = "W4 interpreter")

    Write-Host ""
    Write-Host ("==> " + $Label) -ForegroundColor Cyan

    $ok = 0
    $bad = 0

    foreach ($f in (Get-ChildItem $Dir -Filter *.mc | Sort-Object Name)) {
        $expPath = Join-Path $f.DirectoryName ($f.BaseName + ".expected")
        if (-not (Test-Path $expPath)) {
            Write-Host ("  [SKIP] " + $f.BaseName + " (no .expected)") -ForegroundColor Yellow
            continue
        }

        $modeArgs = $Mode -split ' '
        $actual = (& $script:exe @modeArgs $f.FullName 2>&1) -join "`n"
        $expected = Get-Content $expPath -Raw

        $a = Normalize $actual
        $e = Normalize $expected

        if ($a -eq $e) {
            Write-Host ("  [PASS] " + $f.BaseName) -ForegroundColor Green
            $ok++
        } else {
            Write-Host ("  [FAIL] " + $f.BaseName) -ForegroundColor Red
            $al = $a -split "`n"
            $el = $e -split "`n"
            $max = [Math]::Max($al.Count, $el.Count)
            for ($i = 0; $i -lt $max; $i++) {
                $x = if ($i -lt $el.Count) { $el[$i] } else { "<nothing>" }
                $y = if ($i -lt $al.Count) { $al[$i] } else { "<nothing>" }
                if ($x -ne $y) {
                    Write-Host ("         first diff at line " + ($i + 1))
                    Write-Host ("           expected: " + $x)
                    Write-Host ("           actual  : " + $y)
                    break
                }
            }
            $bad++
        }
    }

    return @($ok, $bad)
}

function Run-LLVM {
    param([string]$Dir, [string]$Clang, [string]$Opt)

    Write-Host ""
    Write-Host "==> W7 LLVM backend (emit .ll -> clang -> run)" -ForegroundColor Cyan

    if (-not (Test-Path $Clang)) {
        Write-Host ("  [SKIP] clang not found: " + $Clang) -ForegroundColor Yellow
        return @(0, 0)
    }

    $ok = 0
    $bad = 0
    $tmpLl = Join-Path $env:TEMP "mc_w7.ll"
    $tmpExe = Join-Path $env:TEMP "mc_w7.exe"

    foreach ($f in (Get-ChildItem $Dir -Filter *.mc | Sort-Object Name)) {
        $expPath = Join-Path $f.DirectoryName ($f.BaseName + ".expected")
        if (-not (Test-Path $expPath)) { continue }

        # 1) emit LLVM IR
        $txt = & $script:exe --emit-llvm $f.FullName 2>&1
        [System.IO.File]::WriteAllText($tmpLl, (($txt | Out-String) -replace "`r`n", "`n"), [System.Text.Encoding]::ASCII)

        # 2) verify the IR with opt
        if (Test-Path $Opt) {
            & $Opt -passes=verify -disable-output $tmpLl 2>$null
            if ($LASTEXITCODE -ne 0) {
                Write-Host ("  [FAIL] " + $f.BaseName + "  (invalid LLVM IR)") -ForegroundColor Red
                $bad++
                continue
            }
        }

        # 3) compile with clang
        if (Test-Path $tmpExe) { Remove-Item $tmpExe -Force }
        & $Clang $tmpLl -o $tmpExe 2>$null
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path $tmpExe)) {
            Write-Host ("  [FAIL] " + $f.BaseName + "  (clang failed)") -ForegroundColor Red
            $bad++
            continue
        }

        # 4) run and compare
        $got = (& $tmpExe 2>&1) -join "`n"
        $exp = Get-Content $expPath -Raw
        if ((Normalize $got) -eq (Normalize $exp)) {
            Write-Host ("  [PASS] " + $f.BaseName) -ForegroundColor Green
            $ok++
        } else {
            Write-Host ("  [FAIL] " + $f.BaseName) -ForegroundColor Red
            Write-Host ("         expected: " + (Normalize $exp))
            Write-Host ("         actual  : " + (Normalize $got))
            $bad++
        }
    }

    return @($ok, $bad)
}

function Run-GPU {
    param([string]$Dir, [string]$LlvmBin, [string]$CudaBin)

    Write-Host ""
    Write-Host "==> GPU kernels (emit .ll -> PTX -> ptxas -> check)" -ForegroundColor Cyan

    $llc = Join-Path $LlvmBin "llc.exe"
    $ptxas = Join-Path $CudaBin "ptxas.exe"
    if (-not (Test-Path $llc) -or -not (Test-Path $ptxas)) {
        Write-Host "  [SKIP] llc or ptxas not found" -ForegroundColor Yellow
        return @(0, 0)
    }

    $ok = 0
    $bad = 0
    $tmpLl = Join-Path $env:TEMP "mc_gpu.ll"
    $tmpPtx = Join-Path $env:TEMP "mc_gpu.ptx"
    $tmpCubin = Join-Path $env:TEMP "mc_gpu.cubin"

    foreach ($f in (Get-ChildItem $Dir -Filter *.mc | Sort-Object Name)) {
        $expPath = Join-Path $f.DirectoryName ($f.BaseName + ".expect")
        if (-not (Test-Path $expPath)) { continue }

        # 1) emit LLVM IR
        $txt = & $script:exe --emit-llvm $f.FullName 2>&1
        [System.IO.File]::WriteAllText($tmpLl, (($txt | Out-String) -replace "`r`n", "`n"), [System.Text.Encoding]::ASCII)

        # 2) llc -> PTX
        & $llc -march=nvptx64 -mcpu=sm_89 $tmpLl -o $tmpPtx 2>$null
        if ($LASTEXITCODE -ne 0) {
            Write-Host ("  [FAIL] " + $f.BaseName + "  (llc failed)") -ForegroundColor Red
            $bad++
            continue
        }

        # 3) ptxas -> cubin
        & $ptxas -arch=sm_89 $tmpPtx -o $tmpCubin 2>$null
        if ($LASTEXITCODE -ne 0) {
            Write-Host ("  [FAIL] " + $f.BaseName + "  (ptxas failed)") -ForegroundColor Red
            $bad++
            continue
        }

        # 4) required instructions must appear in the PTX
        $ptxText = [System.IO.File]::ReadAllText($tmpPtx)
        $missing = @()
        foreach ($needle in (Get-Content $expPath)) {
            $n = $needle.Trim()
            if ($n.Length -gt 0 -and -not $ptxText.Contains($n)) { $missing += $n }
        }

        if ($missing.Count -eq 0) {
            Write-Host ("  [PASS] " + $f.BaseName) -ForegroundColor Green
            $ok++
        } else {
            Write-Host ("  [FAIL] " + $f.BaseName + "  (PTX missing: " + ($missing -join ", ") + ")") -ForegroundColor Red
            $bad++
        }
    }

    return @($ok, $bad)
}

Write-Host "==> Configure" -ForegroundColor Cyan
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 | Out-Null
if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }

Write-Host "==> Build" -ForegroundColor Cyan
$buildLog = cmake --build build --config Release 2>&1
if ($LASTEXITCODE -ne 0) {
    $buildLog | Select-Object -Last 40
    throw "build failed"
}

$script:exe = Join-Path $PSScriptRoot "build\Release\mc.exe"
if (-not (Test-Path $script:exe)) { throw "mc.exe not found" }

Write-Host ""
Write-Host "==> Token stream: test\sample.mc" -ForegroundColor Cyan
& $script:exe "test\sample.mc" | Select-Object -First 12

$r1 = Run-Suite "test\cases"     ""       "W1 lexer"
$r2 = Run-Suite "test\ast\expr"  "--expr" "W2-M1 parser: expressions"
$r3 = Run-Suite "test\ast\prog"  "--ast"  "W2-M2 parser: programs"
$r4 = Run-Sema  "test\sema"
$r5 = Run-Programs "test\run" "--run"    "W4 interpreter"
$r6 = Run-Programs "test\run" "--run-ir" "W5 IR interpreter (same programs, via IR)"
$r7 = Run-Programs "test\run" "--run-ssa" "W6 SSA interpreter (same programs, via SSA)"

$llvmBin = "D:\LLVM-23.1.6\llvm\bin"
if ($env:LLVM_ROOT) { $llvmBin = Join-Path $env:LLVM_ROOT "bin" }
$r8 = Run-LLVM "test\run" (Join-Path $llvmBin "clang.exe") (Join-Path $llvmBin "opt.exe")
$r9 = Run-Programs "test\run" "--run-ir --opt" "W9 optimizer (same output, optimized IR)"
$r10 = Run-Programs "test\opt" "--run-ir --opt" "W9 constant folding demo"

$cudaRoot = "C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v11.8"
if ($env:CUDA_ROOT) { $cudaRoot = $env:CUDA_ROOT }
$r11 = Run-GPU "test\gpu" $llvmBin (Join-Path $cudaRoot "bin")

$pass = $r1[0] + $r2[0] + $r3[0] + $r4[0] + $r5[0] + $r6[0] + $r7[0] + $r8[0] + $r9[0] + $r10[0] + $r11[0]
$fail = $r1[1] + $r2[1] + $r3[1] + $r4[1] + $r5[1] + $r6[1] + $r7[1] + $r8[1] + $r9[1] + $r10[1] + $r11[1]

Write-Host ""
if ($fail -eq 0) {
    Write-Host ("All " + $pass + " test(s) passed.") -ForegroundColor Green
} else {
    Write-Host ("" + $pass + " passed, " + $fail + " failed.") -ForegroundColor Red
    exit 1
}