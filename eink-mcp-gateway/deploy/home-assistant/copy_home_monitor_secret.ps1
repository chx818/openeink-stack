$ErrorActionPreference = 'Stop'
$path = Join-Path $env:LOCALAPPDATA 'EinkGateway/gw-home-monitor.dpapi'
$secret = Get-Content -LiteralPath $path | ConvertTo-SecureString
$token = [System.Net.NetworkCredential]::new('', $secret).Password
Set-Clipboard -Value ('eink_home_authorization: "Bearer ' + $token + '"')
Remove-Variable token
Write-Output '已复制 Home Assistant 的监控配置行。'
