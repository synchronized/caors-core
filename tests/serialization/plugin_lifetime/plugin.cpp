// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "fixture.h"

#include "caors/serialization/native.h"

namespace {
struct module_lifetime {
  load_observer observer{};
  ~module_lifetime() {
    if (observer.notify)
      observer.notify(observer.context, load_event::unloaded, 0);
  }
};
module_lifetime module;

void report(load_event event, int value = 0) noexcept {
  module.observer.notify(module.observer.context, event, value);
}

struct generation_lifetime {
  generation_lifetime() = default;
  generation_lifetime(const generation_lifetime&) = delete;
  ~generation_lifetime() { report(load_event::generation_destroyed); }
};

struct player {
  int score = 0;
  bool received_input = false;
  int get_score() const noexcept { return score; }
  bool set_score(int value) noexcept {
    report(load_event::entered);
    received_input = true;
    if (value >= 0)
      score = value;
    report(load_event::setter_finished, score);
    return value >= 0;
  }
  ~player() {
    // 只观察实际接收存档的玩家，Any 建立空对象时也可能移动临时值。
    if (received_input)
      report(load_event::object_destroyed, score);
  }
};
} // namespace

bool register_save(caors::meta::registry_builder& types, load_observer observer) {
  module.observer = observer;
  return types.type<player>(save_guid)
              .emplace_metadata<generation_lifetime>()
              .metadata(caors::serialization::record{caors::serialization::record_policy::all})
              .property<&player::get_score, &player::set_score>("score")
              .commit().ok();
}
