[CmdletBinding()]
param(
    [string]$GamePath = '',
    [string]$CliPath = ''
)

. (Join-Path $PSScriptRoot 'Find-MGRRInstall.ps1') -GamePath $GamePath

$issues = New-Object System.Collections.Generic.List[string]
$warnings = New-Object System.Collections.Generic.List[string]

Write-Host 'MGRR-Online environment verification'
Write-Host "PowerShell: $($PSVersionTable.PSVersion)"
Write-Host "OS: $([System.Environment]::OSVersion.VersionString)"
Write-Host "64-bit OS: $([System.Environment]::Is64BitOperatingSystem)"
Write-Host ''

$cmake = Get-Command cmake -ErrorAction SilentlyContinue
if ($null -eq $cmake) {
    $issues.Add('CMake is not on PATH.')
    Write-Host 'CMake: not found'
}
else {
    Write-Host "CMake: $($cmake.Source)"
    $cmakeVersion = & cmake --version | Select-Object -First 1
    Write-Host "  $cmakeVersion"
}

$git = Get-Command git -ErrorAction SilentlyContinue
if ($null -eq $git) {
    $warnings.Add('Git is not on PATH; it is only needed for source checkout and version control.')
    Write-Host 'Git: not found'
}
else {
    Write-Host "Git: $($git.Source)"
    $gitVersion = & git --version
    Write-Host "  $gitVersion"
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$visualStudio = $null
if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
    $visualStudio = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
}
if ([string]::IsNullOrWhiteSpace($visualStudio)) {
    $issues.Add('Visual Studio C++ x86 build tools were not found by vswhere. Install VS Build Tools with the VCTools workload.')
    Write-Host 'Visual Studio C++ tools: not found'
}
else {
    Write-Host "Visual Studio C++ tools: $visualStudio"
}

$repositoryRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$cliCandidates = @(
    $CliPath,
    (Join-Path $PSScriptRoot 'mgro_cli.exe'),
    (Join-Path $repositoryRoot 'build\Release\mgro_cli.exe'),
    (Join-Path $repositoryRoot 'build\mgro_cli.exe')
) | Where-Object { -not [string]::IsNullOrWhiteSpace($_) }
$cli = $cliCandidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
if ([string]::IsNullOrWhiteSpace($cli)) {
    $warnings.Add('mgro_cli.exe is not built yet. Run Build-MGRROnline.ps1.')
    Write-Host 'mgro_cli.exe: not found'
}
else {
    $cli = (Resolve-Path -LiteralPath $cli).Path
    Write-Host "mgro_cli.exe: $cli"
    & $cli version | ForEach-Object { Write-Host "  $_" }
    if ($LASTEXITCODE -ne 0) {
        $issues.Add('mgro_cli.exe version check failed.')
    }
}

Write-Host ''
$game = Get-MGRRInstallInfo -GamePath $GamePath
if (-not $game.Found) {
    $warnings.Add('Metal Gear Rising installation was not found automatically. Pass -GamePath on the handoff machine.')
    Write-Host 'Game installation: not found'
    Write-Host "  $($game.Message)"
}
else {
    Write-Host 'Game installation: found'
    Write-Host "  Executable: $($game.ExecutablePath)"
    Write-Host "  Version: $($game.FileVersion) / $($game.ProductVersion)"
    Write-Host "  SHA-256: $($game.Sha256)"
    Write-Host "  Scripts directory exists: $($game.ScriptsDirectoryExists)"
    Write-Host "  MGRROnline.asi installed: $($game.PluginInstalled)"
    Write-Host "  ASI files: $($game.AsiFiles -join ', ')"
    Write-Host "  Potential loader DLLs: $($game.PotentialLoaderDlls -join ', ')"
}

Write-Host ''
try {
    $addresses = Get-NetIPAddress -AddressFamily IPv4 -ErrorAction Stop |
        Where-Object { $_.IPAddress -notlike '127.*' -and $_.IPAddress -notlike '169.254.*' } |
        Select-Object -ExpandProperty IPAddress -Unique
    Write-Host "Local IPv4 addresses: $($addresses -join ', ')"
}
catch {
    Write-Host 'Local IPv4 addresses: unavailable'
}

Write-Host ''
if ($warnings.Count -gt 0) {
    Write-Host 'Warnings:'
    foreach ($warning in $warnings) {
        Write-Host "  - $warning"
    }
}
if ($issues.Count -gt 0) {
    Write-Host 'Blocking issues:'
    foreach ($issue in $issues) {
        Write-Host "  - $issue"
    }
    exit 1
}
Write-Host 'Environment prerequisite check passed.'
exit 0
