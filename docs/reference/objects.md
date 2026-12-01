<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 对象系统

本文档说明 CAORS 对象系统的当前设计边界、已实现能力和后续扩展方向。当前对象系统处于基础阶段，目标是为后续反射、序列化、资源系统和编辑器工具提供稳定入口。

## 设计目标

CAORS 对象系统第一阶段只解决几件事：

- 对象实例有运行期唯一标识。
- 对象类型复用 `meta::type`，包含类型标识、名称、稳定 GUID、大小、对齐和父类型。
- 对象类型通过 `registration::type_<T>()` 写入 `meta::registry`。
- 需要按运行期类型创建对象时，注册 Meta 工厂，由返回的拥有值管理实例。
- 对象创建和销毁可以接入 `memory_resource`。
- 宿主拥有对象，并按其生命周期规则查询和移除实例。

当前不会实现：

- GC。
- 脚本绑定。
- 信号事件系统。
- 对象模块自行维护一套独立属性 / 方法反射。
- 对象模块自行实现格式后端或对象图存档策略。

对象指针、句柄、引用计数对象和多态对象的序列化适配位于 `caors/object/serialization.h`，具体读写、
resolver、构造策略和格式后端仍由 `serialization` 模块负责。

## 核心概念

### 命名空间

最小对象身份定义位于 `caors::meta` 命名空间，例如 `meta::object`、`meta::object_id` 和
`meta::object_base<T>`。`objects` 模块在此基础上只提供对象生命周期、句柄和引用等组合能力，例如
`objects::handle`、`objects::typed_handle<T>`、`objects::ptr<T>`、`objects::ref_counted`、
`objects::ref<T>` 和 `objects::weak_ref<T>`。

属性、方法、metadata、schema 和动态调用能力都归属 `meta`。对象模块不再维护独立反射数据，也不把
`meta::detail` 的对象 traits 作为对象模块公共扩展点转发。

为了保持常用 API 简洁，根命名空间保留带对象语义的别名：`caors::object`、`caors::object_id`、
`caors::type_id`、`caors::object_base<T>`、`caors::object_ptr<T>`、`caors::object_handle`、
`caors::typed_object_handle<T>`、`caors::object_ref<T>` 和 `caors::object_weak_ref<T>`。

`objects::ptr<T>`、`objects::handle` 和 `objects::typed_handle<T>` 的运行期读写函数表作为
`meta::capabilities` 模块静态能力声明，并接入 `meta::type` 静态能力查询链路。
拿得到 `meta::type` 时可通过 `objects::ptr_capability` 或
`objects::handle_capability` 查询类型级能力；拿到 `any_ref` 时，对象模块会从
`any_ref` 携带的 `meta::type` 查询并绑定为 `ptr_view` 或 `handle_view`。

### object_id

`object_id` 是运行期对象实例标识。`0` 保留为无效值。普通对象构造时会通过
`meta::generate_object_id()` 从 CAORS 核心库中的全局原子生成器取得新 id。

```cpp
actor instance;
caors::object_id id = instance.id();
```

正常情况下 id 在当前进程内全局递增且不复用；理论上耗尽 `std::uint64_t` 可用空间后会返回无效 id，
不会回绕复用旧 id。它只表示当前进程运行期间的对象身份，不承诺跨进程、跨版本或跨存档稳定。需要
持久对象引用时，后续应使用显式 `object_guid` / 业务持久 id，再在加载时映射到运行期 `object_id`。
`generate_object_id()` 内部使用原子计数器，可以从多个线程并发调用。

### object_guid

`object_guid` 是对象系统里对 `core::guid` 的语义别名，用于表达跨存档、资源、网络或场景文件稳定的
对象身份。CAORS 不自动生成持久 GUID；调用方应从资源数据库、场景文件或编辑器保存的数据中提供。

宿主负责将持久 GUID 映射到存活对象，见[持久引用示例](../../examples/object/persistent_reference.cpp)。

### 线程安全边界

对象系统当前只保证 `meta::generate_object_id()` 的并发调用安全。它只负责生成当前进程内唯一的
运行期 id，不访问对象实例、注册表或 manager。

其他对象系统组件默认不提供内部同步：

