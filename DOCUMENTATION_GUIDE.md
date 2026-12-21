<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# CAORS 文档规范

## 当前分支的事实来源

以当前源码、公共头、构建目标和测试为准。使用者无需了解以前的接口即可完成任务。删除或改名时同时更新示例、索引、调用方和受影响的说明，避免并列维护新旧写法。

| 读者的问题 | 维护入口 |
| --- | --- |
| 如何开始 | 根 README 和[文档中心](docs/README.md) |
| 如何执行一项操作 | [指南](docs/guides/README.md) |
| 为什么有这些边界 | [概念](docs/concepts/README.md) |
| 现在能调用什么 | [参考](docs/reference/README.md)及公共头 Doxygen |
| 如何构建、评审和交付 | [工程维护](docs/engineering/README.md) |
| 还有什么待验证 | [路线图](docs/roadmap.md)与[目标设计](docs/design/README.md) |
| 尚未发布的兼容变化 | [CHANGELOG](CHANGELOG.md) 的 Unreleased |
| 固定版本及验收 | Git 标签、发布准备 PR、GitHub Release 和制品清单 |

## 目录与导航

`docs/` 根仅保留 `README.md` 和 `roadmap.md`。每个专题放在最贴近用途的目录，使用小写英文单词和连字符，目录入口为 `README.md`。新增或移动页面时更新分类索引、文档中心的阅读路径及所有引用。一个事实只设一个维护入口，其他页使用相对链接。

日常计划、执行日志和逐版迁移教程不进入主线。发布前把用户可见的不兼容点和对应操作记入 Unreleased。版本准备 PR 保存完整说明，发布时转入 GitHub Release，证据由工作流、清单和 PR 承载。历史源码和文档按标签查阅。已公开的链接须有可访问的固定目标。

## 设计与实现

设计页只记录仍有效的目标、约束、取舍与验证条件，候选接口必须明确标识。实现落地时，将行为契约写入参考、原理写入概念、操作步骤写入指南，并移除已完成的目标条目。临时计划留在本地，协作范围与未完成事项写在 Issue 或 PR。存档格式的版本兼容和安装包迁移属于当前行为，须保留。

## CAORS 专项要求

- 使用中文说明，保留英文 API 标识；自有 Markdown 使用统一 SPDX/MIT 和 CAORS 版权头、UTF-8、LF。
- 参考文档重点说明所有权、借用有效期、长期/临时内存资源、线程和回调线程、错误与失败行为。
- 涉及跨 DLL/插件、类型身份和卸载时，链接现有 ABI 与模块边界说明，避免承诺独立稳定 C++ ABI。
- 协程、请求、资源缓存等说明应区分句柄存活与服务存活，区分取消请求与工作实际停止。
- 已删除的接口不得出现在现行示例或入口摘要中；旧名称的映射仅用于待发布变更和发布说明。
- 可编译的完整示例放在 `examples/`，文档保留必要片段并链接源码；伪代码明确标注。
- MSVC 命令沿用构建指南的开发环境约束；编译探针、相关回归、全量测试和性能测量分别说明覆盖范围。
- 性能记录遵守 `benchmarks/results/README.md`，区分显式 resource 与全局分配、采样吞吐与饱和吞吐。

## 提交检查

运行 `python scripts/check_docs.py` 和 `git diff --check`。手工核对命名、归属、行为、示例所需头文件和错误路径。对有变化的完整示例做编译或运行验证。纯文档变更无需启动全平台构建。修改 Agent 工作约束须同步项目输入，再按[开发流程](docs/engineering/development.md)生成并校验。

检查脚本按配置、构建和测试阶段核对 README 与文档中直接写出的 CMake、CTest 和 `msvc.ps1` 预设名，
跳过变量和占位符。构建指南常用选项表中的 `CAORS_*` 名称须能在根 CMakeLists.txt 或 `cmake/*.cmake`
中找到显式选项或缓存声明。默认值、平台条件和运行结果仍需单独核实。

### 验证完整示例

在已初始化编译器的终端使用空的源码输出目录，将 `/path/to/prefix` 换成当前安装前缀。下面的命令提取入门、日志、PMR 和序列化程序，并为 [Meta 片段](docs/reference/meta/type.md) 补齐头文件和入口，再编译运行。共享库需按[构建指南](docs/guides/build.md)配置运行时搜索路径。

```sh
python scripts/check_docs.py --examples build/doc-examples
cmake -G Ninja -S build/doc-examples -B build/doc-tests -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/path/to/prefix
cmake --build build/doc-tests
ctest --test-dir build/doc-tests --no-tests=error --output-on-failure
```
