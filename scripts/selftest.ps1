# Needs a finished build (build.bat).
# End-to-end check: starts the real program with demo data and walks through every screen.
# Independent parts run side by side. Reports and screenshots stay in build\selftest\<part>.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$base = "$root\build\selftest"
if (Test-Path $base) { Remove-Item -Recurse -Force $base }
# The windows overlap; without this the browser freezes the covered ones.
$env:WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS = '--disable-features=CalculateNativeWinOcclusion --disable-backgrounding-occluded-windows --disable-renderer-backgrounding'
# Client sizes are those of the target station: 16:9 at 1920x1080 and a 1280x1024 screen, without taskbar and title.
$parts = @(
    @('race', 1880, 990), @('editor', 1280, 930), @('archive', 1880, 990),
    @('map', 1880, 990), @('garage', 1880, 990), @('english', 1264, 930), @('screens-wide', 1880, 990), @('screens-square', 1264, 930))
$failed = 0
# All at once on a big processor; on a small one three at a time, otherwise the timing checks become unreliable.
$batch = if ([Environment]::ProcessorCount -ge 16) { 8 } else { 3 }
for ($i = 0; $i -lt $parts.Count; $i += $batch) {
    $jobs = foreach ($p in $parts[$i..($i + $batch - 1)]) {
        @{ Part = $p[0]; Process = Start-Process "$root\build\PitWall-ETS2.exe" -ArgumentList '--selftest', $p[0], '--size', $p[1], $p[2], '--data', "`"$base\$($p[0])`"" -PassThru }
    }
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
exit [int]($failed -gt 0)
