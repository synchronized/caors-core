<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P13 槽位句柄与内存池基线

## 问题与结果

两个同类型的 `slot_map` 都可能交出槽 0、第 1 代的句柄。场景卸载后在同一地址构造新容器，也会重现同样的槽与代。容器域用于区分这些情况。对照实验让两个容器都使用手填编号 7，B 接受了 A 的句柄并返回 B 的对象。改为由宿主和插件共享的 Runtime 为每个容器取一个编号后，跨容器查询和擦除均被拒绝。在原地址重建容器时，旧句柄同样失效。[实验提交 0e36871f](https://github.com/synchronized/caors-core/tree/0e36871f/tests/prototypes/greenfield-p13)

| 场景 | 原型观察 |
| --- | --- |
| 擦除中间元素 | 末元素移到空位，原句柄仍能找到它，被擦除对象的句柄失效 |
| 槽位反复复用 | 用 8 位代数跑完 255 代，槽位耗尽后退出空闲链，255 个旧句柄全部被拒绝 |
| 清空与移动构造 | 清空后再插入，旧句柄失效；移动后原句柄只在目标容器有效 |
| 稠密存储与异常 | 原型要求元素可无异常移动构造、移动赋值及析构，拒绝可能在移动时抛出的类型。128 字节对齐的载荷在扩容后仍正确对齐 |
| 插入中途失败 | 分别注入槽表与稠密数组的首次分配失败、已有对象时扩容失败，以及复用槽时的元素构造异常。已有句柄仍有效，重试成功，资源最终归还 |

标准布局采用 64 位域、32 位槽及 32 位代数。在 Windows x64 和 Web wasm32 的本次构建中，每个句柄为 16 字节。自动取号只发生在构造容器时，查询和擦除只读取本容器数据。移动构造转交域，源对象仅保留空态。本次没有测量吞吐或缓存成本。

## 复现与范围

从 `7868390b` 建立 `feature/greenfield-p13`，独立配置 `tests/prototypes/greenfield-p13`。例如在 Linux 运行：

```sh
cmake -S tests/prototypes/greenfield-p13 -B build/p13 -DCMAKE_BUILD_TYPE=Release
cmake --build build/p13
ctest --test-dir build/p13 -V
```

Windows MSVC 19.41 的 Debug、Release，以及 Linux GCC、Clang Release，均通过宿主与独立共享库的用例。Windows Debug 迭代器代理会在容器构造时申请内存，因此故障注入以插入操作开始前的分配计数为基准。Emscripten 5.0.6 单线程静态 Release 开启异常，Node 上通过同组句柄用例，模块使用静态链接。动态加载器卸载后重新建立整个 Runtime 的情形未覆盖，句柄寿命限于该 Runtime 实例。[Linux 定向运行](https://github.com/synchronized/caors-core/actions/runs/47668043098)

内存池沿用现有实现作对照。在 `1aab2003` 的 Windows MSVC 共享 Release 上重跑 `caors.memory.resource_policy` 和 `caors.memory.size_class_pool`，两项通过。覆盖块复用、分级及过对齐分配、上游失败和整池释放。该基线的固定块池共用一条空闲链；部分对象存活时归还全空 slab 的结果见下文正式实现。[固定块池实现](../../src/caors/memory/fixed_block_pool.cpp)

## 正式实现

[实现 PR #70](https://github.com/synchronized/caors-core/pull/70) 在 `feature/slot-map-pool-trim` 的 `4db2df48` 落实[容器设计](../plans/greenfield/memory-containers.md)。宿主及共享库分别从空表插入首个元素，后者拒绝前者的句柄。覆盖同址重建、移动源复用、分配及构造失败、过对齐和元素构造使用指定资源。生产代数的边界单测直接验证最大值退休；完整的多代复用循环使用前述 8 位原型。域取号以 64 位单调计数实现；全域空间用尽调用 Runtime 的 fatal 路径，防止回绕。本次未实际跑到全域耗尽。

固定块池在 4 个 chunk 中交错归还 6 个块，`trim()` 恰好归还 2 个全空 chunk。余下两个活跃对象的内容与地址保持有效，部分空闲的 chunk 可继续分配。固定块池不向上游为整理申请存储；对分级池另验证归还的字节数及超范围直配的存储仍可访问和配对释放。

Windows x64 MSVC 19.41 共享 Release 的槽位句柄、共享库边界、池回收及两组既有池回归共 5 项 CTest 通过。Emscripten 5.0.6 单线程静态 Release 的 `caors.web.protocol` 通过；Web 覆盖静态宿主的句柄和池回收。

Windows MSVC Debug 的句柄、跨共享库误用和回收共 3 项 CTest 通过。另从 Windows Release 安装包构建独立消费者，8 个线程各自构造一张表并取得首个句柄，结果两两不同。固定块池压力检查以 130013 为随机种子，在 337 个位置中进行 1000 轮分配、归还和整理，每轮 100 次随机操作。逐轮核对存量数据、使用量、可用量、回收数量与整理期间上游申请次数，最终上游活跃字节为零。另向两种池的上游分别注入第 1、2 次分配失败，覆盖 chunk 元数据和载荷申请。失败时上游无活跃分配，随后重试成功。在上游下一次分配将失败的条件下，trim 仍成功归还全空 chunk，分配故障点未被触发。这些检查只验证正确性。

2026-12-07 本地集成复验组合 PR #68 `1e5d986b`、#69 `1aab2003`、#70 `91da8c59`，仅在 CHANGELOG 同时插入未发布条目处保留双方说明。Windows MSVC 共享 Release 的 result、系统信息、VM 释放失败、virtual arena、slot map、跨库句柄及 pool trim 共 7 项 CTest 通过。从组合后的安装包构建独立消费者，以 virtual arena 为 slot map 的上游；销毁旧表后重置与 trim，重建的表拒绝旧句柄，任务结束时可整段释放。此验证在本地临时集成工作树完成。

`4db2df48` 的 [Linux 常规矩阵](https://github.com/synchronized/caors-core/actions/runs/47669684563) 6/6 通过，覆盖 GCC、Clang、ASan 与 UBSan；[Windows 常规矩阵](https://github.com/synchronized/caors-core/actions/runs/47669684621) 4/4 通过，覆盖 MSVC、clang-cl 的静态与共享构建。PR 头 `91da8c59` 仅移动参考文档章节并调整两处 C++ 换行。P13 的句柄和全空 slab 回收项均取得正式实现的验证证据。
