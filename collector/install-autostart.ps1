# Cria um atalho na pasta Inicializar do Windows para o serviço subir sozinho no login.
# Uso: powershell -ExecutionPolicy Bypass -File install-autostart.ps1 [-Remove]
param([switch]$Remove)
$link = Join-Path ([Environment]::GetFolderPath('Startup')) 'Claude Monitor.lnk'
if ($Remove) { Remove-Item $link -ErrorAction SilentlyContinue; Write-Host 'Atalho removido.'; exit }
New-Item -ItemType Directory -Force (Join-Path $PSScriptRoot 'data') | Out-Null
$s = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
$s.TargetPath = 'wscript.exe'
$s.Arguments = '"' + (Join-Path $PSScriptRoot 'start-monitor.vbs') + '"'
$s.WorkingDirectory = $PSScriptRoot
$s.Save()
Write-Host "Pronto: $link"
Write-Host 'Para iniciar agora sem reiniciar: wscript.exe start-monitor.vbs (log em data\server.log)'
