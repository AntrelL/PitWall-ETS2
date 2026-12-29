# Publishes the current commit as a GitHub release; programs in use offer it as an update.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
Set-Location $root
if (git status --porcelain) { throw 'There are uncommitted changes' }
git fetch -q origin main
if ((git rev-parse HEAD) -ne (git rev-parse origin/main)) { throw 'The commit is not pushed to origin/main' }
$version = [regex]::Match((Get-Content -Raw CMakeLists.txt), 'VERSION (\d+\.\d+\.\d+) LANGUAGES').Groups[1].Value
$log = [regex]::Match((Get-Content -Raw -Encoding UTF8 CHANGELOG.md), "(?ms)^## $([regex]::Escape($version)) .*?\r?\n(.*?)(?=^## |\z)").Groups[1].Value.Trim()
if (-not $version -or -not $log) { throw "CHANGELOG.md has no section for version $version" }
if (git ls-remote --tags origin "v$version") { throw "Version $version is already released" }
& "$root\build.ps1"; if ($LASTEXITCODE) { throw 'Build or tests failed' }
& "$root\scripts\selftest.ps1"; if ($LASTEXITCODE) { throw 'End-to-end check failed' }
$notes = "$root\build\notes.md"
[IO.File]::WriteAllText($notes, $log)
& "$root\scripts\build-linux.ps1"; if ($LASTEXITCODE) { throw 'The Linux build failed' }
gh release create "v$version" "$root\build\PitWall-ETS2.exe" "$root\build\linux\PitWall-ETS2-linux" --target (git rev-parse HEAD) --title "PitWall $version" --notes-file $notes
if ($LASTEXITCODE) { throw 'GitHub refused the release' }
