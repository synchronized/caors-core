<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 CAORS contributors -->

# 自定义编解码与对象引用

## 扫描存档中的对象引用

编辑器可以用 `plan.scan_references(value)` 从存档列出依赖，也可以传入 `json::open_reader` 或 `messagepack::open_reader` 返回的 Reader 的 `root()`。扫描借用现有冻结计划，只读逻辑数据，无需创建宿主或加载目标。

例如，一个记录保存自己的 GUID 字段 `id`，还有一组登记了 `meta::cap::identity_reference` 的 `links`。若 `links` 依次为 B、B、nil，扫描返回两条 B，路径分别为 `["links", "0"]` 和 `["links", "1"]`。每条结果包含目标 GUID、引用域、声明的目标类型 ID 和拥有的路径。普通 GUID 和 nil 引用跳过，未加载目标的非空 GUID 仍会报告。[引用图用例](../../../tests/serialization/value/reference_graph_test.cpp)

路径中的序列和映射下标对应本次输入的位置，映射条目通过 `key` 或 `value` 区分两侧。可空值和显式表示类型使用内部值的位置。封闭分支使用分支编号，独占多态对象使用 `$value` 进入载荷。读取受执行预算约束，失败时返回 `plan_error`。

自定义 Codec 用静态函数 `references()` 声明哪些存档字段可能含对象引用。例如，物品的 `id` 和 `target` 都编码为 GUID，只有 `target` 引用另一个对象。在物品 Codec 中声明：

~~~cpp
using codec = caors::serialization::cap::codec;
static codec::reference_fields references() {
  return {codec::field<link>("target")};
}
~~~

登记 `codec::of<item, item_codec, link>()` 后，扫描在字段实际出现时交给 `link` 的冻结计划。字段是否必填由 Schema 决定。计划构建会检查子类型是否已声明、字段是否重名，以及显式记录契约中是否存在该字段。[Codec 字段扫描用例](../../../tests/serialization/value/reference_graph_test.cpp)

返回空列表 `return {};` 表示整个载荷无对象引用，扫描仍检查输入契约和预算。标准路径、时长和系统时间点 Codec 都使用这项声明。省略 `references()` 的 Codec 在被扫描时返回 `unsupported`，调用方可据此识别依赖清单无法生成的存档。

## 强类型 ID 的成员 Codec

当包装类型的全部持久状态由一个可写成员表示时，可以用 `codec::member` 显式选中它。宿主需要能默认构造，成员类型支持 `caors::guid` 和最多 64 位的非布尔整数。普通结构体不会自动拆解。

```cpp
struct asset_id {
  caors::guid value;
  auto operator<=>(const asset_id&) const = default;
};

caors::meta::registry_builder types;
auto status = types.extend<asset_id>()
                  .capability(caors::serialization::cap::codec::member<&asset_id::value>())
                  .commit();
```

该绑定同时提供 Schema、写入、构造和原位恢复。构造先执行 `T{}` 再写入成员。原位恢复只写指定成员，类型不符或整数越界时保留原值。需要检查业务约束或调用专用构造函数时使用自定义 Codec。

映射键使用相同的逻辑表示，见[映射与集合](plan.md)和[强类型键往返用例](../../../tests/serialization/value/plan_guid_test.cpp)。

## Plan 中的自定义 Codec

为类型登记 `serialization::cap::codec::of<T, Codec>()` 生成的能力绑定后，Plan 通过 Codec 的静态函数处理该类型。
三个方向按根请求分别检查。采集调用 `write(writer&, const T&)`，构造调用
`construct(reader_node)`，就地更新调用 `restore_into(reader_node, T&)`。
整值替换先构造候选，成功后才安装。记录字段的 Codec 如果只提供构造入口，Plan 可通过字段的 setter 或可赋值的可写成员安装候选。Codec 也可用于容器元素。

```cpp
struct distance { std::int64_t metres; };
struct distance_codec {
  static constexpr bool nullable = false;
  static caors::error write(caors::serialization::writer& out, const distance& d) {
    return out.write_i64(d.metres);
  }
  static caors::result<distance> construct(caors::serialization::reader_node in) {
    if (const auto* n = in.get_if<std::int64_t>()) return distance{*n};
    return caors::unexpected{caors::error{caors::serialization::errc::invalid_type}};
  }
};
auto status = types.type<distance>(caors::stable_type_id{distance_guid})
    .capability(caors::serialization::cap::codec::of<distance, distance_codec>())
    .commit();
```

