param([string]$Destination = 'prebuilt')
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath($Destination)
New-Item -ItemType Directory -Force $root | Out-Null
function Expand-Verified([string]$url,[string]$name,[string]$sha,[string]$target) {
    $archive = Join-Path $root $name
    $folder = Join-Path $root $target
    if (!(Test-Path $archive)) { Invoke-WebRequest -Uri $url -OutFile $archive }
    if ((Get-FileHash $archive -Algorithm SHA256).Hash.ToLowerInvariant() -ne $sha) {
        Remove-Item $archive -Force
        throw "SHA256 mismatch: $name"
    }
    New-Item -ItemType Directory -Force $folder | Out-Null
    & 7z x $archive "-o$folder" -y | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Extraction failed: $name" }
}
Expand-Verified 'https://github.com/opencv/opencv/releases/download/4.12.0/opencv-4.12.0-windows.exe' 'opencv-4.12.0-windows.exe' 'b753b14d880b9bc8d89d6acd3b665c040baec0211078435432fcae117db707af' 'opencv'
Expand-Verified 'https://github.com/libusb/libusb/releases/download/v1.0.29/libusb-1.0.29.7z' 'libusb-1.0.29.7z' '964a38152ca9a104cd00ec8d2f0617b89cd814f9b635e29763c68563d951521d' 'libusb'
$cvDll = Get-ChildItem (Join-Path $root 'opencv') -Recurse -File -Filter 'opencv_world4120.dll' | Where-Object FullName -Match '[\\/]x64[\\/]' | Select-Object -First 1
if (!$cvDll) { throw 'OpenCV x64 release DLL missing' }
$cvConfig = Join-Path $cvDll.Directory.Parent.FullName 'lib/OpenCVConfig.cmake'
if (!(Test-Path $cvConfig)) { throw "OpenCV CMake config missing: $cvConfig" }
$usbRoot = Join-Path $root 'libusb'
$usbLib = Get-ChildItem $usbRoot -Recurse -File -Filter 'libusb-1.0.lib' | Where-Object { $_.FullName -match '[\\/](VS2022|v143)[\\/]' -and $_.FullName -match '[\\/](MS64|x64)[\\/]' -and (Test-Path (Join-Path $_.DirectoryName 'libusb-1.0.dll')) } | Select-Object -First 1
if (!$usbLib) {
    $usbLib = Get-ChildItem $usbRoot -Recurse -File -Filter 'libusb-1.0.lib' | Where-Object { $_.FullName -match '[\\/](MS64|x64)[\\/]' -and (Test-Path (Join-Path $_.DirectoryName 'libusb-1.0.dll')) } | Select-Object -First 1
}
if (!$usbLib) { throw 'libusb x64 dynamic import library missing' }
$usbHeader = Get-ChildItem $usbRoot -Recurse -File -Filter 'libusb.h' | Select-Object -First 1
if (!$usbHeader) { throw 'libusb header missing' }
$vars = @{
    STUDIO_OPENCV_DIR = (Split-Path $cvConfig)
    STUDIO_OPENCV_BIN = $cvDll.DirectoryName
    STUDIO_LIBUSB_INCLUDE = $usbHeader.DirectoryName
    STUDIO_LIBUSB_LIBRARY = $usbLib.FullName
    STUDIO_LIBUSB_BIN = $usbLib.DirectoryName
    STUDIO_PREBUILT_ROOT = $root
}
foreach ($entry in $vars.GetEnumerator()) {
    Write-Host "$($entry.Key)=$($entry.Value)"
    if ($env:GITHUB_ENV) { "$($entry.Key)=$($entry.Value)" | Out-File $env:GITHUB_ENV -Encoding utf8 -Append }
}
