param(
    [string]$Root=(Split-Path $PSScriptRoot -Parent),
    [string]$Configuration='Release'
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
New-Item -ItemType Directory -Path $destination -Force | Out-Null
Copy-Item -Path (Join-Path $runtime '*') -Destination $destination -Recurse -Force
foreach($name in 'SysMonitorUltimate.exe','SysMonitorRyzenHelper.exe','PresentMon.exe','PresentMon-LICENSE.txt'){
    $file=Join-Path $source $name
    if(Test-Path -LiteralPath $file){Copy-Item -LiteralPath $file -Destination $destination -Force}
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
Write-Output "Portable x64 release: $destination"