若自定义记录中有字段需要按另一个原生类型的策略处理，可登记 `codec::of<Parent, ParentCodec, Child>()`。冻结计划只需添加 `Parent` 根。计划在同一注册代解析 `Child`，并按父回调的方向检查子计划的采集或构造能力。

- 写回调可接收第三个参数 `codec_write_context& ctx`。在 `out.begin_record(...)` 与 `out.end_record()` 之间调用 `ctx.write_field("payload", value.payload)`，由子计划写入名称和值。
- 构造回调可使用 `construct(reader_node, memory_resource*, codec_read_context& ctx)`。就地更新可使用 `restore_into(reader_node, Parent&, codec_read_context& ctx)`。两者均可调用 `ctx.construct_field<Child>("payload")`，成功时得到拥有子对象的 `meta::any`。
- 上下文的寿命限于回调，字段执行受深度和节点预算约束。未声明类型返回 `unsupported`。父 Codec 自行定义线上的记录形状，可通过 `schema()` 指定格式解码所需的精确标量类型。采集和恢复预检发现契约错误时，`plan_error::path` 包含父字段和载荷内的具体位置。例如，`payload` 中的序列 `samples` 缺少第三项的必填字段 `value`，路径为 `["payload", "samples", "2", "value"]`。[具名字段组合用例](../../../tests/serialization/value/plan_codec_test.cpp)

如果同一字段在不同实例中可以保存不同原生类型，把所有候选列在 `codec::of<Parent, ParentCodec, Children...>()` 中，并为每个候选登记稳定 GUID。例如，秒和毫秒都可能编码为数字 `7`。父 Codec 可以把实际类型的 GUID 写到 `type` 字段，再调用 `ctx.write_dynamic_field("value", payload.borrow())` 写出数值。读取时，父 Codec 从 `type` 取回 GUID，调用 `ctx.construct_dynamic_field("value", guid)` 得到对应类型的 `meta::any`。JSON 和 MessagePack 使用同一套选择规则。空 GUID 返回 `invalid_type`，候选列表以外的 GUID 返回 `unsupported`，错误路径包含载荷字段名。[秒和毫秒往返用例](../../../tests/serialization/value/plan_codec_test.cpp)

动态构造只决定读写时执行哪个子计划。引用扫描的 `references()` 仍按字段名指定固定子类型；各候选的引用形状不同时，这个声明无法表达按 GUID 分派的扫描逻辑。

也可以从 `type.capability<serialization::cap::codec>()` 取得相同的类型句柄。
`codec.construct(input, resource)` 在指定资源上构造值，`codec.bind(host)` 的结果可调用
`write(out)`，就地恢复需要显式 `bind<meta::cap::access::read_write>(host)`。
绑定校验宿主的类型和注册代，插件分离后调用返回错误。直接调用使用逻辑 Reader/Writer，执行预算与 Schema 校验由冻结计划负责。

需要为结果对象分配存储时，类型化 Codec 可实现 `construct(reader_node, memory_resource*)`，并将收到的资源交给业务工厂。若同时提供单参数版本，绑定优先使用双参数版本。资源须活过所有从中分配的对象；直接调用时资源指针可以为空。使用单参数 `construct(reader_node)` 的 Codec 可以继续使用原签名。

对 `std::filesystem::path`、标准纳秒至小时的六种整型时长以及 `system_clock::time_point`，
包含 `caors/serialization/cap/codec/std.h` 后可用 `.capability(serialization::cap::codec::of<T>())`
显式登记。普通 JSON 和 MessagePack 中，路径使用 UTF-8 通用路径字符串，时长使用自身单位的有符号整数，
系统时间点使用 Unix epoch 毫秒，亚毫秒向零截断。超出时钟范围的输入会使恢复失败并保留原值。

这个 Codec 支持采集、构造和整值替换。额外请求就地恢复会使计划构建失败。为同一类型另外声明 `record` 时，Plan 使用记录字段。
透明 Optional 的内部 Codec 须声明 `nullable = false`，执行时也会拒绝其读写 Null。

写出端接受一个完整逻辑值的事件，记录、序列、映射须给出实际项数。读入端可按字段名或下标
借用子节点，借用仅在回调期间有效。Plan 的 Core Value 适配检查深度、节点、容器项数、
文本和二进制字节限制。自定义读取错误会传给调用方，并保留外层记录字段或容器元素的路径。

