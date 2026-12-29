# End-to-end check: starts the real program with demo data and walks through every screen.
# Independent parts run side by side. Reports and screenshots stay in build\selftest\<part>.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$base = "$root\build\selftest"
if (Test-Path $base) { Remove-Item -Recurse -Force $base }
# The windows overlap; without this the browser freezes the covered ones.
$env:WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS = '--disable-features=CalculateNativeWinOcclusion --disable-backgrounding-occluded-windows --disable-renderer-backgrounding'
$jobs = foreach ($part in 'race', 'editor', 'archive') {
    @{ Part = $part; Process = Start-Process "$root\build\PitWall-ETS2.exe" -ArgumentList '--selftest', $part, '--data', "`"$base\$part`"" -PassThru }
}
$failed = 0
$deadline = (Get-Date).AddSeconds(60)
foreach ($j in $jobs) {
    $left = [Math]::Max(1, ($deadline - (Get-Date)).TotalMilliseconds)
    if (-not $j.Process.WaitForExit([int]$left)) { Stop-Process -Id $j.Process.Id; Write-Host "FAIL $($j.Part): timeout"; $failed++; continue }
    $r = Get-Content -Raw -Encoding UTF8 "$base\$($j.Part)\selftest.json" | ConvertFrom-Json
    $bad = @($r.report | Where-Object { -not $_.ok })
    foreach ($b in $bad) { Write-Host "FAIL $($j.Part) / $($b.name) at $($b.at) ms: $($b.extra | ConvertTo-Json -Compress)" }
    Write-Host "$($j.Part): $($r.report.Count) checks, $($bad.Count) failed"
    $failed += $bad.Count
}
exit [int]($failed -gt 0)
