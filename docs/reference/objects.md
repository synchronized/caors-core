<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 对象所有权与身份迁移

v0.9.0 将领域对象表移交给宿主。升级旧 Object 模块时，先按用途区分拥有对象、临时借用和持久引用。

## 宿主对象所有权

需要独占、稳定地址的原生对象可使用 `caors::owned_object<T>`。移动拥有句柄仍保留完整对象的地址。宿主负责定义运行期 ID、处理删除后的查找，以及在最后一次借用结束后销毁对象。由动态模块构造的对象须先销毁，再卸载其实现模块。[拥有句柄](../../include/caors/core/owned_object.h) · [模块关闭顺序](../guides/plugin-integration.md)

存档中的引用使用稳定 GUID。宿主负责将 GUID 映射到本次运行中的实体；类型可通过 `meta::cap::identity_reference` 描述其引用领域与目标。[序列化参考](serialization.md#扫描存档中的对象引用)

## 对象类型 API

使用 Meta 的普通类型注册来声明属性、继承和构造签名。需要按运行时类型创建对象时，从注册代取得类型，选择构造或工厂签名并调用 `invoke()`。保留返回的拥有值，在其寿命内借用对象。[构造与工厂](meta.md#构造与工厂) · [拥有原生对象](meta-values.md#拥有原生对象)
