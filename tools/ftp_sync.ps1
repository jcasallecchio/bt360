# Baja bt360.log, respalda el plugin de la consola y sube build\bt360.xex por FTP (Aurora).
# Uso: .\tools\ftp_sync.ps1 [-Ip 192.168.10.23] [-NoUpload]
param([string]$Ip = "192.168.10.23", [switch]$NoUpload)
$ErrorActionPreference = "Stop"
$root  = Split-Path $PSScriptRoot -Parent
$stamp = Get-Date -Format "yyyyMMdd_HHmmss"
New-Item -ItemType Directory -Force "$root\logs" | Out-Null

# Credenciales cifradas con DPAPI (solo tu usuario de Windows las puede leer), fuera de Nextcloud.
# Para cambiarlas: borra este archivo.
$credFile = "$env:LOCALAPPDATA\bt360\xbox_ftp.cred.xml"
if (Test-Path $credFile) {
    $cred = Import-Clixml $credFile
} else {
    $cred = Get-Credential -Message "FTP de la Xbox ($Ip) - se guardara cifrado"
    New-Item -ItemType Directory -Force (Split-Path $credFile) | Out-Null
    $cred | Export-Clixml $credFile
}
$w = New-Object Net.WebClient
$w.Credentials = $cred.GetNetworkCredential()

try {
    $w.DownloadFile("ftp://$Ip/Hdd1/bt360.log", "$root\logs\bt360_$stamp.log")
} catch {
    # Aurora also answers 530 when its FTP is busy (e.g. after an interrupted upload), so never delete the
    # saved credentials automatically: that once forced the user to type them again.
    if ($_.Exception.Message -match "530") {
        Write-Host "Login rechazado (530): reinicia Aurora/la consola y reintenta. Si la clave cambio, borra $credFile a mano."
    }
    throw
}
Write-Host "Log -> logs\bt360_$stamp.log"

if (-not $NoUpload) {
    $w.DownloadFile("ftp://$Ip/Hdd1/bt360.xex", "$root\build\bt360_console_backup_$stamp.xex")
    Write-Host "Respaldo -> build\bt360_console_backup_$stamp.xex"
    $w.UploadFile("ftp://$Ip/Hdd1/bt360.xex", "$root\build\bt360.xex") | Out-Null
    Write-Host "Plugin nuevo subido. Reinicia la consola para cargarlo."
    if (Test-Path "$root\build\bt360_manager.xex") {
        $mgr = "ftp://$Ip/Hdd1/Apps/BT360/default.xex"
        $w.DownloadFile($mgr, "$root\build\bt360_manager_console_backup_$stamp.xex")
        $w.UploadFile($mgr, "$root\build\bt360_manager.xex") | Out-Null
        Write-Host "Manager subido (respaldo -> build\bt360_manager_console_backup_$stamp.xex)"
    }
}
Write-Host "OK"
