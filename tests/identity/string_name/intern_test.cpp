// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/identity/string_name.h"
#include "caors/memory/memory_tag.h"

#include "caors/memory/memory_resource.h"

#include <catch2/catch_all.hpp>

#include <array>
#include <atomic>
#include <set>
#include <string>
#include <thread>
#include <unordered_set>

TEST_CASE("core - string names are interned", "[core]") {
  const caors::string_name first{"caors.test.sample"};
  const caors::string_name second{"caors.test.sample"};
  const caors::string_name other{"caors.test.other"};

  CHECK(first);
  CHECK(first == second);
  CHECK(first != other);
  CHECK(first.view() == "caors.test.sample");
  CHECK(first.to_string() == "caors.test.sample");

  auto found = caors::string_name::find("caors.test.sample");
  REQUIRE(found.has_value());
  CHECK(*found == first);
  CHECK_FALSE(caors::string_name::find("caors.test.not_interned").has_value());
}

TEST_CASE("core - interned names keep their own bytes through table growth", "[core]") {
  std::string source(200, 'x');
  source[100] = '\0';
  const std::string expected = source;
  const caors::string_name name{source};
  const char* bytes = name.view().data();
  source.assign(200, 'y');
  for (int i = 0; i < 512; ++i) {
    const caors::string_name inserted{"caors.test.name.growth." + std::to_string(i)};
    REQUIRE(inserted);
  }
  CHECK(name.view().data() == bytes);
  REQUIRE(name.view() == expected);
  CHECK(caors::string_name::find(expected) == name);
  CHECK_FALSE(caors::string_name::find(std::string_view{expected}.substr(0, 100)).has_value());
}

TEST_CASE("core - text queries use the cached string name hash without interning", "[core]") {
  const std::string_view text{"actor\0state", 11};
  const std::string_view miss{"actor\0other", 11};
  const caors::string_name name{text};
  std::unordered_set<caors::string_name, caors::string_name::hash, std::equal_to<>> names{
      caors::string_name{}, name};

  CHECK(std::hash<caors::string_name>{}(name) == caors::string_name::hash{}(text));
  CHECK(names.contains(text));
  CHECK(names.contains(std::string_view{}));
  CHECK_FALSE(names.contains(miss));
  CHECK_FALSE(caors::string_name::find(miss).has_value());
}

TEST_CASE("驻留表对节点与长文本计费，命中后查询无需再次分配", "[core]") {
  const auto tag = caors::memory::register_memory_tag("caors.string_name");
  std::string text = "caors.test.string_name.tag.";
  text.append(2048, 'x');
  while (caors::string_name::find(text)) {
    text += 'x';
  }
  const auto before = caors::memory::statistics(tag);
  const caors::string_name stored{text};
  const auto after = caors::memory::statistics(tag);
  CHECK(after.live_bytes >= before.live_bytes + text.size());
  REQUIRE(caors::string_name::find(text) == stored);
  CHECK(caors::string_name{text} == stored);
  CHECK(caors::memory::statistics(tag).allocation_count == after.allocation_count);
}

TEST_CASE("驻留名称的空值与二进制文本遵循字节字典序", "[core]") {
  using caors::identity::string_name;
  const auto empty = string_name::find({});
  REQUIRE(empty.has_value());
  CHECK(empty->empty());
  CHECK(string_name::intern({}) == *empty);
  const auto prefix = string_name::intern("a");
  const auto longer = string_name::intern(std::string_view{"a\0x", 3});
  const auto high = string_name::intern(std::string_view{"\xff", 1});
  std::set<string_name, std::less<>> ordered{high, longer, *empty, prefix};
  CHECK(*ordered.begin() == *empty);
  CHECK(prefix < longer);
  CHECK(longer < high);
  CHECK(ordered.contains(std::string_view{"a\0x", 3}));
  const std::string_view miss = "caors.test.string_name.ordered.miss";
  CHECK_FALSE(ordered.contains(miss));
  CHECK_FALSE(string_name::find(miss));
}

TEST_CASE("共享名称表的最后一个名额只发布一次，条数与字节独立计费", "[core]") {
  using caors::identity::string_name;
  const auto baseline = string_name::statistics();
  struct reset_limits {
    caors::identity::name_limits limits;
    ~reset_limits() { (void)string_name::set_limits(limits); }
  } reset{baseline.limits};
  constexpr std::array names{std::string_view{"race.a"}, std::string_view{"race.b"}};
  REQUIRE_FALSE(string_name::set_limits({baseline.entries + 1, baseline.text_bytes + 5}));
  auto denied = string_name::try_intern(names[0]);
  REQUIRE_FALSE(denied);
  CHECK(denied.error().code() == std::errc::no_buffer_space);
  caors::error status;
  CHECK_FALSE(string_name::try_intern("", status));
  REQUIRE_FALSE(status);
  CHECK_FALSE(string_name::try_intern(names[0], status));
  REQUIRE(status.code() == std::errc::no_buffer_space);
  REQUIRE_FALSE(string_name::set_limits({baseline.entries + 1, baseline.text_bytes + 6}));
  CHECK_FALSE(string_name::try_intern(names[0], status));
  CHECK(status.code() == std::errc::no_buffer_space);
  CHECK_FALSE(string_name::find(names[0]));
  std::atomic<bool> start{false};
  std::array<bool, 2> success{};
  auto insert = [&](std::size_t i) {
    while (!start.load(std::memory_order_acquire))
      std::this_thread::yield();
    success[i] = string_name::try_intern(names[i]).has_value();
  };
  std::thread first(insert, 0), second(insert, 1);
  start.store(true, std::memory_order_release);
  first.join();
  second.join();
  REQUIRE(success[0] != success[1]);
  status = {};
  const auto winner = names[success[0] ? 0 : 1];
  CHECK(string_name::try_intern(winner, status) == winner);
  CHECK_FALSE(status);
  CHECK(string_name::try_intern({})->empty());
  CHECK(string_name::set_limits({baseline.entries, baseline.text_bytes}).code() ==
        std::errc::invalid_argument);
  auto full = string_name::statistics();
  CHECK(full.entries == baseline.entries + 1);
  CHECK(full.text_bytes == baseline.text_bytes + 6);
  REQUIRE_FALSE(string_name::set_limits({full.entries, full.text_bytes + 16}));
  CHECK_FALSE(string_name::try_intern(names[success[0] ? 1 : 0]));
  CHECK_FALSE(string_name::find(names[success[0] ? 1 : 0]));
}
