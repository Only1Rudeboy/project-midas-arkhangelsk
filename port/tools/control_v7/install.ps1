# control_v7 installer. Run only after Rudi explicitly approves installation.
# Never launches the game. Requires a verified local transfer of the zip.
param(
    [Parameter(Mandatory=$true)][string]$ZipSha256,
    [string]$TransferRoot = 'C:\Users\Rudeboy\gexfer'
)
$ErrorActionPreference = 'Stop'
$Game = 'D:\Games\Project Midas'
$Archive = 'D:\GoldenAi\ge_control\v7'
$Zip = Join-Path $TransferRoot 'control_v7.zip'
$Stage = Join-Path $TransferRoot 'control_v7_stage'
$Baseline = 'e2c1c4c0bd8940b1ea03afa9649bae7f42477785f45ecd164f4803169c4b9348'
function AssertStopped {
    if (Get-Process -Name ProjectMidas -ErrorAction SilentlyContinue) {
        throw 'ABORT: ProjectMidas is running. Nothing will be installed.'
    }
}
function Hash([string]$Path) { (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash.ToLowerInvariant() }
AssertStopped
$Exe = Join-Path $Game 'ProjectMidas.exe'
$Ini = Join-Path $Game 'midas.ini'
if ((Hash $Exe) -ne $Baseline) { throw 'ABORT: installed EXE differs from audited control_v6 baseline.' }
if ((Hash $Zip) -ne $ZipSha256.ToLowerInvariant()) { throw 'ABORT: transfer zip SHA256 mismatch.' }
if (Test-Path -LiteralPath $Archive) { throw 'ABORT: v7 archive already exists; refusing overwrite.' }
if (Test-Path -LiteralPath $Stage) { throw 'ABORT: staging directory already exists; refusing overwrite.' }
Expand-Archive -LiteralPath $Zip -DestinationPath $Stage
$Manifest = Get-Content -LiteralPath (Join-Path $Stage 'manifest.json') -Raw | ConvertFrom-Json
if ($Manifest.version -ne 'control_v7' -or $Manifest.baseline_exe_sha256 -ne $Baseline -or $Manifest.exe_sha256 -ne '@EXE_SHA256@') { throw 'ABORT: unexpected manifest.' }
$Payload = Join-Path $Stage 'ProjectMidas.exe'
if ((Hash $Payload) -ne $Manifest.exe_sha256) { throw 'ABORT: payload EXE SHA256 mismatch.' }
$Change = Join-Path $Stage 'CHANGELOG_control_v7.md'
if ((Hash $Change) -ne $Manifest.changelog_sha256) { throw 'ABORT: changelog SHA256 mismatch.' }
$IniBefore = Hash $Ini
AssertStopped
New-Item -ItemType Directory -Path $Archive | Out-Null
$Backup = Join-Path $Archive 'backup_before'
New-Item -ItemType Directory -Path $Backup | Out-Null
Copy-Item -LiteralPath $Exe -Destination (Join-Path $Backup 'ProjectMidas.exe')
Copy-Item -LiteralPath $Ini -Destination (Join-Path $Backup 'midas.ini')
$InstalledChange = Join-Path $Game 'CHANGELOG_control_v7.md'
if (Test-Path -LiteralPath $InstalledChange) { Copy-Item -LiteralPath $InstalledChange -Destination $Backup }
if ((Hash (Join-Path $Backup 'ProjectMidas.exe')) -ne $Baseline) { throw 'ABORT: backup EXE verification failed.' }
if ((Hash (Join-Path $Backup 'midas.ini')) -ne $IniBefore) { throw 'ABORT: backup INI verification failed.' }
Copy-Item -LiteralPath $Zip -Destination (Join-Path $Archive 'control_v7.zip')
Copy-Item -LiteralPath $Stage -Destination (Join-Path $Archive 'payload') -Recurse
Copy-Item -LiteralPath $PSCommandPath -Destination (Join-Path $Archive 'install.ps1')
AssertStopped
try {
    Copy-Item -LiteralPath $Payload -Destination $Exe -Force
    Copy-Item -LiteralPath $Change -Destination $InstalledChange -Force
    if ((Hash $Exe) -ne $Manifest.exe_sha256) { throw 'Installed EXE verification failed.' }
    if ((Hash $InstalledChange) -ne $Manifest.changelog_sha256) { throw 'Installed changelog verification failed.' }
    if ((Hash $Ini) -ne $IniBefore) { throw 'INI changed during installation.' }
    if ((Hash (Join-Path $Archive 'control_v7.zip')) -ne $ZipSha256.ToLowerInvariant()) { throw 'Archive zip verification failed.' }
    $Report = [ordered]@{
        version = 'control_v7'; commit = $Manifest.commit;
        installed_at_vienna = [System.TimeZoneInfo]::ConvertTimeBySystemTimeZoneId((Get-Date), 'W. Europe Standard Time').ToString('yyyy-MM-dd HH:mm:ss') + ' Europe/Vienna';
        baseline_exe_sha256 = $Baseline; installed_exe_sha256 = (Hash $Exe);
        ini_sha256_unchanged = $IniBefore; archive = $Archive; game_started = $false
    }
    $Report | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Archive 'install_result.json') -Encoding UTF8
} catch {
    Copy-Item -LiteralPath (Join-Path $Backup 'ProjectMidas.exe') -Destination $Exe -Force
    $SavedChange = Join-Path $Backup 'CHANGELOG_control_v7.md'
    if (Test-Path -LiteralPath $SavedChange) { Copy-Item -LiteralPath $SavedChange -Destination $InstalledChange -Force }
    if ((Hash $Exe) -ne $Baseline) { throw 'Rollback EXE verification failed.' }
    throw
}
# Cleanup requires explicit installation approval; only our own files.
Remove-Item -LiteralPath $Stage -Recurse -Force
Remove-Item -LiteralPath $Zip -Force
if ($PSCommandPath -eq (Join-Path $TransferRoot 'install_control_v7.ps1')) { Remove-Item -LiteralPath $PSCommandPath -Force }
$Report | ConvertTo-Json
