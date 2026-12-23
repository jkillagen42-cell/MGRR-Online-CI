[CmdletBinding()]
param(
    [ValidateSet('Menu', 'Doctor', 'Sim', 'Host', 'Join')]
    [string]$Mode = 'Menu',
    [string]$CliPath = '',
    [string]$GamePath = '',
    [ValidateRange(1, 65535)]
    [int]$Port = 7777,
    [string]$HostAddress = '127.0.0.1',
    [ValidateRange(1, 3600)]
    [int]$Seconds = 30,
    [ValidateRange(0, 3)]
    [int]$Clients = 1,
    [ValidateRange(0, 5000)]
    [int]$LatencyMs = 0,
    [ValidateRange(0, 5000)]
    [int]$JitterMs = 0,
    [ValidateRange(0.0, 1.0)]
    [double]$Loss = 0.0,
    [ValidateRange(0.0, 1.0)]
    [double]$Duplicate = 0.0,
    [ValidateRange(0, 600000)]
    [int]$OutageMs = 0,
    [string]$Password = '',
    [string]$Name = '',
    [switch]$NoAutoplay,
    [switch]$NoMission,
    [switch]$ShowStatus,
    [switch]$Json,
    [switch]$Quiet
)

. (Join-Path $PSScriptRoot 'Find-MGRRInstall.ps1') -GamePath $GamePath

function Resolve-MgrrCli {
    param([string]$RequestedPath)
    $repositoryRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
    $candidates = @(
        $RequestedPath,
        (Join-Path $PSScriptRoot 'mgro_cli.exe'),
        (Join-Path (Split-Path $PSScriptRoot -Parent) 'mgro_cli.exe'),
        (Join-Path $repositoryRoot 'build\Release\mgro_cli.exe'),
        (Join-Path $repositoryRoot 'build\mgro_cli.exe'),
        (Join-Path $repositoryRoot 'build-mingw\mgro_cli.exe')
    ) | Where-Object { -not [string]::IsNullOrWhiteSpace($_) }
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            return (Resolve-Path -LiteralPath $candidate).Path
        }
    }
    throw 'mgro_cli.exe was not found. Build it with Build-MGRROnline.ps1 or pass -CliPath.'
}

function Get-MgrrCli {
    return Resolve-MgrrCli -RequestedPath $CliPath
}

function Show-GameDiscovery {
    $info = Get-MGRRInstallInfo -GamePath $GamePath
    if (-not $info.Found) {
        Write-Host 'Game discovery: not found (this is expected on a machine without the game).'
        Write-Host $info.Message
        return
    }
    Write-Host 'Game discovery: found'
    Write-Host "  Executable:   $($info.ExecutablePath)"
    Write-Host "  Version:      $($info.FileVersion) / $($info.ProductVersion)"
    Write-Host "  Size:         $($info.FileSizeBytes) bytes"
    Write-Host "  SHA-256:      $($info.Sha256)"
    Write-Host "  Scripts dir:  $($info.ScriptsDirectory) (exists=$($info.ScriptsDirectoryExists))"
    Write-Host "  Plugin file:  installed=$($info.PluginInstalled)"
    Write-Host "  ASI files:    $($info.AsiFiles -join ', ')"
    Write-Host "  Loader DLLs:  $($info.PotentialLoaderDlls -join ', ')"
    Write-Host "  Note:         $($info.Note)"
}

function Show-NetworkHints {
    Write-Host 'Network interfaces:'
    try {
        $addresses = Get-NetIPAddress -AddressFamily IPv4 -ErrorAction Stop |
            Where-Object { $_.IPAddress -notlike '127.*' -and $_.IPAddress -notlike '169.254.*' } |
            Select-Object -ExpandProperty IPAddress -Unique
        if ($addresses) {
            foreach ($address in $addresses) {
                Write-Host "  $address"
            }
        }
        else {
            Write-Host '  No non-loopback IPv4 address was reported.'
        }
    }
    catch {
        Write-Host '  Could not enumerate IPv4 addresses.'
    }
    Write-Host 'LAN test: use one local IPv4 address and UDP port on the same network.'
    Write-Host 'Internet test: forward the same UDP port to the host PC; direct-IP works only when reachable.'
    Write-Host 'Symmetric NAT or carrier-grade NAT may still block direct connections without a relay.'
}

function Invoke-Doctor {
    $cli = Get-MgrrCli
    Write-Host 'MGRR-Online Doctor'
    Write-Host 'This checks the build, the mock simulation, UDP loopback capability and local game discovery.'
    Write-Host 'It does not launch or modify the game.'
    Write-Host ''
    Write-Host 'CLI version:'
    & $cli version | ForEach-Object { Write-Host $_ }
    if ($LASTEXITCODE -ne 0) {
        return $LASTEXITCODE
    }
    Write-Host ''
    Show-GameDiscovery
    Write-Host ''
    Show-NetworkHints
    Write-Host ''
    Write-Host 'Running a deterministic cloud-equivalent mock simulation (no game executable involved)...'
    $simArguments = @('sim', '--clients', '1', '--seconds', '30', '--seed', '1', '--json')
    $simOutput = & $cli @simArguments
    $simExit = $LASTEXITCODE
    $simOutput | Write-Host
    Write-Host "Doctor simulation exit code: $simExit"
    Write-Host 'Game-specific hooks remain unverified until tested on a Windows machine with the retail game.'
    return $simExit
}

