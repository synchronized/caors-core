---
document_id: caors.greenfield.base-platform
version: "0.07"
design_status: candidate
implementation_status: not_started
validation_status: not_validated
updated: 2026-12-06
---
<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS Base / Platform 详细设计 v0.07

- 状态：候选设计，待评审；不是实施计划
- 目标：游戏引擎底座，从零设计，不考虑历史兼容
- 上位文档：[总体架构](architecture.md)、[全局基础契约](contracts.md)
- 参考：CAORS 0.9.0 架构审查；Gneiss ZIP 未能读取，本稿未借用其实际结构。

本设计中的候选接口按[本版延期项](../greenfield-architecture.md#候选能力的延期条件)确定 v0.10 验收范围。

## 1. 设计边界

Base 是无 CAORS 依赖的契约根；Platform 只依赖 Base、标准库和系统 API。两者均不得使用 CAORS Memory、Containers、Identity、Diagnostics。允许标准库内部实现分配，但 Base 原语不得主动为自身状态分配；Platform 的底层操作不得要求 CAORS 堆已初始化。

```mermaid
flowchart TD
  M[Memory] --> P[Platform]
  M --> B[Base]
  P --> B
  P --> OS[OS APIs]
  B --> STL[C++20 STL]
```

箭头指向被依赖方。Base 不通过回调主动查找 Platform；上层注入的断言回调不是源码依赖，但仍受重入和寿命约束。

## 2. Base 设计

### 2.1 公共接口目录

| 文件 | 公共职责 | 禁止职责 |
|---|---|---|
| config.h | 编译选项与功能宏 | 运行时探测 |
| export.h | 符号可见性 | 插件协议 |
| assert.h | 编程契约与致命终止 | 日志收集 |
| error.h | 通用错误码 | 动态错误文本 |
| result.h | 成功/失败值 | 隐式堆分配 |
| alignment.h | 对齐验证与计算 | 分配内存 |
| checked_arithmetic.h | 整数溢出检查 | 饱和行为的隐式选择 |
| scope_guard.h | 作用域清理 | 对象管理器 |
| bit.h / traits.h / concepts.h | 标准库缺失的必要工具 | 重复包装 STL |
| sha256.h、按需增加的字节哈希头 | 无分配字节哈希与固定状态摘要 | 身份注册、密码认证服务 |

公共命名空间统一为 `caors::base`；宏使用 `CAORS_`；内部模板使用 `base::detail`。直接使用 `std::source_location` 和 `std::chrono`，不建立无价值的同义包装。

### 2.2 错误与结果（B-ERR）

- B-ERR-01：`result<T,E>` 仅构造活动分支，支持 move-only payload；`result<void,E>` 成功态不保存 T。
- B-ERR-02：通过 `unexpected<E>` 显式构造失败，避免 T 与 E 同类型时歧义。禁止引用类型 payload；借用使用显式视图或 reference_wrapper。
- B-ERR-03：`has_value()`、显式 bool、`value()`、`error()`；访问非活动分支是契约违反，必须明确 fail-fast，不返回伪造默认值。提供 const/ref 限定访问；右值访问不延长 payload 寿命。
- B-ERR-04：构造与移动的异常说明由 payload 决定；不无条件 noexcept。赋值要求至少一个分支可无异常移动构造。跨态构造失败时保留目标的原分支和值，同态赋值沿用载荷自身的异常保证。两个分支都能从右值构造和赋值时启用移动重载，否则可用的复制重载接收右值。
- B-ERR-05：通用 errc 只覆盖 invalid_argument、overflow、out_of_memory、not_supported、cancelled 等共享概念；专业错误由各模块定义。不得把原生系统错误压缩成无信息的通用码。
- B-ERR-06：默认 C++20 异常开启；可预期失败返回 result；用户异常按接口契约传播。关闭异常构建暂不承诺，需单独评审。

候选接口（仅签名示意）：

```cpp
namespace caors::base {
  template<class E> class unexpected;
  template<class T, class E> class result;
  enum class errc;
}
```

### 2.3 断言与清理（B-ASSERT）

断言用于程序员错误，不用于外部输入校验。普通 debug assert 可编译移除，表达式不得有必要副作用；始终开启的契约检查与 fatal 终止单独命名。默认终止路径不需要堆、日志、锁或 Platform。候选诊断回调为 noexcept 函数指针，安装/注销须与调用同步；不承诺信号处理安全。scope_guard 只接受可无异常调用的清理操作，移动后源失效，支持 release，析构至多执行一次。

### 2.4 算术与对齐（B-ARITH）

checked_add/mul/sub 返回显式溢出状态，禁止先执行有符号溢出再检查。对齐值必须非零且为二次幂；align_up 先检查加法溢出；align_down 不改变合法对齐语义。初版对齐接口采用无符号大小类型，不假设任意整数可安全转换为指针。零大小的分配策略由 Memory 定义。

### 2.5 哈希（B-HASH）

区分进程内快速哈希和持久内容摘要。快速哈希不承诺跨版本稳定；SHA-256 按标准字节顺序输出固定 32 字节，支持增量 update 和非破坏性 digest，长度溢出返回错误并保持状态。SHA-1 仅为 GUID v5 所需，候选私有实现归 Identity（沿用架构 v0.02 第 23.2 节的较新决策，解决第 5 节的表述冲突）。不提供自制密码学认证、随机数或密钥管理。

## 3. Platform 设计

### 3.1 公共能力

| 子系统 | 候选公共接口 | 关键契约 |
|---|---|---|
| 编译探测 | detection.h, build_info.h | 区分编译目标和运行环境 |
| 系统信息 | system_info.h | 页大小、分配粒度、进程可用 CPU |
| CPU | cpu_features.h, cpu_topology.h, cache_info.h | 不把未知当零，不把硬件支持当 OS 可用 |
| 虚拟内存 | virtual_memory.h | reserve/commit/decommit/release |
| 随机源 | random.h | 系统熵，失败显式返回 |
| 时间 | clock.h | 仅系统特有计时能力 |
| 线程 | 亲和性候选 | 线程绑定的恢复条件见[版本计划](../greenfield-architecture.md#候选能力的延期条件) |
| 动态库 | shared_library.h | 句柄所有权、符号借用 |

所有普通 API 位于 `caors::platform`，OS 实现在 src/caors/platform/{windows,linux,macos,emscripten}/，不暴露 OS 命名空间。公共接口避免 native OS 头文件泄漏。

### 3.2 错误与能力模型（P-ERR）

候选 `platform_error` 保存通用类别、原生错误域及固定宽度原生码；错误文本格式化由调用方缓冲区或高层完成。区分 unsupported（能力不存在）、unknown（信息不可确定）、failed（调用失败）、合法零值。原生错误在失败后立即捕获，不被后续清理覆盖。查询失败不填入伪造数据。

### 3.3 编译与运行时探测（P-INFO）

编译期描述 OS、架构、编译器、语言模式、标准库、ABI、指针宽度、字节序、异常/RTTI 配置；运行时描述实际系统能力。两者不得混为一谈。build_info 仅用于筛除已知不兼容，不能证明 ABI 安全。公开结构优先固定大小字段，未知值显式表示；不使用 Identity GUID。

CPU 特性需区分硬件位与 OS 保存/恢复执行状态能力，例如 AVX 路径必须验证相应 OS 状态。异构 CPU、亲和性变化、虚拟机限制应纳入契约；无法保证所有可运行 CPU 支持时不宣称全局安全。CPU 数量区分逻辑处理器、物理核心、进程可用处理器；不得用 hardware_concurrency 的返回值冒充所有指标。

### 3.4 变长查询（P-QUERY）

候选接口：

```cpp
base::result<query_report, platform_error>
query_cpu_topology(std::span<cpu_core_info> output);
```

query_report 包含 required、written、complete；空 span 可用于容量查询。容量不足返回 complete=false，written 为 0（不发布部分拓扑）；两次查询之间拓扑可能变化，调用者须有限次重试。完整结果描述一次后端采样，不保证查询返回后拓扑不变。无法取得一致采样时返回明确错误。Platform 内部若必须分配临时缓冲，使用独立 STL/系统路径并在公开契约中声明；虚拟内存原语不得依赖该路径。

### 3.5 虚拟内存（P-VM）

| 操作 | 语义 |
|---|---|
| reserve | 保留地址范围，不承诺物理内存驻留 |
| commit | 使指定页范围可访问，不承诺预触页或物理驻留 |
| decommit | 使范围不可访问，旧内容不再有效 |
| release | 释放完整 reservation，地址失效 |

候选 move-only `virtual_region` 拥有 reservation，保存基址和实际保留大小；子范围用 offset/length 描述。校验页对齐、边界及溢出；区分页大小与 reserve 粒度。初版禁止并发修改同一区域，访问方须与 decommit/release 同步。显式 release 失败时返回系统错误并保留基址和实际大小，持有者可重试整段释放。所有借用结束后，若析构仍持有区域则尝试释放一次，失败时向标准错误报告基址、大小和系统错误码，进程继续运行。该映射可能保留到进程退出。禁止隐式回退 malloc。Linux 等平台的 overcommit 不等同于 Windows commit 保证，公开契约仅承诺成功后的访问权限语义；不承诺系统不会在后续内存压力下终止进程。Web 不支持的操作返回 not_supported。

### 3.6 系统随机源与时钟（P-RNG / P-TIME）

`secure_random(std::span<std::byte>)` 使用系统熵源，成功填满全部缓冲；失败时缓冲内容不保证，调用方不得使用。处理短读与可重试中断，不回退伪随机生成器。GUID 由 Identity 负责版本位与格式。标准单调时间和系统时间直接使用 chrono；仅在确有额外精度或平台需求时增加原生计时接口，声明单位、频率、溢出和单调性。

### 3.7 线程与动态库（P-THREAD / P-DLL）

线程操作不创建调度器，不决定 worker 数量；亲和性变更失败须报告，不默认静默降级。v0.10 的线程命名限定在线程池。游戏通过 `execution::thread_pool_options::thread_name` 提供调试名称，Execution 内部完成平台调用。动态库句柄 move-only，符号地址借用库代码寿命；宿主保证所有回调、对象、注册代、任务均结束后才关闭。显式 close 报告错误，析构不抛异常；加载路径和搜索策略显式，避免默认不安全搜索路径。函数符号转换依平台契约实现，不宣称任意对象指针与函数指针转换可移植。Platform 不承担插件发现、热重载或 ABI 协商。

## 4. 构建与依赖契约

Base 可由 INTERFACE 与少量编译实现组成（断言/摘要）；Platform 编译实现独立内部 target，最终可聚合到唯一 Runtime。公共 target 名称 caors::base、caors::platform；不要求独立 DLL。Base 不传播 GLM、线程池、Memory 或 OS 动态库依赖；Platform 的系统链接依赖按静态/共享消费需要正确传递。安装头自包含，禁止跨模块 detail 访问。

## 5. 设计验收条件（非实施任务）

| ID | 验收证据 |
|---|---|
| V-B01 | Base 独立消费，无 CAORS 反向依赖；公共头自包含 |
| V-B02 | result move-only、void、同类型 T/E、异常构造与活动分支析构测试 |
| V-B03 | 整数边界、非法对齐、SHA-256 标准向量及分块一致性 |
| V-P01 | Platform 独立消费，不引入 Memory/GLM；bootstrap 路径无递归 |
| V-P02 | CPU 特性与 OS 状态组合测试；未知/不支持语义明确 |
| V-P03 | 变长查询容量不足、拓扑变化、重试上限测试 |
| V-P04 | VM 页边界、失败原子性、移动所有权与释放；平台差异记录 |
| V-P05 | 随机源失败、短读；动态库加载/查找/关闭及错误传播 |
| V-P06 | Windows x64、Linux x64、单线程 Web 的能力矩阵；macOS 待环境验证 |

性能不预设虚构阈值；记录查询成本、系统调用、分配次数、锁与阻塞行为。任何热路径缓存必须明确失效条件。

## 6. 待评审决策

1. 是否需要为链式调用场景提供 monadic API。跨态赋值的约束见 B-ERR-04。
2. 断言回调的安装模型、终止路径与构建配置。
3. Platform 错误码域与跨平台映射；是否采用 std::error_code 适配。
4. 新增 VM 后端时核对其保留粒度、页权限与丢弃语义；释放契约见 P-VM。
5. CPU 拓扑一致采样能力、Windows 处理器组及 Web 降级。
6. 线程亲和性与动态库路径的最小可移植接口。

本稿提出的是候选接口和契约，不是已实现 API。已验证部分及对应提交由[开发计划](../greenfield-architecture.md)记录。文档组织遵循统一 Doc Index 与快照版本。
