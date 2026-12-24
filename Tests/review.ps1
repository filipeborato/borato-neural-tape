# Run against existing Release binaries. Run the variants sequentially, they share the screenshot folder.
param([switch]$Cuda, [switch]$Reaper,
      [string]$Python = 'build/data/Scripts/python.exe',
      [string]$VisualPython = 'build/venv/Scripts/python.exe')
$ErrorActionPreference = 'Stop'
Push-Location "$PSScriptRoot/.."
try {
    $build = if ($Cuda) { 'build' } else { 'build/cpu' }
    ctest --test-dir $build -C Release --output-on-failure --no-tests=error --timeout 120
    if ($LASTEXITCODE) { throw 'CTest failed' }
    if (!$Cuda) { Copy-Item validation/cpu.csv validation/cpu-only.csv }
    $visual = if ($Cuda) { '--cuda' } else { '--standalone' }
    & $VisualPython tools/validate_ui_assets.py $visual
    if ($LASTEXITCODE) { throw 'Visual comparison failed' }
    & $Python Tests/test_controls.py --build $build
    if ($LASTEXITCODE) { throw 'VST3 control test failed' }
    & $Python Tests/test_alignment.py
    if ($LASTEXITCODE) { throw 'Alignment test failed' }
    & $Python Tests/preset_harness.py --cpu-build build/cpu --cuda-build build
    if ($LASTEXITCODE) { throw 'Preset harness failed' }
    if ($Reaper) {
        & "$PSScriptRoot/reaper.ps1" -CpuOnly:(!$Cuda)
        & $Python ML/check_reaper.py
        if ($LASTEXITCODE) { throw 'REAPER render mismatch' }
        & "$PSScriptRoot/reaper_presets.ps1" -CpuOnly:(!$Cuda) -Python $Python
        if ($LASTEXITCODE) { throw 'REAPER preset verification failed' }
    }
} finally {
    Pop-Location
}
