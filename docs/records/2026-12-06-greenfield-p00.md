<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P00 组件消费与共享 Runtime 实验

基线 `7868390b` 的库源码与 v0.9.0 标签一致。该版的 `caors` 目标公开链接 GLM，使用外部 GLM 构建时，安装包会无条件查找它。独立工作树中的原型保留同一个 CAORS 二进制，将普通组件与 Math 的安装导出分组，仅由 Math 与聚合入口引入 GLM。实验源码固定在[提交 374b1593](https://github.com/synchronized/caors-core/commit/374b15931e6b3869bb5d1233f187e76d53fd8598)，生产实现尚待设计评审。

## Windows 验证

Windows x64，Visual Studio 2022、MSVC 19.41.34123、Windows SDK 10.0.22621.0、CMake 4.5.1、GLM 1.0.3。生产者使用 VS generator，安装消费者使用 Ninja，均为 Release。

| 实验 | 结果 |
| --- | --- |
| 构建树单组件及聚合入口 | Base、Platform、Memory、Identity、Data、Math、聚合入口分别编译、链接并运行。共享、静态各 7 项通过。 |
| 安装后的独立工程 | 两种安装各通过 9 项测试。5 个非 Math 组件分别在禁用 GLM 查找时运行，编译探针同时检查 GLM 头与配置宏不可见。Math 和聚合入口取得 GLM 的深度约定。单独请求 Math 并禁用 GLM 时，配置按预期失败。 |
| 共享 Runtime | 宿主先登记额外类型，再与两个 DLL 查询共同类型及同一驻留名。三者的默认资源地址、驻留文本地址相同，类型编号均为 2。`dumpbin /dependents` 显示三个模块都导入 caors.dll。 |
| 私有静态副本反例 | 同一宿主与两个 DLL 各自静态链接 CAORS，默认资源与驻留文本各出现三个不同地址。类型编号依次为 2、1、1；三个模块均无 caors.dll 导入。实验只取样比较，未跨副本传递待释放的对象。 |
| 可见的依赖边 | 按基线目录统计公开头的直接 include 649 条，私有头和实现 521 条，其中按目录识别的跨模块 detail 引用共 18 条。候选 Base 的 5 个头、3 个实现通过小范围白名单检查。分别向公共头与私有实现注入 GLM 头和内存资源头，两项模拟违规均被检出。统计不展开条件宏，旧目录也不等于新模块归属。 |

## Linux 验证

Debian 13 x64，GCC 14 与 Clang 19，分别构建 Release 的共享、静态安装包。普通组件禁用 GLM 查找，Math 与聚合入口使用同一 GLM 1.0.3 外部前缀。静态反例中，宿主先登记另一类型，以区别共享编号和各副本独立发号。

- [首轮实验](https://github.com/synchronized/caors-core/actions/runs/47610177711)中两种编译器的共享组通过。静态组的三个默认资源地址各异，共同类型编号均为 2，未达到私有副本的隔离预期。仅凭编号相等判断两个模块属于同一 Runtime 会得到错误结论。
- [可见性调整](https://github.com/synchronized/caors-core/commit/db3201a6)仅作用于私有静态反例：宿主和插件隐藏 C++ 模板符号，显式导出插件探针入口。测试条件保留对资源、驻留名及类型编号的检查。[修订后的四组运行](https://github.com/synchronized/caors-core/actions/runs/47610448546)全部通过，每组 7 项构建树测试及 8 项安装消费测试。两种编译器的私有静态反例均得到三个不同资源地址，类型编号为 2、1、1；共享组均为一个资源地址，编号为 2、2、2。可在原型分支手动运行 Linux 工作流并选择 `greenfield_p00` 复现。
- 替代方案是由各逻辑组件链接同一共享 Runtime，或者让私有 Runtime 之间只传明确定义的数据协议。此次共享配置在宿主和两个共享库中成功观察到相同的默认资源、驻留名及编号。

## 旧 Map 键对照

v0.9.0 允许同一个 Map 以布尔 `true`、有符号整数 `1` 和字符串 `"true"` 保存三个不同的值。独立消费者构造该 Map，经 v1 自描述 JSON 和 MessagePack 分别编码、解码，两份结果均与原 Map 相等。自动把布尔键转为整数或字符串会与已有键冲突。宿主已确认没有需要迁移的历史存档，此样例仅作为 v0.9.0 行为对照。

## Windows 复现

在原型提交的工作树打开 x64 MSVC 开发终端。以下命令假定 `$glmPrefix` 是仅安装 GLM 1.0.3 的前缀，`$out` 是本次实验的绝对输出目录。GLM 可从仓库版本目录指定的源码以 `GLM_BUILD_LIBRARY=OFF` 单独安装。

```powershell
$probe = 'tests/prototypes/greenfield-p00'
python "$probe/include_inventory.py" > "$out/include-edges.csv"
python "$probe/base_boundary.py" --negative-controls
foreach ($kind in 'SHARED', 'STATIC') {
    cmake -S "$probe/producer" -B "$out/$kind" -G 'Visual Studio 17 2022' -A x64 "-DCAORS_LIBRARY_TYPE=$kind" "-DCMAKE_PREFIX_PATH=$glmPrefix" "-DCMAKE_INSTALL_PREFIX=$out/pkg-$kind" -DBUILD_TESTING=OFF -DCAORS_BUILD_EXAMPLES=OFF
    cmake --build "$out/$kind" --config Release --parallel 3
    ctest --test-dir "$out/$kind" -C Release --output-on-failure
    cmake --install "$out/$kind" --config Release
    python "$probe/verify.py" "$out/pkg-$kind" "$glmPrefix" "$out/verify-$kind"
    dumpbin /dependents "$out/verify-$kind/topology/probe.exe"
}
```

消费者目录生成 `compile_commands.json`，MSVC 链接器为宿主和两个 DLL 生成 `.map`。禁用 GLM 的配置反例可在新的构建目录对 `consumer` 指定 `P00_COMPONENT=math`、`CMAKE_DISABLE_FIND_PACKAGE_glm=TRUE`，将 `CMAKE_PREFIX_PATH` 仅指向共享包安装前缀。

## 验收边界

Windows 与 Linux 的实验覆盖消费接口及链接拓扑。完整 Runtime 的生产构建仍用 GLM，组件共用安装头目录。全库内部编译依赖检查需在模块归属明确后扩展；二进制裁剪能力尚待单独验证。这些限制应在阶段 1 评审时保留。
