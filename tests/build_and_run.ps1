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
    (Join-Path $root 'App\Src\protocol.c'),
    (Join-Path $root 'App\Src\box_map.c'),
    (Join-Path $root 'App\Src\state_machine.c'),
    (Join-Path $root 'App\Src\display_model.c'),
    (Join-Path $root 'Comm\Src\link.c'),
    (Join-Path $tests 'test_main.c'),
    (Join-Path $tests 'test_protocol.c'),
    (Join-Path $tests 'test_boxmap.c'),
    (Join-Path $tests 'test_link.c'),
    (Join-Path $tests 'test_display.c'),
    (Join-Path $tests 'test_sm.c'),
    (Join-Path $tests 'test_integration.c')
)

$inc = @(
    "-I$(Join-Path $root 'App\Inc')",
    "-I$(Join-Path $root 'Comm\Inc')",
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
exit $LASTEXITCODE
