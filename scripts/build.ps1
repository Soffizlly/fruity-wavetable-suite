param(
    [string]$BuildType = "Release",
    [switch]$RunTests
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $ProjectRoot "build"

if (Test-Path (Join-Path $BuildDir "CMakeCache.txt")) {
    $cacheTxt = Get-Content (Join-Path $BuildDir "CMakeCache.txt") -Raw
    if ($cacheTxt -match "CMAKE_CXX_COMPILER:FILEPATH=CMAKE_CXX_COMPILER-NOTFOUND") {
        Remove-Item -Recurse -Force $BuildDir
    }
}

$VcVars = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
$CMakeExe = "C:\Program Files\CMake\bin\cmake.exe"
$CTestExe = "C:\Program Files\CMake\bin\ctest.exe"
$NinjaExe = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe"

$batFile = Join-Path $ProjectRoot "build_runner.bat"
$batContent = @"
@echo off
call "$VcVars"
if errorlevel 1 exit /b %errorlevel%
"$CMakeExe" -S "$ProjectRoot" -B "$BuildDir" -G Ninja -DCMAKE_MAKE_PROGRAM="$NinjaExe" -DCMAKE_BUILD_TYPE=$BuildType
if errorlevel 1 exit /b %errorlevel%
"$CMakeExe" --build "$BuildDir"
if errorlevel 1 exit /b %errorlevel%
"@

if ($RunTests) {
    $batContent += "`r`n`"$CTestExe`" --test-dir `"$BuildDir`" --output-on-failure`r`nif errorlevel 1 exit /b %errorlevel%`r`n"
}

Set-Content -Path $batFile -Value $batContent -Encoding ASCII
try {
    & cmd.exe /c "`"$batFile`""
    if ($LASTEXITCODE -ne 0) {
        throw "Build or tests failed with exit code $LASTEXITCODE"
    }
} finally {
    Remove-Item -Force $batFile -ErrorAction SilentlyContinue
}
