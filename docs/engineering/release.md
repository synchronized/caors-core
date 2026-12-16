<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 版本准备与发布

版本源为 [caors_version.cmake](../../cmake/caors_version.cmake)。由 CMake 派生生成头、运行时查询和包版本。按用户授权区分准备、验收及公开发布，公开前执行[发布清单](checklists/release-readiness.md)。

## 准备版本

1. 功能和修复先合入 `main`。从最新 `origin/main` 建立 `release/X.Y.Z`，只提交版本元数据和交付收口。
2. 按[模板](templates/README.md)将 [Unreleased](../../CHANGELOG.md#unreleased) 的完整内容复制到准备 PR，说明受影响的调用方、升级操作和范围。核对 PR 正文已保存后，在同一 PR 中清空已纳入本次的条目，保留标题和未纳入的变化。若放弃发布，将条目恢复到 Unreleased。
3. 核对版本源、生成常量、运行时和安装包精确版本消费。合并后将最终 SHA、工作流和附件摘要记录在准备 PR。不要为记录自身 SHA 改动发布提交。

## 验收最终 main 提交

版本准备 PR 合并后，获取并固定最终 main SHA。确认最终提交已进入 origin/main；
干净工作树中的源版本、生成版本与目标标签 `vX.Y.Z` 一致，标签尚未使用。
可用 `git fetch origin main` 后的 `git rev-parse origin/main` 取得完整 SHA，核对它与版本准备 PR 的合并提交一致，再从主检出创建独立的干净工作树：

```sh
git worktree add --detach .worktrees/release-verify <最终完整SHA>
```

若 main 已前进，从版本准备 PR 取得合并提交，用 `git merge-base --is-ancestor <最终完整SHA> origin/main` 核实它仍在主线历史中。在验证工作树运行 `git status --porcelain` 和 `git rev-parse HEAD`，确认没有待提交内容且 HEAD 与发布对象一致。按[CI 策略](ci.md)查验每个工作流实际运行的 `headSha`，归档、manifest 和标签始终使用这一 SHA。

按[CI 策略](ci.md)在固定提交上完成适用矩阵和专项。确认工作流实际运行的 SHA。失败时先修复并重新固定提交，保留失败和复验证据。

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
