<#
.SYNOPSIS
    Builds mbMediathek for Windows, deploys it with windeployqt and packs it into a
    Qt Installer Framework setup program in install\Output.

.DESCRIPTION
    Steps:
      1. find Qt (qmake), the compiler (MSVC nmake/jom or MinGW), liblzma and the Qt Installer Framework
      2. qmake + build in build-windows\ (release)
      3. run the unit tests (skip with -SkipTests)
      4. copy mbMediathek.exe into the installer package and run windeployqt on it
      5. add liblzma.dll and the license, fill in version and date
      6. binarycreator -> install\Output\mbMediathek-<version>-win64-setup.exe

    Run it from a "x64 Native Tools Command Prompt for VS" (MSVC) or from a shell where
    the MinGW compiler that belongs to your Qt is in PATH. build-installer.bat does that for you
    if Visual Studio is installed.

.PARAMETER QtDir
    Qt kit directory, e.g. C:\Qt\6.8.3\msvc2022_64. Default: $env:QTDIR, $env:QT_ROOT_DIR or qmake in PATH.
.PARAMETER IfwDir
    bin directory of the Qt Installer Framework. Default: $env:QTIFWDIR or C:\Qt\Tools\QtInstallerFramework\*\bin.
.PARAMETER LzmaDir
    liblzma prefix with include\, lib\ and bin\, e.g. C:\vcpkg\installed\x64-windows. Default: $env:LZMA_DIR or vcpkg.
