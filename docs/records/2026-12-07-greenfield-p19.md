<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P19 名称驻留预算与 GUID 取熵失败

## 验证结果

GUID 实验直接编译基线 `7868390b` 的 `src/caors/base/guid.cpp`。验证 DNS 命名空间的 16 字节顺序、大写输入和小写输出、UUIDv5 标准向量，以及系统熵生成的 UUIDv4 版本位和 variant 位。在 Linux 链接时截获 `getentropy`，先写入 8 字节再返回错误。生产 `guid::v4()` 返回空值，恢复真实熵源后可再次生成有效值。[实验代码 b6accccc](https://github.com/synchronized/caors-core/tree/b6accccc/tests/prototypes/greenfield-p19)

名称表实验沿用现有实现的节点存储、完整字节比较和互斥锁。在独立表上增加条数与文本字节两项预算，所有键强制使用相同哈希。名称视图借用表内存储，表必须活过读者。

| 场景 | 实际结果 |
| --- | --- |
| 含零字节的两个名字 | 三字节的 `x\0a` 和 `x\0b` 得到不同条目，分别计费 |
| 字节预算恰好用完 | 新名称被拒；重复登记返回原地址。零条目、零字节额度仍可取得空名称 |
| 多线程首次登记与扩容 | 8 个线程取得同一名称地址，各自加入 64 个不同名称。扩容期间可读取原始视图 |
| 并发争最后一个名额 | 8 个线程同步发起请求，恰有一个新名称成功 |
| 节点或长文本分配失败 | 按分配次序注入异常，已有条目保持稳定；剩余额度可完整用于另一个等长名称 |

字节只累计成功发布的文本长度；节点、哈希桶与分配器开销需用内存统计观察。正式 `string_name` 仍使用共享表，此次只验证预算算法。真实项目的默认额度、插件与存档是否共用额度仍需决定。正式 API 接入后应复验注册与加载错误能传回调用方；该项阻塞生产验收。

## 复现与边界

在 `feature/greenfield-p19` 的实验提交运行：

```sh
cmake -S tests/prototypes/greenfield-p19 -B build/p19 -DCMAKE_BUILD_TYPE=Release
cmake --build build/p19
ctest --test-dir build/p19 --output-on-failure --repeat until-fail:8
```

Windows x64（MSVC 19.41 Debug、Release）与 Linux x64（GCC、Clang Release）各重复 8 轮，两个用例均通过。Web wasm32 单线程 Release 在 Node 中通过 GUID、碰撞、预算及分配失败用例。系统熵故障注入仅覆盖 Linux，Windows 和 Web 使用真实熵源验证成功路径。并发证据限于原生平台；本次未测性能和实际游戏名称数量。上述范围支持评审预算策略。[Linux 定向运行](https://github.com/synchronized/caors-core/actions/runs/47672197695)

## 生产接入

[PR #72](https://github.com/synchronized/caors-core/pull/72) 将操作系统取熵归入 Platform，UUIDv4 的位设置保留在 Identity 实现。零长度请求直接成功，非空区间在每段均成功后才交付。Linux 的独立测试按顺序注入中断、首段成功与第二段 I/O 错误，再验证恢复后填满 513 字节。Web 另验证宿主写入一个字节后抛错的路径。名称预算与 GUID 错误入口的评审建议见[开发计划](../plans/greenfield-architecture.md#基础模块已确认契约)。

Windows 与 Web 在生产提交 `2f06451d` 上通过常规检查。Linux 的首次检查发现独立故障用例缺少 ASan 编译和链接配置，`7d842644` 补齐后六组全部通过。[Linux](https://github.com/synchronized/caors-core/actions/runs/47674001841) · [Windows](https://github.com/synchronized/caors-core/actions/runs/47673335659) · [Web](https://github.com/synchronized/caors-core/actions/runs/47673334540)
