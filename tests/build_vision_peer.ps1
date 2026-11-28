param([Parameter(Mandatory=$true)][string]$Compiler)
$ErrorActionPreference = 'Stop'
$peer = Split-Path -Parent $PSScriptRoot
$build = Join-Path $PSScriptRoot '_build'
New-Item -ItemType Directory -Path $build -Force | Out-Null
$sourceNames = @(
    'Comm/Src/protocol.c','App/Src/box_map.c','App/Src/state_machine.c',
    'App/Src/display_model.c','Comm/Src/link.c','Comm/Src/vision_client.c',
    'Comm/Src/tjc_protocol.c','Comm/Src/screen_client.c','tests/test_main.c',
    'tests/test_protocol.c','tests/test_boxmap.c','tests/test_link.c',
    'tests/test_display.c','tests/test_sm.c','tests/test_integration.c',
    'tests/test_vision_client.c','tests/test_screen_client.c'
)
$sources = $sourceNames | ForEach-Object { Join-Path $peer $_ }
$runner = @('Comm/Src/protocol.c','Comm/Src/link.c','Comm/Src/vision_client.c','tests/peer_runner.c') |
    ForEach-Object { Join-Path $peer $_ }
$inc = @('-I',(Join-Path $peer 'App/Inc'),'-I',(Join-Path $peer 'Comm/Inc'),
    '-I',(Join-Path $peer 'Config'),'-I',$PSScriptRoot)
$flags = @('-Wall')
if ((Split-Path -Leaf $Compiler) -notmatch '^tcc') { $flags += @('-std=c11','-Wextra','-Werror','-pedantic') }
foreach ($variant in @('production','bench')) {
    $defs = @()
    if ($variant -eq 'bench') { $defs = @('-DVISION_ALLOW_BENCH=1') }
    $exe = Join-Path $build ('host_tests_'+$variant+'.exe')
    & $Compiler @flags @inc @defs -o $exe @sources
    if ($LASTEXITCODE -ne 0) { throw 'C compile failed; did not run previous executable' }
    & $exe | Tee-Object (Join-Path $build ($variant+'.log'))
    if ($LASTEXITCODE -ne 0) { throw 'C test failed' }
    $runnerExe = Join-Path $build ('peer_runner_'+$variant+'.exe')
    & $Compiler @flags @inc @defs -o $runnerExe @runner
    if ($LASTEXITCODE -ne 0) { throw 'C peer runner compile failed' }
}
Write-Output ('Compiler: '+$Compiler)
