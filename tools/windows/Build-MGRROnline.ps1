[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Configuration = 'Release',
    [string]$Architecture = 'Win32',
    [switch]$Clean,
    [switch]$SkipTests
)

$repositoryRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$buildDirectory = Join-Path $repositoryRoot 'build'

if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    throw 'CMake was not found. Install CMake and reopen the terminal, or run Test-MGRREnvironment.ps1 for diagnostics.'
}

Write-Host "Repository: $repositoryRoot"
Write-Host "Build directory: $buildDirectory"
Write-Host "Configuration: $Configuration ($Architecture)"

if ($Clean -and (Test-Path -LiteralPath $buildDirectory -PathType Container)) {
    Write-Host "Removing project build directory: $buildDirectory"
    Remove-Item -LiteralPath $buildDirectory -Recurse -Force
}

& cmake -S $repositoryRoot -B $buildDirectory -A $Architecture -DMGRR_BUILD_TESTS=ON -DMGRR_BUILD_ASI_PLUGIN=ON
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

& cmake --build $buildDirectory --config $Configuration --parallel
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

if (-not $SkipTests) {
    & ctest --test-dir $buildDirectory -C $Configuration --output-on-failure
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
}

$releaseDirectory = Join-Path $buildDirectory $Configuration
Write-Host ''
Write-Host 'Build completed. Expected artifacts:'
foreach ($name in @('mgro_cli.exe', 'mgro_tests.exe', 'MGRROnline.asi')) {
    $path = Join-Path $releaseDirectory $name
    Write-Host "  $path (exists=$(Test-Path -LiteralPath $path -PathType Leaf))"
}
Write-Host ''
Write-Host 'MGRROnline.asi is a safe scaffold with no game-memory hooks. Real-game integration is unverified.'
exit 0
