# Takes the screenshots for the README in English and Russian from the demo mode. Needs a finished build. Look at the result before committing.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$base = "$root\build\images"
if (Test-Path $base) { Remove-Item -Recurse -Force $base }
$env:WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS = '--use-fake-device-for-media-stream --use-fake-ui-for-media-stream --mute-audio'
# part, screenshot, name in docs\images
$shots = @(@('race', 'race-running', 'race'), @('screens-wide', 'board', 'telemetry'), @('archive', 'replay', 'replay'), @('screens-wide', 'garage', 'garage'), @('map', 'markers', 'map'), @('radio', 'receive', 'radio'))
# Both languages at once on a big processor. One copy of the program for every part.
$groups = if ([Environment]::ProcessorCount -ge 16) { , @('en', 'ru') } else { @('en'), @('ru') }
Add-Type -AssemblyName System.Drawing
foreach ($group in $groups) {
    $jobs = foreach ($lang in $group) { foreach ($part in $shots | ForEach-Object { $_[0] } | Select-Object -Unique) {
        $dir = "$base\$lang-$part"
        New-Item -ItemType Directory -Force $dir | Out-Null
        [IO.File]::WriteAllText("$dir\config.json", (@{ lang = $lang } | ConvertTo-Json))
        Start-Process "$root\build\PitWall-ETS2.exe" -ArgumentList '--selftest', $part, '--size', 1880, 990, '--data', "`"$dir`"" -PassThru
    } }
    $deadline = (Get-Date).AddSeconds(75)
    # A copy is stopped as soon as the pictures are there: the rest of its checks does not matter here.
    $wanted = foreach ($lang in $group) { foreach ($s in $shots) { "$base\$lang-$($s[0])\shots\$($s[1]).png" } }
    while ((Get-Date) -lt $deadline -and @($wanted | Where-Object { -not (Test-Path $_) }).Count) { Start-Sleep -Milliseconds 300 }
    Start-Sleep 1
    foreach ($j in $jobs) { if (-not $j.HasExited) { Stop-Process -Id $j.Id } }
    foreach ($lang in $group) { foreach ($s in $shots) {
        $shot = "$base\$lang-$($s[0])\shots\$($s[1]).png"; $name = $s[2] + $(if ($lang -eq 'en') { '-en' })
        if (-not (Test-Path $shot)) { Write-Host "none $name"; continue }
        if ($s[2] -eq 'radio') {                                            # the lower half of this page is empty
            $whole = New-Object Drawing.Bitmap $shot; $part = $whole.Clone((New-Object Drawing.Rectangle 0, 0, $whole.Width, 540), $whole.PixelFormat)
            $part.Save("$root\docs\images\$name.png"); $part.Dispose(); $whole.Dispose()
        } else { Copy-Item $shot "$root\docs\images\$name.png" }
        Write-Host "ok   $name"
    } }
}
