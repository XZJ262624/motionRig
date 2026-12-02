param(
    [string]$Sdk = 'E:\ti\mspm0_sdk_2_11_00_07',
    [string]$Compiler = 'E:\ti\ccs2020\ccs\tools\compiler\ti-cgt-armllvm_4.0.3.LTS',
    [string]$SysConfig = 'E:\ti\sysconfig_1.28.0'
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
function Invoke-Checked([string]$Tool, [string[]]$Options) {
    & $Tool @Options
    if ($LASTEXITCODE -ne 0) { throw "$Tool exited with $LASTEXITCODE" }
}

$build = Join-Path $PSScriptRoot 'build'
$generated = Join-Path $build 'syscfg'
$temp = Join-Path $build 'temp'
foreach ($dir in @($generated, $temp)) {
    [void][IO.Directory]::CreateDirectory($dir)
}
$oldTemp, $oldTmp, $oldTmpDir = $env:TEMP, $env:TMP, $env:TMPDIR
$env:TEMP = $env:TMP = $env:TMPDIR = $temp
Push-Location $build
try {
    $sdkSource = Join-Path $Sdk 'source'
    $cc = Join-Path $Compiler 'bin/tiarmclang.exe'
    Invoke-Checked (Join-Path $SysConfig 'nodejs/node.exe') @(
        (Join-Path $SysConfig 'dist/cli.js'), '--script', (Join-Path $PSScriptRoot 'motionRig.syscfg'),
        '-o', $generated, '-s', (Join-Path $Sdk '.metadata/product.json'), '--compiler', 'ticlang'
    )
    $architecture = @('-march=thumbv6m', '-mcpu=cortex-m0plus', '-mfloat-abi=soft', '-mthumb')
    $flags = $architecture + @('-O0', '-gdwarf-3', '-Wall', ('@' + (Join-Path $generated 'device.opt')),
        '-I', $PSScriptRoot, '-I', $generated, '-I', $sdkSource,
        '-I', (Join-Path $sdkSource 'third_party/CMSIS/Core/Include'))
    $sources = @(
        (Join-Path $PSScriptRoot 'main.c'),
        (Join-Path $PSScriptRoot 'speed_control.c'),
        (Join-Path $generated 'ti_msp_dl_config.c'),
        (Join-Path $sdkSource 'ti/devices/msp/m0p/startup_system_files/ticlang/startup_mspm0g350x_ticlang.c')
    )
    $objects = @()
    foreach ($source in $sources) {
        $object = Join-Path $build ([IO.Path]::GetFileNameWithoutExtension($source) + '.o')
        Invoke-Checked $cc ($flags + @('-c', $source, '-o', $object))
        $objects += $object
    }
    $linkerScript = Join-Path $generated 'device_linker.cmd'
    if (!(Test-Path -LiteralPath $linkerScript)) {
        $linkerScript = Join-Path $Sdk 'examples/nortos/LP_MSPM0G3507/driverlib/empty/ticlang/device_linker.cmd'
    }
    $output = Join-Path $build 'motionRig.out'
    Invoke-Checked $cc ($architecture + $objects + @('-Wl,-u,_c_int00', '-Wl,--rom_model',
        '-Wl,--warn_sections', '-Wl,-m=motionRig.map', "-Wl,-i$generated", "-Wl,-i$sdkSource",
        ('-Wl,-i' + (Join-Path $Compiler 'lib')), '-Wl,-ldevice.cmd.genlibs', '-Wl,-llibc.a',
        $linkerScript, '-Wl,--stack_size=2048', '-o', $output))
    Write-Host "Built $output"
} finally {
    Pop-Location
    $env:TEMP, $env:TMP, $env:TMPDIR = $oldTemp, $oldTmp, $oldTmpDir
}
