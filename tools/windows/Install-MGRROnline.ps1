[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [string]$GamePath = '',
    [string]$AsiPath = '',
    [switch]$Uninstall,
    [switch]$Rollback,
    [string]$BackupRoot = ''
)

$script:MgrrInstallCmdlet = $PSCmdlet

. (Join-Path $PSScriptRoot 'Find-MGRRInstall.ps1') -GamePath $GamePath

if ($Uninstall -and $Rollback) {
    throw 'Choose either -Uninstall or -Rollback, not both.'
}

$install = Get-MGRRInstallInfo -GamePath $GamePath
if (-not $install.Found) {
    throw $install.Message
}

$baseProcessName = [System.IO.Path]::GetFileNameWithoutExtension($install.ExecutableName)
$running = @(Get-Process -Name $baseProcessName -ErrorAction SilentlyContinue)
if ($running.Count -gt 0) {
    throw "Close $($install.ExecutableName) before changing MGRROnline.asi."
}

if ([string]::IsNullOrWhiteSpace($BackupRoot)) {
    $BackupRoot = Join-Path $env:LOCALAPPDATA 'MGRR-Online\backup'
}
if (-not (Test-Path -LiteralPath $BackupRoot -PathType Container)) {
    if ($script:MgrrInstallCmdlet.ShouldProcess($BackupRoot, 'Create MGRR-Online backup directory')) {
        New-Item -ItemType Directory -Path $BackupRoot -Force | Out-Null
    }
}

$scriptsDirectory = $install.ScriptsDirectory
$targetPath = Join-Path $scriptsDirectory 'MGRROnline.asi'

function Backup-ExistingPlugin {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        return $null
    }
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
    $backupPath = Join-Path $BackupRoot ("MGRROnline.asi.$stamp.bak")
    if ($script:MgrrInstallCmdlet.ShouldProcess($Path, "Back up MGRROnline.asi to $backupPath")) {
        Copy-Item -LiteralPath $Path -Destination $backupPath -Force
    }
    return $backupPath
}

if ($Rollback) {
    $latestBackup = Get-ChildItem -LiteralPath $BackupRoot -Filter 'MGRROnline.asi.*.bak' -File -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTimeUtc -Descending |
        Select-Object -First 1
    if ($null -eq $latestBackup) {
        throw "No MGRROnline.asi backup was found in $BackupRoot."
    }
    if (-not (Test-Path -LiteralPath $scriptsDirectory -PathType Container)) {
        if ($script:MgrrInstallCmdlet.ShouldProcess($scriptsDirectory, 'Create scripts directory')) {
            New-Item -ItemType Directory -Path $scriptsDirectory -Force | Out-Null
        }
    }
    $currentBackup = Backup-ExistingPlugin -Path $targetPath
    if ($script:MgrrInstallCmdlet.ShouldProcess($targetPath, "Restore $($latestBackup.FullName)")) {
        Copy-Item -LiteralPath $latestBackup.FullName -Destination $targetPath -Force
    }
    [PSCustomObject]@{
        Action = 'rollback'
        GameDirectory = $install.GameDirectory
        TargetPath = $targetPath
        RestoredFrom = $latestBackup.FullName
        ReplacedCurrentBackup = $currentBackup
    } | ConvertTo-Json -Depth 4
    return
}

if ($Uninstall) {
    if (-not (Test-Path -LiteralPath $targetPath -PathType Leaf)) {
        [PSCustomObject]@{
            Action = 'uninstall'
            GameDirectory = $install.GameDirectory
            TargetPath = $targetPath
            Removed = $false
            Message = 'MGRROnline.asi was not present; nothing was changed.'
        } | ConvertTo-Json -Depth 4
        return
    }
    $backupPath = Backup-ExistingPlugin -Path $targetPath
    if ($script:MgrrInstallCmdlet.ShouldProcess($targetPath, 'Remove MGRROnline.asi')) {
        Remove-Item -LiteralPath $targetPath -Force
    }
    [PSCustomObject]@{
        Action = 'uninstall'
        GameDirectory = $install.GameDirectory
        TargetPath = $targetPath
        Removed = $true
        BackupPath = $backupPath
        OtherAsiFilesUntouched = $install.AsiFiles | Where-Object { $_ -ne 'MGRROnline.asi' }
    } | ConvertTo-Json -Depth 4
    return
}

if ([string]::IsNullOrWhiteSpace($AsiPath)) {
    $candidates = @(
        (Join-Path $PSScriptRoot 'MGRROnline.asi'),
        (Join-Path (Split-Path $PSScriptRoot -Parent) 'MGRROnline.asi'),
        (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) 'build\Release\MGRROnline.asi'),
        (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) 'build-mingw\MGRROnline.asi')
    )
    $AsiPath = $candidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
}
if ([string]::IsNullOrWhiteSpace($AsiPath) -or -not (Test-Path -LiteralPath $AsiPath -PathType Leaf)) {
    throw 'MGRROnline.asi was not found. Pass -AsiPath or place it beside the launcher.'
}
$sourcePath = (Resolve-Path -LiteralPath $AsiPath).Path
if (-not (Test-Path -LiteralPath $scriptsDirectory -PathType Container)) {
    if ($script:MgrrInstallCmdlet.ShouldProcess($scriptsDirectory, 'Create scripts directory')) {
        New-Item -ItemType Directory -Path $scriptsDirectory -Force | Out-Null
    }
}
$existingBackup = Backup-ExistingPlugin -Path $targetPath
if ($script:MgrrInstallCmdlet.ShouldProcess($targetPath, "Copy $sourcePath to MGRROnline.asi")) {
    Copy-Item -LiteralPath $sourcePath -Destination $targetPath -Force
}
$sourceHash = (Get-FileHash -LiteralPath $sourcePath -Algorithm SHA256).Hash
$targetHash = (Get-FileHash -LiteralPath $targetPath -Algorithm SHA256).Hash
[PSCustomObject]@{
    Action = 'install'
    GameDirectory = $install.GameDirectory
    SourcePath = $sourcePath
    TargetPath = $targetPath
    ExistingPluginBackup = $existingBackup
    SourceSha256 = $sourceHash
    InstalledSha256 = $targetHash
    HashMatches = ($sourceHash -eq $targetHash)
    OtherAsiFilesUntouched = $install.AsiFiles | Where-Object { $_ -ne 'MGRROnline.asi' }
    Note = 'Only MGRROnline.asi was copied. The launcher does not modify the game executable or other mods.'
} | ConvertTo-Json -Depth 4
