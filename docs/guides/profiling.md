<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 使用 Tracy 分析 CPU 耗时

默认 `CAORS_PROFILING_BACKEND=NONE`。所有分析宏均不求值，构建无需 Tracy。原生开发构建可选 `TRACY`，Emscripten 仅支持 NONE。使用已初始化的工具链，按[构建指南](build.md)准备依赖。

```sh
cmake -S . -B build/profile -G Ninja -DCMAKE_BUILD_TYPE=Release -DCAORS_LIBRARY_TYPE=STATIC -DCAORS_PROFILING_BACKEND=TRACY -DCAORS_PROFILING_LEVEL=DETAILED -DCAORS_BUILD_TESTING=ON
cmake --build build/profile --target caors_profile_host caors_profile_probe caors_profile_runtime
ctest --test-dir build/profile -R "^profiling[.]" --output-on-failure
```

默认 BASIC 记录手动轮询尝试、驱动回调与作业推进。DETAILED 另记录普通工作项和实际节点。空轮询也有批次区间。父区间含子区间耗时。跨挂起点或跨线程的逻辑操作用 [Diagnostics](../reference/diagnostics.md) 关联。

## 采集

使用与[固定版本](../../cmake/caors_dependency_catalog.cmake)匹配的 Tracy 工具。在一个终端运行 `build/profile/tests/profiling/caors_profile_host capture`，立即在另一终端运行 `tracy-capture -a 127.0.0.1 -o sample.tracy`。Windows 可执行文件加 `.exe`。样例在手动采集时预留三秒连接时间，退出前留一秒传输时间。快速测试不传参数。原生平台还可在 `capture` 后附上同目录下测试插件的完整路径，例如 Windows 的 `caors_profile_plugin.dll`。确认 `host.plugin` 之后仍有 `host.worker` 区间。

用 `tracy-csvexport sample.tracy` 或查看器检查 `host.manual` 和 `host.shared`。每个批次都执行三个作业。详细模式应共看到六个 `jobs.node` 和一个 `execution.work_item`。样例中的手动批次以外还有共享驱动，节点数与工作项数无须相等。

## 宿主接入

```cmake
find_package(caors CONFIG REQUIRED COMPONENTS profiling)
target_link_libraries(host PRIVATE caors::profiling)
```

实现文件包含 `<caors/profiling/profiling.h>`。用 `CAORS_PROFILE_FUNCTION()` 或 `CAORS_PROFILE_SCOPE("asset.decode")` 标记同步区间，细粒度调用用 `CAORS_PROFILE_DETAIL_SCOPE("asset.item")`。每个词法块只放一个区间，禁止跨协程挂起点。名称和消息用字面量，参数不得依赖副作用。

线程入口调用 `CAORS_PROFILE_THREAD("worker")`。真实帧边界由唯一宿主调用 `CAORS_PROFILE_FRAME_MARK()`。`CAORS_PROFILE_MESSAGE("ready")` 记录静态文本，`CAORS_PROFILE_PLOT("jobs.count", count)` 将已有快照转换为 double。捕获可能包含源码路径，分享前请检查内容。

## 依赖和部署

`TRACY_ON_DEMAND` 默认 ON。关闭该选项可采集启动期。要求本机监听、禁止广播和源码传输。开启时仍有线程和内存开销。禁用需要重新构建库与使用方。

- 默认 SOURCE 使用 [caors-build 缓存](third-party-dependencies.md)，将上游 Client、头文件和包配置一同安装。`CAORS_TRACY_PROVIDER=PACKAGE` 使用已安装的同版本包。使用父工程提供的目标或外部包时，由宿主一同部署该依赖。
- 所有参与模块共享一个 Client。静态最终程序可用 `TRACY_STATIC=ON`，涉及 DLL 时配置 `TRACY_STATIC=OFF`，使宿主和各库解析到同一共享库。Windows 运行时需部署 TracyClient.dll，动态 CAORS 还需要 caors.dll。
- 仅链接普通组件的源文件不会继承分析宏。已插桩的静态库仍需要最终链接 Client。可卸载插件只由常驻宿主包围调用边界，详见[生命周期限制](../design/profiling.md)。
