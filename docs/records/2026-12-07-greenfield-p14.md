<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P14 对象所有权与缓冲冻结

## 基线与差异

对照 `7868390b`，Core 的既有测试使用偏移地址的第二基类视图访问 128 字节对齐的派生对象。移动转交完整对象，最终每个完整对象析构一次；构造抛错时归还分配。小对象内联移动后地址改变；堆对象移动保留原地址。空回调通过独立进程验证终止诊断。[对象测试](../../tests/core/foundation_storage/storage_test.cpp) · [擦除存储测试](../../tests/core/foundation_storage/erased_storage_test.cpp)

基线的 `byte_buffer::freeze()` 只转交长期堆的原块。即使经 `data()` 或可写视图取过地址，冻结结果也指向这块内存，调用者需要自行约束旧借用。JSON 的 Base64 解码和 MessagePack 输出则使用各自私有的缓冲做追加写入，能够直接转交。

[实现 PR #71](https://github.com/synchronized/caors-core/pull/71) 在当前分配上记录可写借用。移动带走标记，清空长度保留标记，换块后重新开始记录。冻结已借出的块时先把有效内容复制到长期堆；新副本建立后才释放原块。冻结后旧视图失效。纯追加写入的长期堆缓冲可直接转交，切片继续共享冻结结果。外部临时资源可通过显式复制发布。

## 验证与边界

Windows x64 MSVC 19.41 共享 Release 上运行 `caors.core.foundation_storage`、`caors.config.fatal`、`caors.core.value` 与 `caors.serialization.value`，四组通过。新增回归验证指针、视图、下标引用与两个迭代器入口；保留借用后先移动、清空并重填，再冻结，结果保留写入内容且位于另一块内存。扩容换块后，未再借出可写地址时，冻结结果与新块同址。测试只在旧借用有效期间写入。

该分支的常规检查均已通过。[Linux](https://github.com/synchronized/caors-core/actions/runs/47672839787) · [Windows](https://github.com/synchronized/caors-core/actions/runs/47672839908) · [Web](https://github.com/synchronized/caors-core/actions/runs/47672840259)

本次验证覆盖冻结别名与对象存储的行为。现有 `owned_object<Base>` 在构建完整对象时保存实际类型编号。序列化通过 Meta 读取这个编号与完整地址，以保存派生类型，即使基类析构函数不是虚函数。[Meta 访问入口](../../include/caors/meta/cap/owned_object/model.h) · [真实存档用例](../../tests/serialization/value/owned_object_test.cpp)

Core 的候选依赖表将所有权放在 Base 与 Memory 之上。是否对 `owned_object` 单独保留 Identity 依赖，影响组件独立消费与游戏侧多态工厂入口，仍待阶段评审。该项阻塞所有权模块归位；冻结行为可单独验收。本次未测冻结耗时。
