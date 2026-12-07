<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P03 两个插件的原生类型编号对照

v0.9.0 的 [type_id_of](https://github.com/synchronized/caors-core/blob/v0.9.0/include/caors/base/type_id.h) 对 T 移除顶层 cv/ref，将编译器提供的名称传给[共享 Runtime](https://github.com/synchronized/caors-core/blob/v0.9.0/src/caors/base/type_id.cpp)，然后在模板入口缓存返回的编号。名称表按完整文本驻留。原有契约将匿名和局部类型的使用限制在本模块。

## 基线

[原型提交 fb277b4c](https://github.com/synchronized/caors-core/commit/fb277b4c) 从 `7868390b` 构建一个宿主、两个插件和一个共享 Runtime。三个模块包含相同的共享类型定义。两个插件分别编译同一份源文件，各自的匿名命名空间都定义了 `local_state`。这两个类型在 C++ 中相互独立。探针只比较编号，各模块仅操作自身的类型。

| Release x64 | 共享头类型，宿主 / A / B | 插件 A 私有类型 | 插件 B 私有类型 |
| --- | --- | --- | --- |
| Windows MSVC 19.41 | 1 / 1 / 1 | 2 | 2 |
| Ubuntu GCC 14 | 1 / 1 / 1 | 2 | 2 |
| Ubuntu Clang 18 | 1 / 1 / 1 | 2 | 2 |

这组构建中，现有机制可以识别共同定义的类型，也会给语言层不同的同名局部类型分配相同编号。数字仅对该次进程有效。重复查询、顶层限定符归一化、void 无效、指针目标的 const 区分也已检查。可从实验工作树配置 `tests/prototypes/greenfield-p03` 为独立 CMake 工程，构建 Release 并运行 CTest。[Linux 运行记录](https://github.com/synchronized/caors-core/actions/runs/47623851733)

## 登记时机的评审结论

现有 [owned_object](../../include/caors/core/owned_object.h) 在构造时按值保存类型编号，[类型描述符](../../include/caors/meta/detail/type_descriptor_model.h)也在首次构造时记录编号。若允许同一类型先取模块私有编号、稍后改为共享编号，已保存的对象和描述符都会保留旧值。

评审已采纳[首次查询前完成共享登记的规则](../plans/greenfield/identity-core.md#identity)。上表记录 v0.9.0 基线。以下实验验证采用该规则的候选。

## 模块域与显式共享

[实验分支提交 6a63dafe](https://github.com/synchronized/caors-core/commit/6a63dafe) 为每次模块加载建立独立的域。查询方显式传入域，以去除顶层 cv/ref 的类型标记查找编号。共享 Runtime 统一发号，模块首次查询与绑定在同一把域锁内决定结果。宿主为共同头文件中的类型声明带类型的编号，插件在首次使用前绑定。模板标记只在本域内比较。宿主在关闭动态库前销毁该次加载的域，并在下次加载时新建域。

| 场景 | 实测结果 |
| --- | --- |
| 两个插件、共同头、模块私有类型 | 共同类型在宿主、两个插件和插件的第二个翻译单元均返回同一编号。两个插件各自的同名私有类型得到不同编号。顶层 const/ref、指针目标 const 及 void 的规则通过检查。 |
| 已发号后补登记 | 补登记返回冲突，重复查询仍返回原私有编号。同一插件中的另一类型随后绑定成功。空共享凭据、重复相同绑定和不同绑定分别报告缺失、重复和冲突。 |
| 并发首次访问 | 8 个线程同时查询同一私有类型，全部取得同一非零编号。另在 32 个新域中让绑定与首次查询竞争，每次均符合先完成者的结果。 |
| 卸载及重载 | 两插件分别打开、关闭两轮，宿主观察到 4 次插件卸载析构。宿主共同编号保持有效，重新加载的插件获得新私有编号。同一已加载插件的同一类型标记在另一个新域也取得新号，覆盖标记地址相同的情况。 |
| 能力键 | 用候选编号作为小型能力表的键，共享键可跨模块查到相同值，重复插入和缺失查询可区分。两个插件的私有同名键互不命中。实际 Meta 注册与调用链尚待集成复验。 |

Windows x64 MSVC 19.41 Release，普通构建和链接时优化各通过 4 项测试。Linux GCC 14、Clang 18 各在默认配置及隐藏插件符号加链接时优化配置下通过 4 项测试，每个构建均运行 local/global 加载用例。Windows 的加载器忽略该可见性参数。原型沿用上节的独立 CMake 工程，链接优化可加 `-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON -DP03_HIDE_PLUGIN_SYMBOLS=ON`。[Linux 完整日志](https://github.com/synchronized/caors-core/actions/runs/47626526044)

[查询成本对照](../../benchmarks/results/2026-12-06-greenfield-p03-identity.md)覆盖首次查询、绑定和热查询。建议由模块接入或描述符构造阶段取得编号，再由高频调用复用。原型的域参数和锁表用来验证身份与寿命，公共模板入口仍待模块实现收口。

## 基础标量接入前后的对照

现有[跨模块反射构造用例](../../tests/meta/module_lifetime/host.cpp)由宿主传入一个 `int`，按参数类型匹配插件构造器。提交 6a63dafe 以相同原生类型演示了两种顺序：插件先查 `int` 得到私有编号，事后共享登记返回冲突；另一插件先绑定，得到与宿主一致的编号。这里比较的是身份键，未运行完整的反射构造流程。

评审采用[统一的基础标量清单](../plans/greenfield/identity-core.md#identity)，包含八种固定宽度整数。[实验提交 e771a874](https://github.com/synchronized/caors-core/commit/e771a874) 在 Runtime 中一次生成只读编号表。模块域构造完成即可使用该表；同一原生类型的别名在编译期选中同一槽位，每个实际类型只申请一次编号。

宿主和两个插件在两轮加载中分别查询 25 种类型写法。用例比较三方首次取得的编号，并在每个模块中逐对核对编号相等与 C++ 类型相同是否一致。覆盖显式清单、常见原生整数名、顶层 cv/ref、普通 `char`、`std::byte`、字节枚举和指针。插件未手工登记标量；补绑宿主的同一 `int` 身份得到重复绑定结果。插件卸载后，下一轮仍使用宿主原编号。

Windows x64 MSVC 19.41 Release 的普通构建、链接时优化构建，以及 [Linux GCC 14、Clang 18 的四种配置](https://github.com/synchronized/caors-core/actions/runs/47627325649) 各通过 4 项测试。这里完成的是 P03 原型的身份验证，完整 Meta 反射调用仍待集成复验。

## 标量声明名称与固定 GUID

[实验提交 2d31bf79](https://github.com/synchronized/caors-core/commit/2d31bf79) 为 11 种规范标量各分配一个 UUIDv4，并将值写入常量表。编译期通过 `core::declared_type_name<T>()` 和 `core::declared_type_guid<T>()` 读取。P03 的进程内编号仍由 Runtime 管理。跨模块测试读取独立的[固定样本](https://github.com/synchronized/caors-core/blob/2d31bf79/tests/prototypes/greenfield-p03/scalar-identities.txt)，在两轮加载中逐项比对宿主和两个插件查询的名称与 GUID，验证 GUID 非空且互不重复。顶层 cv/ref 和类型别名选择同一条目；普通 char、字节枚举、指针及其他独立原生类型均未取得规范标量的 GUID。

在当前 Windows/Linux x64 上，原来的声明名 `int` 和 `float` 分别变为 `i32` 和 `f32`。按名称查找的代码以及依赖自动组合名称的字符串需同步更新，例如 `std.vector<int>` 变为 `std.vector<i32>`。显式为规范标量登记其他 GUID 会触发注册冲突。

该批次的实验提交 [a72093e3](https://github.com/synchronized/caors-core/commit/a72093e3) 在 Windows 普通构建、链接时优化构建和 [Linux 四种配置](https://github.com/synchronized/caors-core/actions/runs/47628722333) 中各通过 4 项 P03 测试。Windows MSVC 19.41 x64 Release 共享库构建另通过完整工程中 11 组受影响的 Meta 和 Serialization 测试。类型注册按名称与 GUID 找到同一条目，冲突名称和其他标量的 GUID 均被拒绝。模块寿命用例核对宿主实参与插件属性的 `i32`、固定 GUID，再调用插件构造器并读回整数 88；序列化计划仍能为 `f32` 绑定自定义读写行为。这些用例验证现有 Meta 链路对新声明的消费。当时的测试仍使用现有 Meta 的编号机制。

## 模块域接入 Meta 注册与能力查询

[集成用例](https://github.com/synchronized/caors-core/tree/020ea9a9/tests/prototypes/greenfield-p03/meta)独立配置完整的 CAORS 共享库，令库、宿主和两个插件的 `type_id_of<T>()` 均查询所属映像的模块域。两个插件从同一源文件编译各自的匿名类型，分别以 `left`、`right` 登记进同一个宿主注册表。宿主只向左侧插件提供共享能力的登记键。

[保留 RTTI 索引的对照](https://github.com/synchronized/caors-core/actions/runs/47631469969)在 Windows MSVC 19.41 和 Linux Clang 18 上均在右侧插件登记时返回 `invalid type`。注册表先检查域内分配的编号，再检查全局 `std::type_index` 索引。两个私有类型通过了编号检查，却在 RTTI 检查处发生冲突。Linux GCC 的完整集成任务在同组失败后被取消。

[候选修订 020ea9a9](https://github.com/synchronized/caors-core/commit/020ea9a9)移除了注册、回滚和校验中的 RTTI 辅助索引，以及 `registry.find_type(const std::type_info&)` 重载。已知静态类型仍可用 `registry.find_type<T>()`，已持有反射身份可用 `registry.find_type(id)`。仅持有多态基类引用且依赖 `typeid(obj)` 反查动态类型的调用方，需要由对象或反射视图提供真实类型编号。该取舍已纳入 [Meta 设计](../plans/greenfield/meta-serialization.md#meta)。该批次以标量和显式共享的自定义能力验证模块域。

Windows x64 MSVC 19.41 Release 及 [Linux GCC 14、Clang 18 Release](https://github.com/synchronized/caors-core/actions/runs/47631897422) 均通过完整 Meta 的两项加载测试（Linux 分别使用 local、global，Windows 使用系统默认加载行为）。两轮均在同一注册表内保留两个私有类型，卸载后析构计数和新一轮编号均符合预期。宿主用标量 88 调用两侧的构造器并读回对应属性；两插件均能在本地看到自己的能力，宿主只在显式共享的一侧成功调用。Windows 的常规共享库构建另通过 5 组回归测试，覆盖类型注册、注册构建器、注册表视图和插件寿命。

## 具体类型视图与内建能力

[实验提交 7027fc37](https://github.com/synchronized/caors-core/commit/7027fc37)在集成原型中由共享 Runtime 一次签发 12 个内建 Meta 协议的类型键。每个模块在自己的域首次开放查询前绑定这组键；具体容器类型和应用自定义协议仍按原有共享登记规则取得编号。

两个插件各自定义一个多态基类和一个带序列属性的派生类型。用具体对象创建的视图能找到派生属性；用基类引用创建的视图只能看到基类，用派生类型描述与基类引用强行配对会返回空视图。宿主通过反射构造对象，读取整数属性 88，再通过 sequence 和 scalar 将序列第二项从 89 改为 90 并读回。宿主按自己的 `std::vector<int>` 直接提取插件容器会返回空指针。该用例覆盖两项内建协议的实际读写，其他协议在本批次验证启动绑定。

Windows x64 MSVC 19.41 Release 和 [Linux GCC 14、Clang 18 Release](https://github.com/synchronized/caors-core/actions/runs/47633138866) 均通过两项完整 Meta 集成用例，每项覆盖两轮插件加载与卸载。Linux 四组独立 P03 配置也通过原有测试。
