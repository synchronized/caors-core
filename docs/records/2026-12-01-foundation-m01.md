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
其他使用旧分配器的消费者仍待迁移。字符串驻留热路径待迁移完成后按[同机基线](../../benchmarks/results/2026-11-30-windows-msvc-string-name.md)复测。

## 生产标签与跨标签释放

Tag0 与具名标签共用固定堆。登记表拥有名称，标签编号及 PMR 地址保留到进程结束；登记表自身使用原生资源以避免递归。
PMR 头保存原标签指针，释放时按调用方给回的大小与对齐定位分配块，统计只计请求载荷。
进程资源的等价判断基于本 Runtime 已发布的资源地址，跨标签比较成本随已登记标签数变化。默认标签与自身的比较不需要扫描。

字符串驻留使用 `caors.string_name`。库内的节点与长文本共用该标签，消费者可按名称查询余额。
跨 DLL 用例由生产者按名取得资源，宿主在两个等价标签之间交换容器并核对原标签余额。
另有跨线程过对齐释放、零字节和溢出失败用例；阶段运行后再记录实测统计值。

本机 MSVC 共享 Debug 全工程及静态 Debug 的字符串驻留目标已编译链接。两个配置分别安装到全新前缀后，独立消费者均能从安装头登记标签、编译统计查询并链接。共享消费者导入 CAORS 的标签与资源符号，静态消费者未导入 caors.dll。clang-cl 以 /GR- 对标签实现执行 C++20 语法编译通过。上述结果均为编译或产物检查。

## 显式原生身份进入 Runtime

Base 提供共享键、可选 GUID 与 ABI 修订号的登记。指针及 pair 依次登记组成类型，成员冲突会传至外层查询。Meta 与 Base 共用类型表及编号序列，能力编号由独立表管理。键索引、编号反查和 GUID 索引在同一锁内提交，跨 DLL 夹具已改为直接链接 CAORS。登记失败注入、并发首次登记、成员冲突及退出顺序均已有对应测试源码。

本机 Windows x64、MSVC 共享 Debug 编译链接宿主、两个 DLL 和两项退出夹具；静态 Debug 编译链接两项退出夹具。两个配置均安装到新前缀，独立消费者从安装头调用 Base 并比较 Meta 编号，编译链接通过。clang-cl 以 C++20、关闭 RTTI 语法编译跨库调用方和基准程序；Base 登记实现另以关闭 RTTI 及异常编译通过。

本轮只做编译链接。并发行为、失败回滚、跨 DLL 的实际编号和退出回调待阶段运行；身份登记规模测量沿用[既有同机基线](../../benchmarks/results/2026-11-30-windows-msvc-native-identity.md)。迁移期保留 Meta 对未声明类型的旧入口。
