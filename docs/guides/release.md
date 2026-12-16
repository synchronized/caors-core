<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 版本准备与发布流程

CAORS 采用人工发布。版本准备 PR、最终提交验收和对外发布可以分次进行。维护者可以分别委托 Agent：

| 请求 | 本次交付 |
| --- | --- |
| “准备 X.Y.Z，交付 alpha 源码” | 核对范围与阻塞项，从最新 `origin/main` 建立 `release/X.Y.Z`，提交版本准备 PR 和候选验收记录。 |
| “验收 X.Y.Z” | 在准备 PR 已合入后固定完整提交 SHA，按清单验证该提交并校验本批制品，给出证据、失败项或待验证项。 |
| “公开发布已验收的 X.Y.Z” | 核对版本、固定 SHA、预发布标记和交付物，创建标签和 GitHub Release，从公开入口下载复核并回写结果。 |

Linux、Windows、Emscripten 和压力验证使用仓库已有工作流。打包、创建标签和公开发布由维护者执行。发布后的附件可用只读脚本复核。

## 本机离线交付复验

在已初始化的 Windows x64 MSVC 开发终端中，从干净检出运行
[本地验证脚本](../../scripts/verify_local_package.py)。需要 Python、Git、CMake、Ninja 和
[固定的 caors-build 和 GLM 源码归档](third-party-dependencies.md)。将 `--archives` 指向已准备的
缓存 archives 目录。每次使用一个新输出目录，保留历史证据。

```powershell
python -B scripts/verify_local_package.py --archives vendor/cache/archives --output build/verify-static --linkage STATIC
python -B scripts/verify_local_package.py --archives vendor/cache/archives --output build/verify-shared --linkage SHARED
```

脚本从当前 Git 提交创建源码归档，另存有固定摘要的 caors-build 和 GLM 归档。只有二者合用才满足本次离线重建条件。
按 Release 配置构建，不启用测试或基准的生产端依赖。
独立的 CaorsBuild 和 SDK 验证从新位置解压并移走原前缀后执行。共享模式另从运行时包启动两个宿主。
目标机仍需匹配的 MSVC 运行库。静态模式由最终宿主携带代码，无独立 CAORS DLL。

输出的 `artifacts` 目录包含各归档、逐文件摘要、`release-manifest.json` 与 `SHA256SUMS`。
本机清单带有 `purpose=local-verification`，仅说明本次复验输入和输出。它不含对外标签或预发布声明，
不能作为发布清单上传。复验不创建发布分支、标签或 Release，不证明重复构建字节一致。

## 职责和事实来源

| 内容 | 维护入口 |
| --- | --- |
| 工程版本 | [caors_version.cmake](../../cmake/caors_version.cmake) 的 `CAORS_PROJECT_VERSION`；根 `project()` 读取并派生版本组件 |
| 版本范围、任务依赖、发布出口 | [versions](../versions/README.md) 中对应版本文档 |
| 单项实现与待办 | Issue 或 PR，不复制版本清单 |
| 用户可见变化、破坏性影响和迁移入口 | [CHANGELOG](../../CHANGELOG.md) |
| 版本验证条件 | [发布清单](../checklists/release-readiness.md) |
| 最终提交、环境、测试与制品结果 | 按[验收模板](../templates/release-acceptance.md)在 `docs/versions/` 建立的验收文件|
| 当前兼容和稳定性政策 | [API 稳定性](../reference/api-stability.md) |

生成头 `caors/version.h` 由 `include/caors/version.h.in` 从工程版本生成；运行时版本查询来自同一组常量。
不要手改生成头或在 README 另维护版本号。CMake 包版本匹配策略不等同于 API/ABI 稳定承诺。

## 分支与阶段

```text
feature / fix ──PR──> main ──创建 release/X.Y.Z
                                  │
                         版本范围、版本号、变更和验收收口
                                  │
                             版本准备 PR
                                  ↓
                                 main
                                  │
                       固定最终 SHA，干净构建与完整验收
                                  │
                         制品验证 → tag / Release → 下载复核
```

main 是唯一集成分支。功能和修复先通过各自 PR 合入 main；release 分支从最新 origin/main 创建，
只承载版本号、变更记录、版本文档和验收收口，不作为第二个功能集成分支。
若准备期间发现必须修复的缺陷，先按 fix 流程合入 main，再把 main 合入 release 分支。
默认不重写共享分支历史，不自动执行强推。版本准备 PR 合并后，短期 release 分支即可结束。

## 1. 确定版本范围

从[版本模板](../templates/version-plan.md)建立 `docs/versions/vX.Y.Z.md`，明确目标、非目标、
关联任务、依赖、承诺平台、源码或二进制交付形式，以及阻塞项。
不把整个库笼统声明为稳定，也不把已经完成的旧功能自动纳入本次发布范围。
CAORS 仍处于早期阶段，破坏性调整必须记录影响和升级操作，但不新增稳定 C++ ABI 承诺。

## 2. 准备版本提交

在 release 分支中完成：

