param(
    [string]$BuildDirectory = 'build-studio',
    [string]$Destination = 'dist'
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$build = (Resolve-Path $BuildDirectory).Path
$dest = [System.IO.Path]::GetFullPath($Destination)
if (Test-Path $dest) { throw "Destination already exists: $dest" }
New-Item -ItemType Directory $dest | Out-Null
function Copy-BuiltFile([string]$name) {
    $file = Get-ChildItem $build -Recurse -File -Filter $name | Select-Object -First 1
    if (!$file) { throw "Missing built file: $name" }
    Copy-Item $file.FullName $dest
}
Copy-BuiltFile 'kinect-studio.exe'
Copy-BuiltFile 'kinect-studio-qt.exe'
Copy-BuiltFile 'freenect.dll'
Copy-Item (Join-Path $env:STUDIO_OPENCV_BIN 'opencv_world4120.dll') $dest
Copy-Item (Join-Path $env:STUDIO_LIBUSB_BIN 'libusb-1.0.dll') $dest
$deploy = Get-Command windeployqt.exe -ErrorAction Stop
& $deploy.Source --release --no-translations --dir $dest (Join-Path $dest 'kinect-studio-qt.exe')
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed: $LASTEXITCODE" }
if (!(Test-Path (Join-Path $dest 'platforms/qwindows.dll'))) { throw 'Windows Qt platform plugin missing' }
$offscreen = Join-Path $env:QT_ROOT_DIR 'plugins/platforms/qoffscreen.dll'
if (Test-Path $offscreen) { Copy-Item $offscreen (Join-Path $dest 'platforms') }
Copy-Item (Join-Path $root 'APACHE20'),(Join-Path $root 'GPL2'),(Join-Path $root 'CONTRIB'),(Join-Path $root 'studio/README.md'),(Join-Path $root 'studio/packaging/WINDOWS.md') $dest
$licenses = Join-Path $dest 'licenses'
New-Item -ItemType Directory -Force $licenses | Out-Null
foreach ($dep in @('opencv','libusb')) {
    $dir = Join-Path $licenses $dep
    New-Item -ItemType Directory -Force $dir | Out-Null
    $base = Join-Path $env:STUDIO_PREBUILT_ROOT $dep
    Get-ChildItem $base -Recurse -File | Where-Object {
        $_.BaseName -in @('LICENSE','COPYING','NOTICE','COPYRIGHT')
    } | ForEach-Object {
        $relative = $_.FullName.Substring($base.Length+1)
        $target = Join-Path $dir $relative
        New-Item -ItemType Directory -Force (Split-Path $target) | Out-Null
        Copy-Item $_.FullName $target
    }
}
$qtLicenses = Join-Path $env:QT_ROOT_DIR 'LICENSES'
if (Test-Path $qtLicenses) { Copy-Item $qtLicenses (Join-Path $licenses 'Qt') -Recurse }
# Do not rely on the development Qt or dependency SDK PATH during the staged smoke test.
$env:PATH = "$dest;$env:SystemRoot\System32;$env:SystemRoot"
$env:QT_PLUGIN_PATH = ''
$env:QT_QPA_PLATFORM_PLUGIN_PATH = ''
$env:QT_QPA_PLATFORM = 'offscreen'
Push-Location $dest
try {
    & .\kinect-studio.exe --help
    if ($LASTEXITCODE -ne 0) { throw 'CLI smoke test failed' }
    $p = Start-Process -FilePath (Join-Path $dest 'kinect-studio-qt.exe') -ArgumentList '--smoke-test' -PassThru
    if (!$p.WaitForExit(30000)) { $p.Kill(); throw 'GUI smoke test timed out' }
    if ($p.ExitCode -ne 0) { throw "GUI smoke test failed: $($p.ExitCode)" }
} finally { Pop-Location }
Get-ChildItem $dest -Recurse -File | ForEach-Object {
    $hash = Get-FileHash $_.FullName -Algorithm SHA256
    "$($hash.Hash.ToLower())  $($_.FullName.Substring($dest.Length+1).Replace('\','/'))"
} | Set-Content (Join-Path $dest 'SHA256SUMS.txt') -Encoding ascii
 } | ForEach-Object {
        $relative = $_.FullName.Substring($base.Length+1)
        $target = Join-Path $dir $relative
        New-Item -ItemType Directory -Force (Split-Path $target) | Out-Null
        Copy-Item $_.FullName $target
    }
}
$qtLicenses = Join-Path $env:QT_ROOT_DIR 'LICENSES'
if (Test-Path $qtLicenses) { Copy-Item $qtLicenses (Join-Path $licenses 'Qt') -Recurse }
# Do not rely on the development Qt or vcpkg PATH during the staged smoke test.
$env:PATH = "$dest;$env:SystemRoot\System32;$env:SystemRoot"
$env:QT_PLUGIN_PATH = ''
$env:QT_QPA_PLATFORM_PLUGIN_PATH = ''
$env:QT_QPA_PLATFORM = 'offscreen'
Push-Location $dest
try {
    & .\kinect-studio.exe --help
    if ($LASTEXITCODE -ne 0) { throw 'CLI smoke test failed' }
    $p = Start-Process -FilePath (Join-Path $dest 'kinect-studio-qt.exe') -ArgumentList '--smoke-test' -PassThru
    if (!$p.WaitForExit(30000)) { $p.Kill(); throw 'GUI smoke test timed out' }
    if ($p.ExitCode -ne 0) { throw "GUI smoke test failed: $($p.ExitCode)" }
} finally { Pop-Location }
Get-ChildItem $dest -Recurse -File | ForEach-Object {
    $hash = Get-FileHash $_.FullName -Algorithm SHA256
    "$($hash.Hash.ToLower())  $($_.FullName.Substring($dest.Length+1).Replace('\','/'))"
} | Set-Content (Join-Path $dest 'SHA256SUMS.txt') -Encoding ascii
