# Run from the VS2015 x64 Native Tools prompt, with Qt and OpenCV on PATH.
[CmdletBinding()]
param([string]$BuildRoot = (Join-Path $PSScriptRoot ("build-win-" + [guid]::NewGuid().ToString("N"))))
$ErrorActionPreference = "Stop"
if (!(Test-Path -LiteralPath "$env:OPENCV_DIR/include/opencv2/core.hpp")) {throw "Set OPENCV_DIR to the OpenCV build root"}
if (!(Test-Path -LiteralPath "$env:OPENCV_LIB" -PathType Leaf)) {throw "Set OPENCV_LIB to opencv_world420.lib"}
Get-Command qmake,nmake,cl | Select-Object Name,Source
$qt = & qmake -query QT_VERSION
if ($qt -ne "5.9.7") {throw "Expected Qt 5.9.7, found $qt"}
if (Test-Path $BuildRoot) {throw "Use a new output directory"}
$BuildRoot = (New-Item -Path $BuildRoot -ItemType Directory).FullName
function Build-Project([string]$Name,[string]$Project,[string]$Mode) {
    $out = (New-Item -ItemType Directory -Path (Join-Path $BuildRoot $Name)).FullName
    Push-Location $out
    try {
        if ($Mode -eq "implicit_load") {Copy-Item "$BuildRoot/operators/release/ImageOperators.lib" .}
        $opts = @((Join-Path $PSScriptRoot $Project),"CONFIG-=debug","CONFIG+=release")
        if ($Mode) {$opts += "CONFIG+=$Mode"}
        & qmake @opts
        if ($LASTEXITCODE -ne 0) {throw "qmake failed for $Name"}
        & nmake /NOLOGO
        if ($LASTEXITCODE -ne 0) {throw "nmake failed for $Name"}
        if ($Mode -like "*_load") {Copy-Item "$BuildRoot/operators/release/ImageOperators.dll" release}
    } finally {Pop-Location}
}
function Check-Version([string]$File) {
    $v = (Get-Item -LiteralPath $File).VersionInfo
    foreach ($field in "ProductName","FileDescription","CompanyName","OriginalFilename","LegalCopyright","FileVersion","ProductVersion") {
        if (![string]::IsNullOrWhiteSpace($v.$field)) {Write-Host "$field = $($v.$field)"}
        else {throw "Missing $field in $File"}
    }
    if ($v.FileVersion -ne "0.3.0.0" -or $v.ProductVersion -ne "0.3.0.0" -or $v.OriginalFilename -ne (Split-Path -Leaf $File)) {throw "Wrong version or filename in $File"}
}
Build-Project app ImagePreprocessDemo.pro ""
Build-Project tests ImagePreprocessDemo.pro tests
Build-Project operators ImageOperators.pro ""
Check-Version "$BuildRoot/app/release/ImagePreprocessDemo.exe"
Check-Version "$BuildRoot/operators/release/ImageOperators.dll"
& "$BuildRoot/tests/release/DemoTests.exe"
if ($LASTEXITCODE -ne 0) {throw "QtTest failed"}
foreach ($mode in "implicit_load","explicit_load") {
    Build-Project "check-$mode" plugincheck.pro $mode
    & "$BuildRoot/check-$mode/release/PluginCheck.exe"
    if ($LASTEXITCODE -ne 0) {throw "Plugin check failed in $mode"}
    Build-Project "app-$mode" ImagePreprocessDemo.pro $mode
}
Write-Host "Builds and verification passed. Outputs in $BuildRoot"