1. 修改 `cmake/caors_version.cmake` 中唯一的工程版本，确认生成常量、版本函数及包版本一致。
2. 把 CHANGELOG 的相应 Unreleased 内容移入带版本、日期的章节，保留新的 Unreleased 入口。
3. 版本文档固定范围与门槛；关联任务标明真实完成范围与延期，不保留虚假的“已通过”。
4. 建立候选验收文件，记录当前提交与验证证据；发布状态写“候选验收中/已验收，尚未发布”。
5. 相关文档、示例、迁移说明和已知限制完成收口，检查 diff 后提交、推送并创建版本准备 PR。

源码、CMake、依赖或版本配置有变化时按[CI 策略](ci.md)验证，不能把版本准备当作纯 Markdown 改动。
发布前必须已说明范围和风险，不能等 tag 创建后再补关键兼容事实。

## 3. 验收最终 main 提交

版本准备 PR 合并后，获取并固定最终 main SHA。确认最终提交已进入 origin/main；
干净工作树中的源版本、生成版本与目标标签 `vX.Y.Z` 一致，标签尚未使用。
可用 `git fetch origin main` 后的 `git rev-parse origin/main` 取得完整 SHA，核对它与版本准备 PR 的合并提交一致，再从主检出创建独立的干净工作树：

```sh
git worktree add --detach .worktrees/release-verify <最终完整SHA>
```

若 main 已前进，从版本准备 PR 取得合并提交，用 `git merge-base --is-ancestor <最终完整SHA> origin/main` 核实它仍在主线历史中。在验证工作树运行 `git status --porcelain` 和 `git rev-parse HEAD`，确认没有待提交内容且 HEAD 与发布对象一致。按[CI 策略](ci.md)查验每个工作流实际运行的 `headSha`，归档、manifest 和标签始终使用这一 SHA。

执行[发布清单](../checklists/release-readiness.md)，最终 SHA 的证据先保存在按 SHA 标识的 CI 运行、
制品 manifest 或发布附件；发布后把这些链接写回验收文件，不为写入自身 SHA 而改变已冻结的发布提交。
预发布标记不能替代检查；不能覆盖的平台应从承诺交付范围中移除并明确说明，或等待环境补齐。
自动创建 tag 前的门禁尚未实现，目前由维护者按清单逐项执行。

## 4. 制品与人工发布

当前可使用经验证提交对应的源码发布；二进制 SDK 只有在完成该批实际文件的干净构建、安装、
consumer 和部署复验后才能交付。`cmake --install` 可用不代表通用 SDK 打包已经完成。

源码归档不包含忽略的依赖缓存；需要下载开发依赖的版本，发布前验证归档的联网冷配置与预填缓存离线配置，
说明详见[第三方依赖指南](third-party-dependencies.md)。

交付二进制时，说明系统、架构、编译器/工具集、CRT、Debug/Release、Static/Shared、异常/RTTI、
CAORS 配置与私有依赖边界；这类 C++ 库不能仅凭“同为 Windows x64”声称可通用链接。
每批制品附 SHA-256 和提交/环境 manifest；安装 consumer 必须针对将要交付的同一批文件执行。

确认清单通过后，维护者为固定 SHA 创建 `vX.Y.Z` 标签和 GitHub Release，预发布阶段明确标记。
Release 说明引用对应 CHANGELOG、版本范围和验收记录，包含交付形式、已知限制与迁移方式。
先为该 SHA 创建并推送带注释的标签，再为已推送的标签创建 Release。使用 GitHub CLI 时，`gh release create` 的 `--verify-tag` 要求远端标签已存在；创建前仍须核对该标签解引用后的提交。alpha 源码发布显式使用 `--prerelease`，并上传本次验收的归档、manifest 与校验清单。

## 5. 发布后复核与失败处理

从实际 Release 下载入口重新获取制品，检查文件集、SHA-256、manifest、标签 SHA 和下载状态。
源码制品核对归档内容与标签；二进制制品核对已验收字节，不能只重用本地原文件证明下载成功。
确认后将版本文档和验收文件更新为“已发布”，附公开链接及复核结果；发布前不可提前写已发布。
这一更新只记录公开事实，不用来补做发布前未完成的设计或验收。

构建或发布前检查失败时停止，修复后重新固定提交与验证。
若已经公开的标签或制品存在问题，记录失败证据并发布修订版本，不移动公开标签或静默替换制品。
发布操作中断或网络超时时先查询真实 tag/Release 状态，不盲目重试造成提交或制品不一致。

### 复核公开下载

在 CAORS 检出中，用已登录的 GitHub CLI 和 Python 3 运行[下载复核脚本](../../scripts/verify_release_download.py)。输入是**发布前验收并留存的原始 manifest 文件**。例如，v0.9.0 的本地制品目录为 `build/release/v0.9.0/` 时，可执行：

```sh
python scripts/verify_release_download.py --manifest build/release/v0.9.0/release-manifest.json
```

脚本读取 manifest 的版本、提交和预发布标记，核对远端带注释标签、Release 状态和附件名称，在新临时目录下载附件，比对归档字节数、SHA-256、公开 manifest 与校验清单。成功返回 0；失败返回非零并指出原因，供维护者调查。复核通过后把结果写回验收文件。后续自动化范围见[发布自动化方向](../roadmap.md#发布自动化)。
