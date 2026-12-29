# Downloads the portable toolchain into .tools (git-ignored). Nothing is installed system-wide.
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$tools = Join-Path (Split-Path $PSScriptRoot) '.tools'
New-Item -ItemType Directory -Force "$tools\dl" | Out-Null

if (-not (Test-Path "$tools\llvm\m\bin\clang++.exe")) {
    $version = '20261215'
    $name = "llvm-mingw-$version-ucrt-x86_64"
    Write-Host 'Downloading llvm-mingw (about 190 MB)...'
    Invoke-WebRequest "https://github.com/mstorsjo/llvm-mingw/releases/download/$version/$name.zip" -OutFile "$tools\dl\llvm.zip"
    New-Item -ItemType Directory -Force "$tools\llvm" | Out-Null
    & "$env:SystemRoot\System32\tar.exe" -xf "$tools\dl\llvm.zip" -C "$tools\llvm"
    if ($LASTEXITCODE) { throw 'Cannot unpack llvm-mingw' }
    Move-Item "$tools\llvm\$name" "$tools\llvm\m"
}
if (-not (Test-Path "$tools\py\bin\cmake.exe")) {
    Write-Host 'Downloading CMake and Ninja...'
    python -m pip install -q --target "$tools\py" cmake==4.5.2 ninja==1.13.2
    if ($LASTEXITCODE) { throw 'pip failed: Python 3 is required' }
}
