<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Base 内存、Core 生命周期与不可变值验收

2026-12-05，在 `feature/foundation-redesign` 的 `f43999a1` 上，用 Windows x64 MSVC Debug 共享库集中构建并运行 14 组 CTest，全部通过。

| 范围 | 本机观察 |
| --- | --- |
| Base 内存边界 | DLL 分配的块与嵌套 PMR 容器可由宿主释放。容器在不等价资源间移动赋值后仍使用目标资源，等价资源间移交的缓冲区可正确释放。覆盖键和值的分配器传播、过对齐分配和分配失败后重试。[跨 DLL 用例](../../tests/memory/pmr_boundary/host.cpp) |
| Core 生命周期 | 移动拥有句柄后，基类视图仍指向正确子对象，销毁时析构完整对象。内联擦除对象移动后换址，堆对象移交后地址稳定。Arena 内层回退后可复用其地址，外层值仍有效；测试只在有效期内解引用。8 个线程争用 3 字节预算，释放预留后用量归零，可再次预留全部额度。[存储用例](../../tests/core/foundation_storage/storage_test.cpp) · [Arena](https://github.com/synchronized/caors-core/blob/20a9f0b8/tests/core/arena/arena_resource_test.cpp) · [预算](https://github.com/synchronized/caors-core/blob/20a9f0b8/tests/core/resource_budget/resource_budget_test.cpp) |
| 不可变值 | 一批补丁的第六步遇到重复键时返回操作及路径位置，输入记录保留原值；成功批次的逆补丁恢复原根。自描述 JSON 与 MessagePack 保留值种类和身份，具名变换记录覆盖嵌套字段编辑、差异重放和原生恢复。[补丁](https://github.com/synchronized/caors-core/blob/7004b4da/tests/core/value/patch_test.cpp) · [JSON](../../tests/serialization/value/value_json_test.cpp) · [MessagePack](../../tests/serialization/messagepack/value_messagepack_test.cpp) · [变换记录](../../tests/serialization/math/math_record_test.cpp) |

## 旧 DOM 的仓内调用方

检查了公共头、实现、示例、测试和基准。旧 `meta/value/variant.h` 的两处引用均为检查退役头文件缺席的 `__has_include`；仓内已无旧可变值树调用方。各入口的去向如下。

- 普通 JSON 和 MessagePack 的 `parse` 返回 `value_result`，即 `result<core::value>`。需要保留类型身份时使用两种格式各自的自描述 `encode/decode`。[结果类型](../../include/caors/serialization/types.h) · [JSON](../../include/caors/serialization/json/value.h) · [MessagePack](../../include/caors/serialization/messagepack/value.h)
- 序列化基准按 Schema 解码后将不可变值交给冻结计划的 `restore_into`；部分测试名称、局部变量和诊断文字仍称其为 DOM。[基准调用方](../../benchmarks/serialization/serialization_bench.cpp)
- 原生 C++ 的 `std::variant` 继续由反射能力访问。可变 DOM 与旧迁移回调的删除已有[原实施记录](2026-12-01-foundation-value-serialization.md#2026-12-03-退役可变-dom-编辑接口)。

## 复验

在已初始化的 x64 MSVC 开发环境和已配置的 `windows-msvc-debug` 构建目录中执行：

```powershell
cmake --build build/windows-msvc-debug --target caors_pmr_boundary_test caors_memory_allocator_test caors_memory_pmr_test caors_memory_resource_policy_test caors_core_containers_test caors_core_foundation_storage_test caors_core_memory_block_test caors_core_arena_test caors_core_resource_budget_test caors_core_value_test caors_serialization_value_test caors_serialization_messagepack_test caors_serialization_core_test caors_serialization_math_test
ctest --test-dir build/windows-msvc-debug --output-on-failure --no-tests=error -R '^caors\.(memory\.(allocator|pmr|resource_policy|pmr_boundary)|core\.(arena|containers|foundation_storage|memory_block|resource_budget|value)|serialization\.(value|math|core|messagepack))$'
ctest --test-dir build/windows-msvc-debug --output-on-failure --no-tests=error --repeat until-fail:20 -j 2 -R '^caors\.(core\.resource_budget|memory\.pmr_boundary)$'
```

跨 DLL 和并发预算两组各额外运行 20 次，全部通过。本次范围为 Windows 共享库的三个专项；静态链接、Linux、Web 和 sanitizer 随版本验收另行复验。
