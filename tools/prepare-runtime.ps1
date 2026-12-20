param([string]$Root=(Split-Path $PSScriptRoot -Parent))
$ErrorActionPreference='Stop'
$packages=Join-Path $env:USERPROFILE '.nuget\packages'
$runtime=Join-Path $Root '.winapp\selfcontained'
New-Item -ItemType Directory -Path $runtime -Force | Out-Null
$xml=[xml](Get-Content -LiteralPath (Join-Path $Root 'app.manifest') -Raw)
$assembly=$xml.DocumentElement
$assembly.SetAttribute('xmlns:asmv3','urn:schemas-microsoft-com:asm.v3')
$assembly.SetAttribute('xmlns:winrtv1','urn:schemas-microsoft-com:winrt.v1')
$fileNodes=@{}
function Get-FileNode([string]$name) {
    if(!$fileNodes.ContainsKey($name)){
        $m=$xml.CreateElement('asmv3','file','urn:schemas-microsoft-com:asm.v3')
        $m.SetAttribute('name',$name)
        $null=$assembly.AppendChild($m);$fileNodes[$name]=$m
    }
    return $fileNodes[$name]
}
foreach($component in @('foundation','interactiveexperiences','winui','dwrite')){
    $package=Join-Path $packages "microsoft.windowsappsdk.$component\2.7.2"
    $framework=Join-Path $package 'runtimes-framework'
    $native=Join-Path $framework 'win-x64\native'
    if(!(Test-Path -LiteralPath $native)){throw "Missing framework $component"}
    Copy-Item -Path (Join-Path $native '*') -Destination $runtime -Recurse -Force
    $metadata=Join-Path $package 'metadata'
    if(Test-Path -LiteralPath $metadata){
        Get-ChildItem -LiteralPath $metadata -File -Filter '*.winmd' | Copy-Item -Destination $runtime -Force
        $platform=Join-Path $metadata '10.0.18362.0'
        if(Test-Path -LiteralPath $platform){Get-ChildItem -LiteralPath $platform -File -Filter '*.winmd' | Copy-Item -Destination $runtime -Force}
    }
    $fragment=Join-Path $framework 'package.appxfragment'
    if(!(Test-Path -LiteralPath $fragment)){continue}
    $doc=[xml](Get-Content -LiteralPath $fragment -Raw)
    foreach($server in $doc.SelectNodes("//*[local-name()='InProcessServer']")){
        $name=$server.SelectSingleNode("*[local-name()='Path']").InnerText
        $target=Get-FileNode $name
        foreach($class in $server.SelectNodes("*[local-name()='ActivatableClass']")){
            $node=$xml.CreateElement('winrtv1','activatableClass','urn:schemas-microsoft-com:winrt.v1')
            $node.SetAttribute('name',$class.GetAttribute('ActivatableClassId'))
            $node.SetAttribute('threadingModel','both')
            $null=$target.AppendChild($node)
        }
    }
    foreach($stub in $doc.SelectNodes("//*[local-name()='ProxyStub']")){
        $name=$stub.SelectSingleNode("*[local-name()='Path']").InnerText
        if($name -in @('PushNotificationsLongRunningTask.ProxyStub.dll','Microsoft.Windows.Widgets.dll')){continue}
        $target=Get-FileNode $name
        $class=$xml.CreateElement('asmv3','comClass','urn:schemas-microsoft-com:asm.v3')
        $class.SetAttribute('clsid','{'+$stub.GetAttribute('ClassId')+'}')
        $null=$target.AppendChild($class)
        foreach($iface in $stub.SelectNodes("*[local-name()='Interface']")){
            $node=$xml.CreateElement('asmv3','comInterfaceProxyStub','urn:schemas-microsoft-com:asm.v3')
            $node.SetAttribute('name',$iface.GetAttribute('Name'))
            $node.SetAttribute('iid','{'+$iface.GetAttribute('InterfaceId')+'}')
            $null=$target.AppendChild($node)
        }
    }
}
# WinUI's XBF theme resources are stored in the framework PRI databases.
# Unpackaged apps require a combined application resource index.
$makepriPath=Get-ChildItem -LiteralPath (Join-Path $packages 'microsoft.windows.sdk.buildtools\10.0.28000.3231\bin') -Recurse -Filter 'makepri.exe' |
    Where-Object {$_.Directory.Name -eq 'x64'} | Select-Object -First 1 -ExpandProperty FullName
if(!$makepriPath){throw 'MakePRI from Windows SDK Build Tools is required.'}
$priStage=Join-Path $Root '.winapp\pri-input'
New-Item -ItemType Directory -Path $priStage -Force | Out-Null
foreach($name in 'Microsoft.UI.pri','Microsoft.UI.Xaml.Controls.pri','Microsoft.WindowsAppRuntime.pri'){
    Copy-Item -LiteralPath (Join-Path $runtime $name) -Destination $priStage -Force
}
$priConfig=Join-Path $Root '.winapp\priconfig.xml'
& $makepriPath createconfig /cf $priConfig /dq en-US /o | Out-Null
if($LASTEXITCODE){throw 'MakePRI configuration failed.'}
[xml]$priXml=Get-Content -LiteralPath $priConfig -Raw
$packaging=$priXml.SelectSingleNode('//packaging')
if($packaging){$null=$packaging.ParentNode.RemoveChild($packaging)}
$priXml.Save($priConfig)
$mergedPri=Join-Path $runtime 'resources.pri'
& $makepriPath new /pr $priStage /cf $priConfig /in SysMonitorUltimate /of $mergedPri /o | Out-Null
if($LASTEXITCODE -or !(Test-Path -LiteralPath $mergedPri)){throw 'WinUI resource index merge failed.'}
Copy-Item -LiteralPath $mergedPri -Destination (Join-Path $runtime 'SysMonitorUltimate.pri') -Force
$xml.Save((Join-Path $Root '.winapp\app.local.manifest'))
Write-Output "WinUI app-local resources and manifest prepared."