- 宿主负责同步活动对象表与 GUID 绑定的变更，读者访问对象期间须维持其寿命。
- `objects::ptr<T>`、`objects::handle` 和 `objects::typed_handle<T>`：只是轻量引用或身份描述，不延长对象生命周期，也不隐式保证对象仍然存活。
- 对象类型注册应在启动注册阶段完成；运行期并发注册和查询的策略由上层调度保证。

因此对象系统不会维护全局对象实例表，也不会在 `objects::ptr<T>` 或 `objects::handle` 中自动解引用全局状态。需要跨线程共享对象时，
建议在上层 manager、场景数据库或资源系统外包一层同步和生命周期策略。

### meta 类型信息

meta 类型信息由 `meta::registry` 内部保存，并通过 `meta::type` 对外查询。普通对象 API 默认使用全局
registry；序列化等 context-first 入口可以通过 `serialization::context::type_context` 指定本次读写使用的
`meta::context`。meta 类型信息包含：

- `id`
- `name`
- 可选 `type_guid`
- `size`
- `alignment`
- `parent_id`

其中名称、GUID 和父类型属于 meta 类型记录；大小、对齐和默认值操作函数通过同一 `type_id`
对应的 `meta::type` 查询。对象模块只通过 `meta::type` 查询这些信息，不直接暴露底层实现对象。

对象 API 直接使用 meta 的 `type_id`，不再定义单独的对象类型 id 别名。该 id 由 C++ 对象类型的
运行期 key 派生，不由对象类型名派生：

```cpp
caors::type_id id = player::static_type_id();
```

对象类型名用于查找、调试和工具展示；稳定序列化身份应由显式 `type_guid`、上层格式和迁移策略
处理。

### object

`object` 是可选基类，提供：

- `id()`
- `type_id()`
- `type_name()`

它不负责对象所有权，也不内置引用计数或 GC。

### objects::object_view

`objects::object_view` 是对象系统的高层反射访问门面。它不拥有对象，只保存外部实例引用，并在需要时
复用 `meta::instance` 读取属性、写入属性和调用方法。普通对象访问优先使用 `meta::value`：

```cpp
auto object = caors::objects::view(actor);

object.set("health", caors::meta::value{100});
caors::meta::value health = object.get("health");

caors::meta::invoke_value_result result = object.call("add_health", 5);
```

对象指针属性也走同一条高层路径：`objects::ptr<T>` 属性读出非空值时返回
`meta::value::object`，写入时可以传入 `meta::value::from_object(ptr)`、派生自
`caors::object` 的裸指针，或 `nullptr` 清空指针：

```cpp
object.set("target", caors::meta::value::from_object(&target));
caors::object* target_object = object.get("target").as_object();

object.set("target", nullptr);
```

`object_view::instance()` 可以取回底层 `meta::instance`，用于缓存 `meta::property` /
`meta::method_set` 后走热点路径。需要精确 C++ 类型、复杂参数、引用返回或低层桥接时，仍可使用
`get_ref()`、`get_any()`、`set_any()` 和 `call_any()`；这些属于高级入口，不是普通对象访问的首选。

### objects::ptr

`objects::ptr<T>` 是非拥有对象指针，只保存对象指针，不延长对象生命周期：

```cpp
caors::objects::ptr<actor> ptr{&instance};
caors::object_id id = ptr.id();
```

它适合表达运行期对象关系。序列化时需要通过 `serialization::external_ref_resolver_ops` 把对象指针转换为
`object_id` 或 `object_guid`，反序列化时再解析回对象指针。`object_id` 本身仍是运行期标识，跨存档稳定
引用应使用 `object_guid`。

运行期值可以通过对象模块入口查询对象指针能力：

```cpp
caors::any_ref value = caors::any_ref::from(ptr);
auto ptr = value.get_capability<caors::objects::ptr_capability>();
if (ptr) {
  caors::object* object = ptr.get();
}
```

### 高级用法：对象 view 工厂

`objects::make_ptr_view(any_ref)` 和 `objects::make_handle_view(any_ref)` 是显式 view 工厂，
主要服务 capability 绑定、meta/对象桥接和高级适配代码。普通用户应优先使用
`any_ref::get_capability<objects::ptr_capability>()` /
`any_ref::get_capability<objects::handle_capability>()`。直接查询 `ptr_view` / `handle_view`
的旧方式不再保留。