#>
[CmdletBinding()]
param(
    [string]$QtDir = "",
    [string]$IfwDir = "",
    [string]$LzmaDir = "",
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"
$Root = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
$BuildDir = Join-Path $Root "build-windows"
$OutputDir = Join-Path $Root "install\Output"

function Step($text) { Write-Host "`n==> $text" -ForegroundColor Cyan }
function Fail($text) { Write-Host "FEHLER / ERROR: $text" -ForegroundColor Red; exit 1 }
function Run($exe, [string[]]$arguments) {
    Write-Host "   $exe $($arguments -join ' ')"
    & $exe @arguments
    if ($LASTEXITCODE -ne 0) { Fail "$exe exited with code $LASTEXITCODE" }
}

# --- 1. tools --------------------------------------------------------------------
Step "Werkzeuge suchen / locating tools"
if (-not $QtDir) { $QtDir = $env:QTDIR }
if (-not $QtDir) { $QtDir = $env:QT_ROOT_DIR }
if ($QtDir) {
    $qmake = Join-Path $QtDir "bin\qmake.exe"
} else {
    $cmd = Get-Command qmake.exe -ErrorAction SilentlyContinue
    if (-not $cmd) { $cmd = Get-Command qmake6.exe -ErrorAction SilentlyContinue }
    if (-not $cmd) { Fail "qmake not found. Pass -QtDir C:\Qt\6.x.y\msvc2022_64 or set QTDIR." }
    $qmake = $cmd.Source
    $QtDir = Split-Path (Split-Path $qmake)
}
if (-not (Test-Path $qmake)) { Fail "qmake not found at $qmake" }
$windeployqt = Join-Path $QtDir "bin\windeployqt.exe"
if (-not (Test-Path $windeployqt)) { Fail "windeployqt not found at $windeployqt" }
Write-Host "   Qt:          $QtDir"

if (-not $IfwDir) { $IfwDir = $env:QTIFWDIR }
if (-not $IfwDir) {
    $candidates = @()
    foreach ($base in @($env:IQTA_TOOLS, (Join-Path (Split-Path (Split-Path $QtDir)) "Tools"), "C:\Qt\Tools")) {
        if ($base -and (Test-Path $base)) {
            $candidates += Get-ChildItem -Path (Join-Path $base "QtInstallerFramework") -Directory -ErrorAction SilentlyContinue |
                Sort-Object Name -Descending | ForEach-Object { Join-Path $_.FullName "bin" }
        }
    }
    $IfwDir = $candidates | Where-Object { Test-Path (Join-Path $_ "binarycreator.exe") } | Select-Object -First 1
}
if (-not $IfwDir -or -not (Test-Path (Join-Path $IfwDir "binarycreator.exe"))) {
    Fail "Qt Installer Framework (binarycreator.exe) not found. Install it with the Qt Maintenance Tool or pass -IfwDir."
}
$binarycreator = Join-Path $IfwDir "binarycreator.exe"
Write-Host "   IFW:         $IfwDir"

if (-not $LzmaDir) { $LzmaDir = $env:LZMA_DIR }
if (-not $LzmaDir) {
    foreach ($v in @($env:VCPKG_INSTALLATION_ROOT, $env:VCPKG_ROOT, "C:\vcpkg")) {
        if ($v -and (Test-Path (Join-Path $v "installed\x64-windows\include\lzma.h"))) {
            $LzmaDir = Join-Path $v "installed\x64-windows"; break
        }
    }
}
if (-not $LzmaDir -or -not (Test-Path (Join-Path $LzmaDir "include\lzma.h"))) {
    Fail "liblzma not found. Install it e.g. with 'vcpkg install liblzma:x64-windows' and pass -LzmaDir."
}
$LzmaDir = (Resolve-Path $LzmaDir).Path
Write-Host "   liblzma:     $LzmaDir"

$isMsvc = [bool](Get-Command cl.exe -ErrorAction SilentlyContinue)
if ($isMsvc) {
    $make = if (Get-Command jom.exe -ErrorAction SilentlyContinue) { "jom.exe" } else { "nmake.exe" }
} elseif (Get-Command mingw32-make.exe -ErrorAction SilentlyContinue) {
    $make = "mingw32-make.exe"
} else {
    Fail "No compiler found. Start this script from the 'x64 Native Tools Command Prompt for VS' or put MinGW into PATH."
}
Write-Host "   make:        $make"

$proText = Get-Content (Join-Path $Root "src\app\app.pro") -Raw
if ($proText -match "(?m)^\s*VERSION\s*=\s*([0-9.]+)") { $Version = $Matches[1] } else { $Version = "0.0.0" }
Write-Host "   Version:     $Version"

# --- 2. build --------------------------------------------------------------------
Step "Bauen / building"
New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
Push-Location $BuildDir
try {
    Run $qmake @((Join-Path $Root "mbMediathek.pro"), "-spec", $(if ($isMsvc) { "win32-msvc" } else { "win32-g++" }),
                 "CONFIG+=release", "CONFIG-=debug_and_release", "LZMA_DIR=$($LzmaDir -replace '\\','/')")
    $makeArgs = @()
    if ($make -eq "mingw32-make.exe") { $makeArgs = @("-j$([Environment]::ProcessorCount)") }
    Run $make $makeArgs
} finally { Pop-Location }

$exe = Join-Path $BuildDir "bin\mbMediathek.exe"
if (-not (Test-Path $exe)) { $exe = Get-ChildItem -Path $BuildDir -Recurse -Filter mbMediathek.exe | Select-Object -First 1 -ExpandProperty FullName }
if (-not $exe -or -not (Test-Path $exe)) { Fail "mbMediathek.exe was not built" }

# --- 3. tests --------------------------------------------------------------------
$env:PATH = "$(Join-Path $QtDir 'bin');$(Join-Path $LzmaDir 'bin');$env:PATH"
if (-not $SkipTests) {
    Step "Tests"
    $test = Get-ChildItem -Path (Join-Path $BuildDir "tests\tst_core") -Recurse -Filter tst_core.exe | Select-Object -First 1
    if ($test) {
        $env:QT_QPA_PLATFORM = "offscreen"
        & $test.FullName -o "-,txt"
        if ($LASTEXITCODE -ne 0) { Fail "unit tests failed" }
        Remove-Item Env:QT_QPA_PLATFORM
    } else {
        Write-Host "   tst_core.exe not found, skipped" -ForegroundColor Yellow
    }
}

# --- 4./5. package data -------------------------------------------------------------
Step "windeployqt"
$Stage = Join-Path $BuildDir "ifw"
if (Test-Path $Stage) { Remove-Item -Recurse -Force $Stage }
Copy-Item -Recurse (Join-Path $PSScriptRoot "config") (Join-Path $Stage "config")
Copy-Item -Recurse (Join-Path $PSScriptRoot "packages") (Join-Path $Stage "packages")
$pkg = Join-Path $Stage "packages\de.mbmediathek.app"
$data = Join-Path $pkg "data"
New-Item -ItemType Directory -Force -Path $data | Out-Null
Copy-Item $exe $data
Run $windeployqt @("--release", "--compiler-runtime", "--no-system-d3d-compiler", "--translations", "de,en",
                   (Join-Path $data "mbMediathek.exe"))

$lzmaDll = Get-ChildItem -Path (Join-Path $LzmaDir "bin") -Filter "*lzma*.dll" -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $lzmaDll) { Fail "liblzma DLL not found in $(Join-Path $LzmaDir 'bin')" }
Copy-Item $lzmaDll.FullName $data
Copy-Item (Join-Path $Root "LICENSE") (Join-Path $data "LICENSE.txt")
Copy-Item (Join-Path $Root "README.md") (Join-Path $data "README.md")
Copy-Item (Join-Path $Root "LICENSE") (Join-Path $pkg "meta\license.txt")
Copy-Item (Join-Path $Root "resources\icons\mbmediathek.ico") (Join-Path $Stage "config\mbmediathek.ico")
Copy-Item (Join-Path $Root "resources\icons\mbmediathek.png") (Join-Path $Stage "config\mbmediathek.png")

$date = Get-Date -Format "yyyy-MM-dd"
foreach ($f in @((Join-Path $Stage "config\config.xml"), (Join-Path $pkg "meta\package.xml"))) {
    $text = [IO.File]::ReadAllText($f).Replace("@VERSION@", $Version).Replace("@DATE@", $date)
    [IO.File]::WriteAllText($f, $text, (New-Object Text.UTF8Encoding($false)))
}

# --- 6. installer ------------------------------------------------------------------
Step "Installer erstellen / creating installer"
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
$setup = Join-Path $OutputDir "mbMediathek-$Version-win64-setup.exe"
if (Test-Path $setup) { Remove-Item -Force $setup }
Run $binarycreator @("--offline-only", "-c", (Join-Path $Stage "config\config.xml"), "-p", (Join-Path $Stage "packages"), $setup)

Write-Host "`nFertig / done: $setup" -ForegroundColor Green
