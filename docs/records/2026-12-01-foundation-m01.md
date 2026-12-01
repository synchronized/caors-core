<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Foundation M01 实施记录

## 固定 PMR 与容器分配器

首批从 `b14c0cbd` 的 P02 原型迁入 Base 公共接口。固定资源由 CAORS Runtime 导出，分配和释放走系统 new/delete PMR。
字符串驻留表首先采用该资源；节点自身拥有文本并缓存内容哈希，重排哈希桶后仍可通过已有名称取回原地址。

Windows x64、MSVC 19.41、共享 Debug 严格警告下，全工程编译链接通过。
[跨库生产者](../../tests/memory/pmr_boundary/producer.cpp)和[宿主](../../tests/memory/pmr_boundary/host.cpp)均链接同一个 CAORS。
夹具覆盖 DLL 中默认创建的嵌套容器、宿主显式资源、分配失败及资源等价时的交换。
本机构建安装到全新前缀后，独立消费者通过 `find_package(caors)` 使用新头并链接成功。

阶段运行须复验 `caors.memory.pmr_boundary` 和字符串驻留增长、嵌入空字节、透明查询及退出用例。
生产标签登记、分配归属和其他旧分配器消费者仍待迁移。字符串驻留热路径待迁移完成后按[同机基线](../../benchmarks/results/2026-11-30-windows-msvc-string-name.md)复测。