如果只拿到类型视图，可以先查询类型级能力，再绑定到实例：

```cpp
auto capability =
    caors::meta::resolve<caors::objects::ptr<actor>>()
        .get_capability<caors::objects::ptr_capability>();
auto view = capability.bind(caors::any_ref::from(ptr));
```

如果只需要直接访问对象指针属性，也可以使用 `objects::object_view` 的显式指针 helper：

```cpp
auto object = caors::objects::view(owner);
object.set_ptr("target", &target);
caors::object* target = object.get_ptr("target");
```

`objects::view(owner)` 会显式绑定当前派生对象指针，因此 `object.ptr()` 可以返回 `&owner`。
如果只通过 `objects::view(any_ref)` 包装已经类型擦除的实例视图，不会尝试从派生类型自动反推出
`caors::object*`；这避免在没有完整对象类型语义时做不安全转换。需要当前对象指针时，
优先使用 `objects::view(T&)`，或由上层对象 manager / 场景系统显式提供。

`meta::property` 只保留通用属性读写能力，不直接暴露对象专用 `get/set` 接口。

如果 `objects::ptr<T>` / `objects::handle` 作为反射属性或容器元素使用，属性和容器元素 `any_ref`
会携带声明类型的 `meta::type`，属性读写和序列化路径不需要手动注册动态 capability。

它表达的是“当前已经拿到了对象地址”。如果对象由场景树或其他上层容器拥有，
调用方必须保证 `ptr<T>` 的使用时间不超过对象生命周期；对象销毁后已有 `ptr<T>` 不会自动置空。

### objects::handle 和 objects::typed_handle

`objects::handle` 是只保存 `object_id` 和 `type_id` 的身份描述，不拥有对象，也不提供解引用：

```cpp
caors::objects::handle handle{instance.id(), instance.type_id()};
```

`objects::typed_handle<T>` 是类型化身份句柄，内部同样只保存 `objects::handle`。它不会延长对象生命周期，
也不会隐式查询全局对象表；需要解析时应显式传给宿主对象数据库。当前阶段如果需要把对象关系序列化为运行期对象 id，可以使用 `objects::ptr<T>` 和
`serialization::external_ref_resolver_ops`，由宿主提供整数 ID 与存活对象之间的映射。

两者共享相同的身份语义：`objects::handle` 是非类型化身份，`objects::typed_handle<T>` 是带
C++ 编译期类型约束的公开句柄类型。类型化句柄可以从非类型化句柄构造，也可以通过 `.handle()` 取回
非类型化句柄：

```cpp
caors::objects::typed_handle<player> typed{instance};
caors::objects::handle handle = typed.handle();
```

因此三类对象引用语义的边界是：

- `objects::ptr<T>`：保存地址，适合短期直接访问，不拥有对象。
- `objects::handle` / `objects::typed_handle<T>`：保存身份，适合 manager、world、场景树或序列化关系，必须通过 manager、对象数据库或资源系统解析。
- `objects::ref<T>` / `objects::weak_ref<T>`：保存引用计数所有权或弱观察关系，只管理 `objects::make_ref<T>()` 创建的对象。

### 对象引用计数

对象引用计数是可选所有权策略，而不是替换当前所有对象关系：

- `objects::ptr<T>` 继续表示非拥有裸引用，不增加引用计数。
- `objects::handle` / `objects::typed_handle<T>` 继续表示可解析身份，不隐式访问全局对象表，也不延长生命周期。
- 宿主通过 `memory::unique_ptr<T>` 持有独占对象，删除器记录创建时使用的内存资源。
- `objects::ptr<T>`、`objects::handle` 和 `objects::typed_handle<T>` 这类对象身份引用继续写出
  `object_id` 或 `object_guid`，不延长对象生命周期。
- `objects::ref<T>` 作为拥有型 inline value 序列化内部对象值，空引用写 `null`，不序列化运行期引用计数。

