// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include <caors/base/memory_resource.h>
#include <caors/core/value/patch.h>
#include <caors/meta/registry_builder.h>
#include <caors/serialization/data_schema.h>
#include <caors/serialization/json.h>
#include <caors/serialization/messagepack.h>
#include <caors/serialization/plan_set.h>

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <type_traits>

namespace {
using namespace caors;
using namespace caors::core;
namespace ser = caors::serialization;

void check(bool ok, const char* diagnostic) {
  if (!ok) {
    std::fprintf(stderr, "%s\n", diagnostic);
    std::abort();
  }
}

template <class T> void check_scalar(const meta::registry_ref& registry, T nan) {
  const auto type = registry.resolve<T>();
  ser::plan_set_builder plans{registry};
  check(!plans.add_root(type, ser::plan_operation::capture | ser::plan_operation::restore_into),
        "标量根登记失败");
  auto plan_set = plans.build().value();
  auto plan = plan_set.find(type).value();
  for (T input : {T{1.25}, T{0}, -T{0}, nan, std::numeric_limits<T>::infinity(),
                  -std::numeric_limits<T>::infinity()}) {
    const auto captured = plan.capture(meta::make_any_ref(type, input)).value();
    check(captured.template get_if<T>() != nullptr, "采集改变了浮点位宽");
    const auto json = ser::json::encode(captured).value();
    const auto bytes = ser::messagepack::encode(captured).value();
    const auto from_json = ser::json::decode(json).value();
    const auto from_binary = ser::messagepack::decode(bytes.view()).value();
    if (std::isnan(input) || (input == 0 && std::signbit(input))) {
      using bits = std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint64_t>;
      const auto raw = [](T x) { return static_cast<unsigned long long>(std::bit_cast<bits>(x)); };
      std::printf("f%zu input=%llx json=%llx messagepack=%llx\n", sizeof(T) * 8, raw(input),
                  raw(*from_json.template get_if<T>()), raw(*from_binary.template get_if<T>()));
    }
    for (const auto& decoded : {from_json, from_binary}) {
      check(decoded == captured && decoded.hash() == captured.hash(), "值或哈希改变");
      T restored{};
      check(plan.restore_into(meta::make_any_ref(type, restored), decoded).has_value(),
            "恢复浮点值失败");
      check(value{restored} == captured, "恢复的原生值不等");
    }
  }
}

void check_tagged_patch() {
  constexpr global_tag transform{guid::literal("ff0cfffa-f009-4cf7-9274-ace0092c2479")};
  constexpr global_tag pose{guid::literal("437f0620-139d-41e1-87cc-9cb3376085d1")};
  auto position = value::record({}, std::array{record_field{"x", value{1.f}}}).value();
  auto payload = value::record({}, std::array{record_field{"position", position}}).value();
  const auto before = value::tagged(transform, payload).value();
  const auto other = value::tagged(pose, payload).value();
  const value_path path{tagged_step{transform}, property_step{"position"}, property_step{"x"}};
  const value_patch patch{{path, replace_value{value{10.f}}}};
  const auto after = apply_patch(before, patch).value();
  check(read_path(before, path).value() == value{1.f} &&
            read_path(after, path).value() == value{10.f},
        "修改了原根或丢失了标签");
  const auto schema =
      ser::data_schema::build(std::array<ser::schema_node, 4>{
                                  ser::schema_tagged{{{transform, 1}}},
                                  ser::schema_record{{}, 0, {{"position", 2, true}}},
                                  ser::schema_record{{}, 0, {{"x", 3, true}}}, value_kind::float32})
          .value();
  check(schema.validate(after).has_value(), "补丁结果与快照不符");
  const auto replay = diff(before, after);
  check(apply_patch(before, replay).value() == after, "差异重放失败");
  check(!schema.validate(other), "Schema 接受了未声明的标签");
  const auto changed_tag = diff(before, other);
  check(changed_tag.size() == 1 && changed_tag.front().path.empty() &&
            apply_patch(before, changed_tag).value() == other,
        "换标签时未整体替换分支");
  const value_patch remove_payload{{{}, record_remove{"payload"}}};
  check(!apply_patch(before, remove_payload), "将必需载荷当作普通字段删除");
  const auto bad = apply_patch(other, patch);
  check(!bad && bad.error().operation == 0 && bad.error().location.step == 0 &&
            bad.error().location.reason == path_errc::tag_mismatch &&
            other.as_tagged()->content == payload,
        "错误分支的诊断或回滚异常");
  auto missing = path;
  missing.back() = property_step{"y"};
  const value_patch two_steps{patch[0], {missing, replace_value{value{20.f}}}};
  const auto rejected = apply_patch(before, two_steps);
  check(!rejected && rejected.error().operation == 1 && rejected.error().location.step == 2 &&
            read_path(before, path).value() == value{1.f},
        "第二步失败后发布了部分修改");
}
void check_depth_and_release() {
  const auto initial = base::statistics({});
  {
    auto before = value{1.f};
    auto after = value{2.f};
    ser::value_format_limits limit;
    const auto depth = limit.max_depth;
    for (std::size_t i = 1; i < depth; ++i) {
      before = value::record({}, std::array{record_field{"child", before}}).value();
      after = value::record({}, std::array{record_field{"child", after}}).value();
    }
    const auto patch = diff(before, after);
    check(patch.size() == 1 && patch.front().path.size() == depth - 1, "深层叶值差异定位错误");
    check(apply_patch(before, patch).value() == after, "深层差异重放失败");
    check(ser::json::encode(after, limit).has_value() &&
              ser::messagepack::encode(after, limit).has_value(), "深度边界内编码失败");
    --limit.max_depth;
    check(!ser::json::encode(after, limit) && !ser::messagepack::encode(after, limit),
          "超出指定编码深度时未拒绝");
  }
  const auto final = base::statistics({});
  check(final.live_bytes == initial.live_bytes && final.allocation_count > initial.allocation_count &&
            final.allocation_count - initial.allocation_count ==
                final.deallocation_count - initial.deallocation_count, "深层树存储未配对释放");
}
} // namespace

int main() {
  const auto registry = meta::registry_builder{}.build().value();
  check_scalar(registry, std::bit_cast<float>(std::uint32_t{0x7fc00042}));
  check_scalar(registry, std::bit_cast<double>(std::uint64_t{0x7ff8000000000042ULL}));
  check(value{1.25f} != value{1.25}, "不同位宽的值相等");
  check_tagged_patch();
  check_depth_and_release();
}
