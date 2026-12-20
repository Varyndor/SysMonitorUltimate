param(
    [string]$Root=(Split-Path $PSScriptRoot -Parent),
    [string]$Configuration='Release',
    [switch]$SkipArchive,
    [string]$CertificateThumbprint=$env:SYSMON_CERT_THUMBPRINT,
    [string]$SignTool=$env:SYSMON_SIGNTOOL,
    [string]$TimestampUrl='http://timestamp.digicert.com'
)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path -LiteralPath $Root).Path
$source=Join-Path $Root "build\bin\$Configuration"
$runtime=Join-Path $Root '.winapp\selfcontained'
$destination=Join-Path $Root 'dist'
if(!(Test-Path -LiteralPath (Join-Path $source 'SysMonitorUltimate.exe'))){throw 'Build missing. Run CMake build first.'}
foreach($name in 'resources.pri','SysMonitorUltimate.pri'){
    if(!(Test-Path -LiteralPath (Join-Path $runtime $name))){throw "Missing merged WinUI resource index: $name. Run tools/prepare-runtime.ps1."}
}
$cmake=Get-Content -LiteralPath (Join-Path $Root 'CMakeLists.txt') -Raw
if($cmake -notmatch 'project\(SysMonitorUltimate VERSION ([0-9]+\.[0-9]+\.[0-9]+)'){throw 'Could not read project version from CMakeLists.txt.'}
$version=$Matches[1]

if(Test-Path -LiteralPath $destination){Remove-Item -LiteralPath $destination -Recurse -Force}
New-Item -ItemType Directory -Path $destination -Force | Out-Null
Copy-Item -Path (Join-Path $runtime '*') -Destination $destination -Recurse -Force
Copy-Item -LiteralPath (Join-Path $source 'SysMonitorUltimate.exe') -Destination $destination -Force
$helper=Join-Path $source 'SysMonitorRyzenHelper.exe'
if(Test-Path -LiteralPath $helper){Copy-Item -LiteralPath $helper -Destination $destination -Force}
Copy-Item -LiteralPath (Join-Path $Root '.tools\presentmon\PresentMon.exe') -Destination $destination -Force
Copy-Item -LiteralPath (Join-Path $Root '.tools\presentmon\LICENSE.txt') -Destination (Join-Path $destination 'PresentMon-LICENSE.txt') -Force
$startBat="@echo off`r`nstart `"`" `"%~dp0SysMonitorUltimate.exe`"`r`n"
[System.IO.File]::WriteAllText((Join-Path $destination 'Start.bat'),$startBat,[System.Text.Encoding]::ASCII)

# Optional Authenticode signing (set SYSMON_SIGNTOOL and SYSMON_CERT_THUMBPRINT, or pass parameters).
if($CertificateThumbprint){
    if(!$SignTool){
        $cmd=Get-Command signtool.exe -ErrorAction SilentlyContinue
        if($cmd){$SignTool=$cmd.Source}
        else{
            $kits=@('C:\Program Files (x86)\Windows Kits\10\bin','C:\Program Files\Windows Kits\10\bin')
            $candidate=Get-ChildItem -Path $kits -Filter signtool.exe -Recurse -ErrorAction SilentlyContinue | Where-Object { $_.FullName -match '\\x64\\' } | Sort-Object FullName -Descending | Select-Object -First 1
            if($candidate){$SignTool=$candidate.FullName}
        }
    }
    if(!$SignTool -or !(Test-Path -LiteralPath $SignTool)){throw 'SYSMON_CERT_THUMBPRINT is set but signtool.exe was not found. Pass -SignTool or install the Windows SDK.'}
    foreach($name in 'SysMonitorUltimate.exe','SysMonitorRyzenHelper.exe'){
        $file=Join-Path $destination $name
        if(Test-Path -LiteralPath $file){
            & $SignTool sign /sha1 $CertificateThumbprint /fd sha256 /tr $TimestampUrl /td sha256 $file
            if($LASTEXITCODE -ne 0){throw "signtool failed for $name with exit code $LASTEXITCODE."}
        }
    }
}

