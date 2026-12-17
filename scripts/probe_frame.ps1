# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

$ErrorActionPreference = "Stop"
$failed = $false
foreach ($opt in @('/O2', '/Od')) {
    cl.exe /nologo /std:c++20 /EHsc /MD /utf-8 $opt /Fobuild/frame_probe.obj /Febuild/frame_probe.exe scripts/probes/frame_cleanup.cpp
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    Write-Output "frame probe $opt"
    foreach ($fill in @('0','255')) {
        $env:FRAME_FILL = $fill
        Write-Output "fill $fill"
        & .\build\frame_probe.exe
        if ($LASTEXITCODE) { $failed = $true }
    }
}
if ($failed) { exit 1 }
