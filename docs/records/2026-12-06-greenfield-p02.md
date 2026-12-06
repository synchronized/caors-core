<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P02 嵌套标准 PMR 字符串的资源归属

插件把对象放入私有堆后，嵌套成员仍需选择相应资源。[P02 实验分支提交 6f395bf8](https://github.com/synchronized/caors-core/commit/6f395bf8) 以 v0.9.0 的 `7868390b` 为基线，同时构建现有分配器与一个候选。候选允许 CAORS allocator 转换为持有同一资源的标准 PMR allocator，沿用已有的 C++20 allocator-aware construct。此转换只在实验目标启用。

用单独计量的 A、B、标准 PMR 默认资源 D 运行，字符串长 256 字符。每例检查元素的分配器，默认构造的混合场景还检查 D 实际收到的申请。所有对象销毁后检查三处存活字节均为零。

| 操作 | v0.9.0 | 候选 |
| --- | --- | --- |
| CAORS vector 装 CAORS string，或标准 PMR vector 装标准 PMR string，外层用 A | 字符串用 A | 字符串用 A |
| CAORS vector 装标准 PMR string，外层用 A，构造元素时仅传长度和值 | 字符串用 D | 字符串用 A |
| 将上一行容器复制构造到指定的 B | 字符串用 D | 字符串用 B |
| 源容器及其中字符串都用 A，将容器显式移动构造到不等价的 B | 外层用 B，字符串保留 A 的原缓冲区 | 外层和字符串都用 B，字符串重新取得缓冲区 |

Windows MSVC 19.41 /MD、/MT Release 与 [Linux GCC 14、Clang 18](https://github.com/synchronized/caors-core/actions/runs/47621045917) 每组通过 2 个对照目标。复现可从实验工作树配置 `tests/prototypes/greenfield-p02` 为独立 CMake 工程，构建 Release 并运行 CTest。

待评审的是混用两套分配器时的公开契约。建议 CAORS 外层容器自动把资源传给使用标准 PMR 分配器的嵌套元素。这样跨不等价资源移动后，示例中的字符串也随外层转移。旧写法 `emplace_back(256, 'm', &a)` 显式指定元素资源，启用传播后须改为 `emplace_back(256, 'm')`，由外层提供分配器。刻意为个别元素绑定独立资源的调用方需要保留独立的所有权与寿命设计。

本轮覆盖 CAORS 外层向标准 PMR 字符串的方向。待契约确定后，P02 继续复验容器传播矩阵、用户自定义 allocator-aware 类型、合法交换与拒绝不等价交换、扩容失败及 move-only 元素。候选的泛型隐式转换对其他重载的影响仍需核查，评审语义时可单独选择实现方式。
