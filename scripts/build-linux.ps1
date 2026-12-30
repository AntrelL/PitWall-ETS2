# Builds the Linux version on Windows with Zig: static programs for any x86-64 distribution. Run build.ps1 first,
# the plugin for Proton and the interface come from there. Result: build\linux.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
Set-Location $root
& "$PSScriptRoot\bootstrap.ps1"
$version = [regex]::Match((Get-Content -Raw CMakeLists.txt), 'VERSION (\d+\.\d+\.\d+) LANGUAGES').Groups[1].Value
$out = 'build/linux'
New-Item -ItemType Directory -Force "$out/res" | Out-Null
Copy-Item src/ui/index.html, src/ui/phone.html, src/ui/panel.js, src/ui/app.css, build/app.bundle.js, build/ets2-pitwall.dll, thirdparty/opensans/*.woff2 "$out/res"
[IO.File]::WriteAllText("$root\build\linux\res\version.h", "#define PITWALL_VERSION `"$version`"`n")
$common = @('-target', 'x86_64-linux-musl', '-O2', '-std=c++20', '-s', '-Wall', '-include', "$out/res/version.h", '-Isrc/core', '-Isrc/app', '-Isrc/shared', '-Isrc/linux', '-Ithirdparty/nlohmann', '-Ithirdparty/monocypher')
$core = (Get-ChildItem src/core/*.cpp | ForEach-Object { "src/core/$($_.Name)" })
$linux = (Get-ChildItem src/linux/*.cpp | Where-Object Name -ne main.cpp | ForEach-Object { "src/linux/$($_.Name)" })
$cc = @('-target', 'x86_64-linux-musl', '-O2')
& .tools\zig\zig.exe cc @cc -c thirdparty/monocypher/monocypher.c -o "$out/monocypher.o"; if ($LASTEXITCODE) { exit 1 }
# The resources are read by the assembler, which the cache of Zig does not notice, so their checksum is part of the command.
$stamp = (Get-FileHash "$out/res/*" | ForEach-Object { $_.Hash.Substring(0, 8) }) -join ''
& .tools\zig\zig.exe c++ @common "-DSTAMP=x$stamp" "-Wa,-I$out/res" -c src/linux/main.cpp -o "$out/main.o"; if ($LASTEXITCODE) { exit 1 }
& .tools\zig\zig.exe c++ @common -o "$out/PitWall-ETS2-linux" "$out/main.o" @core @linux src/app/app.cpp src/app/pit.cpp src/app/race.cpp src/app/event.cpp src/app/room.cpp src/app/lang.cpp src/app/channel.cpp src/app/link.cpp src/app/screens.cpp src/app/updater.cpp src/app/telemetry_source.cpp src/app/plugin_file.cpp src/app/game_sound.cpp "$out/monocypher.o"
if ($LASTEXITCODE) { exit 1 }
& .tools\zig\zig.exe c++ @common -o "$out/car" @core src/tools/car.cpp src/linux/game.cpp src/app/plugin_file.cpp; if ($LASTEXITCODE) { exit 1 }
& .tools\zig\zig.exe c++ @common -o "$out/core-tests" @core tests/core_tests.cpp; if ($LASTEXITCODE) { exit 1 }
& .tools\zig\zig.exe c++ @common -o "$out/link-tests" @core tests/link_tests.cpp src/app/channel.cpp src/app/room.cpp "$out/monocypher.o"; if ($LASTEXITCODE) { exit 1 }
& .tools\zig\zig.exe c++ @common -o "$out/screens-tests" tests/screens_tests.cpp src/app/screens.cpp; if ($LASTEXITCODE) { exit 1 }
Write-Host "Ready: $root\build\linux\PitWall-ETS2-linux ($version)"
