# 编译并运行主机侧单元测试（不需要 ARM 工具链）
#   用法： .\build_and_run.ps1
# 退出码 0 = 全部通过

$ErrorActionPreference = 'Stop'

$gcc = 'C:\Program Files\mingw64\bin\gcc.exe'
if (-not (Test-Path $gcc)) {
    $c = Get-Command gcc -ErrorAction SilentlyContinue
    if ($c) { $gcc = $c.Source } else { Write-Error '找不到 gcc，请安装 MinGW 或把 gcc 加入 PATH' }
}

$tests = $PSScriptRoot
$root  = Split-Path -Parent $tests
$out   = Join-Path $tests '_build'

if (-not (Test-Path $out)) { New-Item -ItemType Directory -Path $out | Out-Null }

$src = @(
    (Join-Path $root 'Comm\Src\protocol.c'),
    (Join-Path $root 'App\Src\box_map.c'),
    (Join-Path $root 'App\Src\state_machine.c'),
    (Join-Path $root 'App\Src\display_model.c'),
    (Join-Path $root 'Comm\Src\link.c'),
    (Join-Path $root 'Comm\Src\vision_client.c'),
    (Join-Path $root 'Comm\Src\tjc_protocol.c'),
    (Join-Path $root 'Comm\Src\screen_client.c'),
    (Join-Path $tests 'test_main.c'),
    (Join-Path $tests 'test_protocol.c'),
    (Join-Path $tests 'test_boxmap.c'),
    (Join-Path $tests 'test_link.c'),
    (Join-Path $tests 'test_display.c'),
    (Join-Path $tests 'test_sm.c'),
    (Join-Path $tests 'test_integration.c'),
    (Join-Path $tests 'test_vision_client.c'),
    (Join-Path $tests 'test_screen_client.c')
)

$inc = @(
    "-I$(Join-Path $root 'App\Inc')",
    "-I$(Join-Path $root 'Comm\Inc')",
    "-I$(Join-Path $root 'Config')",
    "-I$tests"
)

$exe = Join-Path $out 'host_tests.exe'

Write-Host "gcc : $gcc"
Write-Host "out : $exe"
Write-Host ''

& $gcc -std=c11 -O1 -Wall -Wextra -Werror -pedantic `
    @inc -o $exe @src

if ($LASTEXITCODE -ne 0) {
    Write-Host ''
    Write-Host 'COMPILE FAILED' -ForegroundColor Red
    exit 1
}

Write-Host 'build ok, running...' -ForegroundColor Green
Write-Host ''
& $exe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Real scheduler + fake IO: abort must cancel any delayed claw opening.
$motionExe = Join-Path $out 'motion_abort.exe'
& $gcc -std=c11 -O1 -Wall -Wextra -Werror -pedantic -DBSP_STUB_MOTION=0 `
    "-I$(Join-Path $root 'App\Inc')" "-I$(Join-Path $root 'Config')" `
    "-I$(Join-Path $root 'Bsp\Inc')" `
    (Join-Path $root 'Bsp\Src\bsp_motion.c') `
    (Join-Path $tests 'test_motion_abort.c') -o $motionExe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $motionExe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# Actual App source with fake hardware: test both real sensor and bench branches.
foreach ($stub in @(0, 1)) {
    $appExe = Join-Path $out "app_identity_$stub.exe"
    & $gcc -std=c11 -O1 -Wall -Wextra -Werror -pedantic `
        "-DBSP_STUB_MOTION=$stub" -DBSP_BENCH_MIRROR=0 @inc `
        -DSORT_PICK_X_MIN=0 -DSORT_PICK_X_MAX=1500 -DSORT_PICK_Y_MIN=0 -DSORT_PICK_Y_MAX=1500 `
        "-I$(Join-Path $root 'Bsp\Inc')" `
        (Join-Path $tests 'test_app_identity.c') `
        (Join-Path $root 'App\Src\state_machine.c') `
        (Join-Path $root 'App\Src\box_map.c') `
        (Join-Path $root 'App\Src\display_model.c') `
        (Join-Path $root 'Comm\Src\tjc_protocol.c') `
        (Join-Path $root 'Comm\Src\screen_client.c') `
        (Join-Path $root 'Comm\Src\protocol.c') `
        (Join-Path $root 'Comm\Src\vision_client.c') `
        (Join-Path $root 'Comm\Src\link.c') -o $appExe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $appExe
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
exit 0
