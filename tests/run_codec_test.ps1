# SPDX-License-Identifier: MIT
# Reuse installed MSVC; keep every generated file on the approved volume.
. F:\ESP32Platform\src\esp32-platform\scripts\Enter-Project.ps1
$codecRoot = Split-Path -Parent $PSScriptRoot
$codecOutput = Join-Path 'F:\ESP32Platform\audit\host-tests' ((Get-Date -Format 'yyyyMMdd-HHmmss') + '-deck-codec')
New-Item -ItemType Directory -Path $codecOutput -Force | Out-Null
$vswhere = 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) { throw 'Existing MSVC discovery tool not found; no compiler was installed.' }
$compiler = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'VC\Tools\MSVC\**\bin\Hostx64\x64\cl.exe' | Select-Object -First 1
if (-not $compiler) { throw 'Existing MSVC compiler not found; no compiler was installed.' }
$msvcRoot = (Get-Item -LiteralPath $compiler).Directory.Parent.Parent.Parent.FullName
$sdkRoot = 'C:\Program Files (x86)\Windows Kits\10'
$sdkVersion = Get-ChildItem -LiteralPath (Join-Path $sdkRoot 'Include') -Directory |
    Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'ucrt\assert.h') } |
    Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty Name
if (-not $sdkVersion) { throw 'Existing Windows SDK not found; no SDK was installed.' }
$oldInclude = $env:INCLUDE
$oldLib = $env:LIB
Push-Location -LiteralPath $codecRoot
try {
    $env:INCLUDE = "$msvcRoot\include;$sdkRoot\Include\$sdkVersion\ucrt;$sdkRoot\Include\$sdkVersion\shared;$sdkRoot\Include\$sdkVersion\um"
    $env:LIB = "$msvcRoot\lib\x64;$sdkRoot\Lib\$sdkVersion\ucrt\x64;$sdkRoot\Lib\$sdkVersion\um\x64"
    & $compiler /nologo /std:c++14 /EHsc /W4 /WX /Iinclude "/Fo$codecOutput\deck_codec_test.obj" "/Fe$codecOutput\deck_codec_test.exe" "/Fd$codecOutput\deck_codec_test.pdb" tests/deck_codec_test.cpp /link /INCREMENTAL:NO *> "$codecOutput\build.log"
    $buildExit = $LASTEXITCODE
    $testExit = $null
    if ($buildExit -eq 0) {
        & "$codecOutput\deck_codec_test.exe" *> "$codecOutput\run.log"
        $testExit = $LASTEXITCODE
    }
    [ordered]@{ compiler = $compiler; sdk = $sdkVersion; standard = 'C++14'; warnings = 'W4 WX'; build_exit = $buildExit; run_exit = $testExit; hardware_tested = $false } |
        ConvertTo-Json | Set-Content -LiteralPath "$codecOutput\result.json"
    if ($buildExit -ne 0 -or $testExit -ne 0) { throw "Codec host check failed; inspect $codecOutput" }
    Write-Output "Codec host checks passed. Audit: $codecOutput"
} finally {
    $env:INCLUDE = $oldInclude
    $env:LIB = $oldLib
    Pop-Location
}