第一阶段提供侵入式引用计数基础设施。对象类型显式继承 `objects::ref_counted`，并通过
`objects::make_ref<T>()` 创建由 `objects::ref<T>` 拥有的对象。强引用在构造、拷贝、移动、析构和
`reset()` 时维护计数；最后一个强引用释放时，会按创建时传入的 `memory_resource` 销毁对象。
弱引用使用 `objects::weak_ref<T>` 表达，它不延长对象生命周期；对象仍存活时可以通过 `lock()`
尝试提升为强引用，对象销毁后 `lock()` 返回空强引用。
`objects::weak_ref<T>` 不按普通 inline value 展开对象本体，而是通过序列化 context 的
external-ref resolver 写出和恢复 `object_id` 或 `object_guid`。读回目标必须仍由
`objects::ref<T>` 控制块管理；resolver 未命中、类型不匹配或对象没有控制块时返回错误并保留原弱引用。
不具备稳定外部身份的关系应改用 `objects::handle`、资源 id 或上层对象数据库可解析的身份。

`objects::ref<Derived>` 可以隐式转换为 `objects::ref<Base>`，`objects::weak_ref<Derived>`
也可以转换为 `objects::weak_ref<Base>`。转换只在 `Derived*` 可安全转换为 `Base*` 时启用，引用计数
控制块仍保存创建时的真实销毁函数，因此最后一个基类强引用释放时仍会按真实派生类型销毁对象。
不提供向下转换或横向转换；需要这类操作时应先通过对象类型信息显式判断。
序列化读入 `objects::ref<Base>` 的多态 envelope 时，也会创建真实派生对象并让强引用接管对应控制块；
引用计数仍是运行期状态，不写入存档。

```cpp
class actor : public caors::object_base<actor>,
              public caors::objects::ref_counted {
public:
  static constexpr std::string_view object_type_name = "game.actor";
};

caors::tracking_resource tracking(&caors::get_system_memory_resource());
caors::objects::ref<actor> owner = caors::objects::make_ref<actor>(&tracking);
caors::objects::ref<actor> copy = owner;
caors::objects::weak_ref<actor> weak = owner;

owner.reset(); // copy 仍然持有对象。

if (caors::objects::ref<actor> locked = weak.lock()) {
  // 对象仍然存活。
}

copy.reset(); // 最后一个强引用释放，对象通过 tracking 销毁。
weak.lock();  // 返回空强引用。
```

`objects::ref_counted` 内部关联一个独立控制块。对象销毁后，只要仍存在 `objects::weak_ref<T>`，
控制块会继续保留，用于安全判断对象是否失效；最后一个弱引用释放后，控制块也会通过创建时使用的
`memory_resource` 释放。控制块中的强/弱计数使用原子变量，保证引用增减和 `weak_ref<T>::lock()`
可跨线程执行；这只保证生命周期控制，不表示对象内部状态可以并发读写。

由 `objects::make_ref<T>()` 创建的对象由强引用共同拥有。宿主独占的对象由宿主决定何时停止查找与析构。

`objects::weak_ref<T>` 和 `objects::typed_handle<T>` 解决的问题不同：

- `objects::weak_ref<T>` 面向引用计数对象，可以通过控制块安全判断对象是否仍由强引用持有。
- `objects::typed_handle<T>` 面向 manager / world 托管对象，只保存 `object_id` 和类型，必须显式通过
  宿主对象数据库解析。

因此场景树、world 或 manager 拥有的对象关系仍优先使用 `objects::ptr<T>` / `objects::typed_handle<T>`；
临时共享对象、资源对象或不挂在 manager 下的对象可以使用 `objects::ref<T>` / `objects::weak_ref<T>`。

### 宿主对象所有权

从 v0.8.0 迁移时，将原 `objects::manager` 持有的实例转入宿主的活动对象表。通过
`memory::make_unique<T>(resource, args...)` 创建对象，其删除器会用相同资源执行具体类型的析构与释放。
资源本身须存活到最后一个对象销毁。解析旧句柄时同时检查 ID 和声明类型，按宿主规则处理子类型。

需要延迟销毁时，先使 ID 和 GUID 查询失效，在宿主允许释放的时刻销毁独占指针。
[对象所有权示例](../../examples/object/host_ownership.cpp)通过提取容器节点分开这两个时刻。
若还要将节点存入可能分配失败的延迟队列，先准备队列空间，再从活动表移除对象。
迁移原 `object_index` 的宿主应拒绝重复绑定到不同对象的 GUID，并在维护双向索引时保证两边同时成功或回滚。

### object_base

