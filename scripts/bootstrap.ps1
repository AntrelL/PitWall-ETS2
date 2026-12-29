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
if (-not (Test-Path "$tools\zig\zig.exe")) {
    # Cross-compiler for the Linux version: static programs that run on any distribution.
    $version = '0.17.1'
    Write-Host 'Downloading Zig (about 100 MB)...'
    Invoke-WebRequest "https://ziglang.org/download/$version/zig-x86_64-windows-$version.zip" -OutFile "$tools\dl\zig.zip"
    if ((Get-FileHash "$tools\dl\zig.zip" -Algorithm SHA256).Hash -ne 'b03f477a1943673e02aca0f570e8030dffd536ce1f45cbc4d3326ec31159562e') { throw 'Zig: wrong checksum' }
    New-Item -ItemType Directory -Force "$tools\zigtmp" | Out-Null
    & "$env:SystemRoot\System32\tar.exe" -xf "$tools\dl\zig.zip" -C "$tools\zigtmp"
    if ($LASTEXITCODE) { throw 'Cannot unpack Zig' }
    Move-Item "$tools\zigtmp\zig-x86_64-windows-$version" "$tools\zig"
    Remove-Item "$tools\zigtmp"
}
