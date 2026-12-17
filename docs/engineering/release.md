<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 版本准备与发布

版本源为 [caors_version.cmake](../../cmake/caors_version.cmake)。由 CMake 派生生成头、运行时查询和包版本。按用户授权区分准备、验收及公开发布，公开前执行[发布清单](checklists/release-readiness.md)。

## 准备版本

1. 功能和修复先合入 `main`。从最新 `origin/main` 建立 `release/X.Y.Z`，只提交版本元数据和交付收口。
2. 按[模板](templates/README.md)将 [Unreleased](../../CHANGELOG.md#unreleased) 的完整内容复制到准备 PR，说明受影响的调用方、升级操作和范围。核对 PR 正文已保存后，在同一 PR 中清空已纳入本次的条目，保留标题和未纳入的变化。若放弃发布，将条目恢复到 Unreleased。
3. 核对版本源、生成常量、运行时和安装包精确版本消费。合并后将最终 SHA、工作流和附件摘要记录在准备 PR。不要为记录自身 SHA 改动发布提交。

## 冻结提交与验收

优先在版本准备 PR 的候选分支验收。事先确认仓库允许保留提交的快进更新，且不违反保护规则、审批或必需检查。不能保证时先按正常 PR 流程合并，改在实际合并提交上完整验收。两种路径都需明确合并授权。

1. 刷新远端引用，记录准备 PR、起始 main SHA 和候选完整 SHA。合并后验收取准备 PR 实际合并 SHA，核实它在 `origin/main` 历史中。确认版本、分支、标签可用性及干净工作树。
2. 固定验收提交，在独立工作树核对 `git rev-parse HEAD`、`git status --porcelain` 和工程版本。例：`git worktree add --detach .worktrees/release-verify <完整SHA>`。
3. 按[CI 策略](ci.md)查重，按需执行 `gh workflow run ci.yml --ref <branch> -f profile=release`。也可分别在同一提交手动运行 Linux（full 并启用 contracts）、Windows（full）、Emscripten 和 Linux Stress（full）。核实每次运行的实际 headSha、配置与作业结果，排除 PR 临时合并提交。失败先修复复验，缺少必要平台时阻塞发布。
4. 完成[清单](checklists/release-readiness.md)及下述制品检查，在准备 PR 保存运行链接、验收提交和原始 manifest 摘要。制品独立保留至下载复核完成。

## 快进与回退

只在候选验收模式下执行快进。重新读取远端主线和候选，确认与冻结值一致、主线是候选祖先、PR 指向正确且审批和检查仍有效。用普通非强制推送将 main 快进至已验收的精确提交，再读回远端 SHA 并核对准备 PR 的合并状态。不得强推、绕过规则或用 squash、rebase、合并提交代替快进。

若分支移动、规则变化或快进失败，停止并检查远端实际状态。尚未合入时，更新候选重新验收，或按正常 PR 合并后验收。若已经合入，核实实际提交和主线历史。提交变化时重新完整验收和生成制品，即使文件树相同。丢失或损坏的制品不得直接发布，重新验收实际交付字节。相同 SHA 且制品完整时直接复用，不重复运行矩阵或打包。

## 源码预发布工具

工具维护时运行 `python -B scripts/test_release.py`。测试使用临时 Git 仓库和模拟的 GitHub 操作，不需要发布权限。

在干净的验收工作树根目录执行。需要 Python 3.12+、Git、已登录的 GitHub CLI、CMake、Ninja 和原生编译环境。Windows 使用已加载 VsDevCmd 的开发终端。以下变量表示固定版本、验收提交、准备 PR 编号及独立的新输出目录。`ci` 是该提交统一发布验收的手动运行 ID。若按平台分别验收，将 `--runs "$ci"` 替换为 `--runs "$linux" "$windows" "$web" "$stress"`，顺序不限，两种方式不能混用。先执行版本准备和文档审核，脚本不修改版本文件、不触发 Actions。

```sh
python -B scripts/prepare_release.py --version "$version" --commit "$sha" --out "$out"
python -B scripts/verify_release_candidate.py --out "$out" --runs "$ci"
```

第一步按 Git 树逐项核对归档。第二步核对工作流路径、手动事件、实际提交、全部 17 个作业和成功状态，执行文档检查、源码包联网及离线配置、离线静态构建、Tracy 探针与安装消费，生成 `release-manifest.json` 和 `SHA256SUMS`。仅对可信提交运行。保存整个目录，将输出的 manifest SHA-256 独立记录在准备 PR。验收脚本不能代替清单中的人工审查。调整工作流名称或作业时同步维护 `verify_release_candidate.py` 的验收集合。

仅在获准合并且准备 PR 满足快进条件时执行下一条命令。`base` 是冻结的 main 完整 SHA，`digest` 必须取自先前留存的准备 PR 记录。脚本使用标准 GitHub origin 地址，遇到受保护主线即停止，按正常 PR 合并后验收。合并后验收路径跳过此命令。

```sh
python -B scripts/publish_release.py --out "$out" --manifest-sha256 "$digest" --pr "$pr" --fast-forward "$base"
```

确认 GitHub 已将准备 PR 标为合并且合并 SHA 一致，刷新本地远端引用。先运行只读复核。只有用户明确授权公开该源码预发布版后，才执行带 `--publish` 的命令。脚本重新核对工作流记录，使用相同附件创建带注释的标签和 Release，并自动下载复核。任一步失败先检查实际状态；已有标签会阻止再次执行，不能重建或移动标签。

```sh
python -B scripts/publish_release.py --out "$out" --manifest-sha256 "$digest" --pr "$pr"
python -B scripts/publish_release.py --out "$out" --manifest-sha256 "$digest" --pr "$pr" --publish "v$version" --notes "$notes"
```

## 制品与人工发布

当前可使用经验证提交对应的源码发布；二进制 SDK 只有在完成该批实际文件的干净构建、安装、
consumer 和部署复验后才能交付。`cmake --install` 可用不代表通用 SDK 打包已经完成。

源码归档不包含忽略的依赖缓存；需要下载开发依赖的版本，发布前验证归档的联网冷配置与预填缓存离线配置，
说明详见[第三方依赖指南](../guides/third-party-dependencies.md)。

交付二进制时，说明系统、架构、编译器/工具集、CRT、Debug/Release、Static/Shared、异常/RTTI、
CAORS 配置与私有依赖边界；这类 C++ 库不能仅凭“同为 Windows x64”声称可通用链接。
每批制品附 SHA-256 和提交/环境 manifest；安装 consumer 必须针对将要交付的同一批文件执行。

确认清单通过后，维护者为固定 SHA 创建 `vX.Y.Z` 标签和 GitHub Release，预发布阶段明确标记。
Release 说明引用准备 PR、版本范围和验收证据，包含交付形式、已知限制与迁移方式。
先为该 SHA 创建并推送带注释的标签，再为已推送的标签创建 Release。使用 GitHub CLI 时，`gh release create` 的 `--verify-tag` 要求远端标签已存在；创建前仍须核对该标签解引用后的提交。alpha 源码发布显式使用 `--prerelease`，并上传本次验收的归档、manifest 与校验清单。

## 发布后复核与失败处理

从 GitHub Release 下载验证标签、文件集、字节数和摘要。在准备 PR 回填公开地址、最终结果与限制。中断后先查询实际状态，公开制品有误时发布修订版，不移动标签或替换已发布附件。

### 复核公开下载

在 CAORS 检出中，用已登录的 GitHub CLI 和 Python 3 运行[下载复核脚本](../../scripts/verify_release_download.py)。输入是**发布前验收并留存的原始 manifest 文件**。例如，vX.Y.Z 的本地制品目录为 `build/release/vX.Y.Z/` 时，可执行：

```sh
python scripts/verify_release_download.py --manifest build/release/vX.Y.Z/release-manifest.json
```

脚本读取 manifest 的版本、提交和预发布标记，核对远端带注释标签、Release 状态和附件名称，在新临时目录下载附件，比对归档字节数、SHA-256、公开 manifest 与校验清单。成功返回 0；失败返回非零并指出原因，供维护者调查。复核通过后把结果写回准备 PR。后续自动化范围见[发布自动化方向](../roadmap.md#发布自动化)。

## 本机离线交付复验

在已初始化的 Windows x64 MSVC 开发终端中，从干净检出运行
[本地验证脚本](../../scripts/verify_local_package.py)。需要 Python、Git、CMake、Ninja 和
[固定的 caors-build 和 GLM 源码归档](../guides/third-party-dependencies.md)。将 `--archives` 指向已准备的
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
