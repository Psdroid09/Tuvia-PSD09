param(
    [string]$SdkRoot = '',
    [string]$CMakeExecutable = 'cmake',
    [string]$PythonExecutable = 'python'
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if (!$SdkRoot) { $SdkRoot = Join-Path $projectRoot 'build\host-tools\vitasdk' }
$SdkRoot = (Resolve-Path -LiteralPath $SdkRoot).Path
$buildRoot = Join-Path $projectRoot 'build'
$taskTemp = Join-Path $buildRoot 'tmp'
New-Item -ItemType Directory -Path $taskTemp -Force | Out-Null
$previousPath = $env:PATH
$previousSdk = $env:VITASDK
$previousTemp = $env:TEMP
$previousTmp = $env:TMP
try {
    $env:VITASDK = $SdkRoot
    $env:TEMP = $taskTemp
    $env:TMP = $taskTemp
    $cmakeCommand = Get-Command $CMakeExecutable -ErrorAction Stop
    $env:PATH = (Split-Path -Parent $cmakeCommand.Source) + ';' + (Join-Path $SdkRoot 'bin') + ';' + $env:PATH
    & $PythonExecutable -B (Join-Path $PSScriptRoot 'bootstrap_paf.py') --probe --sdk $SdkRoot
    if ($LASTEXITCODE -ne 0) { throw 'PAF bootstrap failed' }
    & $CMakeExecutable -S $projectRoot -B (Join-Path $buildRoot 'paf-probe') -G Ninja
    if ($LASTEXITCODE -ne 0) { throw 'PAF probe configuration failed' }
    & $CMakeExecutable --build (Join-Path $buildRoot 'paf-probe') --parallel 4
    if ($LASTEXITCODE -ne 0) { throw 'PAF probe build failed' }
    Write-Output (Join-Path $buildRoot 'paf-probe\Tuvia.vpk')
} finally {
    $env:PATH = $previousPath
    $env:VITASDK = $previousSdk
    $env:TEMP = $previousTemp
    $env:TMP = $previousTmp
}
