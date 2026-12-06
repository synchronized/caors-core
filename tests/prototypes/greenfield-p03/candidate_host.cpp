// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "candidate.h"
#include "caors/platform/shared_library.h"

#include <algorithm>
#include <array>
#include <barrier>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <thread>

namespace {
using namespace p03;
using namespace caors::platform;
bool load_api(shared_library& image, plugin_api& api) {
  auto fn = image.find_function<open_plugin>("load_candidate");
  if (fn)
    fn(&api);
  return fn != nullptr;
}

bool concurrent(domain& host, const plugin_api& api) {
  domain first_use;
  std::array<id, 8> result{};
  std::array<std::thread, 8> threads;
  std::barrier start(8);
  for (std::size_t i = 0; i < threads.size(); ++i)
    threads[i] = std::thread([&, i] {
      start.arrive_and_wait();
      result[i] = api.local(first_use);
    });
  for (auto& worker : threads)
    worker.join();
  for (auto value : result)
    if (!value || value != result.front())
      return false;

  auto key = host.declare_shared<draw_mesh>();
  const auto shared = host.query<draw_mesh>();
  for (unsigned i = 0; i < 32; ++i) {
    domain fresh;
    std::barrier gate(2);
    id observed{};
    std::thread worker([&] {
      gate.arrive_and_wait();
      observed = api.draw(fresh);
    });
    gate.arrive_and_wait();
    const auto status = api.bind_draw(fresh, key);
    worker.join();
    if (!observed || observed != api.draw(fresh))
      return false;
    if (status == binding::added && observed == shared)
      continue;
    if (status == binding::conflict && observed != shared)
      continue;
    return false;
  }
  return true;
}

bool check_scalars(domain& host, domain& left, domain& right, const plugin_api& a,
                   const plugin_api& b) {
  const auto expected = samples::query(host);
  const auto first = a.scalars(left);
  const auto second = b.scalars(right);
  const auto types = samples::types();
  const auto end_of_list = types.begin() + 13;
  for (std::size_t i = 0; i < types.size(); ++i) {
    const bool shared = std::find(types.begin(), end_of_list, types[i]) != end_of_list;
    if (!expected[i] || !first[i] || !second[i] || (expected[i] == first[i]) != shared ||
        (expected[i] == second[i]) != shared || (first[i] == second[i]) != shared)
      return false;
    for (std::size_t j = 0; j < i; ++j) {
      const bool alias = types[i] == types[j];
      if ((expected[i] == expected[j]) != alias || (first[i] == first[j]) != alias ||
          (second[i] == second[j]) != alias)
        return false;
    }
  }
  const auto integer = host.declare_shared<int>();
  return a.bind_integer(left, integer) == binding::duplicate &&
         b.bind_integer(right, integer) == binding::duplicate &&
         a.bind_integer(left, {}) == binding::missing;
}

bool verify_declarations(const plugin_api& a, const plugin_api& b, const char* golden_file) {
  const auto local = samples::declarations();
  if (a.declarations() != local || b.declarations() != local)
    return false;

  // 用独立的历史样本固定名字和 UUID；同宽的其他原生类型不能借用此身份。
  const std::map<std::type_index, std::string_view> canonical{
      {typeid(bool), "bool"},         {typeid(std::int8_t), "i8"},
      {typeid(std::uint8_t), "u8"},   {typeid(std::int16_t), "i16"},
      {typeid(std::uint16_t), "u16"}, {typeid(std::int32_t), "i32"},
      {typeid(std::uint32_t), "u32"}, {typeid(std::int64_t), "i64"},
      {typeid(std::uint64_t), "u64"}, {typeid(float), "f32"},
      {typeid(double), "f64"}};
  std::ifstream input(golden_file);
  std::map<std::string, caors::guid, std::less<>> frozen;
  std::set<caors::guid> ids;
  for (std::string name, text; input >> name;) {
    if (!(input >> text))
      return false;
    const auto guid = caors::guid::parse(text);
    if (!guid || guid->is_nil() || !ids.insert(*guid).second || !frozen.emplace(name, *guid).second)
      return false;
  }
  if (!input.eof() || frozen.size() != canonical.size())
    return false;
  const auto types = samples::types();
  for (std::size_t i = 0; i < types.size(); ++i) {
    const auto entry = canonical.find(types[i]);
    if (entry == canonical.end()) {
      if (!local[i].guid.is_nil())
        return false;
      continue;
    }
    const auto golden = frozen.find(entry->second);
    if (golden == frozen.end() || local[i].name != entry->second || local[i].guid != golden->second)
      return false;
  }
  return true;
}

bool generation(domain& host, const plugin_api& a, const plugin_api& b, id& previous) {
  domain left, right;
  if (!check_scalars(host, left, right, a, b))
    return false;
  const auto shared = host.declare_shared<draw_mesh>();
  const auto late = host.declare_shared<late_type>();
  const auto draw = host.query<draw_mesh>();
  if (!shared || !late || !draw || host.query<const draw_mesh&>() != draw ||
      host.query<draw_mesh*>() == host.query<const draw_mesh*>() || host.query<const void>())
    return false;

  // 已经向左侧模块发出的私有编号不能升级；同一个模块内其他类型仍可正常绑定。
  const auto old = a.late(left);
  if (!old || a.bind_late(left, late) != binding::conflict || a.late(left) != old ||
      old == host.query<late_type>() || b.bind_late(right, late) != binding::added ||
      b.late(right) != host.query<late_type>())
    return false;

  domain another_authority;
  if (a.bind_draw(left, {}) != binding::missing || a.bind_draw(left, shared) != binding::added ||
      a.bind_draw(left, host.declare_shared<draw_mesh>()) != binding::duplicate ||
      a.bind_draw(left, another_authority.declare_shared<draw_mesh>()) != binding::conflict ||
      b.bind_draw(right, shared) != binding::added || a.draw(left) != draw ||
      a.draw_other_tu(left) != draw || b.draw(right) != draw || b.draw_other_tu(right) != draw)
    return false;

  const auto local = a.local(left);
  if (!local || local == previous || local == b.local(right) || local == draw)
    return false;
  previous = local;

  // 能力表只保存身份和值，两个模块分别按本地查询结果读写。
  std::map<id, int> capabilities;
  if (!capabilities.emplace(draw, 42).second || capabilities.emplace(a.draw(left), 99).second ||
      capabilities.at(b.draw(right)) != 42 ||
      !capabilities.emplace(a.local_capability(left), 7).second ||
      capabilities.contains(b.local_capability(right)))
    return false;
  domain fresh;
  return a.local(fresh) != local && concurrent(host, a);
}
}

int main(int argc, char** argv) {
  if (argc != 5)
    return 2;
  const auto mode =
      std::string_view(argv[3]) == "global" ? library_load_mode::global : library_load_mode::local;
  domain host;
  unsigned closed = 0;
  id previous{};
  for (unsigned round = 0; round < 2; ++round) {
    auto left = shared_library::open(argv[1], mode);
    auto right = shared_library::open(argv[2], mode);
    if (!left || !right)
      return 1;
    plugin_api a{}, b{};
    if (!load_api(left.value(), a) || !load_api(right.value(), b))
      return 1;
    a.on_unload(&closed);
    b.on_unload(&closed);
    if (!verify_declarations(a, b, argv[4]) || !generation(host, a, b, previous))
      return 1;
    if (!right.value().close() || !left.value().close() || closed != (round + 1) * 2)
      return 1;
    std::printf("generation=%u private=%llu shared=%llu unloaded=%u\n", round + 1,
                static_cast<unsigned long long>(previous),
                static_cast<unsigned long long>(host.query<draw_mesh>()), closed);
  }
}
