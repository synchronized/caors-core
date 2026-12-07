<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P02 插件私有堆与嵌套容器传播

## 跨体系自动传播对照

插件把对象放入私有堆后，嵌套成员仍需选择相应资源。[P02 实验分支提交 6f395bf8](https://github.com/synchronized/caors-core/commit/6f395bf8) 以 v0.9.0 的 `7868390b` 为基线，同时构建现有分配器与一个候选。候选允许 CAORS allocator 转换为持有同一资源的标准 PMR allocator，沿用已有的 C++20 allocator-aware construct。此转换只在实验目标启用。

用单独计量的 A、B、标准 PMR 默认资源 D 运行，字符串长 256 字符。每例检查元素的分配器，默认构造的混合场景还检查 D 实际收到的申请。所有对象销毁后检查三处存活字节均为零。

| 操作 | v0.9.0 | 候选 |
| --- | --- | --- |
| CAORS vector 装 CAORS string，或标准 PMR vector 装标准 PMR string，外层用 A | 字符串用 A | 字符串用 A |
| CAORS vector 装标准 PMR string，外层用 A，构造元素时仅传长度和值 | 字符串用 D | 字符串用 A |
| 将上一行容器复制构造到指定的 B | 字符串用 D | 字符串用 B |
| 源容器及其中字符串都用 A，将容器显式移动构造到不等价的 B | 外层用 B，字符串保留 A 的原缓冲区 | 外层和字符串都用 B，字符串重新取得缓冲区 |

Windows MSVC 19.41 /MD、/MT Release 与 [Linux GCC 14、Clang 18](https://github.com/synchronized/caors-core/actions/runs/47621045917) 每组通过 2 个对照目标。复现可从实验工作树配置 `tests/prototypes/greenfield-p02` 为独立 CMake 工程，构建 Release 并运行 CTest。

该候选会改变显式传入元素资源的写法，以及跨资源移动后字符串的归属。评审后选用[同体系传播契约](../plans/greenfield/memory-containers.md#10-allocator-与容器传播c-alloc)。上表保留备选方案的实验结果。

## 推荐组合与失败路径

[实验提交 6a71b9a2](https://github.com/synchronized/caors-core/commit/6a71b9a2) 移除了候选隐式转换，分配器公共头与 v0.9.0 基线相同。宿主调用独立编译的插件，在插件内部用两个固定后备区模拟私有堆，每次释放核对地址、字节数及对齐。每个堆销毁时都检查分配已全部归还。

| 验证 | 结果 |
| --- | --- |
| CAORS vector/string、标准 PMR vector/string | 两种组合都用外层资源构造长字符串。普通复制选择各自默认资源，指定资源复制、移动及赋值都保留预期资源。跨不等价资源移动构造后，销毁源堆，目标容器及字符缓冲区仍在目标堆，内容可读。 |
| 等价与不等价交换 | 两个视图借用同一后备区时，交换保留双方分配器，另一视图可配对释放原缓冲区。元素仍可借用创建它的视图，该视图须活过元素。检查函数对不等价资源返回失败，双方保持原值。 |
| 映射与用户元素 | map 节点的长字符串键和用户元素内的 vector 均从插件私有堆取得存储。用户构造函数在成员分配后抛出，旧元素保留，同键重试成功。 |
| 内联存储与扩容 | small_vector 从内联转向堆时模拟分配失败，原字符串和值保留，重试后数组和字符缓冲区均属于源堆。另一例把只可移动的元素跨资源移入目标堆。 |

Windows MSVC 19.41 x64 的 /MD Release、/MT Release 与 Debug 配置各通过 5 项测试。[Linux GCC 14 和 Clang 18 Release，以及 Clang 18 Debug ASan/UBSan](https://github.com/synchronized/caors-core/actions/runs/47623719913) 各通过 5 项。实验的 CMake 源目录仍为 `tests/prototypes/greenfield-p02`。

P02 的同体系传播原型验收通过。实验的检查函数用于验证交换前置条件，公共 API 的命名随模块实现确定。这里验证的是资源寿命与异常行为，插件动态卸载由 P04 验证。
