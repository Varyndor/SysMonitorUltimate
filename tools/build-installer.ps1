param(
    [string]$Root=(Split-Path $PSScriptRoot -Parent),
    [string]$Iscc=''
)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path -LiteralPath $Root).Path
$dist=Join-Path $Root 'dist'
if(!(Test-Path -LiteralPath (Join-Path $dist 'SysMonitorUltimate.exe'))){throw 'Portable publish output is missing. Run tools\publish.ps1 first.'}
$cmake=Get-Content -LiteralPath (Join-Path $Root 'CMakeLists.txt') -Raw
if($cmake -notmatch 'project\(SysMonitorUltimate VERSION ([0-9]+\.[0-9]+\.[0-9]+)'){throw 'Could not read project version from CMakeLists.txt.'}
$version=$Matches[1]

if(!$Iscc){
    $candidates=@()
    $pf86=[Environment]::GetFolderPath('ProgramFilesX86')
    $pf=[Environment]::GetFolderPath('ProgramFiles')
    if($pf86){$candidates+=Join-Path $pf86 'Inno Setup 6\ISCC.exe'}
    if($pf){$candidates+=Join-Path $pf 'Inno Setup 6\ISCC.exe'}
    foreach($candidate in $candidates){
        if(Test-Path -LiteralPath $candidate){$Iscc=$candidate;break}
    }
    if(!$Iscc){
        $cmd=Get-Command iscc.exe -ErrorAction SilentlyContinue
        if($cmd){$Iscc=$cmd.Source}
    }
}
if(!$Iscc -or !(Test-Path -LiteralPath $Iscc)){throw 'Inno Setup 6 (ISCC.exe) was not found. Install it from https://jrsoftware.org/isdl.php or pass -Iscc <path>.'}

New-Item -ItemType Directory -Path (Join-Path $Root 'artifacts') -Force | Out-Null
& $Iscc "/DMyAppVersion=$version" (Join-Path $PSScriptRoot 'installer.iss')
if($LASTEXITCODE -ne 0){throw "Inno Setup compilation failed with exit code $LASTEXITCODE."}
$setup=Get-ChildItem -LiteralPath (Join-Path $Root 'artifacts') -Filter "SysMonitorUltimate-$version-win-x64-setup.exe" | Select-Object -First 1
if(!$setup){throw 'Installer output was not produced.'}
$hash=(Get-FileHash -Algorithm SHA256 -LiteralPath $setup.FullName).Hash.ToLowerInvariant()
[System.IO.File]::WriteAllText("$($setup.FullName).sha256","$hash  $($setup.Name)`n",[System.Text.Encoding]::ASCII)
Write-Output "Installer: $($setup.FullName)"
Write-Output "SHA-256: $($setup.FullName).sha256"
