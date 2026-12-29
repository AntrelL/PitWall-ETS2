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
# Both dashboards from src/ui/panel.js, drawn by Edge.
$edge = @("${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
$panel = [IO.File]::ReadAllText("$root\src\ui\panel.js")
foreach ($lang in 'en', 'ru') {
    $page = "<!DOCTYPE html><meta charset=utf-8><style>body{margin:0;display:flex;gap:20px;background:#101317}body>div{width:930px;height:418px}</style><body><script>$panel
const l = { connection: 'live', car: { speed: 45, rpm: 5900, gear: 4, throttle: .8, brake: 0, fuel: 41 }, race: { delta: -.24, run: { elapsed: 83.4, lap: 2, passes: [] } }, state: { rpmLimit: 8000, revZones: [5270, 6500, 7760], fuelCapacity: 70, waterTemp: 91, oilTemp: 98, brakeTemp: 240, wear: [0], lowBeam: true } };
for (const k of ['dials', 'classic']) { const b = document.createElement('div'), v = Panels.View(); b.append(v.el); document.body.append(b); v.show({ look: Panels.Ready[k].look, items: Panels.Ready[k].wide }, '$lang'); v.live(l); }</script>"
    [IO.File]::WriteAllText("$base\dashboard-$lang.html", $page)
    $name = 'dashboard' + $(if ($lang -eq 'en') { '-en' })
    Start-Process $edge -Wait -ArgumentList '--headless=new', '--mute-audio', '--no-first-run', '--hide-scrollbars', "`"--user-data-dir=$base\edge`"", '--window-size=1880,418', '--timeout=2500', "`"--screenshot=$root\docs\images\$name.png`"", "`"file:///$($base -replace '\\', '/')/dashboard-$lang.html`""
    Write-Host "ok   $name"
}
