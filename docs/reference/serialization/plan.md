<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 原生类型与冻结计划

## Plan 如何选择持久化策略

在类型注册上调用 `.metadata(serialization::use_capability<C>{})`，可以为同时支持多种协议的类型固定存档形状。例如用 `C = meta::cap::sequence` 按顺序保存，用 `C = meta::cap::associative` 按键值关系保存。选中序列时，已有的 `sequence_identity` 继续提供元素身份。显式 Record 或带 `variant_schema` 的 Variant 也参与选择。

若未指定，Plan 先使用本注册代为类型登记的 `serialization::cap::codec`，再尝试推导唯一的默认表示。多项选择冲突时，`plan_error::candidates` 列出相关名称，嵌套字段可结合 `path` 定位。构建时会分别检查根请求的操作，缺少任一方向就返回失败。计划诊断的 `phase` 标识出错阶段，`native_type` 标识原生类型，已登记持久身份时同时提供 `stable_id`。构建递归子计划时保留出错子类型，执行边界可用根类型定位对应计划。

## Plan 中的原生表达

原生类型通过 `meta::cap::representation` 声明单步表达类型，并通过 `.metadata(use_capability<meta::cap::representation>{})` 授权该转换用于存档。采集要求正向转换，
构造要求反向转换且表达值可构造；原地恢复还要求目标能够安装完整候选。计划支持多步表达链，
直接复用最终表达类型的逻辑形态及空值规则。转换失败向调用方传递错误。

## 元组的持久化

`meta::cap::tuple` 提供 pair 和 tuple 的反射访问。冻结 Plan 由业务类型登记存档形状。pair 可直接把两个成员登记为具名字段；异质 tuple 可用 `representation` 转换到具名 Record。空 tuple 可登记为空 Record，写成 `{}`。含只读成员的记录可以采集，构建恢复计划时会报告不可写的字段。

需要固定位置的数组时，同质元素可显式转换为 `std::array<T, N>`。长度或元素类型不匹配会使恢复失败。异质数组需要按其业务格式提供 `serialization::cap::codec`。[元组的冻结计划用例](../../../tests/serialization/container/tuple_variant_test.cpp)

## 从原生记录采集不可变值