`object_base<Derived, Base>` 帮助派生类提供运行期类型查询。派生类需要提供 `object_type_name`：

```cpp
class actor : public caors::object_base<actor> {
public:
  static constexpr std::string_view object_type_name = "game.actor";
};

class player : public caors::object_base<player, actor> {
public:
  static constexpr std::string_view object_type_name = "game.player";
  static constexpr caors::type_guid static_type_guid{caors::guid::from_bytes(
      caors::guid::byte_array{0x92, 0x8d, 0x35, 0x70, 0x54, 0x68, 0x46, 0x5c,
                              0x9d, 0xc4, 0x30, 0x7f, 0xb7, 0x45, 0xf2, 0x2c})};
};
```

`static_type_guid` 是可选静态成员。运行期临时对象可以不声明，`meta::type::guid()` 会保持 nil；可序列化、可反射或跨插件暴露的对象类型建议显式声明稳定 GUID。

对象实例的 `id()`、`type_id()` 和 `type_name()` 可在注册前使用。按名称或 GUID 查找类型、查询反射属性和沿注册继承链转换指针，都需要使用保存相应记录的注册表。

### 对象类型 API

使用 `registration::type_<T>(context, name)` 注册到指定上下文。需要沿继承链查询或转换时，先注册基类，再在派生类上声明 `.parent<Base>()`。需要使用 `type.is_object()` 时，注册链应包含 `caors::object`。

| 原入口 | 迁移方式 |
| --- | --- |
| `objects::object_type<T>()` | 使用普通类型注册；按需声明父类型、属性和工厂。 |
| `objects::find()`、`objects::is_a()` | 使用目标注册表的 `find_type()`、`is_a()`。未找到时类型视图无效。 |
| `objects::create<T>()`、`objects::destroy<T>()` | 已知具体类型时使用 `caors::memory::make_unique<T>(resource)` 管理资源，或用同一资源配对调用 `caors::make<T>()` 和 `caors::destroy()`。 |

## 创建和销毁

需要按注册名创建实例时，在具体类型的注册链上调用 `.meta().factory()`。从类型视图取得 `meta::factory_capability` 后，`construct(resource)` 返回拥有实例的 `meta::any`。先检查拥有值，再用 `registry.upcast()` 获取已登记基类的借用指针。拥有值析构时释放实例，调用方须让指定的内存资源存活至释放完成。完整示例见[按名称创建对象](../../examples/object/basic_object.cpp)。

## 当前已实现能力

- `object_id`：运行期对象实例标识。
- `meta::generate_object_id()`：全进程运行期对象 id 生成入口，正常返回非 0 且不复用的
  `object_id`。
- `object_guid`：对象系统对 `guid` 的语义别名，用于持久对象身份。
- `type_id`：运行期对象类型标识。
- `object`：基础对象身份和类型查询入口。
- `object_base<Derived, Base>`：CRTP 类型查询辅助。
- `meta::type` / `meta::registry`：对象系统和 meta 属性/方法共享的全局类型视图和元数据注册表。
- `objects::ref_counted`：可选侵入式引用计数基类。
- `objects::ref<T>`：引用计数对象的强引用，只管理 `objects::make_ref<T>()` 创建的对象。
- `objects::weak_ref<T>`：引用计数对象的弱引用，可通过 `lock()` 尝试提升为强引用。
- `objects::make_ref<T>()`：接入 `memory_resource` 创建引用计数对象并返回强引用。
- 运行期整数 ID 和持久 GUID 由宿主对象表解析，回调与数据格式见[对象引用序列化](serialization.md#object-pointers)。
- 读入已有多态实例时由宿主负责其所有权。创建新值可使用序列化上下文的 `resolvers.construction`。

## 后续路线图

对象图存档和并发容器等后续方向由[统一路线图](../roadmap.md#foundation-重构主线)维护。
原完成清单保留在[整理前基线](../records/history/2026-10-19-roadmap-baseline.md)。

## 相关入口

- 可运行示例位于 `examples/object/`，示例组织规则见 [examples/README.md](../../examples/README.md)。
- 行为测试位于 `tests/object/`，测试组织规则见 [tests/README.md](../../tests/README.md)。
- 对象序列化行为测试位于 `tests/serialization/object/`，多态对象读写测试位于
  `tests/serialization/polymorphic/`。
