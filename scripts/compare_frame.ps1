# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

$ErrorActionPreference = 'Stop'
$test = 'tests/async/runtime/frame_resource_test.cpp'
$original = [IO.File]::ReadAllText($test)
$failed = @()
try {
    $probe = $original.Replace('#include <catch2/catch_all.hpp>', "#include <catch2/catch_all.hpp>`n#include <cstring>`n#include <cstdlib>")
    $probe = $probe.Replace('    size = bytes;', '    if (auto* fill = std::getenv("FRAME_FILL"))
      std::memset(block, std::atoi(fill), bytes);
    size = bytes;')
    [IO.File]::WriteAllText($test, $probe)
    cmake --build --preset $env:PRESET --target caors_async_runtime_test
    if ($LASTEXITCODE) { throw '构建失败' }
    $obj = "build/$env:PRESET/tests/CMakeFiles/caors_async_runtime_test.dir/async/runtime/frame_resource_test.cpp.obj"
    dumpbin /disasm $obj | Select-String '^\?dtor.*with_parameter|^\?with_parameter@' -Context 0,58
    foreach ($fill in @('0','255','0','255')) {
        $env:FRAME_FILL = $fill
        Write-Output "CHECK: fill $fill"
        ctest --preset $env:PRESET -R '^caors[.]async[.]runtime$' --no-tests=error --output-on-failure
        if ($LASTEXITCODE) { $failed += $fill }
    }
} finally {
    [IO.File]::WriteAllText($test, $original)
}
Write-Output "FAILED CASES: $failed"
if ($failed.Count) { exit 1 }