`meta::registry_builder` 构建一代独立的反射描述。直接在原生类型和属性上附加 Serialization 定义的 `record`、`field`。默认只采集标记的属性，选择 `record_policy::all` 时，计划先处理本类型的直接声明，再按基类登记顺序逐支处理继承属性。显式排除的字段会跳过，存储名称重复时报错。这个顺序与反射默认枚举的基类优先顺序不同。`field` 的 `name` 决定存储名称，业务字段可使用 `$type` 等名称。pair 或 tuple 也可登记 GUID、`record` 和命名属性，冻结计划按这些属性采集和恢复。例如可将 `std::pair` 的 `first`、`second` 成员分别登记为 `left`、`right`。数学类型的具名记录和矩阵列序见[数学类型序列化](../math.md#冻结计划的具名记录)。

冻结计划按申请的操作校验标量绑定。采集需要读取操作，就地恢复需要对应的写入操作；同一标量可以只启用其中一个方向。

下面的独立示例链接 `caors::serialization_native`。只登记 `score` 为存档字段，原地恢复时保留 `temporary`。

```cpp
#include <caors/serialization/native.h>

struct player { int score{}; int temporary{}; };

int main() {
  using namespace caors::serialization;
  constexpr caors::stable_type_id player_id{
      caors::guid::literal("a52f08d7-5c5f-4dcc-9e71-776acf39c757")};
  caors::meta::registry_builder types;
  auto status = types.type<player>(player_id)
      .metadata(record{})
      .constructor<>()
      .property<&player::score>("score")(field{})
      .property<&player::temporary>("temporary")
      .commit();
  if (status.failed()) return 1;
  auto registry = types.build();
  if (!registry) return 2;
  auto type = registry->resolve<player>();
  plan_set_builder builder{*registry};
  auto registration = builder.add_root(type, plan_operation::capture |
                                             plan_operation::construct |
                                             plan_operation::restore_into);
  if (registration.failed()) return 3;
  auto plans = builder.build();
  if (!plans) return 4;
  auto root = plans->find(type);
  if (!root) return 5;
  player source{12, 5};
  auto ref = caors::meta::make_any_ref(type, source);
  auto saved = root->capture(ref);
  if (!saved) return 6;
  auto candidate = root->construct(*saved);
  if (!candidate) return 7;
  source = {0, 9};
  if (!root->restore_into(ref, *saved)) return 8;
  return source.score == 12 && source.temporary == 9 ? 0 : 9;
}
```

计划集拥有冻结注册代，`find()` 返回的根计划借用计划集。构建时逐项检查申请的操作；仅登记采集时允许只读 getter。数据成员在采集时只读借用，按值返回的 getter 只求值一次。`construct()` 值初始化同类型对象，成功时交付拥有对象的 `meta::any`。对象反射查询期间须保持注册代有效。`restore_into()` 需要同代、同类型的可写目标并保持根对象地址。

记录字段使用 `field{.required = true}` 声明必须出现。可选字段缺失时保留目标现值或新对象的初值。写入前会预检整棵记录的 GUID、字段与标量，包括同符号整数的原生范围和浮点宽度。未知字段默认报错，`execution_options::ignore_unknown_fields` 可显式忽略。`string_name` 默认只恢复已经驻留的名称，显式设置 `allow_intern` 方可新增名称。实际写入时消耗 Runtime 共享额度，耗尽时通过 `plan_error::cause` 返回 `no_buffer_space`。

`.property<&T::get, &T::set>("name")(field{})` 可登记 getter 和 setter。部分嵌套记录通过 setter 写回时，先读取已有子对象的副本，更新输入里出现的字段，再调用一次 setter。结构预检失败发生在原生写入之前。业务 setter 拒绝或抛异常时，构造候选由 RAII 销毁；就地恢复可能已写入先前字段。没有默认构造函数的现有对象仍可登记就地恢复。

需要用完整输入替换原值时，在根上登记 `plan_operation::replace`，然后调用
`root.replace(meta::value_ref::direct(ref), input)`。若目标是属性，可用
`property.bind(host)` 定位。执行先检查目标注册代、原生类型和写入权限，
再构造独立候选。缺失的可选字段沿用候选的构造初值。构造失败会返回原始错误，目标保持原值。
安装调用一次原生赋值或登记的 setter，目标属性的 getter 不参与此步骤。原生写入失败时，
目标状态遵循该赋值或 setter 的保证。

例如加载整个玩家存档时，可以先用冻结的 Schema 解码 JSON 或 MessagePack，再把逻辑值交给
`plan.replace`。即使等级有效、分数在业务校验时被拒绝，当前玩家仍保留读档前的等级和分数。
该用例通过不会抛出的原生赋值安装完整玩家。若改用 `restore_into` 做局部更新，后续字段被拒绝时，
先前写入的等级可能已经生效。[玩家读档用例](../../../tests/installed_package/components/serialization_native.cpp)

`std::vector<T, Alloc>`（可直接借用元素）和 `std::array<T, N>` 现在可作为位置序列根或记录字段。
元素类型须具有所申请的采集或构造资格。恢复时先检查序列模式、定长约束、全部元素与预算，
再独立构造每个元素。向量在目标分配器上准备完整结果并安装，数组逐元素赋值。
数组的原生赋值若抛异常，先前写入的元素可能已改变。属性 setter 接收完整集合，旧集合的 getter 不参与写回。
错误路径的序列下标从零开始。借用的 span 和使用代理的 `vector<bool>` 尚无这一默认策略。

有序和无序的唯一键映射（`map`、`unordered_map`）编码为 Core Map；对应的 `set` 和
`unordered_set` 编码为独立的 Core Set。映射键和集合元素的逻辑表示限于有符号整数、
无符号整数、拥有的文本（含枚举名称）及 GUID。显式注册的 Codec 也可用作键，其 Schema 根须是这些标量或枚举，写出时需要写入能力，恢复容器时需要构造键的能力。逻辑键严格区分种类，结果按 Core 键序排列。

`restore_into` 完整替换内容，保留现有容器的分配器、比较器或哈希与相等策略。
若两个输入键转换后在目标上等价，恢复在调用本容器的映射值工厂前失败。集合元素的错误路径使用下标，映射键或值的错误路径
以条目下标及 `key` 或 `value` 标示。没有默认构造函数的比较器可用于现有容器的采集和恢复；
独立构造还要求容器本身具有构造资格。能够无异常交换策略的容器在全部候选就绪后交换结果；
其他容器逐节点安装，安装期间原生比较器抛异常可能留下部分内容。
显式改写元素映射的绑定可通过自己的 `visit` 采集。冻结计划只为与原生绑定一致的 Map 和 Set 启用批量恢复，以便在构造映射值之前按目标的等价规则检查全部键。

没有默认构造函数或带只读字段的记录可显式选择构造函数。以下注册把存档字段 `id` 传给构造函数。构建计划时就会校验字段名和原生参数类型。

```cpp
struct ticket {
  explicit ticket(int input) : id(input) {}
  const int id;
};
constexpr caors::stable_type_id ticket_id{
    caors::guid::literal("d6c33510-f806-45db-90cf-2dc44cb67c8a")};
auto status = types.type<ticket>(ticket_id)
    .metadata(caors::serialization::record{caors::serialization::record_policy::all})
    .property<&ticket::id>("id")
    .constructor<int>()(caors::serialization::constructor_binding{"id"})
    .commit();
```

绑定使用直接字段的逻辑名，列表按签名参数顺序排列。每个绑定字段在构造时必须出现，不能重复，且原生类型必须精确匹配。参数支持按值、`const T&` 和 `T&&` 传递。构造函数和工厂均不得保存对临时参数的引用。未绑定的字段在构造之后恢复，缺失的可选字段保留构造初值。记录含只读字段时可单独申请 `construct`。

使用工厂时改为 `.factory<&make_ticket>()(caors::serialization::factory_binding{"id"})`。同一类型可以登记多个构造签名和工厂。计划只选择带有对应绑定的签名，多个签名带绑定或绑定种类与来源不符都会使计划构建失败。返回 `T` 的工厂可在最终地址生成不可移动对象；返回 `result<T,E>` 时，成功值须可移动或复制到目标，`E` 须可转换为 `caors::error`。工厂失败保留错误分类及所在字段路径，原生异常传播。参数句柄容器使用暂存资源，可转入最终对象的参数值使用结果资源。

这条入口目前支持标量、GUID 和嵌套记录。`json::encode()` 可将 Core 值写成 `caors.value` 自描述文档，`json::decode()` 可独立读回。格式保留整数符号、浮点宽度、记录 GUID、序列身份和分支标签；整数载荷为十进制字符串，二进制载荷为 Base64。读取失败时可查询 `error().offset` 获取原文的字节位置。`value_format_limits` 控制文档字节、节点、逻辑深度、容器项数、字符串与二进制长度，`execution_options` 独立控制原生操作的预算、暂存资源与新对象资源。采用该格式的读写双方需同时切换入口。普通业务 JSON 通过对应契约的 `json::restore_into(plan, object, text)` 读取。

## 查询原生记录和字段配置

用类型的 `metadata().find<serialization::record>()` 查询记录策略，用属性的 `metadata().find<serialization::field>()` 查询显式字段名、包含策略和必需标记。借用元数据的生命周期由所属注册代决定，使用借用结果时须持有对应代的所有者。

```cpp
auto record = type.metadata().find<caors::serialization::record>();
auto property = type.find_property("health");
auto field = property.metadata().find<caors::serialization::field>();
```

注册时用 `serialization::field{.name = "hp"}` 标注对应属性。记录策略保存在类型上，字段选项保存在属性上。

## 定位恢复错误

格式后端能定位输入错误时，原生恢复返回的 `plan_error.offset` 是从零起算的字节位置。JSON 和 MessagePack 按 Codec 契约读取时，`path` 同时给出已定位的字段和元素。例如第二项的 `count` 类型错误，会返回 `["samples", "1", "count"]` 和该值的起始偏移。缺少必填字段时，路径包含缺失字段名，偏移指向所属记录的开头。遇到 JSON 语法截断时，路径可定位到已识别的记录字段或位置序列元素；复杂格式包装尚未解析时，路径停在外层。直接从逻辑值恢复时，诊断使用 `path`，`offset` 为空。[格式入口诊断用例](../../../tests/serialization/value/plan_codec_test.cpp)

## 配置的业务约束

`data_schema::validate` 检查逻辑值是否符合字段、类型和容器结构。例如，生命值字段可以要求是整数且必须出现；允许的生命值区间由游戏决定。配置加载后，业务代码可用 `property.metadata().find<T>()` 读取允许值或数值范围并决定是否接受。局部恢复时，输入中缺少的可选字段保留目标对象的原值。新建配置对象的初值由成员初始化或构造函数提供；旧版本数据升级时需要补写的字段由对应版本的迁移规则处理。[属性约束](../meta/property.md#属性约束)

## 容器和分支的存档表示

```cpp
namespace caors::meta::cap {

template <typename T>
struct sequence_traits<my_sequence<T>> {
  using value_type = my_sequence<T>;
  static constexpr bool enabled = true;
  using element_type = T;

  static std::size_t size(const my_sequence<T>& values) noexcept;
  static const element_type* element(const my_sequence<T>& values, std::size_t index) noexcept;
  static element_type* element(my_sequence<T>& values, std::size_t index) noexcept;
  static constexpr bool owns_elements = true;
  static constexpr bool complete_coverage = true;
  static bool insert(my_sequence<T>& values, std::size_t index, T& candidate);
  static bool erase(my_sequence<T>& values, std::size_t index);
};

}
```

游戏保存或加载原生映射时，通过冻结 Plan 处理；已有 `caors::value` Map 或 Set 可直接交给 JSON 或 MessagePack 的值编解码接口。
独立 pair 和 tuple 的存档形状见[元组的持久化](#元组的持久化)。

冻结 Plan 的分支存档使用稳定标签。[Variant](codec.md#plan-中的-variant) 说明类型登记和分支切换。
