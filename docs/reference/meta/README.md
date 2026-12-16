<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# Meta

`registry_builder` 收集类型声明，`build()` 校验并冻结注册代。宿主持有 `registry_ref`，通过 `resolve<T>()` 取得类型视图。
只需要原生类型信息时直接使用 `meta::resolve<T>()`。查询登记的成员前应从对应注册代解析类型。

| 想完成的任务 | 入口 |
| --- | --- |
| 选择运行期或持久身份 | [类型身份](../identity.md) |
| 创建注册代，处理登记失败 | [注册表](registry.md) · [初始化指南](../../guides/type-registration.md) |
| 遍历继承成员，限制为直接声明 | [类型与可见成员](type.md) |
| 访问字段、调用函数 | [属性](property.md) · [方法与重载](method.md) · [模块](module.md) |
| 创建、拥有、借用和修改对象 | [构造与工厂](construction.md) · [值与位置](value.md) |
| 为编辑器声明信息或提供行为 | [注解](metadata.md) · [能力](capability.md) · [容器适配](containers.md) |

`type.properties()` 和 `type.methods()` 枚举可见成员。逐层分析声明时使用 `type.declared()`。
`find_method` 只取登记顺序中的第一项。调用时需要匹配参数，请用 `type.invoke` 或 `find_overloads`。

复制类型、属性或方法视图不会延长注册代寿命。调用时还要保持宿主对象和实现模块有效。见[架构与借用边界](../../concepts/meta-architecture.md)。
