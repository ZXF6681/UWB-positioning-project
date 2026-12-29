# idf-env.ps1 —— 在「普通 PowerShell」里加载 ESP-IDF 环境（esp32s3 工程专用）
#
# 为什么普通 PowerShell 不能直接用 idf.py：
#   1) ESP-IDF 的 cmake / ninja / 工具链 / idf.py.exe 都不在 PATH 里
#   2) Windows 默认执行策略禁止运行 .ps1
#   3) 官方 export.ps1 内部调用 `python`，而系统里的 python 往往是 3.13 等，
#      不是 IDF 需要的 3.11 虚拟环境，activate.py 会直接报错
#
# 本脚本不依赖官方 export.ps1，而是直接按目录结构配好 PATH，最稳。
#
# 用法（注意最前面有个点，表示在当前窗口生效）：
#     cd <工程根目录>
#     Set-ExecutionPolicy -Scope Process Bypass -Force
#     . .\tools\idf-env.ps1
#     idf.py build
#     idf.py -p COM5 flash monitor
#
# 本机默认 IDF: D:\Espressif\frameworks\esp-idf-v5.1.2（脚本已按此配置）
# IDF 装在别处时传参：
#     . .\tools\idf-env.ps1 -IdfPath "E:\esp\esp-idf" -ToolsPath "E:\esp"

param(
    [string]$IdfPath,
    [string]$ToolsPath,
    [string]$Target = 'esp32s3'
)

$ErrorActionPreference = 'Continue'

function Add-ToPath([string]$dir) {
    if (-not $dir) { return }
    if (-not (Test-Path $dir)) { return }
    if (($env:PATH -split ';') -notcontains $dir) { $script:prepend += $dir }
}

# 取某目录下"版本号最大"的子目录
function Newest-Dir([string]$root) {
    if (-not (Test-Path $root)) { return $null }
    $d = Get-ChildItem $root -Directory -ErrorAction SilentlyContinue |
         Sort-Object Name -Descending | Select-Object -First 1
    if ($d) { return $d.FullName }
    return $null
}

$script:prepend = @()

# ---------------- 1) Tools 根目录 ----------------
if ([string]::IsNullOrWhiteSpace($ToolsPath)) {
    foreach ($c in @($env:IDF_TOOLS_PATH, 'D:\Espressif', 'C:\Espressif')) {
        if ($c -and (Test-Path (Join-Path $c 'tools'))) { $ToolsPath = $c; break }
    }
}
if ([string]::IsNullOrWhiteSpace($ToolsPath) -or -not (Test-Path (Join-Path $ToolsPath 'tools'))) {
    Write-Host "[idf-env] 错误: 找不到 ESP-IDF 工具目录, 请用 -ToolsPath 指定(含 tools\ 的那层, 如 D:\Espressif)" -ForegroundColor Red
    return
}

# ---------------- 2) ESP-IDF 本体 ----------------
if ([string]::IsNullOrWhiteSpace($IdfPath)) {
    foreach ($c in @($env:IDF_PATH,
                     'D:\Espressif\frameworks\esp-idf-v5.1.2',
                     'C:\Espressif\frameworks\esp-idf-v5.1.2')) {
        if ($c -and (Test-Path (Join-Path $c 'tools\idf.py'))) { $IdfPath = $c; break }
    }
    if (-not $IdfPath) {
        $fw = Join-Path $ToolsPath 'frameworks'
        if (Test-Path $fw) {
            $d = Get-ChildItem $fw -Directory -Filter 'esp-idf-*' -ErrorAction SilentlyContinue |
                 Sort-Object Name -Descending | Select-Object -First 1
            if ($d) { $IdfPath = $d.FullName }
        }
    }
}
if ([string]::IsNullOrWhiteSpace($IdfPath) -or -not (Test-Path (Join-Path $IdfPath 'tools\idf.py'))) {
    Write-Host "[idf-env] 错误: 找不到 ESP-IDF, 请用 -IdfPath 指定(如 D:\Espressif\frameworks\esp-idf-v5.1.2)" -ForegroundColor Red
    return
}

