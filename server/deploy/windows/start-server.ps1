# Runs the NHL 3 on 3 server on this PC for players on your Tailscale network.
#
#   powershell -ExecutionPolicy Bypass -File server\deploy\windows\start-server.ps1
#
# It listens on this PC's Tailscale address only, so nobody outside your
# tailnet (or the machines you share this PC with) can reach it. Players set
# online_server to the address it prints. Stop it with Ctrl+C; running team
# play matches get up to 4 minutes to finish first.
#
# Windows Firewall must allow the ports from Tailscale: run open-firewall.ps1
# once, as administrator.
param(
    # Listen on every network instead of Tailscale only (for port forwarding).
    [switch]$AllNetworks,
    [ValidateSet('DEBUG', 'INFO', 'WARNING')]
    [string]$LogLevel = 'INFO'
)
# Native programs write to stderr freely; only throw on our own errors.
$ErrorActionPreference = 'Continue'

$server = Join-Path $PSScriptRoot '..\..\nhl3on3_server.py' | Resolve-Path

# --- Tailscale address --------------------------------------------------------
$tailscale = (Get-Command tailscale -ErrorAction SilentlyContinue).Source
if (-not $tailscale) { $tailscale = Join-Path $env:ProgramFiles 'Tailscale\tailscale.exe' }
if (-not (Test-Path $tailscale)) { throw 'Tailscale is not installed (https://tailscale.com/download).' }
$ip = (& $tailscale ip -4 2>$null | Select-Object -First 1)
if ($LASTEXITCODE -ne 0 -or -not $ip) { throw 'Tailscale is not connected. Open Tailscale and sign in, then try again.' }
$ip = $ip.Trim()

# --- Python 3.9+ --------------------------------------------------------------
$python = $null
foreach ($candidate in @('py', 'python', 'python3')) {
    $cmd = Get-Command $candidate -CommandType Application -ErrorAction SilentlyContinue |
        Select-Object -First 1
    if (-not $cmd) { continue }
    $pyArgs = @()
    if ($candidate -eq 'py') { $pyArgs = @('-3') }
    $ok = & $cmd.Source @pyArgs -c 'import sys;print(sys.version_info[:2]>=(3,9))' 2>$null
    if ("$ok".Trim() -eq 'True') { $python = @($cmd.Source) + $pyArgs; break }
}
if (-not $python) { throw 'Python 3.9 or newer is needed (https://www.python.org/downloads/).' }

$bind = if ($AllNetworks) { '0.0.0.0' } else { $ip }
Write-Host ''
Write-Host "Players set this in nhl3on3.toml:  online_server = `"$ip`"" -ForegroundColor Green
Write-Host "Listening on $bind. Press Ctrl+C to stop."
Write-Host ''

$exe = $python[0]
$rest = @($python | Select-Object -Skip 1) + @($server.Path, '--bind', $bind, '--public-ip', $ip, '--log-level', $LogLevel)
& $exe @rest
