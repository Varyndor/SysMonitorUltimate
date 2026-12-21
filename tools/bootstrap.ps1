param([string]$Root=(Split-Path $PSScriptRoot -Parent))
$ErrorActionPreference='Stop'
$Root=(Resolve-Path -LiteralPath $Root).Path
Set-Location -LiteralPath $Root
$toolRoot=Join-Path $Root '.tools'
New-Item -ItemType Directory -Path $toolRoot -Force | Out-Null

$ExpectedHashes = @{
    'winappcli-v0.8.0-x64.zip'                          = '67a8e1d39421a5ef5309c7017327c6a70ea6215a0e56e47ec22a7e9ec3b914e6'
    'cuda_nvml_dev-linux-x86_64-13.5.79-archive.tar.xz' = 'a96426198501cf22fb63b84a689cc6cfbd906fb6b869dfcfdab309201bb8c7df'
    'nvml.h'                                           = '511c746edab90132529904e1674eaaa399094c34941b32886e0712bb018b6e98'
    'PresentMon-2.6.1-x64.exe'                          = '809c339627136cb618b1c702a330045614d90bed42a9a4c74f0d817d8142845a'
    'LICENSE.txt'                                       = '4c949341b1893c8c6ad82f7fb4eedf622cd1fd9c22a9af8f19b2dac19d1947b6'
}

