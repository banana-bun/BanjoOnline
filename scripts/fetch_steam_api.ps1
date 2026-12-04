$ErrorActionPreference = 'Stop'

$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$DestDir = Join-Path $Root 'vendor\steamworks'
$DestDll = Join-Path $DestDir 'steam_api64.dll'
$WantHash = 'EB17909A76668CF9AE0B92A618A34A50F6C73D3A6787CB4DD8CE36A8B10BFB75'

if (Test-Path $DestDll) {
    $got = (Get-FileHash $DestDll -Algorithm SHA256).Hash.ToUpper()
    if ($got -eq $WantHash) {
        Write-Host "steam_api64.dll already present and verified."
        exit 0
    }
}

$Url = 'https://github.com/rlabrecque/Steamworks.NET/releases/download/2025.164.1/Steamworks.NET-Standalone_2025.164.1.zip'
$TmpZip = Join-Path $env:TEMP 'sw_net_2025.164.1.zip'
$TmpDir = Join-Path $env:TEMP 'sw_net_2025.164.1'

Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $TmpZip
Expand-Archive -Path $TmpZip -DestinationPath $TmpDir -Force
$Dll = Get-ChildItem $TmpDir -Recurse -Filter 'steam_api64.dll' | Select-Object -First 1
if (-not $Dll) { throw "steam_api64.dll not found in archive" }

$GotHash = (Get-FileHash $Dll.FullName -Algorithm SHA256).Hash.ToUpper()
if ($GotHash -ne $WantHash) { throw "SHA-256 mismatch: $GotHash != $WantHash" }

New-Item -ItemType Directory -Path $DestDir -Force | Out-Null
Copy-Item $Dll.FullName $DestDll -Force
Remove-Item $TmpZip, $TmpDir -Recurse -Force
Write-Host "Downloaded and verified steam_api64.dll ($GotHash)"
