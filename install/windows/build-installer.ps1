<#
.SYNOPSIS
    Builds mbMediathek for Windows with Qt 6 + MinGW 13, deploys it with windeployqt and packs it
    into a Qt Installer Framework setup program in install\Output.

.DESCRIPTION
    Steps:
      1. find Qt (mingw_64 kit), the MinGW compiler (Qt\Tools\mingw1310_64), liblzma and the
         Qt Installer Framework
      2. qmake (win32-g++) + mingw32-make in build-windows\ (release)
      3. run the unit tests (skip with -SkipTests)
      4. copy mbMediathek.exe into the installer package and run windeployqt on it
         (also copies the MinGW runtime DLLs)
      5. add liblzma-5.dll and the license, fill in version and date
      6. binarycreator -> install\Output\mbMediathek-<version>-win64-setup.exe

    Everything is searched in the usual places of an online Qt installation (C:\Qt), so normally
    no parameters are needed. build-installer.bat calls this script.

.PARAMETER QtDir
    Qt kit directory, e.g. C:\Qt\6.8.3\mingw_64. Default: $env:QTDIR, qmake in PATH or the newest C:\Qt\6.*\mingw_64.
.PARAMETER MingwDir
    bin directory of MinGW, e.g. C:\Qt\Tools\mingw1310_64\bin. Default: g++ in PATH or the newest <Qt>\Tools\mingw*_64\bin.
.PARAMETER IfwDir
    bin directory of the Qt Installer Framework. Default: $env:QTIFWDIR or <Qt>\Tools\QtInstallerFramework\*\bin.
.PARAMETER LzmaDir
    liblzma prefix with include\lzma.h, lib\liblzma.dll.a and bin\liblzma-5.dll, e.g. C:\msys64\mingw64.
    Default: $env:LZMA_DIR, C:\msys64\mingw64, C:\msys64\ucrt64 or vcpkg installed\x64-mingw-dynamic.
#>
[CmdletBinding()]
param(
    [string]$QtDir = "",
    [string]$MingwDir = "",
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
# Sub-directories of $base matching $pattern, newest version first.
function Newest($base, $pattern) {
    if (-not $base -or -not (Test-Path $base)) { return @() }
    Get-ChildItem -Path $base -Directory -Filter $pattern -ErrorAction SilentlyContinue |
        Sort-Object @{ Expression = { try { [version]($_.Name -replace '[^0-9.]', '') } catch { [version]"0.0" } }; Descending = $true },
                    @{ Expression = { $_.Name }; Descending = $true }
}

# --- 1. tools --------------------------------------------------------------------
Step "Werkzeuge suchen / locating tools"
if (-not $QtDir) { $QtDir = $env:QTDIR }
if (-not $QtDir) { $QtDir = $env:QT_ROOT_DIR }
if (-not $QtDir) {
    $cmd = Get-Command qmake.exe -ErrorAction SilentlyContinue
    if (-not $cmd) { $cmd = Get-Command qmake6.exe -ErrorAction SilentlyContinue }
    if ($cmd) { $QtDir = Split-Path (Split-Path $cmd.Source) }
}
if (-not $QtDir) {
    foreach ($ver in (Newest "C:\Qt" "6.*")) {
        $kit = Newest $ver.FullName "mingw*_64" | Select-Object -First 1
        if ($kit -and (Test-Path (Join-Path $kit.FullName "bin\qmake.exe"))) { $QtDir = $kit.FullName; break }
    }
}
if (-not $QtDir) { Fail "Qt (mingw_64) not found. Pass -QtDir C:\Qt\6.x.y\mingw_64." }
$QtDir = (Resolve-Path $QtDir).Path
$qmake = Join-Path $QtDir "bin\qmake.exe"
if (-not (Test-Path $qmake)) { Fail "qmake not found at $qmake" }
$windeployqt = Join-Path $QtDir "bin\windeployqt.exe"
if (-not (Test-Path $windeployqt)) { Fail "windeployqt not found at $windeployqt" }
$QtRoot = Split-Path (Split-Path $QtDir)          # e.g. C:\Qt
Write-Host "   Qt:          $QtDir"
if ((Split-Path $QtDir -Leaf) -notlike "mingw*") {
    Write-Host "   Warnung: $QtDir ist kein MinGW-Kit / is not a MinGW kit" -ForegroundColor Yellow
}

if (-not $MingwDir) {
    $gpp = Get-Command g++.exe -ErrorAction SilentlyContinue
    if ($gpp) { $MingwDir = Split-Path $gpp.Source }
}
if (-not $MingwDir) {
    foreach ($base in @((Join-Path $QtRoot "Tools"), "C:\Qt\Tools")) {
        $m = Newest $base "mingw*_64" | Where-Object { Test-Path (Join-Path $_.FullName "bin\g++.exe") } | Select-Object -First 1
        if ($m) { $MingwDir = Join-Path $m.FullName "bin"; break }
    }
}
if (-not $MingwDir -or -not (Test-Path (Join-Path $MingwDir "g++.exe"))) {
    Fail "MinGW (g++.exe) not found. Install 'MinGW 13.1.0 64-bit' with the Qt Maintenance Tool or pass -MingwDir."
}
$MingwDir = (Resolve-Path $MingwDir).Path
$make = Join-Path $MingwDir "mingw32-make.exe"
if (-not (Test-Path $make)) { Fail "mingw32-make.exe not found in $MingwDir" }
# Qt and MinGW first in PATH so that windeployqt finds the matching runtime DLLs.
$env:PATH = "$(Join-Path $QtDir 'bin');$MingwDir;$env:PATH"
$gccVersion = (& (Join-Path $MingwDir "g++.exe") -dumpversion) | Select-Object -First 1
Write-Host "   MinGW:       $MingwDir (g++ $gccVersion)"
if (-not ($gccVersion -like "13*")) {
    Write-Host "   Warnung: erwartet wird MinGW 13 / MinGW 13 expected" -ForegroundColor Yellow
}

if (-not $IfwDir) { $IfwDir = $env:QTIFWDIR }
if (-not $IfwDir) {
    $candidates = @()
    foreach ($base in @($env:IQTA_TOOLS, (Join-Path $QtRoot "Tools"), "C:\Qt\Tools")) {
        if (-not $base) { continue }
        $candidates += Newest (Join-Path $base "QtInstallerFramework") "*" | ForEach-Object { Join-Path $_.FullName "bin" }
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
    $lzmaCandidates = @("C:\msys64\mingw64", "C:\msys64\ucrt64")
    foreach ($v in @($env:VCPKG_INSTALLATION_ROOT, $env:VCPKG_ROOT, "C:\vcpkg")) {
        if ($v) { $lzmaCandidates += Join-Path $v "installed\x64-mingw-dynamic" }
    }
    $LzmaDir = $lzmaCandidates | Where-Object { Test-Path (Join-Path $_ "include\lzma.h") } | Select-Object -First 1
}
if (-not $LzmaDir -or -not (Test-Path (Join-Path $LzmaDir "include\lzma.h"))) {
    Fail "liblzma not found. Install MSYS2 and run 'pacman -S mingw-w64-x86_64-xz', or pass -LzmaDir."
}
$LzmaDir = (Resolve-Path $LzmaDir).Path
$lzmaDll = Get-ChildItem -Path (Join-Path $LzmaDir "bin") -Filter "liblzma*.dll" -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $lzmaDll) { Fail "liblzma DLL not found in $(Join-Path $LzmaDir 'bin')" }
Write-Host "   liblzma:     $LzmaDir ($($lzmaDll.Name))"
# Copy only the liblzma files into a private folder. Pointing qmake at e.g. C:\msys64\mingw64 directly
# would also put MSYS2's own libstdc++/headers on the search path and mix two MinGW versions.
$LzmaStage = Join-Path $BuildDir "lzma"
if (Test-Path $LzmaStage) { Remove-Item -Recurse -Force $LzmaStage }
New-Item -ItemType Directory -Force -Path (Join-Path $LzmaStage "include"), (Join-Path $LzmaStage "lib"), (Join-Path $LzmaStage "bin") | Out-Null
Copy-Item (Join-Path $LzmaDir "include\lzma.h") (Join-Path $LzmaStage "include")
Copy-Item -Recurse (Join-Path $LzmaDir "include\lzma") (Join-Path $LzmaStage "include\lzma")
$importLib = @("liblzma.dll.a", "lzma.lib", "liblzma.a") | ForEach-Object { Join-Path $LzmaDir "lib\$_" } |
    Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $importLib) { Fail "liblzma import library (liblzma.dll.a) not found in $(Join-Path $LzmaDir 'lib')" }