function Invoke-Sim {
    $cli = Get-MgrrCli
    $arguments = @(
        'sim',
        '--clients', "$Clients",
        '--seconds', "$Seconds",
        '--seed', '1',
        '--latency-ms', "$LatencyMs",
        '--jitter-ms', "$JitterMs",
        '--loss', "$Loss",
        '--duplicate', "$Duplicate"
    )
    if ($OutageMs -gt 0) {
        $arguments += @('--outage-ms', "$OutageMs")
    }
    if (-not [string]::IsNullOrWhiteSpace($Password)) {
        $arguments += @('--password', $Password)
    }
    if ($NoAutoplay) {
        $arguments += '--no-autoplay'
    }
    if ($ShowStatus) {
        $arguments += '--verbose'
    }
    if ($Json) {
        $arguments += '--json'
    }
    & $cli @arguments | ForEach-Object { Write-Host $_ }
    return $LASTEXITCODE
}

function Invoke-Host {
    $cli = Get-MgrrCli
    $arguments = @('host', '--port', "$Port", '--seconds', "$Seconds")
    if (-not [string]::IsNullOrWhiteSpace($Name)) {
        $arguments += @('--name', $Name)
    }
    if (-not [string]::IsNullOrWhiteSpace($Password)) {
        $arguments += @('--password', $Password)
    }
    if ($NoMission) {
        $arguments += '--no-mission'
    }
    if ($Quiet) {
        $arguments += '--quiet'
    }
    Write-Host "Starting mock UDP host on port $Port for $Seconds seconds."
    Write-Host 'This is a networking/mock-session test, not the retail game.'
    Write-Host 'Allow the UDP port through Windows Firewall only if you choose to; the launcher does not change firewall rules.'
    & $cli @arguments | ForEach-Object { Write-Host $_ }
    return $LASTEXITCODE
}

function Invoke-Join {
    $cli = Get-MgrrCli
    $arguments = @(
        'join',
        '--host', $HostAddress,
        '--port', "$Port",
        '--seconds', "$Seconds"
    )
    if (-not [string]::IsNullOrWhiteSpace($Name)) {
        $arguments += @('--name', $Name)
    }
    if (-not [string]::IsNullOrWhiteSpace($Password)) {
        $arguments += @('--password', $Password)
    }
    if ($Quiet) {
        $arguments += '--quiet'
    }
    Write-Host "Joining mock UDP host $HostAddress`:$Port for $Seconds seconds."
    Write-Host 'This validates direct connectivity and snapshots over UDP; it is not the retail game.'
    & $cli @arguments | ForEach-Object { Write-Host $_ }
    return $LASTEXITCODE
}

function Show-Menu {
    Write-Host ''
    Write-Host 'MGRR-Online Windows launcher'
    Write-Host '  1. Doctor (build, mock simulation, discovery, network hints)'
    Write-Host '  2. Cloud-equivalent mock simulation (no sockets)'
    Write-Host '  3. Host a mock UDP session'
    Write-Host '  4. Join a mock UDP session'
    Write-Host '  5. Install MGRROnline.asi into game scripts folder'
    Write-Host '  6. Remove MGRROnline.asi (with backup)'
    Write-Host '  7. Roll back MGRROnline.asi from latest backup'
    Write-Host '  0. Exit'
    $choice = Read-Host 'Select'
    switch ($choice) {
        '1' {
            $code = Invoke-Doctor
            Read-Host 'Press Enter to close' | Out-Null
            exit $code
        }
        '2' {
            $code = Invoke-Sim
            Read-Host 'Press Enter to close' | Out-Null
            exit $code
        }
        '3' {
            $enteredPort = Read-Host "Host UDP port [$Port]"
            if (-not [string]::IsNullOrWhiteSpace($enteredPort)) {
                $script:Port = [int]$enteredPort
            }
            $code = Invoke-Host
            Read-Host 'Press Enter to close' | Out-Null
            exit $code
        }
        '4' {
            $enteredAddress = Read-Host "Host address [$HostAddress]"
            if (-not [string]::IsNullOrWhiteSpace($enteredAddress)) {
                $script:HostAddress = $enteredAddress
            }
            $enteredPort = Read-Host "Host UDP port [$Port]"
            if (-not [string]::IsNullOrWhiteSpace($enteredPort)) {
                $script:Port = [int]$enteredPort
            }
            $code = Invoke-Join
            Read-Host 'Press Enter to close' | Out-Null
            exit $code
        }
        '5' {
            & (Join-Path $PSScriptRoot 'Install-MGRROnline.ps1') -GamePath $GamePath
            Read-Host 'Press Enter to close' | Out-Null
            exit $LASTEXITCODE
        }
        '6' {
            & (Join-Path $PSScriptRoot 'Install-MGRROnline.ps1') -GamePath $GamePath -Uninstall
            Read-Host 'Press Enter to close' | Out-Null
            exit $LASTEXITCODE
        }
        '7' {
            & (Join-Path $PSScriptRoot 'Install-MGRROnline.ps1') -GamePath $GamePath -Rollback
            Read-Host 'Press Enter to close' | Out-Null
            exit $LASTEXITCODE
        }
        default {
            exit 0
        }
    }
}

switch ($Mode) {
    'Doctor' {
        exit (Invoke-Doctor)
    }
    'Sim' {
        exit (Invoke-Sim)
    }
    'Host' {
        exit (Invoke-Host)
    }
    'Join' {
        exit (Invoke-Join)
    }
    default {
        Show-Menu
    }
}