function Download([string]$Uri,[string]$Path,[string]$Sha256) {
    Write-Host "Dependency download: $Uri"
    if(!(Test-Path -LiteralPath $Path)){
        $partial="$Path.part"
        try {
            & curl.exe --fail --location --silent --show-error --connect-timeout 20 --max-time 180 --retry 2 --retry-delay 2 --output $partial -- $Uri
            if($LASTEXITCODE){throw "Download failed: $Uri (curl exit $LASTEXITCODE)"}
            if($Sha256 -and (Get-FileHash -Algorithm SHA256 -LiteralPath $partial).Hash.ToLowerInvariant() -ne $Sha256){
                throw "Checksum mismatch for $Uri"
            }
            Move-Item -LiteralPath $partial -Destination $Path -Force
        } finally {
            if(Test-Path -LiteralPath $partial){Remove-Item -LiteralPath $partial -Force}
        }
    }
    if($Sha256){
        $actual=(Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash.ToLowerInvariant()
        if($actual -ne $Sha256){
            Remove-Item -LiteralPath $Path -Force
            throw "Checksum mismatch for $Uri`nExpected $Sha256`nActual   $actual"
        }
    }
    Write-Host "Dependency verified: $(Split-Path -Leaf $Path)"
}
function Restore-Git([string]$Url,[string]$Folder,[string]$Commit){
    Write-Host "Restoring pinned dependency $Url at $Commit"
    if(!(Test-Path -LiteralPath (Join-Path $Folder '.git'))){
        if((Test-Path -LiteralPath $Folder) -and (Get-ChildItem -LiteralPath $Folder -Force)){
            throw "Dependency directory is not empty: $Folder"
        }
        git init --quiet $Folder
        if($LASTEXITCODE){throw "Cannot initialize dependency: $Folder"}
        git -C $Folder remote add origin $Url
        if($LASTEXITCODE){throw "Cannot configure dependency origin: $Folder"}
    }
    $origin=git -C $Folder remote get-url origin
    if($LASTEXITCODE -or $origin -ne $Url){throw "Beklenmeyen kaynak: $origin (beklenen $Url)"}
    $changes=git -C $Folder status --porcelain
    if($LASTEXITCODE -or $changes){throw "Dependency checkout contains local changes: $Folder"}
    $actual=git -C $Folder rev-parse --verify HEAD 2>$null
    if($actual -ne $Commit){
        git -c credential.interactive=never -c http.lowSpeedLimit=1024 -c http.lowSpeedTime=30 -C $Folder fetch --no-tags --depth=1 origin $Commit
        if($LASTEXITCODE){throw "Dependency fetch failed: $Folder"}
        git -C $Folder checkout --detach $Commit
        if($LASTEXITCODE){throw "Dependency checkout failed: $Folder"}
    }
    $actual=git -C $Folder rev-parse HEAD
    if($LASTEXITCODE -or $actual -ne $Commit){throw "Dependency commit does not match: $Folder"}
    Write-Host "Dependency verified: $(Split-Path -Leaf $Folder)"
}
$cli=Join-Path $toolRoot 'winapp\winapp.exe'
if(!(Test-Path -LiteralPath $cli)){
    $zip=Join-Path $toolRoot 'winappcli-v0.8.0-x64.zip'
    Download 'https://github.com/microsoft/winappCli/releases/download/v0.8.0/winappcli-x64.zip' $zip $ExpectedHashes['winappcli-v0.8.0-x64.zip']
    Expand-Archive -LiteralPath $zip -DestinationPath (Split-Path $cli -Parent) -Force
}
if(!(Test-Path -LiteralPath '.winapp\include\winrt\Microsoft.UI.Xaml.h')){
    New-Item -ItemType Directory -Path (Join-Path $Root '.winapp') -Force | Out-Null
    & $cli restore $Root
    if($LASTEXITCODE -and !(Test-Path -LiteralPath '.winapp\include\.cppwinrt.rsp')){throw 'WinApp dependency restore failed.'}
    if(!(Test-Path -LiteralPath '.winapp\include\winrt\Microsoft.UI.Xaml.h')){
        $generator=Join-Path $env:USERPROFILE '.nuget\packages\microsoft.windows.cppwinrt\3.1.261203.4\bin\cppwinrt.exe'
        $rsp=Join-Path $Root '.winapp\include\.cppwinrt.rsp'
        & $generator "@$rsp"
        if($LASTEXITCODE){throw 'C++/WinRT projection generation failed.'}
    }
    if(!(Test-Path -LiteralPath '.winapp\include\winrt\Microsoft.UI.Xaml.h')){throw 'WinUI projection missing after dependency restore.'}
}
Restore-Git 'https://github.com/GPUOpen-LibrariesAndSDKs/ADLX.git' (Join-Path $toolRoot 'adlx') '58f816d5e2d362cdd8ab6962bda0d16d0705d79f'
Restore-Git 'https://github.com/intel/drivers.gpu.control-library.git' (Join-Path $toolRoot 'igcl') '1db55c364b15649427a71a05d950ab9c1eaf9a07'
$nvml=Join-Path $toolRoot 'nvml'
New-Item -ItemType Directory -Path $nvml -Force | Out-Null
$nvmlHeader=Join-Path $nvml 'nvml.h'
if(!(Test-Path -LiteralPath $nvmlHeader) -or (Get-FileHash -Algorithm SHA256 -LiteralPath $nvmlHeader).Hash.ToLowerInvariant() -ne $ExpectedHashes['nvml.h']){
    $archive=Join-Path $nvml 'cuda_nvml_dev-linux-x86_64-13.5.79-archive.tar.xz'
    Download 'https://developer.download.nvidia.com/compute/cuda/redist/cuda_nvml_dev/linux-x86_64/cuda_nvml_dev-linux-x86_64-13.5.79-archive.tar.xz' $archive $ExpectedHashes['cuda_nvml_dev-linux-x86_64-13.5.79-archive.tar.xz']
    $member='cuda_nvml_dev-linux-x86_64-13.5.79-archive/include/nvml.h'
    $sevenZip=Get-Command 7z.exe -ErrorAction SilentlyContinue
    $sevenZipPath=if($sevenZip){$sevenZip.Source}else{Join-Path $env:ProgramFiles '7-Zip\7z.exe'}
    if(Test-Path -LiteralPath $sevenZipPath){
        Write-Host 'Extracting NVML header with 7-Zip.'
        & $sevenZipPath x $archive "-o$nvml" -y -bd | Out-Null
        if($LASTEXITCODE){throw 'NVML XZ decompression failed.'}
        $tarInput=Join-Path $nvml 'cuda_nvml_dev-linux-x86_64-13.5.79-archive.tar'
        & $sevenZipPath e $tarInput $member "-o$nvml" -y -bd | Out-Null
        if($LASTEXITCODE){throw 'NVML header extraction failed.'}
    } else {
        Write-Host 'Extracting NVML header with Windows tar.'
        $tar=(Get-Command tar.exe -ErrorAction Stop).Source
        $process=Start-Process -FilePath $tar -ArgumentList @('-xf',"`"$archive`"",'-C',"`"$nvml`"",$member) -WindowStyle Hidden -PassThru
        if(!$process.WaitForExit(60000)){
            $process.Kill()
            throw 'Windows tar timed out on the XZ archive. Install 7-Zip and retry bootstrap.'
        }
        if($process.ExitCode){throw 'Windows tar could not extract the XZ archive. Install 7-Zip and retry bootstrap.'}
        Copy-Item -LiteralPath (Join-Path $nvml $member) -Destination $nvmlHeader -Force
    }
    if((Get-FileHash -Algorithm SHA256 -LiteralPath $nvmlHeader).Hash.ToLowerInvariant() -ne $ExpectedHashes['nvml.h']){throw 'Extracted NVML header checksum mismatch.'}
}
$present=Join-Path $toolRoot 'presentmon'
New-Item -ItemType Directory -Path $present -Force | Out-Null
Download 'https://github.com/GameTechDev/PresentMon/releases/download/v2.6.1/PresentMon-2.6.1-x64.exe' (Join-Path $present 'PresentMon.exe') $ExpectedHashes['PresentMon-2.6.1-x64.exe']
Download 'https://raw.githubusercontent.com/GameTechDev/PresentMon/v2.6.1/LICENSE.txt' (Join-Path $present 'LICENSE.txt') $ExpectedHashes['LICENSE.txt']
& (Join-Path $PSScriptRoot 'prepare-runtime.ps1') -Root $Root
