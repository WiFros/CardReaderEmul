[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Configuration = 'Release',

    [string]$QtRoot = 'C:\Qt\6.8.3\msvc2022_64',

    [string]$CMakePath = 'C:\Qt\Tools\CMake_64\bin\cmake.exe',

    [string]$NinjaPath = 'C:\Qt\Tools\Ninja\ninja.exe',

    [string]$WorkRoot = (Join-Path $env:LOCALAPPDATA 'CardReader'),

    [switch]$SkipTests,

    [switch]$SkipDeploy
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$LibOsdpVersion = '3.2.6'
$CUtilsCommit = '33c08a2bf9ff7fb295677c28174180dec690270a'

function Invoke-NativeCommand {
    param(
        [Parameter(Mandatory)]
        [string]$FilePath,

        [Parameter(Mandatory)]
        [string[]]$Arguments
    )

    Write-Host "> $FilePath $($Arguments -join ' ')" -ForegroundColor DarkGray
    $process = [Diagnostics.Process]::new()
    $process.StartInfo.FileName = $FilePath
    $process.StartInfo.UseShellExecute = $false
    foreach ($argument in $Arguments) {
        [void]$process.StartInfo.ArgumentList.Add($argument)
    }
    [void]$process.Start()
    $process.WaitForExit()
    if ($process.ExitCode -ne 0) {
        throw "Command failed with exit code $($process.ExitCode): $FilePath"
    }
}

function Import-MsvcEnvironment {
    $programFilesX86 = [Environment]::GetFolderPath('ProgramFilesX86')
    $vswhere = Join-Path $programFilesX86 `
        'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path -LiteralPath $vswhere -PathType Leaf)) {
        throw 'Visual Studio Installer/vswhere.exe was not found.'
    }

    $vswhereProcess = [Diagnostics.Process]::new()
    $vswhereProcess.StartInfo.FileName = $vswhere
    $vswhereProcess.StartInfo.UseShellExecute = $false
    $vswhereProcess.StartInfo.RedirectStandardOutput = $true
    foreach ($argument in @(
        '-latest', '-products', '*', '-requires',
        'Microsoft.VisualStudio.Component.VC.Tools.x86.x64',
        '-property', 'installationPath'
    )) {
        [void]$vswhereProcess.StartInfo.ArgumentList.Add($argument)
    }
    [void]$vswhereProcess.Start()
    $installationPath = $vswhereProcess.StandardOutput.ReadToEnd().Trim()
    $vswhereProcess.WaitForExit()
    if ($vswhereProcess.ExitCode -ne 0) {
        throw 'vswhere.exe failed while locating MSVC Build Tools.'
    }
    if ([string]::IsNullOrWhiteSpace($installationPath)) {
        throw 'Visual Studio 2022 C++ Build Tools were not found.'
    }

    $devShellModule = Join-Path $installationPath `
        'Common7\Tools\Microsoft.VisualStudio.DevShell.dll'
    Import-Module $devShellModule
    Enter-VsDevShell -VsInstallPath $installationPath `
        -SkipAutomaticLocation `
        -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null

    if ($null -eq (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
        throw 'MSVC cl.exe was not added to PATH by the developer shell.'
    }
    Write-Host "MSVC environment: $installationPath" -ForegroundColor Green
}

function Assert-BuildTools {
    $requiredFiles = @(
        (Join-Path $QtRoot 'lib\cmake\Qt6\Qt6Config.cmake'),
        (Join-Path $QtRoot `
            'lib\cmake\Qt6SerialPort\Qt6SerialPortConfig.cmake'),
        (Join-Path $QtRoot 'bin\windeployqt.exe'),
        $CMakePath,
        $NinjaPath
    )

    foreach ($requiredFile in $requiredFiles) {
        if (-not (Test-Path -LiteralPath $requiredFile -PathType Leaf)) {
            throw "Required Windows build file was not found: $requiredFile"
        }
    }
}

function Install-LibOsdpSource {
    param(
        [Parameter(Mandatory)]
        [string]$Destination
    )

    if (Test-Path -LiteralPath $Destination) {
        throw "Incomplete dependency directory already exists: $Destination"
    }

    $temporaryRoot = Join-Path ([IO.Path]::GetTempPath()) `
        "card-reader-libosdp-$([guid]::NewGuid().ToString('N'))"
    New-Item -ItemType Directory -Path $temporaryRoot | Out-Null

    try {
        $libArchive = Join-Path $temporaryRoot 'libosdp.zip'
        $utilsArchive = Join-Path $temporaryRoot 'c-utils.zip'
        $libExtract = Join-Path $temporaryRoot 'libosdp'
        $utilsExtract = Join-Path $temporaryRoot 'c-utils'

        Write-Host "Downloading LibOSDP v$LibOsdpVersion..."
        Invoke-WebRequest `
            -Uri "https://github.com/osdp-dev/libosdp/archive/refs/tags/v$LibOsdpVersion.zip" `
            -OutFile $libArchive
        Write-Host "Downloading c-utils $CUtilsCommit..."
        Invoke-WebRequest `
            -Uri "https://github.com/osdp-dev/c-utils/archive/$CUtilsCommit.zip" `
            -OutFile $utilsArchive

        Expand-Archive -LiteralPath $libArchive -DestinationPath $libExtract
        Expand-Archive -LiteralPath $utilsArchive `
            -DestinationPath $utilsExtract

        $libSource = Get-ChildItem -LiteralPath $libExtract -Directory |
            Select-Object -First 1
        $utilsSource = Get-ChildItem -LiteralPath $utilsExtract -Directory |
            Select-Object -First 1
        if ($null -eq $libSource -or $null -eq $utilsSource) {
            throw 'The downloaded dependency archives had an unexpected layout.'
        }

        Move-Item -LiteralPath $libSource.FullName -Destination $Destination
        $utilsDestination = Join-Path $Destination 'utils'
        New-Item -ItemType Directory -Path $utilsDestination -Force |
            Out-Null
        Copy-Item -Path (Join-Path $utilsSource.FullName '*') `
            -Destination $utilsDestination -Recurse -Force
    }
    finally {
        if (Test-Path -LiteralPath $temporaryRoot) {
            Remove-Item -LiteralPath $temporaryRoot -Recurse -Force
        }
    }
}

if (-not $IsWindows) {
    throw 'Run this script with Windows PowerShell 7 (pwsh.exe), not WSL PowerShell.'
}

Assert-BuildTools
Import-MsvcEnvironment
Import-Module (Join-Path $PSScriptRoot 'WindowsBuildHelpers.psm1')
$windowsSdkTools = Get-WindowsSdkTools
Initialize-WindowsSdkEnvironment -Tools $windowsSdkTools
Write-Host "Windows SDK: $($windowsSdkTools.Version)" -ForegroundColor Green

$sourceRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$dependencyRoot = Join-Path $WorkRoot 'dependencies'
$libSource = Join-Path $dependencyRoot "libosdp-$LibOsdpVersion"
$libBuild = Join-Path $WorkRoot `
    "build\libosdp-$($Configuration.ToLowerInvariant())"
$libInstall = Join-Path $WorkRoot `
    "install\libosdp-$LibOsdpVersion-$($Configuration.ToLowerInvariant())"
$appBuild = Join-Path $WorkRoot `
    "build\emulator-$($Configuration.ToLowerInvariant())"

New-Item -ItemType Directory -Path $WorkRoot -Force | Out-Null
Set-Location -LiteralPath $WorkRoot
New-Item -ItemType Directory -Path $dependencyRoot -Force | Out-Null
if (-not (Test-Path -LiteralPath (Join-Path $libSource 'CMakeLists.txt'))) {
    Install-LibOsdpSource -Destination $libSource
}

$env:PATH = "$($windowsSdkTools.Bin);$(Join-Path $QtRoot 'bin');$(Split-Path $NinjaPath);$env:PATH"

Invoke-NativeCommand -FilePath $CMakePath -Arguments @(
    '-S', $libSource,
    '-B', $libBuild,
    '-G', 'Ninja',
    "-DCMAKE_MAKE_PROGRAM=$NinjaPath",
    "-DCMAKE_BUILD_TYPE=$Configuration",
    "-DCMAKE_INSTALL_PREFIX=$libInstall",
    '-DOPT_BUILD_SHARED=OFF',
    '-DOPT_BUILD_STATIC=ON',
    '-DOPT_OSDP_LIB_ONLY=ON',
    '-DOPT_OSDP_APP_OWNED_QUEUE_DATA=OFF'
)
Invoke-NativeCommand -FilePath $CMakePath -Arguments @(
    '--build', $libBuild, '--target', 'install', '--parallel'
)

$prefixPath = "$QtRoot;$libInstall"
Invoke-NativeCommand -FilePath $CMakePath -Arguments @(
    '-S', $sourceRoot,
    '-B', $appBuild,
    '-G', 'Ninja',
    "-DCMAKE_MAKE_PROGRAM=$NinjaPath",
    "-DCMAKE_BUILD_TYPE=$Configuration",
    "-DCMAKE_PREFIX_PATH=$prefixPath",
    '-DREADER_EMULATOR_REQUIRE_QT=ON',
    '-DREADER_EMULATOR_REQUIRE_LIBOSDP=ON'
)
Invoke-NativeCommand -FilePath $CMakePath -Arguments @(
    '--build', $appBuild, '--parallel'
)

if (-not $SkipTests) {
    $ctestPath = Join-Path (Split-Path $CMakePath) 'ctest.exe'
    Invoke-NativeCommand -FilePath $ctestPath -Arguments @(
        '--test-dir', $appBuild, '--output-on-failure'
    )
}

$executable = Join-Path $appBuild 'src\osdp-reader-emulator.exe'
if (-not (Test-Path -LiteralPath $executable -PathType Leaf)) {
    throw "Windows executable was not created: $executable"
}

if (-not $SkipDeploy) {
    $distributionRoot = Join-Path $WorkRoot 'dist'
    $deployDirectory = Join-Path $distributionRoot 'windows-x64'
    $zipPath = Join-Path $distributionRoot `
        'osdp-reader-emulator-windows-x64.zip'

    if (Test-Path -LiteralPath $deployDirectory) {
        Remove-Item -LiteralPath $deployDirectory -Recurse -Force
    }
    New-Item -ItemType Directory -Path $deployDirectory -Force | Out-Null
    Copy-Item -LiteralPath $executable -Destination $deployDirectory

    $deployMode = if ($Configuration -eq 'Debug') { '--debug' } else { '--release' }
    $windeployqt = Join-Path $QtRoot 'bin\windeployqt.exe'
    Invoke-NativeCommand -FilePath $windeployqt -Arguments @(
        $deployMode,
        '--no-translations',
        '--no-opengl-sw',
        '--dir', $deployDirectory,
        (Join-Path $deployDirectory 'osdp-reader-emulator.exe')
    )
    $deployedExecutable = Join-Path $deployDirectory 'osdp-reader-emulator.exe'
    Test-WindowsGuiSmoke -Executable $deployedExecutable `
        -WorkingDirectory $deployDirectory

    if (Test-Path -LiteralPath $zipPath) {
        Remove-Item -LiteralPath $zipPath -Force
    }
    Compress-Archive -Path (Join-Path $deployDirectory '*') `
        -DestinationPath $zipPath -CompressionLevel Optimal

    $projectDistribution = Join-Path $sourceRoot 'dist'
    $projectZip = Join-Path $projectDistribution `
        'osdp-reader-emulator-windows-x64.zip'
    New-Item -ItemType Directory -Path $projectDistribution -Force | Out-Null
    Copy-Item -LiteralPath $zipPath -Destination $projectZip -Force

    Write-Host "Deploy directory: $deployDirectory" -ForegroundColor Green
    Write-Host "Deploy archive:   $zipPath" -ForegroundColor Green
    Write-Host "Project archive:  $projectZip" -ForegroundColor Green
}

Write-Host "Windows executable: $executable" -ForegroundColor Green
