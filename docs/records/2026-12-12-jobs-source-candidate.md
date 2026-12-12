<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# JOB-009 · v0.11 Jobs 功能分支源码候选

本批从 `a228ce14` 收口升级说明与 Unreleased 条目，在 `feature/jobs-foundation` 上固定候选提交 `36d5404b5890127ee9313fac3083ab8e63977055`。源码目标为 v0.11.0 alpha。按仓库分支流程，候选内 CMake 源版本仍为 0.10.0，正式版本号由主线集成后的发布准备分支更新。用户接入步骤见[升级指南](../guides/upgrade-v0-11.md)，行为与失败契约见[Jobs 参考](../reference/jobs.md)。

## 归档身份

| 项目 | 值 |
| --- | --- |
| 归档 | `caors-jobs-v0.11-candidate-36d5404b.tar.gz` |
| 文件数 / 压缩字节数 | 1,064 / 1,662,145 |
| SHA-256 | `3ebc06685aaf928e8f60b9bb8ae19e9ac3ec8a352f7187e52980c4a9ade3b999` |
| 本机目录 | `build/jobs-preflight/job-009/36d5404b/`，包含归档、`candidate-manifest.json`、`SHA256SUMS` 和验证日志 |

使用以下命令从提交生成归档。随后读取 tar 的每个文件，按 Git blob 格式重新计算对象 ID，并与该提交的递归树逐项比较。文件路径集合、内容、执行位和唯一性全部吻合。源码包包含已提交的项目文件，下载型依赖通过外部已准备的缓存提供。

```sh
git archive --format=tar.gz --prefix=caors-jobs-v0.11-candidate-36d5404b/ -o caors-jobs-v0.11-candidate-36d5404b.tar.gz 36d5404b5890127ee9313fac3083ab8e63977055
```

## 解包构建与安装消费

从同一归档解包目录分别配置 Windows x64 MSVC 共享 Release 和 Emscripten 单线程静态 Release。两个 producer 均启用 `CAORS_DEPENDENCY_OFFLINE=ON`，通过 `CAORS_DEPENDENCY_SOURCE_CACHE_DIR` 使用仓库预填缓存；构建目录、安装前缀与 consumer 构建目录独立。对解包后的文档核对了本批升级改动中的仓库内链接目标。

| 平台 | 归档构建与安装 | 独立消费结果 |
| --- | --- | --- |
| Windows x64，MSVC 14.41，共享 Release | 成功 | Jobs 与 Async Jobs 两项通过，2/2。 |
| Web wasm32，Emscripten 5.0.6，静态 Release | 成功 | Node 运行同两项通过，2/2。 |

两个 Jobs 消费端均调用了手动调度、定向推进与同步执行；Async Jobs 消费端验证了作业完成后在协程所属执行器恢复。两端 CMake 配置、构建、安装与 CTest 的退出码均为 0。

复验时将 `$src` 指向解包源码，`$prefix` 指向该平台的全新安装目录。Windows 在 VS 2022 x64 开发环境中使用 `windows-msvc-release`；Web 先加载 emsdk，配置时通过 `emcmake cmake` 选择 `emscripten-static-release` 及 Ninja，consumer 额外传入 `-DCMAKE_CXX_FLAGS=-fexceptions` 和 `-DCMAKE_EXE_LINKER_FLAGS=-sDISABLE_EXCEPTION_CATCHING=0`。

```powershell
cmake --preset windows-msvc-release -S $src -B $build "-DCMAKE_INSTALL_PREFIX=$prefix" "-DCAORS_DEPENDENCY_SOURCE_CACHE_DIR=$cache" -DCAORS_DEPENDENCY_OFFLINE=ON -DCAORS_BUILD_TESTING=OFF -DBUILD_TESTING=OFF -DCAORS_BUILD_EXAMPLES=OFF
cmake --build $build --parallel 3
cmake --install $build
cmake -S "$src/tests/installed_package/components" -B $consumer -G Ninja -DCMAKE_BUILD_TYPE=Release "-Dcaors_DIR=$prefix/lib/cmake/caors"
cmake --build $consumer --target jobs_test async_jobs_test --parallel 2
ctest --test-dir $consumer -R '^caors\.component\.(jobs|async_jobs)$' --no-tests=error --output-on-failure --timeout 90
```

## 发布前剩余事项

- [JOB-007](2026-12-12-jobs-platform-acceptance.md)记录实现提交上的 Windows/Web 全量 CTest 和浏览器、迁移前缀证据；[JOB-008](../../benchmarks/results/2026-12-12-jobs-drivers.md)记录独立进程的性能测量。本批在固定归档上验证安装消费，范围与两项先前验证分别记录。
- Linux x64 的 GCC/Clang 静态和共享 Release、Clang ASan 与 UBSan 六组按本轮约定留缺。可继续主线集成，完整发布验收仍要求在最终 SHA 上补齐这些组合，并按[发布清单](../checklists/release-readiness.md)复核 Windows、Web 以及最终制品。
- 仓库后续流程为功能合入 main、建立版本准备分支、更新版本并固定最终 main SHA。届时重新生成对应源码归档、manifest 及校验清单；本记录中的哈希只对应上述功能分支快照。公开标签与 Release 另行授权。
