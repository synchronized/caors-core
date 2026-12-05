<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# M08 仓内契约与平台复验

运行时源码为 `7bbf2fce`，新增的 P05 加载夹具及 clang-cl 测试修正为 `0e7ccc86`。本轮逐项核对原型的失败路径和最近一次可定位的运行证据。发布范围和所需平台见 [v0.9.0](../versions/v0.9.0.md)。

## 原型与证据

| 原型 | 已核对的行为与测试 |
| --- | --- |
| P01 身份 | 宿主和两个动态库并发取得同一原生类型编号，带限定符的组合类型保留区别。对每个登记分配点注入失败后，原键仍在，编号可重用。[身份边界](../../tests/core/native_identity_boundary/host.cpp) |
| P02 PMR | 校验宿主释放 DLL 分配的嵌套负载、跨资源移动后的归属、过对齐及分配失败后重试。[跨库分配](../../tests/memory/pmr_boundary/host.cpp) |
| P03 Registry | 冻结失败可以重试，登记扩展只安装一次，旧代继续可用；切换代后旧视图仍读取旧字段。[候选与失败注入](../../tests/meta/registry/owned_candidate_index_test.cpp) · [注册代](../../tests/meta/registry/registry_test.cpp) |
| P04 拥有与借用 | 覆盖存储寿命与移动、借用不可移动派生对象、完整对象地址与非首基类地址的转换，以及替换失败时宿主对象的状态。[存储验收](2026-12-05-foundation-base-core-value.md) · [独占对象](../../tests/serialization/value/owned_object_test.cpp) · [方法借用](../../tests/meta/value/any_ref_access_test.cpp) |
| P05 能力跨 DLL | 两个模块在静态初始化期间各保存同一契约的编号。宿主先加载 A 或先加载 B，在两个独立进程核对快照、重新加载后的编号以及绑定的实际返回值 7、42。注册代先于模块销毁。[加载夹具](../../tests/meta/plugin_identity/plugin_identity_test.cpp) · [能力与 Codec 生命周期](../../tests/meta/module_lifetime/host.cpp) |
| P06 冻结 Plan | 递归记录沿实际值终止。原生 setter 拒绝时析构新构造的候选，输入预检失败时保持宿主值。[原生恢复](../../tests/serialization/value/plan_restore_test.cpp) · [递归与迁移](../../tests/serialization/value/record_migration_test.cpp) |
| P07 Schema 与格式 | 离线快照跨代保存契约，历史数据和路径经过同一版次迁移。自描述格式保留逻辑种类，MessagePack 用固定字节样本检查。[离线 Schema](../../tests/serialization/value/data_schema_test.cpp) · [JSON](../../tests/serialization/value/value_json_test.cpp) · [MessagePack](../../tests/serialization/messagepack/value_messagepack_test.cpp) |
| P08 执行器 | 普通队列满时调用方保留任务，关闭后已取得的续体许可仍可投递，并计入排空。[手动执行器](2026-12-05-manual-executor.md) · [线程池](2026-12-05-execution-thread-pool.md) |
| P09 协程帧 | 父子帧、深层对称转移、挂起后跨 DLL 恢复与销毁。[帧寿命验收](2026-12-05-async-frame.md) |
| P10 与 P11 | 独立等待者取消，任务完成与关闭竞争，两个工作线程完成后共同后继读取结果，取消后等待在途节点退出。[Async 与 Jobs 验收](2026-12-05-async-jobs.md) |
| P12 浏览器 | 浏览器事件循环分轮运行相依作业、恢复等待协程并排空，宿主销毁后检查队列资源。[Chrome 与 Edge 实测](2026-12-05-async-jobs.md#m08-复验p12-浏览器单线程) |

## Windows 本机运行

Windows x64、Ninja、Debug。公共头独立编译随全量构建执行。共享库的两项能力身份用例分别在独立进程运行；MSVC 对两种加载顺序各重复 20 轮，全部通过。

| 工具链与链接方式 | CTest | 独立安装包消费 |
| --- | ---: | --- |
| MSVC 19.41.34123.0，共享 | 87/87 | 同一运行时源码在上批序列化整理时已通过原路径 5/5 和迁移路径 5/5 |
| MSVC 19.41.34123.0，静态 | 82/82 | 本轮原路径 5/5、迁移路径 5/5 |
| clang-cl 23.1.6，共享 | 87/87 | 本轮原路径 5/5、迁移路径 5/5 |

静态构建少五项，分别为跨 DLL 原生身份、跨 DLL PMR、Meta 模块寿命及两种插件加载顺序。两种共享构建都运行了这五项。clang-cl 初次编译发现泛型测试中依赖类型的成员模板缺少 `template`，修正后在原严格警告配置通过全量。MSVC 两种链接方式均单独重编并复跑了受影响的 `caors.meta.builder`。

在 Visual Studio x64 开发环境中，用对应构建目录执行 `cmake --build build/<配置>` 和 `ctest --test-dir build/<配置> --no-tests=error --output-on-failure`。P05 重复命令为 `ctest --test-dir build/windows-msvc-debug -R "^caors\.meta\.plugin_identity" --repeat until-fail:20 --timeout 30 --no-tests=error`。独立消费者按[安装验证步骤](../guides/build.md)配置，在新前缀与迁移前缀分别构建运行。

## Platform MVP

专项验收源码为 `c05dd265`。[系统查询测试](../../tests/platform/system/system_test.cpp) 在 Windows、Linux 和 Web 使用同一份源码，编译期断言检查工具链和 ABI，运行时按各自系统语义核对页大小、可用处理器与指令集。Windows x64 的 MSVC 19.41 和 clang-cl 23.1.6 均通过六个 Platform 公开头的独立编译，最终共享构建的配置、Platform、Execution 与序列化回归各通过 11/11。Emscripten 5.0.6 单线程静态构建在 Node 运行 `caors.web.protocol` 通过 1/1。

Windows 夹具临时缩小进程亲和性并恢复原掩码。Linux 的[独立错误夹具](../../tests/platform/affinity/affinity_test.cpp)模拟超过固定掩码容量的 CPU 编号以及权限拒绝。Web 验证单线程计数、线性内存页和本次构建的 SIMD 配置。

在本机临时 Debian 12 x86_64 虚拟机（内核 6.1.0-57）中，GCC 12.2 与 Clang 19.1.7 分别构建完整共享库，并运行 `ctest -R '^caors[.]platform[.](affinity|system|shared_library)$' --no-tests=error --output-on-failure`，各通过 3/3。GCC 首次构建发现 JSON 枚举与字段同名，`5d179728` 限定了枚举类型名。额外尝试的 Clang 14 通过独立 Platform 查询测试，整库因 Base 使用 `std::source_location` 未通过，Clang 整库结果取自 19.1.7。Windows、Linux、Web 测试均已接入现有 CI 入口，本次验收使用本地运行结果。

## 工具链基线

本轮本机验证使用 `6eb093d2` 的库与测试源码。桌面以 Debug 构建共享库和静态库，各自安装后用独立 CMake 工程执行 `find_package(caors)`，再移动安装目录并重新配置、构建和运行消费者。Web 使用 wasm32 单线程静态 Debug。面向使用者的工具链要求见[构建指南](../guides/build.md#环境要求)。

两个负例划定了本次基线的边界。Debian 12 的 Clang 14.0.6 配 libstdc++ 12 时，最小 `std::source_location::current()` 编译检查在配置阶段失败。相同系统下 GCC 12.2 能编完整库，但 Async 的跨执行器子帧用例失败，运行时测试超时。保留原始协程表达式做独立复测，GCC 12.2 首次投递未进入子帧，同一用例在 GCC 12.4 和 Clang 19.1.7 通过。

GCC 12.4 的环境为 Debian 13，`libstdc++-12-dev` 为 12.4.0-5，运行库 `libstdc++6` 为 14.2.0-19。Clang 19.1.7 的环境为 Debian 12，开发头文件与运行库均为 12.2.0-14+deb12u1。Windows 两个前端共用 14.41 工具集的 STL。

| 平台与前端 | 共享库 CTest | 静态库 CTest | 独立消费工程 |
| --- | ---: | ---: | --- |
| Linux x86_64 GCC 12.4.0 | 89/89 | 84/84 | 两种库的原路径、迁移路径分别通过 5/5 |
| Linux x86_64 Clang 19.1.7 | 89/89 | 84/84 | 两种库的原路径、迁移路径分别通过 5/5 |
| Windows x64 MSVC 19.41.34123 | 88/88 | 83/83 | 两种库的原路径、迁移路径分别通过 5/5 |
| Windows x64 clang-cl 19.1.7 | 88/88 | 83/83 | 两种库的原路径、迁移路径分别通过 5/5 |
| Web wasm32 Emscripten 5.0.6 | — | Node 3/3 | 原路径、迁移路径分别通过 1/1 |

两个 Linux 共享库均通过导出符号与运行依赖检查，两个前端均通过无异常协程公共头的编译探针。Web 另用 Chromium 158 通过浏览器中的作业图、协程恢复与关闭排空测试。

## 旧接口与性能复核

核对库、示例、测试及基准的 include 和限定名。旧 Tasks、Object、Plugins 的公开根目录，以及旧 `meta::variant`、`serialization::context` 已退出仓内调用。安装消费者用 `__has_include` 检查旧头缺席。

[M00 声明清单](foundation-m00-api.md)中的暂缓项按最终源码处置。固定块池与尺寸分级池仍具备独立的容量和错误测试。矩形、投影、视锥及现有精度别名由 Math 直接维护。延迟派发保留在 Events 的 dispatcher，队列由宿主主动推进。模块级属性与函数使用 `registry.find_module()` 和 `meta::module`，调用选项见 [Meta 参考](../reference/meta.md)。能力契约使用 `type_id`。真实宿主的对象域与插件编排归发布后的 M09。

[同机 Release 对照](../../benchmarks/results/2026-12-06-windows-msvc-foundation-release.md)记录了反射、容器、JSON、调度、分配、编译耗时与 Web 体积，并列出手工 JSON 写入的退化和处置。专项对照另见[驻留名称查询](../../benchmarks/results/2026-11-30-windows-msvc-string-name.md)和[冻结属性借用](../../benchmarks/results/2026-12-05-windows-msvc-property-borrow.md)。

## 发布门槛

最终 main 已通过 Linux 和 Windows 常规 Release、Linux ASan/UBSan/TSan 与重复压力、Web 单线程及安装迁移验收，详见[发布记录](2026-12-06-v0.9.0-acceptance.md)。Windows ASan 的 Async 与 Jobs 专项见 [M07 记录](2026-12-05-async-jobs.md)。Gneiss 场景、资源与世界销毁链路在 v0.9.0 发布后进行 M09，见[版本范围](../versions/v0.9.0.md#固定范围)。
