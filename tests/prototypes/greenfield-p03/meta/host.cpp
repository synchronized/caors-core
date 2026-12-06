// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/scalar.h"
#include "caors/meta/cap/sequence.h"
#include "caors/meta/property.h"
#include "caors/meta/value/any.h"
#include "caors/platform/shared_library.h"
#include "caors/registration.h"
#include "fixture.h"

#include <array>
#include <cstdio>
#include <vector>

namespace {
using namespace p03::meta_test;
using namespace caors;
using namespace caors::platform;

bool exercise(meta::registry& registry, meta::type type, bool shared) {
  int input = 88;
  const auto integer = meta::resolve<int>(registry);
  const auto property = type.find_property("value");
  if (!integer || !property || property.get_type().id() != integer.id() ||
      integer.id() != type_id_of<std::int32_t>())
    return false;
  std::array args{meta::arg(meta::make_any_ref(integer, input))};
  const auto* ctor = type.find_construction(meta::construction_source::constructor, args);
  if (!ctor)
    return false;
  auto object = ctor->invoke(type, args);
  if (!object)
    return false;
  const auto scalar = property.get_ref(object->borrow()).capability<meta::cap::scalar>();
  auto values = type.find_property("values").get_ref(object->borrow());
  if (values.try_get<std::vector<int>>())
    return false;
  const auto sequence = values.capability<meta::cap::sequence, meta::cap::access::read_write>();
  std::int64_t value{};
  if (!scalar || !scalar->read(value) || value != input || !sequence || sequence->size() != 2)
    return false;
  auto element =
      sequence->at(1).try_borrow().capability<meta::cap::scalar, meta::cap::access::read_write>();
  if (!element || !element->read(value) || value != input + 1 || !element->write(std::int64_t{90}))
    return false;
  const int* updated = sequence->at(1).try_borrow_const().try_get<int>();
  if (!updated || *updated != 90)
    return false;
  auto view = object->borrow().capability<reader>();
  return shared ? view && view->read() == input : !view;
}

bool generation(shared_library& left, shared_library& right, p03::shared_key<reader> key,
                unsigned& closed, std::array<type_id, 2>& previous) {
  const auto a = left.find_function<register_fn>("register_types");
  const auto b = right.find_function<register_fn>("register_types");
  meta::registry registry;
  if (!a || !b)
    return false;
  if (!a(registry, "left", key, &closed) || !b(registry, "right", {}, &closed)) {
    std::fputs("插件类型登记失败\n", stderr);
    return false;
  }
  if (registry.freeze())
    return false;
  const auto first = registry.find_type("left");
  const auto second = registry.find_type("right");
  if (!first || !second || first.id() == second.id())
    return false;
  const std::array current{first.id(), second.id()};
  for (const auto id : current)
    if (id == previous[0] || id == previous[1])
      return false;
  previous = current;
  return exercise(registry, first, true) && exercise(registry, second, false);
}
} // namespace

int main(int argc, char** argv) {
  if (argc != 4)
    return 2;
  const auto mode =
      std::string_view(argv[3]) == "global" ? library_load_mode::global : library_load_mode::local;
  const auto key = p03::module_domain().declare_shared<reader>();
  if (!key)
    return 1;
  std::array<type_id, 2> previous{};
  unsigned closed{};
  for (unsigned round = 0; round < 2; ++round) {
    auto left = shared_library::open(argv[1], mode);
    auto right = shared_library::open(argv[2], mode);
    if (!left || !right || !generation(*left, *right, key, closed, previous)) {
      std::fprintf(stderr, "第 %u 轮跨模块反射失败\n", round + 1);
      return 1;
    }
    if (!right->close() || !left->close() || closed != (round + 1) * 2)
      return 1;
  }
}
