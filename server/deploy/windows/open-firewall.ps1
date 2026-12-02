# Lets players on your Tailscale network reach the NHL 3 on 3 server on this PC.
# Run once, as administrator:
#
#   powershell -ExecutionPolicy Bypass -File server\deploy\windows\open-firewall.ps1
#   powershell -ExecutionPolicy Bypass -File server\deploy\windows\open-firewall.ps1 -Remove
#
# The rules only accept connections from Tailscale addresses (100.64.0.0/10),
# so the ports stay closed to your local network and the internet.
param([switch]$Remove)
$ErrorActionPreference = 'Stop'

$principal = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Run this from an administrator PowerShell (right-click PowerShell > Run as administrator).'
}

$group = 'NHL 3on3 server'
Get-NetFirewallRule -Group $group -ErrorAction SilentlyContinue | Remove-NetFirewallRule
if ($Remove) {
    Write-Host 'Removed the NHL 3on3 server firewall rules.'
    return
}

$common = @{
    Group         = $group
    Direction     = 'Inbound'
    Action        = 'Allow'
    RemoteAddress = '100.64.0.0/10'
    Profile       = 'Any'
}
New-NetFirewallRule @common -DisplayName 'NHL 3on3 server lobby (TCP, Tailscale only)' `
    -Protocol TCP -LocalPort 10901, 30380, 42127 | Out-Null
New-NetFirewallRule @common -DisplayName 'NHL 3on3 server tunnel (UDP, Tailscale only)' `
    -Protocol UDP -LocalPort 3670 | Out-Null

Get-NetFirewallRule -Group $group | Select-Object DisplayName, Enabled, Action | Format-Table -AutoSize
Write-Host 'Done: TCP 10901, 30380, 42127 and UDP 3670 are open to Tailscale addresses only.'