## 原生指针字段

`T*`、`std::unique_ptr<T>`、`std::shared_ptr<T>` 可以通过反射检查。冻结 Plan 只处理记录策略选中的属性，默认 `record{}` 只包含显式标记的字段。选中的字段若缺乏持久化策略，构建阶段即返回错误及字段路径。需要保存资源 ID 或对象 ID 时，为业务类型登记身份引用或 Codec。需要按值保存独占多态对象时，登记具体候选并使用 `caors::owned_object<Base>`。若容器中独占指针的业务含义只是一个可空值，可在该注册代为元素类型显式选择 `representation`，并提供双向转换。[可空整数向量用例](../../../tests/serialization/container/vector_test.cpp)

## 借用视图快照

冻结 Plan 的内建 Scalar 要求读回字符串的类型拥有文本或自行管理其生命周期，Sequence 要求拥有元素并覆盖整个容器。选中的 `std::string_view` 或 `std::span<T>` 字段即使显式选择 Scalar 或 Sequence，构建仍会返回 `unsupported`。这个检查同样适用于只申请采集的根。

业务需要保存视图当前内容时，可以为类型显式登记仅实现 `write` 的 `serialization::cap::codec`，并为根申请 `plan_operation::capture`。采集后的快照拥有文本或元素，源视图可以随即失效。读档时恢复到拥有数据的字符串或容器，再由宿主建立视图。[文本与序列快照用例](../../../tests/serialization/codec/builtin_string_view_test.cpp)

## Plan 中的身份引用

显式适配 `meta::cap::identity_reference` 的宿主以 GUID 持久化。空引用编码为 nil GUID。
构建计划前，须为适配器的 `domain_type` 和 `target_type` 注册非空稳定类型 ID。
计划将二者保存在 `reference_occurrence::declaration` 和[导出的契约](schema.md#独立扫描身份引用)中。
`domain` 和 `target_type` 仅在当前运行时内使用。
自定义 Codec 需显式委托包含引用的字段，导出时按子计划补全声明。未委托字段不能自行声明引用。
采集和恢复均无须加载目标。构造引用时使用宿主的默认构造和
GUID 写入操作；仅支持读取的绑定可以构建采集计划。

## Plan 中的 Variant

通过 `variant_schema{domain, alternative_ids}` 为每个原生分支提供稳定的 32 位 ID。
表按原生下标排列，域 GUID 必须非空，ID 必须唯一，零是有效 ID。构建计划会检查分支数量和各子计划。
采集产生 scoped Tagged，恢复时同时匹配域与 ID。valueless、未知 ID、错误的域和裸 Null 均被拒绝。
调整原生候选顺序时，应将原有稳定 ID 随对应分支一起调整。

## Plan 中的可空值

`meta::cap::optional` 在计划中透明编码。空值写为 Null，有值时直接写内部值。
只有内部策略确定无法产生 Null 时才能构建该计划；嵌套的透明 Optional 无法区分两层空值。
恢复 Null 会清空目标。恢复非空输入时先构造内部候选，再重建目标元素。

## 恢复多态对象

普通 Record 授权在类型注解登记时绑定到目标原生类型。裸指针、标准智能指针、`reference_wrapper`、`span` 和 `string_view` 不能仅凭 Record 注解持久化。需要保存领域含义时显式选择 Representation、Codec 或引用身份策略。Optional 的空值语义由其能力决定。

对已注册的独占多态对象调用 `json::restore_into(plan, owner, text)`。冻结计划根据类型 GUID 选择当前注册代允许的派生类型，验证并构造载荷后替换目标。[多态封装用例](../../../tests/serialization/polymorphic/value_wrapper_test.cpp)

## object pointers

冻结 Plan 通过 `meta::cap::identity_reference` 保存对象引用的稳定 GUID。宿主在自己的对象表中解析身份，多个引用和循环引用都可指向同一身份。需要按值保存派生对象时使用 `caors::owned_object<Base>` 并登记候选类型。[身份引用](#plan-中的身份引用) · [原生指针字段](#原生指针字段)

## serialization codec

拥有型字符串和 `guid` 由冻结 Plan 的标量策略处理。借用的 `std::string_view` 需要显式登记只写 Codec 才能保存快照。

冻结 Plan 的扩展协议是 `serialization::cap::codec`。[自定义 Codec](#plan-中的自定义-codec) 说明登记、契约和三个读写方向。