$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if(Test-Path -LiteralPath $vswhere){
    $vs=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if($vs){
        $redist=Join-Path $vs 'VC\Redist\MSVC'
        $crt=Get-ChildItem -LiteralPath $redist -Directory | Where-Object {$_.Name -match '^\d+\.\d+\.\d+$'} | Sort-Object {[version]$_.Name} -Descending | ForEach-Object {Join-Path $_.FullName 'x64\Microsoft.VC143.CRT'} | Where-Object {Test-Path -LiteralPath $_} | Select-Object -First 1
        if($crt){Get-ChildItem -LiteralPath $crt -File -Filter '*.dll' | Copy-Item -Destination $destination -Force}
    }
}
foreach($name in 'vcruntime140.dll','vcruntime140_1.dll','msvcp140.dll'){
    if(!(Test-Path -LiteralPath (Join-Path $destination $name))){throw "Required VC runtime file missing: $name"}
}
$licenses=Join-Path $destination 'licenses'
New-Item -ItemType Directory -Path $licenses -Force | Out-Null
$nuget=Join-Path $env:USERPROFILE '.nuget\packages'
foreach($pkg in 'foundation','interactiveexperiences','winui','dwrite'){
    $folder=Join-Path $nuget "microsoft.windowsappsdk.$pkg\2.7.2"
    foreach($name in 'license.txt','NOTICE.txt'){
        $file=Join-Path $folder $name
        if(Test-Path -LiteralPath $file){Copy-Item -LiteralPath $file -Destination (Join-Path $licenses "$pkg-$name") -Force}
    }
}
foreach($item in @(@('adlx','LICENSE'),@('igcl','LICENSE'))){
    $path=Join-Path $Root ".tools\$($item[0])\$($item[1])"
    if(Test-Path -LiteralPath $path){Copy-Item -LiteralPath $path -Destination (Join-Path $licenses "$($item[0])-LICENSE.txt") -Force}
}
if(!(Test-Path -LiteralPath (Join-Path $licenses 'adlx-LICENSE.txt'))){throw 'ADLX license missing from the portable package.'}

if(!$SkipArchive){
    $artifacts=Join-Path $Root 'artifacts'
    New-Item -ItemType Directory -Path $artifacts -Force | Out-Null
    $packageName="SysMonitorUltimate-$version-win-x64"
    $stageParent=Join-Path $artifacts 'stage'
    $stageDir=Join-Path $stageParent $packageName
    if(Test-Path -LiteralPath $stageParent){Remove-Item -LiteralPath $stageParent -Recurse -Force}
    New-Item -ItemType Directory -Path $stageDir -Force | Out-Null
    try{
        Copy-Item -Path (Join-Path $destination '*') -Destination $stageDir -Recurse -Force
        foreach($name in 'README.md','README.tr.md','LICENSE','THIRD_PARTY_NOTICES.md'){
            $doc=Join-Path $Root $name
            if(Test-Path -LiteralPath $doc){Copy-Item -LiteralPath $doc -Destination $stageDir -Force}
        }
        $zipPath=Join-Path $artifacts "$packageName-portable.zip"
        Compress-Archive -Path $stageDir -DestinationPath $zipPath -Force
        $hash=(Get-FileHash -Algorithm SHA256 -LiteralPath $zipPath).Hash.ToLowerInvariant()
        $shaPath="$zipPath.sha256"
        [System.IO.File]::WriteAllText($shaPath,"$hash  $(Split-Path -Leaf $zipPath)`n",[System.Text.Encoding]::ASCII)
        Write-Output "Portable package: $zipPath"
        Write-Output "SHA-256: $shaPath"
    }finally{
        if(Test-Path -LiteralPath $stageParent){Remove-Item -LiteralPath $stageParent -Recurse -Force}
    }
}
Write-Output "Portable x64 release: $destination"
