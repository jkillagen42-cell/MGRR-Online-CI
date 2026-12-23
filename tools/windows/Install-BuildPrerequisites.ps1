[CmdletBinding()]
param(
    [switch]$Apply,
    [switch]$IncludeVisualStudio
)

if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
    Write-Host 'winget was not found. Install or update Microsoft App Installer, then rerun this script.'
    exit 1
}

$packages = @(
    @{ Id = 'Git.Git'; Name = 'Git' },
    @{ Id = 'Kitware.CMake'; Name = 'CMake' }
)

Write-Host 'MGRR-Online build prerequisites (free/open-source tools):'
foreach ($package in $packages) {
    Write-Host "  $($package.Name) -> winget id $($package.Id)"
}
if ($IncludeVisualStudio) {
    Write-Host '  Visual Studio 2022 Build Tools -> C++ VCTools workload (large download; may prompt for administrator approval)'
}
Write-Host ''

if (-not $Apply) {
    Write-Host 'Dry run. Re-run with -Apply to install missing tools with winget.'
    Write-Host 'Add -IncludeVisualStudio to include the free Visual Studio Build Tools C++ workload.'
    exit 0
}

foreach ($package in $packages) {
    Write-Host "Installing $($package.Name)..."
    & winget install --id $package.Id --exact --source winget --accept-package-agreements --accept-source-agreements
    if ($LASTEXITCODE -ne 0) {
        Write-Host "winget returned $LASTEXITCODE while installing $($package.Name). Install it manually if needed."
    }
}

if ($IncludeVisualStudio) {
    Write-Host 'Installing Visual Studio 2022 Build Tools with the VCTools workload...'
    $override = '--wait --quiet --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended'
    & winget install --id Microsoft.VisualStudio.2022.BuildTools --exact --source winget --accept-package-agreements --accept-source-agreements --override $override
    if ($LASTEXITCODE -ne 0) {
        Write-Host "winget returned $LASTEXITCODE while installing Visual Studio Build Tools."
    }
}

Write-Host 'Finished. Close and reopen the terminal before running Test-MGRREnvironment.ps1.'
exit 0