Copy-Item $importLib (Join-Path $LzmaStage "lib\liblzma.dll.a")
Copy-Item $lzmaDll.FullName (Join-Path $LzmaStage "bin")
Write-Host "   make:        $make"
if (Get-Command sh.exe -ErrorAction SilentlyContinue) {
    Write-Host "   Warnung: sh.exe im PATH kann mingw32-make stören / sh.exe in PATH may confuse mingw32-make" -ForegroundColor Yellow
}

$proText = Get-Content (Join-Path $Root "src\app\app.pro") -Raw
if ($proText -match "(?m)^\s*VERSION\s*=\s*([0-9.]+)") { $Version = $Matches[1] } else { $Version = "0.0.0" }
Write-Host "   Version:     $Version"

# --- 2. build --------------------------------------------------------------------
Step "Bauen / building"
New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
Push-Location $BuildDir
try {
    Run $qmake @((Join-Path $Root "mbMediathek.pro"), "-spec", "win32-g++",
                 "CONFIG+=release", "CONFIG-=debug_and_release", "LZMA_DIR=$($LzmaStage -replace '\\','/')")
    Run $make @("-j$([Environment]::ProcessorCount)")
} finally { Pop-Location }

$exe = Join-Path $BuildDir "bin\mbMediathek.exe"
if (-not (Test-Path $exe)) { $exe = Get-ChildItem -Path $BuildDir -Recurse -Filter mbMediathek.exe | Select-Object -First 1 -ExpandProperty FullName }
if (-not $exe -or -not (Test-Path $exe)) { Fail "mbMediathek.exe was not built" }

# --- 3. tests --------------------------------------------------------------------
if (-not $SkipTests) {
    Step "Tests"
    $test = Get-ChildItem -Path (Join-Path $BuildDir "tests\tst_core") -Recurse -Filter tst_core.exe | Select-Object -First 1
    if ($test) {
        # liblzma next to the test instead of putting the whole MSYS2 bin folder into PATH
        Copy-Item $lzmaDll.FullName $test.DirectoryName -Force
        $env:QT_QPA_PLATFORM = "offscreen"
        & $test.FullName -o "-,txt"
        $rc = $LASTEXITCODE
        Remove-Item Env:QT_QPA_PLATFORM
        if ($rc -ne 0) { Fail "unit tests failed" }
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
