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

内存池沿用现有实现作对照。在 `1aab2003` 的 Windows MSVC 共享 Release 上重跑 `caors.memory.resource_policy` 和 `caors.memory.size_class_pool`，两项通过。覆盖块复用、分级及过对齐分配、上游失败和整池释放。固定块池目前共用一条空闲链。保留一部分活跃对象时单独归还全空 slab 尚未验证，须在支持逐 slab 回收的实现上复验，阻塞 P13 的 Pool 子项收口。[固定块池实现](../../src/caors/memory/fixed_block_pool.cpp)

## 待评审

建议首版由同一个 Runtime 自动为容器取号，游戏无需维护跨场景的唯一编号；句柄仅在当前进程的该 Runtime 生命周期内使用。标准代数用尽后退休槽位。原型的移动赋值、并发修改与跨进程持久化均未作为支持能力。公开 API 和元素类型限制将在[容器设计](../plans/greenfield/memory-containers.md)定案后实施。
