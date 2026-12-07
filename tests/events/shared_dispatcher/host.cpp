// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "fixture.h"

#include "caors/platform/shared_library.h"

#include <iostream>
#include <memory>

namespace {
bool exercise(const char* first_path, const char* second_path) {
  using caors::platform::shared_library;
  dispatcher host;
  const auto shared = host.declare_event<score_event>();
  int host_sum = 0, a_sum = 0, b_sum = 0, fresh_sum = 0, a_private = 0, b_private = 0;
  int a_unloads = 0, b_unloads = 0;
  auto listener =
      host.sink<score_event>().connect([&](const score_event& event) { host_sum += event.points; });
  auto first = shared_library::open(first_path);
  auto second = shared_library::open(second_path);
  if (!first || !second)
    return false;
  auto start_a = first->find_function<decltype(&start_events)>("start_events");
  auto start_b = second->find_function<decltype(&start_events)>("start_events");
  auto prior = first->find_function<decltype(&check_prior_use)>("check_prior_use");
  auto visible = first->find_function<decltype(&visible_scores)>("visible_scores");
  if (!start_a || !start_b || !prior || !visible)
    return false;

  // 负例中的私有队列来自第一个插件，必须在插件仍加载时销毁。
  {
    dispatcher isolated;
    auto declaration = isolated.declare_event<score_event>();
    if (!prior(isolated, declaration) || !isolated.empty<score_event>())
      return false;
  }
  std::unique_ptr<plugin_events> a{start_a(host, shared, a_sum, a_private, a_unloads)};
  std::unique_ptr<plugin_events> b{start_b(host, shared, b_sum, b_private, b_unloads)};
  if (!a || !b || !a->post(2) || host.size<score_event>() != 1 || visible(host) != 1)
    return false;
  a->post_private(3);
  b->post_private(7);
  b->update_private();
  if (a_private != 0 || b_private != 7)
    return false;
  a->update_private();
  host.update();
  if (a_private != 3 || b_private != 7 || host_sum != 2 || a_sum != 2 || b_sum != 2)
    return false;

  a.reset();
  if (!b->post(5) || visible(host) != 0 || !first->close() || a_unloads != 1)
    return false;
  host.update();
  if (host_sum != 7 || a_sum != 2 || b_sum != 7)
    return false;

  auto reloaded = shared_library::open(first_path);
  if (!reloaded)
    return false;
  auto restart = reloaded->find_function<decltype(&start_events)>("start_events");
  if (!restart)
    return false;
  std::unique_ptr<plugin_events> fresh{restart(host, shared, fresh_sum, a_private, a_unloads)};
  if (!fresh || !fresh->post(11))
    return false;
  host.update<score_event>();
  fresh.reset();
  b.reset();
  if (!reloaded->close() || !second->close() || a_unloads != 2 || b_unloads != 1)
    return false;
  host.enqueue(score_event{13});
  host.update();
  return host.empty() && host_sum == 31 && a_sum == 2 && b_sum == 18 && fresh_sum == 11;
}
} // namespace

int main(int argc, char** argv) {
  if (argc != 3 || !exercise(argv[1], argv[2])) {
    std::cerr << "跨模块事件路由或卸载重载检查失败\n";
    return 1;
  }
}
