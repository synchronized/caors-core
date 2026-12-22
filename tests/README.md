<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Tests

本目录存放 CAORS 的行为测试。测试按主题分组，并采用“叶子目录生成测试可执行文件”的组织方式。

## 运行

使用 CTest 运行当前 preset 对应测试：

```sh
ctest --preset windows-clang-debug
ctest --preset linux-gcc-static-debug
```

关闭测试目标：

```sh
cmake --preset windows-clang-debug -DCAORS_BUILD_TESTING=OFF
```

测试框架使用锁定的 Catch2 源码缓存，优先复用父项目完整目标；首次获取、离线与并发规则见[依赖指南](../docs/guides/third-party-dependencies.md)。

Emscripten 使用独立的公共头与协议测试集合，真实浏览器和安装消费端另行验证；范围与命令见 [Web 指南](../docs/guides/emscripten.md)。

## 按标签筛选

构建完成后先用 `-N` 预览，再去掉 `-N` 执行。以下以已有的 Linux 构建为例。
`-L` 接受正则表达式。重复使用 `-L` 要求同时匹配，单个表达式中用 `|` 表示任选其一。

```sh
ctest --preset linux-gcc-static-debug --print-labels
ctest --preset linux-gcc-static-debug -N -L '^(memory|containers)$'
ctest --preset linux-gcc-static-debug -L '^memory$' -L '^allocation$' --no-tests=error --output-on-failure
ctest --preset linux-gcc-static-debug -L '^concurrency$' --no-tests=error --output-on-failure
```

| 维度 | 标记规则 |
| --- | --- |
| 模块或主题 | 普通测试使用首级目录名。组合入口如 `events_async` 同时标记 `events` 和 `async`，便于任一模块检索。 |
| 测试类型 | 每组选择一个主类型。`unit` 检查模块行为，`integration` 检查协作，`consumer` 检查使用方，`contract` 检查工程或平台约束。 |
| 风险 | 按实际覆盖追加 `allocation`、`lifetime`、`concurrency`、`abi`，可同时命中多个。 |

CTest 按整组执行。只运行组内某些用例时，可对相应 Catch2 程序使用 `--list-tags` 和用例标签。
按模块筛选不会自动包含所有下游依赖。改动公共分配器时，可先用 `-L '^(memory|containers|allocation)$'`，
再按受影响的下游补验。主构建中的 `consumer` 包含源码组件消费，安装及迁移还须运行[安装验证脚本](../docs/guides/build.md#安装验证脚本)。

新增普通测试组后，在本目录的 CMakeLists.txt 中核对自动分类和风险标签。自定义测试在注册目录调用
`caors_configure_test(my_test PROJECT caors MODULES memory TYPE unit RISKS allocation)`。
项目、模块、类型和风险同时生成短标签和带维度的标签。父工程可用
`ctest -L '^project[.]caors$' -L '^module[.]memory$' -L '^risk[.]allocation$'`
筛选同时满足三个条件的测试。用 `ctest --show-only=json-v1` 核对当前配置。不同平台和链接方式的测试集合可能不同。

## CMake 集成检查

`caors.cmake.parent_project` 通过独立父工程配置验证 `add_subdirectory()` 接入：父工程同名通用函数
和工程版本保持有效，CAORS 警告选项不向下游传播，生成头与安装包版本使用同一版本来源。
该用例仅运行 CMake 配置，不编译父工程探针。

## 目录与发现规则

`tests/CMakeLists.txt` 会扫描 `tests/` 下的主题目录。普通目录按叶子目录生成测试目标；如果某个目录
提供自己的 `CMakeLists.txt`，则交给该目录自行处理。

叶子目录是指没有更深测试子目录、并包含测试源文件的目录。每个叶子目录递归收集这些文件：

- `*.cpp`
- `*.hpp`
- `*.h`

每个叶子目录生成一个测试目标，目录路径会先转换为合法 C 标识符：

```text
tests/<topic>/<leaf>/ -> caors_<topic_identifier>_<leaf_identifier>_test
```

同时注册一个 CTest 用例：

```text
caors.<topic>.<leaf>
```

例如 `tests/serialization/core/` 会生成：

```text
caors_serialization_core_test
caors.serialization.core
```

如果一级主题目录本身就是叶子目录，也会直接生成 `caors.<topic>`，例如 `tests/config/`。

非叶子分组目录不直接放置 `.cpp` 文件。模块共享测试辅助头文件可以放在模块根目录，例如
`tests/serialization/serialization_test_support.h`；生成测试目标时会把叶子目录和父级测试目录都加入
include 路径。

## 新增测试

新增测试时遵循以下规则：

- 同一叶子主题下的不同特性可以放到不同 `*.cpp` 文件中。
- 新主题直接新增 `tests/<topic>/`，简单主题可以把它作为叶子目录。
- 大主题优先拆成 `tests/<topic>/<leaf>/`，避免单个测试目标过大导致链接变慢。
- 测试文件使用 Catch2，优先覆盖公共 API 的行为、错误路径和边界条件。
- 普通行为测试应优先使用公开入口，例如 `meta::type`、`meta::type::capability<Capability>()`
  和 `any_ref::capability<Capability>()`。直接使用 `storage_ops()`
  或 detail 辅助类型的测试应集中在对应的 meta/native_descriptor 高级主题中。
- 新增功能时优先补充对应叶子主题测试，避免把无关测试塞进已有文件。

## 头文件测试

`tests/headers/` 除了生成所有公开头文件的自包含编译测试，也可以放置手写 include 边界测试。
这类测试应使用公开 API，验证细粒度头只暴露约定能力，避免模块重新依赖隐式包含。

## 文件命名与拆分

- 文件名使用小主题，例如 `vector_test.cpp`、`registration_test.cpp`、`object_ref_test.cpp`，详细场景写在 TEST_CASE 名称中。
- 不重复父目录已有的主题前缀；保持名称简短，避免 Windows/CMake/Ninja 对象路径长度问题。
- 同一主题可包含多个 TEST_CASE；当文件过大或 helper 冲突时再拆分，不按每个用例机械创建文件。
