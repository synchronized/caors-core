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

## 普通堆分配与对象析构

普通堆在原标签之外保存请求大小及对齐，支持仅凭原始指针归还完整分配。标准 PMR 继续使用紧凑的单指针头，两种入口共用计数和系统后端。类型化构造通过 RAII 保护尚未交付的存储。新增用例覆盖零字节、过对齐、溢出、非法对齐、构造抛出和析构，以及生产者 DLL 分配后由宿主线程释放的归属统计。

Windows x64 MSVC 共享 Debug 全工程、静态 Debug 内存后端和身份退出目标编译链接通过；两种安装包均通过独立消费者的编译链接。PE 导入表显示两个身份 DLL 均从 caors.dll 导入生产登记函数，普通堆生产者与宿主分别导入 Base 分配与释放函数。clang-cl 对普通堆实现关闭异常及 RTTI 的语法编译通过。

阶段运行时复验 `caors_memory_backend_test` 普通堆用例和 `caors.memory.pmr_boundary`，并检查释放后的原标签余额。迁移完成后的性能复测继续使用既有环境。

## Result 互斥存储与调用方迁移

以 `76c81699` 为起点，使用 C++20 的 `std::variant` 实现值和错误的互斥生命周期，沿用 `caors::result` 及原有包含路径。赋值切换分支时按类型的无异常移动能力暂存新值或保留旧分支。序列化的 JSON、DOM、MessagePack、内置和自定义 codec，以及 Math/Object 适配均按分支构造。MessagePack 的失败用例改为在结果仍存活时检查临时缓冲区余额为零。显式类型身份使用 `result<type_id, native_identity_status>`；旧 Meta 初始化入口维持原失败策略。

编译期断言覆盖同型值和错误、零值错误、void 和不可复制值。clang-cl 在 C++20、无异常、无 RTTI 模式下通过分支的常量求值；编译引用值的独立反例在预期的约束处报错。本机 MinGW g++ 无法识别 C++20 标准开关，GCC 留待受支持的工具链验证。两侧载荷构造失败的回滚、MessagePack 临时分配和跨模块返回仍须阶段运行。

Windows x64、MSVC 19.41 下，共享 Debug 全工程和静态 Debug 的错误处理、序列化核心、身份退出目标均编译链接成功。两种配置分别安装到新前缀，独立消费者均通过编译链接。原有 Release 增量目录链接到旧 Object 符号；其 `type_record.cpp.obj` 的 Ninja 头依赖数为零。使用仓库离线依赖在全新 Release 目录配置后，`caors_benchmarks` 编译链接通过。此次仅采用干净 Release 构建作为证据，本机该配置的增量头依赖跟踪仍待修复。未运行测试或基准。
