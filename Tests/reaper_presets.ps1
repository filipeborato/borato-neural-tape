param([switch]$CpuOnly, [string]$Python = 'build/data/Scripts/python.exe')
$ErrorActionPreference = 'Stop'
$env:NT1_TEST_ROOT = (Resolve-Path "$PSScriptRoot/..").Path
Set-Location $env:NT1_TEST_ROOT

# 1. Run baseline 0.3.0 REAPER check (also creates build/host/test.RPP)
& "$PSScriptRoot/reaper.ps1" -CpuOnly:$CpuOnly
& $Python ML/check_reaper.py
if ($LASTEXITCODE) { throw 'Baseline REAPER check failed' }

$dir = New-Item -ItemType Directory -Force build/host
$ini = Join-Path $dir.FullName 'reaper.ini'
$reaper = 'C:/Program Files/REAPER (x64)/reaper.exe'

# 2. Save Warm Reel project & render
foreach ($file in @('build/host/warm_saved.wav', 'build/host/warm_restored.wav', 'validation/reaper_presets_save.txt', 'validation/reaper_presets_restore.txt')) {
    if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file }
}
$p1 = Start-Process -FilePath $reaper -ArgumentList "-newinst -nosplash -cfgfile `"$ini`" -new `"$PSScriptRoot/reaper_presets.lua`"" -PassThru -WindowStyle Hidden
if (!$p1.WaitForExit(180000)) { throw "REAPER preset save timeout" }
$p1Render = Start-Process -FilePath $reaper -ArgumentList "-newinst -nosplash -cfgfile `"$ini`" -renderproject `"$($dir.FullName)/preset_warm.RPP`"" -PassThru -WindowStyle Hidden
if (!$p1Render.WaitForExit(90000)) { throw "REAPER preset render timeout" }

# 3. Re-open saved RPP in a new REAPER instance, verify parameter restoration, and re-render
$p2 = Start-Process -FilePath $reaper -ArgumentList "-newinst -nosplash -cfgfile `"$ini`" `"$($dir.FullName)/preset_warm.RPP`" `"$PSScriptRoot/reaper_presets_verify.lua`"" -PassThru -WindowStyle Hidden
if (!$p2.WaitForExit(180000)) { throw "REAPER preset restore timeout" }
$p2Render = Start-Process -FilePath $reaper -ArgumentList "-newinst -nosplash -cfgfile `"$ini`" -renderproject `"$($dir.FullName)/preset_warm_restored.RPP`"" -PassThru -WindowStyle Hidden
if (!$p2Render.WaitForExit(90000)) { throw "REAPER restored render timeout" }

# 4. Also re-render 0.3.0 baseline test.RPP after reopen to verify backward compatibility
$pLegacy = Start-Process -FilePath $reaper -ArgumentList "-newinst -nosplash -cfgfile `"$ini`" -renderproject `"$($dir.FullName)/test.RPP`"" -PassThru -WindowStyle Hidden
if (!$pLegacy.WaitForExit(90000)) { throw "REAPER legacy render timeout" }

$build = if ($CpuOnly) { 'build/cpu' } else { 'build' }
& $Python -c "
import numpy as np, soundfile as sf, pedalboard
from pathlib import Path

save_log = Path('validation/reaper_presets_save.txt').read_text().splitlines()
rest_log = Path('validation/reaper_presets_restore.txt').read_text().splitlines()
assert any('$build/BoratoNT1_artefacts/Release/VST3/' in l for l in save_log), save_log
assert any('num_params 11' in l for l in rest_log), rest_log

def parse_params(lines):
    out = {}
    for l in lines:
        parts = l.split()
        if len(parts) >= 3 and parts[0].isdigit():
            out[' '.join(parts[1:-1])] = float(parts[-1])
    return out

p_save = parse_params(save_log)
p_rest = parse_params(rest_log)
assert p_save == p_rest, (p_save, p_rest)
assert abs(p_rest['BIAS'] - 0.40) < 1e-4
assert abs(p_rest['Tape Speed'] - 0.0) < 1e-4

w_saved, r1 = sf.read('build/host/warm_saved.wav', dtype='float32')
w_rest, r2 = sf.read('build/host/warm_restored.wav', dtype='float32')
assert r1 == r2 == 48000 and w_saved.shape == w_rest.shape
restore_diff = float(np.max(np.abs(w_saved - w_rest)))
assert restore_diff < 1e-6, restore_diff

vst = next(p for p in Path('$build/BoratoNT1_artefacts/Release/VST3').rglob('Borato NT-1.vst3') if p.is_file())
fx = pedalboard.load_plugin(str(vst.resolve()))
fx.input_db = 2.0; fx.drive_db = 4.8; fx.bias = 0.40; fx.mix = 1.0; fx.output_db = -0.22
fx.wow = 0.14; fx.flutter = 0.06; fx.hiss = 0.08; fx.tape_speed = '3.75 IPS'; fx.bypass = False
dry, _ = sf.read('validation/audio/dry.wav', dtype='float32')
pb = fx(dry, 48000, buffer_size=256, reset=True)
pb_diff = float(np.max(np.abs(w_rest[:, 0] - pb)))
assert pb_diff < 1e-4, pb_diff
print(f'REAPER preset save/restore verified: restore_diff={restore_diff:.2e}, pedalboard_diff={pb_diff:.2e}')
"
if ($LASTEXITCODE) { throw 'REAPER preset verification failed' }
