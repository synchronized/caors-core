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

## 待评审的游戏侧取舍

建议首版只在完整空闲尾页上扩容或回收。提交全部成功后才推进分配游标。若系统可能已改变部分尾页，返回错误，停止该 arena 的后续分配及页操作。调用方仍可使用和析构原有对象，等借用结束再整段释放。参数校验失败发生在系统调用前，不需要停用 arena。游戏侧只需处理本次申请失败，后续新分配可由宿主转交另一个 arena。

另一种需求是在同一 reservation 内绕过损坏范围继续分配。这要求记录或重新确认页状态，并维护恢复、重试与复用规则。当前原型只验证权限、内容和释放行为。两种策略的开销、生产接口的边界校验及析构时系统拒绝释放的处置尚待实现和验收。macOS 需要原生后端与运行环境才能验收。本次没有性能结论。