# ---------------- 3) IDF 的 Python 虚拟环境 ----------------
$venv = $null
if ($env:IDF_PYTHON_ENV_PATH -and (Test-Path (Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts\python.exe'))) {
    $venv = $env:IDF_PYTHON_ENV_PATH
}
if (-not $venv) {
    $proot = Join-Path $ToolsPath 'python_env'
    if (Test-Path $proot) {
        $d = Get-ChildItem $proot -Directory -ErrorAction SilentlyContinue |
             Where-Object { Test-Path (Join-Path $_.FullName 'Scripts\python.exe') } |
             Sort-Object Name -Descending | Select-Object -First 1
        if ($d) { $venv = $d.FullName }
    }
}
if (-not $venv) {
    Write-Host "[idf-env] 错误: 找不到 ESP-IDF 的 Python 虚拟环境($ToolsPath\python_env 下无带 Scripts\python.exe 的目录)" -ForegroundColor Red
    return
}

# ---------------- 4) 环境变量 ----------------
$env:IDF_PATH            = $IdfPath
$env:IDF_TOOLS_PATH      = $ToolsPath
$env:IDF_PYTHON_ENV_PATH = $venv
$env:IDF_TARGET          = $Target

$romDir = Newest-Dir (Join-Path $ToolsPath 'tools\esp-rom-elfs')
if ($romDir) { $env:ESP_ROM_ELF_DIR = $romDir }

# ---------------- 5) 组装 PATH ----------------
Add-ToPath (Join-Path $venv 'Scripts')

$cmakeDir = Newest-Dir (Join-Path $ToolsPath 'tools\cmake')
if ($cmakeDir) { Add-ToPath (Join-Path $cmakeDir 'bin') }

Add-ToPath (Newest-Dir (Join-Path $ToolsPath 'tools\ninja'))

# IDF 5.2+ ships one unified toolchain (xtensa-esp-elf); IDF 5.1 and older
# keep a per-target directory such as xtensa-esp32s3-elf. Try both.
$xt = Newest-Dir (Join-Path $ToolsPath 'tools\xtensa-esp-elf')
if ($xt) { Add-ToPath (Join-Path $xt 'xtensa-esp-elf\bin') }
foreach ($t in @('xtensa-esp32s3-elf', 'xtensa-esp32-elf')) {
    $troot = Newest-Dir (Join-Path $ToolsPath ("tools\" + $t))
    if ($troot) { Add-ToPath (Join-Path $troot ($t + '\bin')) }
}

Add-ToPath (Newest-Dir (Join-Path $ToolsPath 'tools\idf-exe'))

$ccacheRoot = Newest-Dir (Join-Path $ToolsPath 'tools\ccache')
if ($ccacheRoot) {
    $cc = Get-ChildItem $ccacheRoot -Directory -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cc) { Add-ToPath $cc.FullName }
}

$env:PATH = ($script:prepend -join ';') + ';' + $env:PATH

# ---------------- 6) 放开当前窗口执行策略(仅本进程) ----------------
try { Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass -Force } catch {}

# ---------------- 7) 自检 ----------------
$haveIdf   = [bool](Get-Command idf.py -ErrorAction SilentlyContinue)
$haveCmake = [bool](Get-Command cmake -ErrorAction SilentlyContinue)
$haveNinja = [bool](Get-Command ninja -ErrorAction SilentlyContinue)
$haveGcc   = [bool](Get-Command xtensa-esp32s3-elf-gcc -ErrorAction SilentlyContinue)
$py        = Get-Command python -ErrorAction SilentlyContinue
$pyVer     = if ($py) { (& python --version 2>&1) -join '' } else { '缺失' }

Write-Host ''
Write-Host '========= ESP-IDF 环境就绪 =========' -ForegroundColor Green
Write-Host ("  IDF_PATH       : {0}" -f $env:IDF_PATH)
Write-Host ("  IDF_TOOLS_PATH : {0}" -f $env:IDF_TOOLS_PATH)
Write-Host ("  IDF_TARGET     : {0}" -f $env:IDF_TARGET)
Write-Host ("  python (venv)  : {0}" -f $pyVer)
Write-Host ("  idf.py         : {0}" -f $(if ($haveIdf)   { 'OK' } else { '缺失' }))
Write-Host ("  cmake          : {0}" -f $(if ($haveCmake) { 'OK' } else { '缺失' }))
Write-Host ("  ninja          : {0}" -f $(if ($haveNinja) { 'OK' } else { '缺失' }))
Write-Host ("  工具链 gcc     : {0}" -f $(if ($haveGcc)   { 'OK' } else { '缺失' }))
Write-Host '===================================='

if ($haveIdf -and $haveCmake -and $haveNinja -and $haveGcc) {
    Write-Host '现在就可用:  idf.py build   /   idf.py -p COM5 flash monitor' -ForegroundColor Green
} else {
    Write-Host '有缺失项, 检查 -ToolsPath / -IdfPath 参数' -ForegroundColor Yellow
}
Write-Host ''
