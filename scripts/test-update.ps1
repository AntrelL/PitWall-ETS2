# Builds a copy that calls itself 0.0.1 and lets it update from GitHub to the latest release.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$dir = "$root\build\update-test"
if (Test-Path $dir) { Remove-Item -Recurse -Force $dir }
$env:PATH = "$root\.tools\llvm\m\bin;$root\.tools\py\bin;$env:PATH"
$env:PYTHONPATH = "$root\.tools\py"
cmake -S $root -B $dir -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_RC_COMPILER=windres -DFAKE_VERSION='0.0.1' | Out-Null
cmake --build $dir --target PitWall-ETS2 | Out-Null
if ($LASTEXITCODE) { throw 'Build failed' }
New-Item -ItemType Directory "$dir\run" | Out-Null
Copy-Item "$dir\PitWall-ETS2.exe" "$dir\run"
# GitHub caches anonymous answers for a minute: wait until the newest release is visible without signing in.
$newest = gh release view --repo AntrelL/PitWall-ETS2 --json tagName -q .tagName
if ($LASTEXITCODE -or -not $newest) { throw 'GitHub did not name the newest release' }
for ($i = 0; (Invoke-RestMethod 'https://api.github.com/repos/AntrelL/PitWall-ETS2/releases/latest' -UserAgent 'PitWall-Updater').tag_name -ne $newest; $i++) {
    if ($i -ge 9) { throw "Release $newest is still not visible without signing in" }
    Start-Sleep 10
}
$before = (Get-FileHash "$dir\run\PitWall-ETS2.exe").Hash
Start-Process "$dir\run\PitWall-ETS2.exe" -ArgumentList '--selftest', 'update', '--data', "`"$dir\data`""
$report = "$dir\data\selftest.json"
for ($i = 0; $i -lt 120 -and -not (Test-Path $report); $i++) { Start-Sleep -Milliseconds 500 }
if (-not (Test-Path $report)) { throw 'No report: the updated copy did not start' }
$r = Get-Content -Raw -Encoding UTF8 $report | ConvertFrom-Json
$r.report | ForEach-Object { Write-Host "$(if ($_.ok) { 'ok  ' } else { 'FAIL' }) $($_.name) $($_.extra | ConvertTo-Json -Compress)" }
if (-not $r.ok -or (Get-FileHash "$dir\run\PitWall-ETS2.exe").Hash -eq $before) { exit 1 }
if ($r.report[-1].extra.version -ne $newest.TrimStart('v')) { throw "Updated to $($r.report[-1].extra.version) instead of $newest" }
