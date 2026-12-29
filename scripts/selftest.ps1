# Needs a finished build (build.bat).
# End-to-end check: starts the real program with demo data and walks through every screen.
# Independent parts run side by side. Reports and screenshots stay in build\selftest\<part>.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$base = "$root\build\selftest"
if (Test-Path $base) { Remove-Item -Recurse -Force $base }
# A generated microphone instead of the real one, and no sound.
$env:WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS = '--use-fake-device-for-media-stream --use-fake-ui-for-media-stream --mute-audio'
# Client sizes are those of the target station: 16:9 at 1920x1080 and a 1280x1024 screen, without taskbar and title.
$parts = @(
    @('race', 1880, 990), @('editor', 1280, 930), @('archive', 1880, 990), @('pit', 1264, 930), @('room', 1264, 930), @('event', 1264, 930),
    @('map', 1880, 990), @('garage', 1880, 990), @('grid', 1264, 930), @('link', 1880, 990), @('radio', 1264, 930), @('library', 1280, 930), @('english', 1264, 930), @('screens-wide', 1880, 990), @('screens-square', 1264, 930))
$failed = 0
# The parts "link" and "radio" are engineers. Their driver is a second copy that waits on this computer only.
$key = 'TEST-TEST-TEST'; $port = 47900
New-Item -ItemType Directory -Force "$base\driver" | Out-Null
[IO.File]::WriteAllText("$base\driver\config.json", (@{ demo = $true; lang = 'ru'; link = @{ listen = 'pc'; port = $port; key = $key }; ui = @{ radio = @{ on = $true } }; room = @{ mode = 'pc'; port = 47910; key = $key } } | ConvertTo-Json -Depth 5))
# "room" joins the race of this driver, who is in a team with a known key.
New-Item -ItemType Directory -Force "$base\driver\demo" | Out-Null
[IO.File]::WriteAllText("$base\driver\demo\team.json", '{"teams":[{"id":"r","name":"Red","color":"#ff7eb6","key":"TEAM-TEAM-TEAM"}],"people":[{"id":"p","name":"Rival","role":"driver","team":"r"}],"self":"p"}')
# "event" holds a race of its own, a third copy keeps trying to join it.
New-Item -ItemType Directory -Force "$base\event", "$base\driver3" | Out-Null
[IO.File]::WriteAllText("$base\event\config.json", (@{ demo = $true; lang = 'ru'; room = @{ mode = 'pc'; port = 47911; key = $key } } | ConvertTo-Json))
[IO.File]::WriteAllText("$base\driver3\config.json", (@{ demo = $true; lang = 'ru'; room = @{ mode = 'join'; invite = "127.0.0.1:47911 $key" } } | ConvertTo-Json))
try {
$driver3 = Start-Process "$root\build\PitWall-ETS2.exe" -ArgumentList '--data', "`"$base\driver3`"", '--size', 960, 640 -PassThru
$driver = Start-Process "$root\build\PitWall-ETS2.exe" -ArgumentList '--data', "`"$base\driver`"", '--size', 960, 640 -PassThru
# "library" copies tracks and runs from a driver without the demo mode: the demo data above moved to the usual place.
for ($i = 0; $i -lt 100 -and @(Get-ChildItem "$base\driver\demo\tracks\*.json" -ErrorAction SilentlyContinue).Count -lt 2; $i++) { Start-Sleep -Milliseconds 100 }
New-Item -ItemType Directory -Force "$base\driver2", "$base\library\tracks" | Out-Null
Copy-Item -Recurse "$base\driver\demo\tracks", "$base\driver\demo\runs" "$base\driver2"
[IO.File]::WriteAllText("$base\driver2\config.json", (@{ lang = 'ru'; gamePath = ''; link = @{ listen = 'pc'; port = $port + 1; key = $key } } | ConvertTo-Json))
$own = Get-Content -Raw -Encoding UTF8 (Get-ChildItem "$base\driver2\tracks\*.json")[0] | ConvertFrom-Json
$own.id = 'engineers-own'; $own.name = 'Own'
[IO.File]::WriteAllText("$base\library\tracks\engineers-own.json", ($own | ConvertTo-Json -Depth 9))
$driver2 = Start-Process "$root\build\PitWall-ETS2.exe" -ArgumentList '--data', "`"$base\driver2`"", '--size', 960, 640 -PassThru
# All at once on a big processor; on a small one three at a time, otherwise the timing checks become unreliable.
$batch = if ([Environment]::ProcessorCount -ge 24) { $parts.Count } elseif ([Environment]::ProcessorCount -ge 16) { 10 } else { 3 }
for ($i = 0; $i -lt $parts.Count; $i += $batch) {
    $jobs = foreach ($p in $parts[$i..($i + $batch - 1)]) {
        $arguments = @('--selftest', $p[0], '--size', $p[1], $p[2], '--data', "`"$base\$($p[0])`"") + $(if ($p[0] -in 'link', 'library', 'radio') { @('--connect', "`"127.0.0.1:$($port + ($p[0] -eq 'library')) $key`"") })
        @{ Part = $p[0]; Process = Start-Process "$root\build\PitWall-ETS2.exe" -ArgumentList ($arguments | Where-Object { $_ }) -PassThru }
    }
    # A change from the command line must reach the running driver and, through the link, the engineer: checked in "radio".
    if ($i -eq 0) { & "$root\build\car.exe" zones demo.gt 3100 5200 7100 --data "$base\driver" --demo | Out-Null; if ($LASTEXITCODE) { Write-Host 'FAIL car.exe'; $failed++ } }
    $deadline = (Get-Date).AddSeconds(85)
    foreach ($j in $jobs) {
        $left = [Math]::Max(1, ($deadline - (Get-Date)).TotalMilliseconds)
        if (-not $j.Process.WaitForExit([int]$left)) { Stop-Process -Id $j.Process.Id; Write-Host "FAIL $($j.Part): timeout"; $failed++; continue }
        $r = Get-Content -Raw -Encoding UTF8 "$base\$($j.Part)\selftest.json" | ConvertFrom-Json
        $bad = @($r.report | Where-Object { -not $_.ok })
        foreach ($b in $bad) { Write-Host "FAIL $($j.Part) / $($b.name) at $($b.at) ms: $($b.extra | ConvertTo-Json -Compress)" }
        Write-Host "$($j.Part): $($r.report.Count) checks, $($bad.Count) failed"
        $failed += $bad.Count
    }
}
if (@(Get-ChildItem "$base\driver3\demo\races\*.json" -ErrorAction SilentlyContinue).Count -ne 1) { Write-Host 'FAIL event: the guest has not kept the result'; $failed++ }
} finally { foreach ($d in $driver, $driver2, $driver3) { if ($d -and -not $d.HasExited) { Stop-Process -Id $d.Id } } }
exit [int]($failed -gt 0)
