<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# P03 两个插件的原生类型编号对照

v0.9.0 的 [type_id_of](../../include/caors/base/type_id.h) 对 T 移除顶层 cv/ref，将编译器提供的名称传给[共享 Runtime](../../src/caors/base/type_id.cpp)，然后在模板入口缓存返回的编号。名称表按完整文本驻留。原有契约将匿名和局部类型的使用限制在本模块。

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

评审已采纳[首次查询前完成共享登记的规则](../plans/greenfield/identity-core.md#identity)。上表记录的是 v0.9.0 基线；模块域、共享能力、迟登记冲突和卸载重载仍待候选原型验证。
