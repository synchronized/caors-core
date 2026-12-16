// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/data/identified_sequence.h"
#include "caors/meta/registry_builder.h"
#include "caors/meta/value/value_path.h"

#include <catch2/catch_all.hpp>
#include <map>
#include <optional>
#include <string>
#include <variant>

namespace {
using namespace caors;
constexpr auto read_write = meta::cap::access::read_write;
constexpr auto root_id = guid::literal("e7f3c712-b811-4e43-905f-cf01e1101590");
constexpr auto branch_id = guid::literal("e7f3c712-b811-4e43-905f-cf01e1101591");
constexpr auto leaf_id = guid::literal("e7f3c712-b811-4e43-905f-cf01e1101592");

struct leaf {
  int number;
  std::string* log;
  bool install(int n) {
    log->push_back('L');
    if (n == 11)
      return false;
    number = n;
    return true;
  }
};
struct branch {
  leaf child;
  leaf get() const {
    child.log->push_back('b');
    return child;
  }
  bool install(leaf v) {
    child.log->push_back('B');
    if (v.number == 12)
      return false;
    child = v;
    return true;
  }
};
struct root {
  branch child;
  branch get() const {
    child.child.log->push_back('r');
    return child;
  }
  bool install(branch v) {
    child.child.log->push_back('R');
    if (v.child.number == 13)
      return false;
    child = v;
    return true;
  }
};

meta::registry_ref types() {
  meta::registry_builder b;
  REQUIRE(b.type<root>(caors::stable_type_id{root_id})
              .property<&root::get, &root::install>("branch")
              .commit()
              .ok());
  REQUIRE(b.type<branch>(caors::stable_type_id{branch_id})
              .property<&branch::get, &branch::install>("leaf")
              .commit()
              .ok());
  REQUIRE(b.type<leaf>(caors::stable_type_id{leaf_id})
              .property<&leaf::number>("number")
              .property<nullptr, &leaf::install>("write")
              .commit()
              .ok());
  return b.build().value();
}

template <typename T> auto ref(const meta::registry_ref& r, T& value) {
  return meta::make_any_ref(r.resolve<T>(), value);
}

struct first_base {
  int sentinel = 23;
};
struct derived_leaf : first_base, leaf {};

TEST_CASE("派生宿主按名定位非首基类的属性并调用只写 setter", "[meta][path]") {
  meta::registry_builder builder;
  REQUIRE(builder.type<leaf>(caors::stable_type_id{leaf_id})
              .property<&leaf::number>("number")
              .property<nullptr, &leaf::install>("write")
              .commit()
              .ok());
  REQUIRE(builder.type<derived_leaf>(caors::stable_type_id{root_id}).base<leaf>().commit().ok());
  const auto registry = builder.build().value();
  std::string log;
  derived_leaf object{{}, {4, &log}};
  auto host = ref(registry, object);
  const meta::value_path number{meta::property_step{"number"}};
  auto location = meta::resolve_path(registry, host.as_const(), number);
  REQUIRE(location);
  CHECK(location->try_borrow_const().try_cast<int>() == &object.number);
  const meta::value_path write{meta::property_step{"write"}};
  auto target = meta::resolve_path<read_write>(registry, host, write);
  REQUIRE(target);
  CHECK_FALSE(target->readable());
  int value = 9;
  REQUIRE(target->set(ref(registry, value)));
  CHECK(object.number == 9);
  CHECK(object.sentinel == 23);
  CHECK(log == "L");
}

TEST_CASE("持久字段步骤需要按当前注册代和借用权限重新解析", "[meta][path]") {
  auto old_registry = types();
  auto current = types();
  std::string log;
  leaf host{7, &log};
  auto previous = ref(old_registry, host);
  value_path logical{property_step{"number"}};
  auto document = encode_value_path(logical);
  REQUIRE(document);
  auto restored = decode_value_path(*document);
  REQUIRE(restored);
  meta::value_path path{std::get<property_step>(restored->front())};

  CHECK_FALSE(meta::read_path(current, previous, path));
  CHECK_FALSE(meta::resolve_path<read_write>(current, previous, path));
  int next = 12;
  CHECK_FALSE(meta::set_path(current, previous, path, ref(current, next)));
  CHECK(host.number == 7);

  auto location = meta::resolve_path(current, ref(current, std::as_const(host)), path);
  REQUIRE(location);
  CHECK_FALSE(location->borrowable());
  CHECK(location->try_borrow_const().data() == &host.number);
  auto writable = meta::resolve_path<read_write>(current, ref(current, host), path);
  REQUIRE(writable);
  auto address = writable->try_borrow().try_cast<int>();
  REQUIRE(address == &host.number);
  *address = 9;
  CHECK(*meta::read_path(current, ref(current, host), path)->try_cast<const int>() == 9);
}

TEST_CASE("原生路径保活临时 getter，解析持久位置要求中间节点可借用", "[meta][path]") {
  auto r = types();
  std::string log;
  root host{{{3, &log}}};
  auto object = ref(r, host);
  meta::value_path path{meta::property_step{"branch"}, meta::property_step{"leaf"},
                        meta::property_step{"number"}};
  CHECK_FALSE(meta::resolve_path(r, object, path));
  CHECK_FALSE(meta::resolve_path<read_write>(r, object, path));
  CHECK(log.empty());
  auto read = meta::read_path(r, object, path);
  REQUIRE(read);
  CHECK(*read->try_cast<const int>() == 3);
  CHECK(log == "rb");

  log.clear();
  auto reject = [](meta::any_ref number) -> result<void> {
    number.try_set(9);
    return caors::unexpected{error{meta::registration_errc::invalid_argument}};
  };
  CHECK_FALSE(meta::modify_path(r, object, path, reject));
  CHECK(host.child.child.number == 3);
  CHECK(log == "rb");
  log.clear();
  REQUIRE(meta::modify_path(r, object, path, [](meta::any_ref number) -> result<void> {
    ++*number.try_cast<int>();
    return {};
  }));
  CHECK(log == "rbBR");
  CHECK(host.child.child.number == 4);
  CHECK(*read->try_cast<const int>() == 3);
}

struct lifetime_state {
  bool parent_alive = false;
  bool child_destroyed_first = false;
};
struct temporary_child {
  lifetime_state& state;
  explicit temporary_child(lifetime_state& s) : state(s) {}
  temporary_child(const temporary_child&) = delete;
  ~temporary_child() { state.child_destroyed_first = state.parent_alive; }
  int get() const { return state.parent_alive ? 7 : 0; }
};
struct temporary_parent {
  lifetime_state& state;
  explicit temporary_parent(lifetime_state& s) : state(s) { state.parent_alive = true; }
  temporary_parent(const temporary_parent&) = delete;
  ~temporary_parent() { state.parent_alive = false; }
  temporary_child child() const { return temporary_child{state}; }
};
struct temporary_root {
  lifetime_state* state;
  temporary_parent parent() const { return temporary_parent{*state}; }
};

TEST_CASE("多级不可复制 getter 在读取和定位失败时都先析构子对象", "[meta][path]") {
  meta::registry_builder builder;
  REQUIRE(builder.type<temporary_root>(caors::stable_type_id{root_id})
              .property<&temporary_root::parent>("parent")
              .commit()
              .ok());
  REQUIRE(builder.type<temporary_parent>(caors::stable_type_id{branch_id})
              .property<&temporary_parent::child>("child")
              .commit()
              .ok());
  REQUIRE(builder.type<temporary_child>(caors::stable_type_id{leaf_id})
              .property<&temporary_child::get>("n")
              .commit()
              .ok());
  auto registry = builder.build().value();
  lifetime_state state;
  temporary_root root{&state};
  meta::value_path path{meta::property_step{"parent"}, meta::property_step{"child"},
                        meta::property_step{"n"}};
  auto result = meta::read_path(registry, ref(registry, root), path);
  REQUIRE(result);
  CHECK(*result->try_cast<const int>() == 7);
  CHECK_FALSE(state.parent_alive);
  CHECK(state.child_destroyed_first);
  state.child_destroyed_first = false;
  path.back() = meta::property_step{"missing"};
  CHECK_FALSE(meta::read_path(registry, ref(registry, root), path));
  CHECK_FALSE(state.parent_alive);
  CHECK(state.child_destroyed_first);
}

TEST_CASE("只写叶直接安装，各层 setter 拒绝后停止向外写回", "[meta][path]") {
  auto r = types();
  std::string log;
  root host{{{3, &log}}};
  auto object = ref(r, host);
  meta::value_path path{meta::property_step{"branch"}, meta::property_step{"leaf"},
                        meta::property_step{"write"}};
  for (auto [input, expected] :
       {std::pair{11, "rbL"}, {12, "rbLB"}, {13, "rbLBR"}, {14, "rbLBR"}}) {
    log.clear();
    auto candidate = meta::any::copy_from_raw(r.resolve<int>(), &input);
    auto installed = meta::set_path(r, object, path, std::move(candidate));
    CHECK(bool(installed) == (input == 14));
    CHECK(bool(candidate) == (input != 14));
    CHECK(log == expected);
    CHECK(host.child.child.number == (input == 14 ? 14 : 3));
  }
  log.clear();
  int copy = 5;
  REQUIRE(meta::set_path(r, object, path, ref(r, copy)));
  CHECK(log == "rbLBR");
  CHECK(host.child.child.number == 5);
}

TEST_CASE("空路径绑定根并保留只读权限、注册代和自别名检查", "[meta][path]") {
  auto r = types();
  const int number = 8;
  auto ro = ref(r, number);
  auto leaf = meta::resolve_path(r, ro, {});
  REQUIRE(leaf);
  CHECK(leaf->try_borrow_const().data() == &number);
  static_assert(!std::convertible_to<decltype(ro), meta::any_ref>);
  CHECK_FALSE(meta::read_path(types(), ro, {}));
  auto owned = meta::any::copy_from_raw(r.resolve<int>(), &number);
  CHECK_FALSE(meta::set_path(r, owned.borrow(), {}, std::move(owned)));
  REQUIRE(owned);
  int target = 0;
  REQUIRE(meta::set_path(r, ref(r, target), {}, std::move(owned)));
  CHECK_FALSE(owned);
  CHECK(target == 8);
}

TEST_CASE("容器路径显式选择分支，键文本独立于原始输入", "[meta][path]") {
  auto r = types();
  using item = std::variant<int, std::map<std::string_view, int>>;
  std::vector<std::optional<item>> items(1);
  auto root = ref(r, items);
  meta::value_path path{meta::index_step{0}, meta::optional_step{}, meta::variant_step{1}};
  {
    std::string text = "key";
    std::string_view view{text};
    auto key = meta::key_step::copy(ref(r, view));
    REQUIRE(key);
    path.emplace_back(*key);
    text[0] = 'X';
    CHECK_FALSE(meta::read_path(r, root, path));
  }
  CHECK_FALSE(items[0]);
  items[0].emplace(3);
  CHECK_FALSE(meta::read_path(r, root, path));
  CHECK(items[0]->index() == 0);
  auto& map = items[0]->emplace<1>();
  map.emplace("key", 17);
  auto location = meta::resolve_path<read_write>(r, root, path);
  REQUIRE(location);
  path.clear();
  map.erase("key");
  CHECK_FALSE(location->available());
  map.emplace("key", 19);
  REQUIRE(location->available());
  CHECK(*location->try_borrow().try_cast<const int>() == 19);
}

TEST_CASE("原生路径按 GUID 跟随身份元素，独占对象步骤检查动态类型", "[meta][path]") {
  auto r = types();
  caors::identified_sequence<int> items;
  REQUIRE(items.emplace(0, leaf_id, 1));
  REQUIRE(items.emplace(1, branch_id, 2));
  meta::value_path by_id{meta::identity_step{leaf_id}};
  auto indexed = meta::resolve_path<read_write>(r, ref(r, items), by_id);
  REQUIRE(indexed);
  REQUIRE(items.move(leaf_id, 1));
  CHECK(*indexed->try_borrow().try_cast<const int>() == 1);
  REQUIRE(items.erase(leaf_id));
  CHECK_FALSE(indexed->available());

  auto owned = caors::make_owned<int>(8);
  meta::value_path object{meta::owned_object_step{type_id_of<int>()}};
  auto slot = meta::resolve_path<read_write>(r, ref(r, owned), object);
  REQUIRE(slot);
  owned.reset();
  CHECK_FALSE(slot->available());
  owned = caors::make_owned<int>(9);
  REQUIRE(slot->available());
  CHECK(*slot->try_borrow().try_cast<const int>() == 9);
  object.front() = meta::owned_object_step{type_id_of<float>()};
  CHECK_FALSE(meta::read_path(r, ref(r, owned), object));
}
} // namespace
