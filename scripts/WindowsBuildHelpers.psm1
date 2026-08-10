Set-StrictMode -Version Latest

function Get-WindowsSdkTools {
    $kitsBin = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) `
        'Windows Kits\10\bin'
    if (-not (Test-Path -LiteralPath $kitsBin -PathType Container)) {
        throw 'The Windows 10/11 SDK bin directory was not found.'
    }

    $versions = Get-ChildItem -LiteralPath $kitsBin -Directory |
        Where-Object { $_.Name -match '^\d+\.' } |
        Sort-Object { [version]$_.Name } -Descending
    foreach ($version in $versions) {
        $sdkBin = Join-Path $version.FullName 'x64'
        $resourceCompiler = Join-Path $sdkBin 'rc.exe'
        $manifestTool = Join-Path $sdkBin 'mt.exe'
        if ((Test-Path -LiteralPath $resourceCompiler -PathType Leaf) -and
            (Test-Path -LiteralPath $manifestTool -PathType Leaf)) {
            return @{
                Bin = $sdkBin
                Rc = $resourceCompiler
                Mt = $manifestTool
                Version = $version.Name
            }
        }
    }

    throw 'A Windows 10 or 11 SDK with x64 rc.exe and mt.exe is required.'
}

function Initialize-WindowsSdkEnvironment {
    param(
        [Parameter(Mandatory)]
        [hashtable]$Tools
    )

    $kitsRoot = Split-Path (Split-Path (Split-Path $Tools.Bin))
    $includeRoot = Join-Path $kitsRoot "Include\$($Tools.Version)"
    $libraryRoot = Join-Path $kitsRoot "Lib\$($Tools.Version)"

    $requiredDirectories = @(
        (Join-Path $includeRoot 'ucrt'),
        (Join-Path $includeRoot 'shared'),
        (Join-Path $includeRoot 'um'),
        (Join-Path $libraryRoot 'ucrt\x64'),
        (Join-Path $libraryRoot 'um\x64')
    )
    foreach ($directory in $requiredDirectories) {
        if (-not (Test-Path -LiteralPath $directory -PathType Container)) {
            throw "Windows SDK directory was not found: $directory"
        }
    }

    $sdkInclude = @(
        (Join-Path $includeRoot 'ucrt'),
        (Join-Path $includeRoot 'shared'),
        (Join-Path $includeRoot 'um'),
        (Join-Path $includeRoot 'winrt'),
        (Join-Path $includeRoot 'cppwinrt')
    ) -join ';'
    $sdkLibrary = @(
        (Join-Path $libraryRoot 'ucrt\x64'),
        (Join-Path $libraryRoot 'um\x64')
    ) -join ';'

    $env:WindowsSdkDir = "$kitsRoot\"
    $env:WindowsSDKVersion = "$($Tools.Version)\"
    $env:INCLUDE = "$sdkInclude;$env:INCLUDE"
    $env:LIB = "$sdkLibrary;$env:LIB"
    $env:PATH = "$($Tools.Bin);$env:PATH"
}

function Test-WindowsGuiSmoke {
    param(
        [Parameter(Mandatory)]
        [string]$Executable,

        [Parameter(Mandatory)]
        [string]$WorkingDirectory
    )

    $process = Start-Process -FilePath $Executable `
        -ArgumentList '--smoke-test' `
        -WorkingDirectory $WorkingDirectory -PassThru
    if (-not $process.WaitForExit(5000)) {
        $process.Kill($true)
        throw 'The deployed Windows GUI smoke test timed out.'
    }
    if ($process.ExitCode -ne 0) {
        throw "The deployed Windows GUI failed with exit code $($process.ExitCode)."
    }
}

Export-ModuleMember -Function Get-WindowsSdkTools, `
    Initialize-WindowsSdkEnvironment, Test-WindowsGuiSmoke
