param([switch]$CpuOnly)
$ErrorActionPreference = 'Stop'
$env:NT1_TEST_ROOT = (Resolve-Path "$PSScriptRoot/..").Path
Set-Location $env:NT1_TEST_ROOT
$dir = New-Item -ItemType Directory -Force build/host
$config = New-Item -ItemType Directory -Force build/host/nt1-config
$ini = Join-Path $config.FullName 'reaper.ini'
$build = if ($CpuOnly) { 'build/cpu' } else { 'build' }
$vst = (Resolve-Path "$build/BoratoNT1_artefacts/Release/VST3").Path
"[REAPER]`nvstpath64=%COMMONPROGRAMFILES%\VST3;%LOCALAPPDATA%\Programs\Common\VST3;$vst`n[audioconfig]`nmode=4`n" | Set-Content -LiteralPath $ini -Encoding ASCII
$info = Join-Path $vst 'Borato NT-1.vst3/Contents/Resources/moduleinfo.json'
if (!(Select-String -LiteralPath $info -SimpleMatch '"Version": "0.2.0"')) { throw 'Wrong NT-1 version' }
foreach ($file in @('build/host/nt1.wav','build/host/automated.wav','validation/reaper.txt')) {
    if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
}
$argsList = "-newinst -nosplash -cfgfile `"$ini`" -new `"$PSScriptRoot/reaper.lua`""
$app = Start-Process -FilePath 'C:/Program Files/REAPER (x64)/reaper.exe' -ArgumentList $argsList -PassThru -WindowStyle Hidden
if (!$app.WaitForExit(300000)) { throw "REAPER test timeout, PID $($app.Id)" }
Get-Content validation/reaper.txt
if (!(Select-String -Path validation/reaper.txt -SimpleMatch 'VST3: Borato NT-1')) { throw 'NT-1 unavailable' }
if (!(Select-String -Path validation/reaper.txt -SimpleMatch 'bias points 3')) { throw 'Bias envelope missing' }
if (!(Select-String -Path validation/reaper.txt -SimpleMatch "binary $build/BoratoNT1_artefacts/Release/VST3/")) { throw 'Unexpected VST3 path' }
foreach ($name in @('test','automated')) {
    $render = "-newinst -nosplash -cfgfile `"$ini`" -renderproject `"$($dir.FullName)/$name.RPP`""
    $app = Start-Process -FilePath 'C:/Program Files/REAPER (x64)/reaper.exe' -ArgumentList $render -PassThru -WindowStyle Hidden
    if (!$app.WaitForExit(90000)) { throw "REAPER render timeout, PID $($app.Id)" }
}
if (!(Test-Path build/host/nt1.wav) -or !(Test-Path build/host/automated.wav)) { throw 'REAPER render missing' }
