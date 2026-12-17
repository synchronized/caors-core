# SPDX-License-Identifier: MIT
# Copyright (c) 2026 CAORS contributors

$ErrorActionPreference = 'Stop'
$test = 'tests/async/runtime/frame_resource_test.cpp'
$header = 'include/caors/async/task.h'
$original = [IO.File]::ReadAllText($header)
$failed = @()
function Invoke-FrameCheck([string]$Label) {
    Write-Output "CHECK: $Label"
    cmake --build --preset $env:PRESET --target caors_async_runtime_test
    if ($LASTEXITCODE) { throw '构建失败' }
    $obj = "build/$env:PRESET/tests/CMakeFiles/caors_async_runtime_test.dir/async/runtime/frame_resource_test.cpp.obj"
    dumpbin /disasm /relocations $obj | Select-String '(^\?dtor.*with_parameter|REL32 .*deallocate_frame)' -Context 0,7 | Select-Object -First 6
    ctest --preset $env:PRESET -R '^caors[.]async[.]runtime$' --repeat until-fail:3 --no-tests=error --output-on-failure
    if ($LASTEXITCODE) { $script:failed += $Label }
}
Invoke-FrameCheck 'original'
$env:PYTHONUTF8 = '1'
$env:PYTHONDONTWRITEBYTECODE = '1'
cmake -E touch $test
Invoke-FrameCheck 'utf8'
Remove-Item Env:PYTHONUTF8,Env:PYTHONDONTWRITEBYTECODE
foreach ($flags in @('/Ob1','/Od','/O2')) {
    $env:_CL_ = $flags
    cmake -E touch $test
    Invoke-FrameCheck $flags
}
Remove-Item Env:_CL_
try {
    [IO.File]::WriteAllText($header, $original.Replace('operator delete(void* ptr)', 'operator delete(void* ptr, std::size_t)'))
    Invoke-FrameCheck 'sized-delete'
} finally {
    [IO.File]::WriteAllText($header, $original)
}
Write-Output "FAILED CASES: $failed"
if ($failed.Count) { exit 1 }
