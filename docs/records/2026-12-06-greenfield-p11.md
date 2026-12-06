<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P11 虚拟内存尾部操作的部分失败

## 问题与环境

线性 `virtual_arena` 扩容时已有对象仍在使用，只有待提交的尾部可以交给操作系统改变权限。P11 核验系统调用返回错误后，哪些页还能访问，以及持有者能否整段释放。实验从 `7868390b` 建立，独立 CMake 工程位于[实验提交 d9c1952a](https://github.com/synchronized/caors-core/tree/d9c1952a/tests/prototypes/greenfield-p11)。[候选 VM 契约](../plans/greenfield/base-platform.md#35-虚拟内存p-vm)与 [Arena 设计](../plans/greenfield/memory-containers.md#6-arenam-arena)分别定义平台原语和分配策略。

| 平台 | 配置及结果 |
| --- | --- |
| Windows x64 | MSVC 19.41，Debug 和 Release 的 `platform.p11` 通过 |
| Linux x64 | Ubuntu 24.04，GCC 13.3 和 Clang 18.1 的 Release 分别通过。[定向运行](https://github.com/synchronized/caors-core/actions/runs/47655040846) |
| Web 单线程 | Emscripten 5.0.6 Release 与 Node，显式返回 `operation_not_supported`，所有者为空，测试通过 |

## 用例与观察

- Windows 和 Linux 保留三页，第一页写入哨兵。随后逐页提交或回收尾部两页，在第二次调用前注入失败。两次操作均留下权限不同的尾页。用 Windows `VirtualQuery` 和 Linux `/proc/self/maps` 独立读取映射权限。已有页的权限和值均保留，显式整段释放后首尾映射均消失。
- Linux 另用两段相邻且均由原型拥有的映射。尾页用只读文件建立共享映射，一次 `mprotect` 对两页申请读写返回 `EACCES`。查询显示第一页已可写，第二页仍不可访问。该用例构造了权限不同的后备映射，用于验证单次调用的失败语义。它没有测量普通匿名区域触发这类错误的概率。
- Linux 对锁定的尾页先撤销权限，再调用 `madvise(MADV_DONTNEED)`。丢弃失败时，该页已不可访问。解除锁定后再次回收成功。由此可见，错误发生在哪一步会影响调用方可做的操作。
- Windows 用非零长度请求 `MEM_RELEASE`，系统拒绝后仍能查到原映射。再以原始基址和零长度释放成功。两种本机后端均检查零长度保留失败、空所有者重复释放。[Windows 释放契约](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualfree)

## 复现

在实验提交上运行下列命令。Windows 的 Visual Studio generator 在构建、测试时分别传入 `--config Release`、`-C Release`。Web 用 `emcmake` 配置，CTest 通过 Node 执行。

```sh
cmake -S tests/prototypes/greenfield-p11 -B build/p11 -DCMAKE_BUILD_TYPE=Release
cmake --build build/p11
ctest --test-dir build/p11 --output-on-failure
```

## 任务内 PMR 容器验证

[实验提交 a8ca80c8](https://github.com/synchronized/caors-core/commit/a8ca80c8) 在同一 reservation 中构造一个任务资源，存量对象容器和临时字节容器均使用它。分别在追加和回收多个尾页时完成第一页操作，再注入失败。独立查询实际页权限，并验证以下行为：

- 超出预留容量的请求被拒绝，游标保持原位；随后临时容器仍能跨页增长，销毁后可以回收完整的空闲尾页。
- 扩容失败时，`vector::reserve` 报告 `std::bad_alloc`。扩容和 trim 两条部分失败路径均拒绝后续单字节分配与 trim。
- 存量容器的大小、容量、元素地址和值保持有效。元素仍可写，作用域结束时析构一次，随后整段释放。Web 仅验证显式不支持 VM。

在该提交上复验 Windows x64 MSVC Debug、Release 和 Web 单线程 Release 均通过。[Linux GCC 与 Clang 定向运行](https://github.com/synchronized/caors-core/actions/runs/47659925476)的两项 Release 用例均通过。

游戏侧采用的行为维护在 [Arena 设计](../plans/greenfield/memory-containers.md#6-arenam-arena)。原型只覆盖上述分配和尾页场景。后续生产实现及释放错误的专项验证见[开发计划](../plans/greenfield-architecture.md#第一批基础模块改动)。macOS 尚无原生后端，恢复条件为增加并验证对应的页权限与丢弃操作，不阻塞 Windows、Linux 和 Web 降级验收。本次未测量性能。

## 生产接口验证

[实现 PR #69](https://github.com/synchronized/caors-core/pull/69) 的 `3d08ff3c` 在 Windows x64 MSVC 19.41 共享 Release 通过 `caors.platform.system`、`caors.platform.virtual_memory_failure` 和 `caors.memory.virtual_arena`。独立消费者通过安装包创建区域、为 PMR 容器分配、回收空闲页并显式释放。Emscripten 5.0.6 静态 Release 采用项目 preset 的异常配置，Node 上的 `caors.web.protocol` 通过，覆盖两个公开预留入口的降级行为。

释放失败探针将生产所有权实现链接到可控的测试后端，检查显式释放返回系统错误、保留地址与大小、重试成功，以及析构失败时标准错误只出现一次带基址、大小和错误码的诊断，进程正常结束。Windows Debug 也通过该探针。Linux 的 arena 用例在独占的预留区中构造只读尾页，从公开接口触发真实的跨页提交失败，并检查存量容器仍可访问及析构。释放失败使用注入验证，本次未测量性能。

同一代码提交的 [Linux 六项矩阵](https://github.com/synchronized/caors-core/actions/runs/47663396369)和 [Windows 四项矩阵](https://github.com/synchronized/caors-core/actions/runs/47663397467)全部通过。Linux 覆盖 GCC、Clang 的静态与共享 Release，以及 Clang ASan 和 UBSan。Windows 覆盖 MSVC、clang-cl 的静态与共享 Release。PR 在此之后的 `1aab2003` 仅更新变更记录和用法文档，文档中的任务示例已使用本机安装包编译运行。
