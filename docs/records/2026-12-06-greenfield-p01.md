<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P01 宿主替换全局分配函数的重入对照

实验针对 v0.9.0 源码基线 `7868390b`。默认堆的原始分配与标签登记的容器都使用 `std::pmr::new_delete_resource()`。宿主在可执行文件中替换全局分配函数时，这两条路径是否会调用宿主，影响宿主能否在替换函数中委托给 CAORS。原型见[实验提交](https://github.com/synchronized/caors-core/commit/9ea11a0b)。

## 方法与结果

每种情况单独启动进程，先直接调用一次全局分配和释放，确认宿主替换确实生效，再清零计数。对照组使用独立的对齐分配后端。两个委托组分别从一次普通堆申请、首次注册一个长标签开始，宿主替换函数收到请求后调用 `caors::base::allocate`。探针在同一线程第二次进入替换函数时抛出 `std::bad_alloc` 并记录深度。该保护只在实验中启用。

| Release 环境 | 独立宿主后端 | 委托给 CAORS |
| --- | --- | --- |
| Windows x64，MSVC 19.41，静态安装包配动态 CRT（/MD） | CAORS 申请成功，宿主钩子计数 0 | 两条路径均未经过宿主钩子。这组配置没有覆盖递归路径。 |
| Windows x64，MSVC 19.41，将基线内存实现与静态 CRT（/MT）编入同一可执行文件 | 调用 1 次，深度 1，释放成功 | 普通申请、首次标签登记均再次进入宿主钩子，深度 2，由探针中止。关闭委托后重新登记标签获得 ID 1。 |
| Ubuntu 24.04 x64，GCC 14.2、Clang 18.1，基线内存实现编入宿主 | 两种编译器均为深度 1 | 两条委托路径在两种编译器下均到达深度 2。关闭委托后登记成功。见 [Linux 运行记录](https://github.com/synchronized/caors-core/actions/runs/47610481968)。 |

这表明同一套源码在不同链接配置下遇到的分配路径可以不同。若要把“宿主替换函数可委托 CAORS”列入支持范围，应为普通堆的原始块和内部元数据同时提供独立后端，并验证对齐、配对释放、OOM、并发首次使用和关闭期寿命。只调整标签表无法打断普通申请的回调环。

## 复现与边界

在原型提交的工作树运行以下命令。Linux 使用 Ninja 和 Release。Windows 复现 /MT 时使用 VS 2022 x64 generator 并加 `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`。/MD 安装消费对照使用静态包和对应 GLM 安装前缀，设 `P01_ISOLATED_BACKEND=OFF`、`P01_EXPECT_INTERCEPT=OFF`。

```sh
cmake -S tests/prototypes/greenfield-p01 -B build/p01 -G Ninja -DCMAKE_BUILD_TYPE=Release -DP01_ISOLATED_BACKEND=ON -DP01_EXPECT_INTERCEPT=ON
cmake --build build/p01 --config Release
ctest --test-dir build/p01 -C Release -V
```

本轮验证了宿主钩子的调用关系。独立 CAORS 后端、跟踪观察器重入、并发与故障注入仍需后续实验。P01 全项验收和默认后端定稿均待完成。
