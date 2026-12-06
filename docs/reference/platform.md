<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Platform

使用 `<caors/platform.h>` 可取得下列接口，链接目标为 `caors::caors`。所有查询位于 `caors::platform`。

| 入口 | 结果与适用场景 |
| --- | --- |
| `<caors/platform/detection.h>` | `#if CAORS_PLATFORM_WINDOWS`、`#if CAORS_ARCH_X86_64` 等 0/1 宏，描述编译目标。Web 与 Android 各自单列 |
| `<caors/platform/build_info.h>` | `target_os`、`target_arch`、`target_compiler`、`target_abi`、`target_stdlib` 可在编译期查询。clang-cl 对应 Clang 前端和 MSVC ABI。另提供 `pointer_bits` 与 `native_endian` |
| `page_size()` | 系统页大小，单位为字节。Windows 读取 `dwPageSize`，Linux 查询 `_SC_PAGESIZE`；单线程 Web 返回 65,536 字节的 WebAssembly 线性内存页。首次查询结果跨线程共享 |
| `available_processor_count()` | 每次读取逻辑处理器亲和性快照。Windows 统计单处理器组的进程硬亲和性掩码，Linux 读取进程主线程的亲和性，单线程 Web 返回 1。Windows 的软 CPU Set 偏好、线程级覆盖及容器 CPU 时间配额不折算成核心数 |
| `secure_random(output)` | 填满调用方的字节区间，空区间直接成功。失败应丢弃整段输出。Windows 使用系统 CNG，POSIX 使用系统熵，Web 使用宿主 Web Crypto。 |
| `query_support(cpu_feature)` | 查询 SSE2、AVX、AVX2、NEON 或 WebAssembly SIMD128。仅在返回 `support_status::supported` 时选择相应的已编译实现。未知与不支持均走基线实现 |

两个系统信息函数返回 `result<T, std::error_code>`。失败保留 Windows 系统错误或 POSIX 的 errno；目标没有对应后端或 Windows 跨处理器组无法用单个掩码表示时，可用处理器数量返回 `std::errc::not_supported`。可用数量与页大小均可由不同线程查询。

Web 的 SIMD128 由模块编译配置决定。Windows 的 AVX 系列通过操作系统查询可用性，探测接口无法确认时返回 `unknown`。[Windows 处理器特性查询](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-isprocessorfeaturepresent)

动态库加载继续使用 `shared_library::open` 和 `library_errc`；后台线程及动态库开关见[编译期配置](config.md)。
