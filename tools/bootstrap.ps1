param([string]$Root=(Split-Path $PSScriptRoot -Parent))
$ErrorActionPreference='Stop'
$Root=(Resolve-Path -LiteralPath $Root).Path
Set-Location -LiteralPath $Root
$toolRoot=Join-Path $Root '.tools'
New-Item -ItemType Directory -Path $toolRoot -Force | Out-Null

function Download([string]$Uri,[string]$Path) {
    if(!(Test-Path -LiteralPath $Path)){Invoke-WebRequest -Uri $Uri -OutFile $Path}
}
function Restore-Git([string]$Url,[string]$Folder,[string]$Commit){
    if(!(Test-Path -LiteralPath (Join-Path $Folder '.git'))){
        git clone $Url $Folder
        if($LASTEXITCODE){throw "Clone failed: $Url"}
    }
    $actual=git -C $Folder rev-parse HEAD
    if($actual -ne $Commit){
        git -C $Folder checkout --detach $Commit
        if($LASTEXITCODE){throw "Dependency checkout failed: $Folder"}
    }
}
$cli=Join-Path $toolRoot 'winapp\winapp.exe'
if(!(Test-Path -LiteralPath $cli)){
    $zip=Join-Path $toolRoot 'winappcli-v0.8.0-x64.zip'
    Download 'https://github.com/microsoft/winappCli/releases/download/v0.8.0/winappcli-x64.zip' $zip
    Expand-Archive -LiteralPath $zip -DestinationPath (Split-Path $cli -Parent) -Force
}
if(!(Test-Path -LiteralPath '.winapp\include\winrt\Microsoft.UI.Xaml.h')){
    & $cli restore $Root
    if(!(Test-Path -LiteralPath '.winapp\include\winrt\Microsoft.UI.Xaml.h')){
        $generator=Join-Path $env:USERPROFILE '.nuget\packages\microsoft.windows.cppwinrt\3.1.261203.4\bin\cppwinrt.exe'
        $rsp=Join-Path $Root '.winapp\include\.cppwinrt.rsp'
        & $generator "@$rsp"
        if($LASTEXITCODE){throw 'C++/WinRT projection generation failed.'}
    }
}
Restore-Git 'https://github.com/GPUOpen-LibrariesAndSDKs/ADLX.git' (Join-Path $toolRoot 'adlx') '58f816d5e2d362cdd8ab6962bda0d16d0705d79f'
Restore-Git 'https://github.com/intel/drivers.gpu.control-library.git' (Join-Path $toolRoot 'igcl') '1db55c364b15649427a71a05d950ab9c1eaf9a07'
$nvml=Join-Path $toolRoot 'nvml'
New-Item -ItemType Directory -Path $nvml -Force | Out-Null
if(!(Test-Path -LiteralPath (Join-Path $nvml 'nvml.h'))){
    $archive=Join-Path $nvml 'cuda_nvml_dev-linux-x86_64-13.5.79-archive.tar.xz'
    Download 'https://developer.download.nvidia.com/compute/cuda/redist/cuda_nvml_dev/linux-x86_64/cuda_nvml_dev-linux-x86_64-13.5.79-archive.tar.xz' $archive
    $member=tar -tf $archive | Where-Object {$_ -match '/nvml\.h$'} | Select-Object -First 1
    if(!$member){throw 'NVML header missing in archive.'}
    tar -xf $archive -C $nvml $member
    if($LASTEXITCODE){throw 'NVML archive extraction failed.'}
    Copy-Item -LiteralPath (Join-Path $nvml $member) -Destination (Join-Path $nvml 'nvml.h')
}
$present=Join-Path $toolRoot 'presentmon'
New-Item -ItemType Directory -Path $present -Force | Out-Null
Download 'https://github.com/GameTechDev/PresentMon/releases/download/v2.6.1/PresentMon-2.6.1-x64.exe' (Join-Path $present 'PresentMon.exe')
Download 'https://raw.githubusercontent.com/GameTechDev/PresentMon/v2.6.1/LICENSE.txt' (Join-Path $present 'LICENSE.txt')
& (Join-Path $PSScriptRoot 'prepare-runtime.ps1') -Root $Root
