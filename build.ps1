$ErrorActionPreference = "Stop"

$Root = $PSScriptRoot
Set-Location $Root

Write-Host "[1/4] Building & running unit tests..." -ForegroundColor Cyan
$TestExe = Join-Path $Root "tests\test_converter.exe"
& g++ -std=c++20 -O2 -Wall -Wextra -finput-charset=UTF-8 -fexec-charset=UTF-8 `
    src/hangul_core.cpp tests/test_converter.cpp -o $TestExe
if ($LASTEXITCODE -ne 0) { throw "Unit test compilation failed ($LASTEXITCODE)" }

& $TestExe
if ($LASTEXITCODE -ne 0) { throw "Unit tests failed ($LASTEXITCODE)" }

Write-Host "[2/4] Compiling Win32 resources..." -ForegroundColor Cyan
$ResFile = Join-Path $Root "src\resource.res"
& windres -i src/resource.rc -o $ResFile -O coff
if ($LASTEXITCODE -ne 0) { throw "windres failed ($LASTEXITCODE)" }

Write-Host "[3/4] Compiling dist\HanEngConverter.exe (v2.0.0)..." -ForegroundColor Cyan
$DistDir = Join-Path $Root "dist"
if (!(Test-Path $DistDir)) { New-Item -ItemType Directory -Path $DistDir | Out-Null }
$OutExe = Join-Path $DistDir "HanEngConverter.exe"

$SpecFile = Join-Path $Root "src\no_default_manifest.specs"
@"
*endfile:
%{mdaz-ftz:crtfastmath.o%s;Ofast|ffast-math|funsafe-math-optimizations:%{!shared:%{!mno-daz-ftz:crtfastmath.o%s}}} %{fvtable-verify=none:%s; fvtable-verify=preinit:vtv_end.o%s; fvtable-verify=std:vtv_end.o%s} crtend.o%s
"@ | Set-Content -Path $SpecFile -Encoding ASCII

$CppFiles = Get-ChildItem -Path (Join-Path $Root "src") -Filter "*.cpp" | ForEach-Object { $_.FullName }
& g++ -std=c++20 -O2 -s -ffunction-sections -fdata-sections "-Wl,--gc-sections" `
    "-specs=$SpecFile" `
    -municode -mwindows -finput-charset=UTF-8 -fexec-charset=UTF-8 `
    -static -static-libgcc -static-libstdc++ `
    @CppFiles $ResFile -o $OutExe `
    -luser32 -lgdi32 -limm32 -lshell32 -lcomdlg32 -lcomctl32 -lole32 -lwinhttp -luuid
if ($LASTEXITCODE -ne 0) { throw "Application compilation failed ($LASTEXITCODE)" }

Write-Host "[4/4] Cleaning temp artifacts & inspecting binary..." -ForegroundColor Cyan
Remove-Item -Path $ResFile, $SpecFile, $TestExe -Force -ErrorAction SilentlyContinue

$Item = Get-Item $OutExe
$SizeKB = [math]::Round($Item.Length / 1KB, 1)
Write-Host ("Built: {0} ({1} bytes, {2} KB)" -f $Item.FullName, $Item.Length, $SizeKB) -ForegroundColor Green

Write-Host "DLL imports:" -ForegroundColor Cyan
& objdump -p $OutExe | Select-String "DLL Name:"
