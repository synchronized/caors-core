<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS Platform 模块设计文档

> 文档职责：Platform 设计提案，API、目录和平台矩阵尚未全面审计或编译验证，不代表当前能力。
> [v0.9.0](../../versions/v0.9.0.md#固定范围) 已采用本文的 [MVP 清单](#mvp-清单)，作为第九个逻辑模块交付。虚拟内存原语、NUMA、线程亲和性和跨 DLL ABI 诊断等扩展，待有具体消费者和验证环境时另行排期。
> 实施前需对照现有平台代码与[活动开发计划](../foundation-redesign.md)评审；当前行为见[模块参考](../../reference/README.md)。
> 来源：用户附件 `platform-design.md`（2026-12-05）。草案版本号表示设计修订，软件版本和验收平台以版本页为准。

| 属性 | 内容 |
|---|---|
| 模块 | Platform |
| 命名空间 | `caors::platform` |
| 语言 | C++20 |
| 版本 | v0.1.0 Draft |
| 定位 | 跨平台基础设施层 |
| 目标平台 | Windows、Linux、macOS、Android、iOS、WebAssembly |

## 1. 背景与设计目标

统一平台差异，为 core、memory、math、tasks、plugins 等模块提供编译期探测、运行时系统信息、能力查询和必要的原生操作。保持低依赖、低开销、按需初始化，支持跨 DLL ABI 诊断。不承担窗口、渲染、音频、输入、资源、VFS、任务调度及应用生命周期管理。

## 2. 总体架构

```mermaid
graph TD
    Host[Host Engine] --> Modules[CAORS Modules]
    Modules --> Platform
    subgraph Platform
      Info[System Information] --> Detection[Compile-time Detection]
      Primitives[Platform Primitives] --> Capabilities[Runtime Capabilities]
      Capabilities --> Detection
      Info --> Backend[Native Backend]
      Primitives --> Backend
    end
    Backend --> OS[Win32 / POSIX / Darwin / Emscripten]
```

编译期探测保持零 CAORS 模块依赖；运行时部分仅依赖标准库和原生 API。不得反向依赖 memory、meta、tasks、plugins。公共导出宏和错误类型若形成循环依赖，应提取到更低层。

## 3. 设计原则

- Mechanism over Policy：提供机制，不决定策略。
- Capability over Platform：优先判断能力，而非操作系统名称。
- Standard First：优先使用标准库。
- Pay for What You Use：按需初始化，避免隐式分配。
- Explicit Failure：明确报告不支持、权限不足和系统错误。
- Native Isolation：公开接口不泄漏原生类型。
- Thread Safety：缓存初始化线程安全。
- ABI Awareness：考虑跨共享库兼容性。

## 4. 编译期平台探测

统一宏为 0/1，使用 `#if`。区分操作系统、平台家族、目标架构、编译器前端、工具链和 ABI。

```cpp
CAORS_PLATFORM_WINDOWS
CAORS_PLATFORM_LINUX
CAORS_PLATFORM_MACOS
CAORS_PLATFORM_ANDROID
CAORS_PLATFORM_IOS
CAORS_PLATFORM_WEB
CAORS_PLATFORM_UNKNOWN
CAORS_PLATFORM_POSIX
CAORS_PLATFORM_APPLE
CAORS_PLATFORM_DESKTOP
CAORS_PLATFORM_MOBILE
CAORS_ARCH_X86
CAORS_ARCH_X86_64
CAORS_ARCH_ARM32
CAORS_ARCH_ARM64
CAORS_ARCH_RISCV32
CAORS_ARCH_RISCV64
CAORS_ARCH_WASM32
CAORS_ARCH_WASM64
```

```cpp
namespace caors::platform {
enum class operating_system { unknown, windows, linux, macos, android, ios, web };
enum class architecture { unknown, x86, x86_64, arm32, arm64, riscv32, riscv64, wasm32, wasm64 };
enum class compiler { unknown, msvc, gcc, clang, apple_clang };
struct compiler_version { unsigned major, minor, patch; };
enum class standard_library { unknown, msvc_stl, libstdcxx, libcxx };
enum class cpp_abi { unknown, msvc, itanium };
inline constexpr auto native_endian = std::endian::native;
inline constexpr std::size_t pointer_bits = sizeof(void*) * CHAR_BIT;
}
```

提供 `target_os`、`target_arch`、`is_windows` 等 constexpr 常量。Android 不等同桌面 Linux；Apple 需区分模拟器；Rosetta 下目标架构不等于物理架构。Clang-cl 使用 Clang 前端与 MSVC ABI；Emscripten 是工具链。记录标准库版本、CRT、调试迭代器等级、异常、RTTI、CAORS ABI 版本。

统一已有 `CAORS_HAS_EXCEPTIONS`、`CAORS_HAS_RTTI`、`CAORS_HAS_THREADS`、`CAORS_HAS_COROUTINES`、`CAORS_FORCE_INLINE`、`CAORS_NO_INLINE`、`CAORS_RESTRICT` 等配置；标准属性优先。

## 5. 平台能力系统

区分编译期启用、运行时支持和具体操作可用性。支持不代表拥有权限或资源。

```cpp
enum class capability {
    threads, thread_affinity, thread_priority, dynamic_library,
    virtual_memory, memory_protection, memory_mapping,
    environment_variables, debugger_detection, stack_trace, address_wait
};
enum class support_status { unknown, unsupported, supported };
[[nodiscard]] support_status query_support(capability value) noexcept;
```

编译期提供 `threads_enabled`、`exceptions_enabled`、`rtti_enabled` 等常量。运行时查询不得将未知当作支持。

## 6. 系统信息查询

```cpp
struct cpu_info {
    architecture arch;
    std::uint32_t logical_processor_count;
    std::uint32_t physical_core_count;
    std::uint32_t available_processor_count;
    std::size_t cache_line_size;
    std::array<char, 32> vendor;
    std::array<char, 128> model;
};
[[nodiscard]] cpu_info query_cpu_info() noexcept;

enum class cache_kind { unknown, instruction, data, unified };
struct cache_info {
    unsigned level;
    cache_kind kind;
    std::size_t size, line_size;
    unsigned associativity, shared_processor_count;
};
struct memory_info {
    std::uint64_t total_physical_memory, available_physical_memory;
    std::size_t page_size, allocation_granularity;
};
[[nodiscard]] memory_info query_memory_info() noexcept;
struct process_memory_info {
    std::uint64_t resident_memory, virtual_memory, peak_resident_memory;
};
[[nodiscard]] process_memory_info query_process_memory_info() noexcept;
struct os_version { unsigned major, minor, patch, build; };
struct os_info {
    operating_system family;
    os_version version;
    std::array<char, 64> name;
};
[[nodiscard]] os_info query_os_info() noexcept;
```

区分系统逻辑处理器、物理核心和进程可用处理器；考虑 affinity、容器限制、异构核心和 Windows Processor Groups。CPU 配额与可用处理器集合不是同一概念。页面大小与分配粒度分开。RSS、Working Set、Private Bytes 的统计口径须明确。未知字段须有明确状态；Web 不依赖浏览器标识猜测宿主系统。

## 7. CPU 指令集探测

| 架构 | 特性 |
|---|---|
| x86/x64 | SSE 系列、AVX、AVX2、FMA、F16C、BMI、POPCNT、AES、AVX-512 子特性 |
| ARM/ARM64 | NEON、CRC32、AES、SHA、FP16、SVE、SVE2 |
| WASM | SIMD128、Relaxed SIMD |
| RISC-V | Vector 等扩展 |

```cpp
enum class cpu_feature {
    sse, sse2, sse3, ssse3, sse41, sse42, avx, avx2,
    fma, bmi1, bmi2, avx512f, neon, sve, sve2, wasm_simd128
};
class cpu_features {
public:
    [[nodiscard]] bool contains(cpu_feature feature) const noexcept;
private:
    // 固定容量特性位集合
};
[[nodiscard]] const cpu_features& get_cpu_features() noexcept;
```

```mermaid
graph TD
    H[Hardware Support] --> O[OS State Support]
    O --> C[Compiled Implementation]
    C --> D[Runtime Dispatch]
```

AVX 检查 CPUID、OSXSAVE、XGETBV；AVX-512 还需对应状态位。探测代码必须以基础指令集编译。异构 CPU 应保证调度范围内安全。WASM SIMD 通常由模块构建及宿主加载能力决定。Platform 提供可用特性，math 负责选择已编译实现。

## 8. 平台基础操作

### 8.1 虚拟内存

```cpp
enum class memory_protection { none, read_only, read_write, read_execute };
struct virtual_memory_region { void* address = nullptr; std::size_t size = 0; };
result<virtual_memory_region> reserve_memory(std::size_t size) noexcept;
result<void> commit_memory(void* address, std::size_t size) noexcept;
result<void> decommit_memory(void* address, std::size_t size) noexcept;
result<void> protect_memory(void* address, std::size_t size, memory_protection protection) noexcept;
result<void> release_memory(virtual_memory_region region) noexcept;
```

| 操作 | Windows | POSIX |
|---|---|---|
| Reserve | VirtualAlloc | mmap |
| Commit | VirtualAlloc | mprotect 等 |
| Decommit | VirtualFree | madvise / 重新映射等 |
| Protect | VirtualProtect | mprotect |
| Release | VirtualFree | munmap |

定义对齐、范围、所有权、失败状态和最低跨平台保证；POSIX commit 不保证物理内存实际分配，不能假定与 Windows 等价。

### 8.2 动态库

```cpp
class dynamic_library {
public:
    dynamic_library() noexcept = default;
    ~dynamic_library();
    dynamic_library(dynamic_library&&) noexcept;
    dynamic_library& operator=(dynamic_library&&) noexcept;
    dynamic_library(const dynamic_library&) = delete;
    dynamic_library& operator=(const dynamic_library&) = delete;
    result<void> open(/* native-compatible path */);
    result<void*> symbol(const char* name) const noexcept;
    void close() noexcept;
    bool is_open() const noexcept;
};
```

RAII、移动所有权、隐藏 HMODULE 等原生类型。Windows 使用 LoadLibraryW/GetProcAddress/FreeLibrary，POSIX 使用 dlopen/dlsym/dlclose。函数指针转换由后端处理。卸载后不得使用符号；插件生命周期由 plugins 协调。显式路径和加载策略应避免不安全搜索路径。

### 8.3 线程

```cpp
enum class thread_priority { lowest, below_normal, normal, above_normal, highest };
result<void> set_current_thread_name(std::string_view name) noexcept;
result<void> set_current_thread_priority(thread_priority value) noexcept;
result<void> set_current_thread_affinity(/* processor set */) noexcept;
```

不重复 std::thread。亲和性不能仅用 uint64_t；优先级仅表达相对语义，权限不足须返回错误。

### 8.4 调试

```cpp
bool is_debugger_present() noexcept;
void debug_break() noexcept;
void debug_output(std::string_view message) noexcept;
std::size_t capture_stack_trace(std::span<void*> frames, std::size_t skip = 0) noexcept;
```

不承担日志、符号解析或崩溃上传；不默认承诺信号处理器安全。

### 8.5 硬件操作

```cpp
void cpu_relax() noexcept;
void prefetch_read(const void* address) noexcept;
void prefetch_write(const void* address) noexcept;
```

不支持时可安全退化；不得将 CPU relax 当作内存屏障。

### 8.6 进程与环境

```cpp
using process_id = std::uint64_t;
process_id current_process_id() noexcept;
```

后续扩展环境变量和可执行文件路径；考虑 Windows Unicode、POSIX 字节路径和进程全局环境并发安全。

### 8.7 地址等待与唤醒

优先使用 C++20 atomic wait/notify。仅当 tasks 需要超时或特殊语义时封装 futex / WaitOnAddress。

## 9. 错误处理

```cpp
enum class errc {
    success = 0, unsupported, unavailable, invalid_argument,
    invalid_handle, invalid_alignment, permission_denied,
    out_of_memory, resource_exhausted, not_found, already_exists,
    system_error, unknown_error
};
struct error { errc code; std::int64_t native_code; };
```

统一错误语义并保留原生错误码。`result<T>` 为示意，优先复用 CAORS 现有设施且避免循环依赖。只有纯性能操作可静默退化；动态库、虚拟内存、亲和性等必须明确失败。信息查询允许未知，CPU 特性未知时保守禁用。

## 10. 初始化与生命周期

不引入全局 initialize/shutdown 管理器。按需、线程安全初始化。

| 信息 | 缓存策略 |
|---|---|
| 编译信息 | constexpr |
| CPU 特性、页面大小、CPU 型号 | 首次查询缓存，明确适用范围 |
| CPU 拓扑、可用核心 | 快照或刷新 |
| 可用内存、进程内存、调试器状态 | 实时查询 |

优先使用 array、span、string_view、bitset；可变长度查询采用调用方缓冲区，避免依赖 CAORS 分配器。

## 11. ABI 与插件兼容性

```cpp
struct build_info {
    operating_system os;
    architecture arch;
    compiler compiler_kind;
    compiler_version compiler_ver;
    standard_library stdlib;
    cpp_abi abi;
    std::uint32_t caors_abi_version, pointer_bits;
    bool exceptions_enabled, rtti_enabled, debug_iterators_enabled;
};
constexpr build_info current_build_info() noexcept;
enum class abi_compatibility { unknown, incompatible, no_known_conflict };
abi_compatibility compare_abi(const build_info& host, const build_info& guest) noexcept;
```

检查架构、指针宽度、字节序、C++ ABI、CAORS ABI 版本、标准库 ABI、编译器、RTTI、异常、CRT、公共结构布局。描述结构需补齐实际检查字段。跨 DLL 使用固定宽度、大小和版本字段的 C ABI 描述，不传递复杂 C++ 对象。无已知冲突不等于保证兼容；plugins 决定加载策略。

## 12. 平台后端设计

CMake 编译期选择后端，不引入虚函数平台管理器。

```cmake
if(EMSCRIPTEN)
    # Web backend
elseif(WIN32)
    # Windows backend
elseif(ANDROID)
    # Android backend
elseif(APPLE)
    # Darwin backend
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Linux backend
else()
    # Unsupported backend
endif()
```

下表为计划支持范围，✓ 支持，~ 受限，— 默认不支持。

| 能力 | Win | Linux | Mac | Android | iOS | Web |
|---|---|---|---|---|---|---|
| 编译探测 | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| 系统信息 | ✓ | ✓ | ✓ | ✓ | ~ | ~ |
| CPU 特性 | ✓ | ✓ | ✓ | ✓ | ~ | ~ |
| 虚拟内存 | ✓ | ✓ | ✓ | ✓ | ~ | — |
| 动态库 | ✓ | ✓ | ✓ | ~ | ~ | ~ |
| 线程命名 | ✓ | ✓ | ✓ | ✓ | ✓ | ~ |
| 线程亲和性 | ✓ | ✓ | ~ | ~ | ~ | — |
| 线程优先级 | ✓ | ✓ | ~ | ~ | ~ | — |
| 调试操作 | ✓ | ✓ | ✓ | ~ | ~ | ~ |
| 环境变量 | ✓ | ✓ | ✓ | ~ | ~ | ~ |
| 调用栈 | ✓ | ✓ | ✓ | ~ | ~ | ~ |

Web 重点考虑单/多线程、浏览器与非浏览器、SIMD128、线性内存增长、SharedArrayBuffer、Emscripten 动态链接及沙箱。

## 13. 推荐目录结构

```text
include/caors/
├── platform.h
└── platform/
    ├── config.h
    ├── detection.h
    ├── operating_system.h
    ├── architecture.h
    ├── compiler.h
    ├── abi.h
    ├── build_info.h
    ├── capability.h
    ├── error.h
    ├── system/
    │   ├── system_info.h
    │   ├── os_info.h
    │   ├── cpu_info.h
    │   ├── cpu_features.h
    │   ├── cache_info.h
    │   └── memory_info.h
    ├── primitives/
    │   ├── virtual_memory.h
    │   ├── dynamic_library.h
    │   ├── thread.h
    │   ├── debug.h
    │   ├── hardware.h
    │   ├── process.h
    │   └── environment.h
    └── detail/
        ├── detect_os.h
        ├── detect_arch.h
        ├── detect_compiler.h
        └── detect_abi.h
src/caors/platform/
├── system_info.cpp
├── cpu_features.cpp
├── capability.cpp
├── error.cpp
└── detail/
    ├── windows/
    ├── linux/
    ├── darwin/
    ├── android/
    ├── emscripten/
    └── unsupported/
tests/platform/
benchmarks/platform/
docs/reference/platform.md
docs/plans/foundation/platform-design.md
```

公开命名空间保持 `caors::platform`，不随目录深度嵌套；使用 snake_case。

## 14. 与现有模块集成

| 模块 | Platform 提供 | 模块保留职责 |
|---|---|---|
| core | 编译宏、调试 | 基础类型、错误处理 |
| memory | 页面大小、虚拟内存 | 分配器、内存资源 |
| math | CPU 特性 | 算法、SIMD 分发 |
| tasks | CPU 数量、线程操作 | 调度、线程池 |
| plugins | 动态库、ABI | 插件生命周期 |
| meta | ABI 诊断 | 类型身份、反射 |
| serialization | 必要平台信息 | 编解码 |

表中的 tasks、plugins 沿用提案用语。v0.9.0 中线程池归 Execution，动态库加载沿用 `platform::shared_library`，插件生命周期由宿主负责。

## 15. 测试设计

单元测试覆盖 detection、architecture、compiler、abi、cpu_info、cpu_features、memory_info、virtual_memory、dynamic_library、thread、capability、error。不得写死机器硬件信息。测试并发首次初始化、无效参数、权限不足、对齐、动态库失败、ABI 差异、禁用 RTTI/异常及 WASM 单/多线程。非法内存访问测试使用隔离子进程。

| 平台 | 架构 | 工具链 |
|---|---|---|
| Windows | x64 | MSVC / Clang-cl |
| Linux | x64 / ARM64 | GCC / Clang |
| macOS | ARM64 / x64 | Apple Clang |
| Android | ARM64 | NDK |
| iOS | ARM64 | Apple Clang |
| Web | wasm32 | Emscripten |

分别记录交叉编译和真实运行结果。

## 16. 性能要求

编译探测零运行时开销；缓存查询与特性位判断 O(1)；系统信息按需调用；cpu_relax/prefetch 内联或低开销；虚拟内存和动态库接近原生 API。Benchmark 覆盖 CPUFeaturesQuery、CPUFeatureContains、PageSizeQuery、VirtualMemoryReserve/Commit/Release。先建立原生对照基准，不预设纳秒指标。

## 17. 开发路线图

1. Platform Foundation：统一 OS、架构、编译器、ABI、标准库、配置宏。
2. System Information：CPU、内存、页面、OS 版本、可用核心。
3. Runtime Capabilities：指令集、OS 状态、线程、动态库、虚拟内存能力。
4. Platform Primitives：虚拟内存、动态库、线程、调试、硬件操作。
5. Module Integration：迁移现有模块重复代码。
6. Advanced Platform Support：NUMA、异构核心、映射、调用栈、ABI 诊断。

### MVP 清单

- [ ] 统一 OS 探测
- [ ] 统一 CPU 架构探测
- [ ] 统一编译器探测
- [ ] 统一 ABI 与标准库探测
- [ ] 整理已有配置宏
- [ ] 系统页面大小查询
- [ ] CPU 可用核心数量查询
- [ ] CPU 基础指令集探测
- [ ] 平台错误处理
- [ ] 基础单元测试
- [ ] 跨平台 CI
- [ ] API 文档

## 18. 风险与约束

| 风险 | 应对 |
|---|---|
| 循环依赖 | 提取最低层公共配置，避免依赖分配器 |
| 宏重复 | 唯一配置来源 |
| 非法 SIMD 指令 | 检查硬件、OS、编译实现 |
| ABI 误判 | 保守诊断 |
| 虚拟内存差异 | 定义最低保证 |
| 卸载后悬空引用 | plugins 协调生命周期 |
| Web 能力受限 | 明确不支持状态 |
| 信息过期 | 区分缓存与实时查询 |
| 职责膨胀 | 严格限制基础设施范围 |
| 错误被忽略 | 统一错误模型 |
| 难以测试 | 后端隔离与 CI |

## 19. 未来扩展

NUMA、CPU 拓扑、性能/效率核心、Large Pages、Memory Mapping、Shared Memory、Stack Unwinding、Process Control、Hardware Performance Counters、System Resource Limits。按实际需求引入。

## 20. 最终模块定位

```mermaid
graph TD
    Host[Game Engine / Host Application] --> Domain[objects / serialization / plugins]
    Domain --> Runtime[meta / events / tasks / math]
    Runtime --> Base[core / memory]
    Base --> Platform[platform]
    Platform --> Native[OS / CPU / Compiler / ABI]
```

Platform 回答程序为哪个平台构建、实际运行环境是什么、具备什么能力、如何统一使用能力。Platform 提供机制，CAORS 模块提供策略，宿主负责应用逻辑。此图为概念分层而非精确依赖图。

## 21. 设计评审结论

建议独立引入 platform，保持低依赖，不重复标准库，不承担窗口、渲染、音频、输入和资源等上层职责。建议保存为 `docs/plans/foundation/platform-design.md`，实现稳定后建立 `docs/reference/platform.md`。

**设计说明：** 本文为设计提案，API、目录、错误模型、支持矩阵和路线图均非已实现功能。尚未全面审计最新仓库或编译验证示例；正式实施前应审查 core、memory、tasks、plugins 与 CMake 的现有平台代码。本文将前述聊天设计整理为 Markdown，合并部分重复说明，并补充少量跨平台语义约束。
