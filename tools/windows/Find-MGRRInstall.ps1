[CmdletBinding()]
param(
    [string]$GamePath = ''
)

function Get-MGRRInstallInfo {
    [CmdletBinding()]
    param(
        [string]$GamePath = ''
    )

    $candidateDirectories = New-Object System.Collections.Generic.List[string]
    $candidateExecutables = New-Object System.Collections.Generic.List[string]

    if (-not [string]::IsNullOrWhiteSpace($GamePath)) {
        if (Test-Path -LiteralPath $GamePath -PathType Leaf) {
            if ([System.IO.Path]::GetExtension($GamePath).ToLowerInvariant() -eq '.exe') {
                $candidateExecutables.Add((Resolve-Path -LiteralPath $GamePath).Path)
            }
        }
        elseif (Test-Path -LiteralPath $GamePath -PathType Container) {
            $candidateDirectories.Add((Resolve-Path -LiteralPath $GamePath).Path)
        }
    }

    $steamRoots = New-Object System.Collections.Generic.List[string]
    foreach ($registryPath in @(
        'HKCU:\Software\Valve\Steam',
        'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam',
        'HKLM:\SOFTWARE\Valve\Steam'
    )) {
        try {
            if (Test-Path $registryPath) {
                $properties = Get-ItemProperty -Path $registryPath -ErrorAction Stop
                foreach ($propertyName in @('SteamPath', 'InstallPath')) {
                    $value = $properties.$propertyName
                    if (-not [string]::IsNullOrWhiteSpace($value) -and (Test-Path -LiteralPath $value)) {
                        $steamRoots.Add((Resolve-Path -LiteralPath $value).Path)
                    }
                }
            }
        }
        catch {
            # Registry access is optional; discovery continues with known paths.
        }
    }
    foreach ($knownSteamRoot in @(
        'C:\Program Files (x86)\Steam',
        'C:\Program Files\Steam'
    )) {
        if (Test-Path -LiteralPath $knownSteamRoot) {
            $steamRoots.Add((Resolve-Path -LiteralPath $knownSteamRoot).Path)
        }
    }

    $libraryRoots = New-Object System.Collections.Generic.List[string]
    foreach ($root in ($steamRoots | Select-Object -Unique)) {
        $libraryRoots.Add($root)
        $vdfPath = Join-Path $root 'steamapps\libraryfolders.vdf'
        if (Test-Path -LiteralPath $vdfPath) {
            try {
                $vdfText = Get-Content -LiteralPath $vdfPath -Raw -ErrorAction Stop
                foreach ($match in [regex]::Matches($vdfText, '"path"\s+"([^"]+)"')) {
                    $libraryPath = $match.Groups[1].Value.Replace('\\', '\')
                    if (Test-Path -LiteralPath $libraryPath) {
                        $libraryRoots.Add((Resolve-Path -LiteralPath $libraryPath).Path)
                    }
                }
            }
            catch {
                # A malformed library file is reported by Doctor, not fatal here.
            }
        }
    }

    foreach ($libraryRoot in ($libraryRoots | Select-Object -Unique)) {
        $commonPath = Join-Path $libraryRoot 'steamapps\common'
        if (-not (Test-Path -LiteralPath $commonPath)) {
            continue
        }
        try {
            foreach ($directory in Get-ChildItem -LiteralPath $commonPath -Directory -ErrorAction Stop) {
                if ($directory.Name -match 'Metal.*Gear.*Rising|MGR.*Revengeance|MGRR') {
                    $candidateDirectories.Add($directory.FullName)
                }
            }
        }
        catch {
            # Unreadable library directories are skipped.
        }
    }

    foreach ($directory in ($candidateDirectories | Select-Object -Unique)) {
        if (-not (Test-Path -LiteralPath $directory -PathType Container)) {
            continue
        }
        try {
            $executables = Get-ChildItem -LiteralPath $directory -File -Filter '*.exe' -ErrorAction Stop |
                Where-Object { $_.Name -match 'METAL.*GEAR.*RISING|MGRR|REVENGEANCE' }
            foreach ($executable in $executables) {
                $candidateExecutables.Add($executable.FullName)
            }
        }
        catch {
            # Unreadable candidate directories are skipped.
        }
    }

    $executablePath = $candidateExecutables | Select-Object -Unique -First 1
    if ([string]::IsNullOrWhiteSpace($executablePath) -or -not (Test-Path -LiteralPath $executablePath -PathType Leaf)) {
        return [PSCustomObject]@{
            Found = $false
            SteamAppId = 235460
            ExecutablePath = $null
            GameDirectory = $null
            Message = 'No Metal Gear Rising: Revengeance executable was found automatically. Pass -GamePath with the installation directory or executable.'
        }
    }

    $executableItem = Get-Item -LiteralPath $executablePath
    $gameDirectory = $executableItem.Directory.FullName
    $scriptsDirectory = Join-Path $gameDirectory 'scripts'
    $pluginPath = Join-Path $scriptsDirectory 'MGRROnline.asi'
    $asiFiles = @()
    if (Test-Path -LiteralPath $scriptsDirectory -PathType Container) {
        $asiFiles = @(Get-ChildItem -LiteralPath $scriptsDirectory -File -Filter '*.asi' -ErrorAction SilentlyContinue |
            ForEach-Object { $_.Name })
    }
    $loaderNamePattern = '^(dinput8|winmm|dsound|version|dxgi|winhttp|xinput1_3|xinput9_1_0)\.dll$'
    $potentialLoaderDlls = @(Get-ChildItem -LiteralPath $gameDirectory -File -Filter '*.dll' -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match $loaderNamePattern } |
        ForEach-Object { $_.Name })

    $hash = $null
    try {
        $hash = (Get-FileHash -LiteralPath $executablePath -Algorithm SHA256 -ErrorAction Stop).Hash
    }
    catch {
        $hash = $null
    }

    return [PSCustomObject]@{
        Found = $true
        SteamAppId = 235460
        ExecutablePath = $executablePath
        ExecutableName = $executableItem.Name
        GameDirectory = $gameDirectory
        FileVersion = $executableItem.VersionInfo.FileVersion
        ProductVersion = $executableItem.VersionInfo.ProductVersion
        FileSizeBytes = $executableItem.Length
        LastWriteTimeUtc = $executableItem.LastWriteTimeUtc.ToString('o')
        Sha256 = $hash
        ScriptsDirectory = $scriptsDirectory
        ScriptsDirectoryExists = (Test-Path -LiteralPath $scriptsDirectory -PathType Container)
        PluginInstalled = (Test-Path -LiteralPath $pluginPath -PathType Leaf)
        PluginPath = $pluginPath
        AsiFiles = $asiFiles
        PotentialLoaderDlls = $potentialLoaderDlls
        Note = 'Executable discovery is informational. Plugin and hook compatibility with this exact executable has not been verified by MGRR-Online.'
    }
}

if ($MyInvocation.InvocationName -ne '.') {
    Get-MGRRInstallInfo -GamePath $GamePath | ConvertTo-Json -Depth 6
}
