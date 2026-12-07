// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "fixture.h"

namespace {
struct unload_probe {
  int* count = nullptr;
  ~unload_probe() {
    if (count)
      ++*count;
  }
};
unload_probe unload;

struct private_event {
  int points;
};

class instance final : public plugin_events {
public:
  instance(dispatcher& host, dispatcher::event_binding binding, int& public_sum, int& private_sum)
      : host_(host), binding_(std::move(binding)),
        public_listener_(host_.sink<score_event>().connect(
            [&](const score_event& event) { public_sum += event.points; })),
        private_listener_(local_.sink<private_event>().connect(
            [&](const private_event& event) { private_sum += event.points; })) {}
  bool post(int points) override { return bool(host_.try_enqueue(score_event{points})); }
  void post_private(int points) override { local_.enqueue(private_event{points}); }
  void update_private() override { local_.update(); }

private:
  dispatcher& host_;
  dispatcher::event_binding binding_;
  dispatcher local_;
  caors::events::scoped_connection public_listener_;
  caors::events::scoped_connection private_listener_;
};
} // namespace

plugin_events* start_events(dispatcher& host, score_declaration shared, int& public_sum,
                            int& private_sum, int& unloads) {
  unload.count = &unloads;
  auto first = host.bind_event(shared);
  if (!first)
    return nullptr;
  auto second = host.bind_event(shared);
  if (!second)
    return nullptr;
  first->reset();
  return new instance(host, std::move(*second), public_sum, private_sum);
}

bool check_prior_use(dispatcher& host, score_declaration shared) {
  host.enqueue(score_event{1});
  auto attempt = host.bind_event(shared);
  return !attempt && attempt.error() == caors::events::event_bind_error::type_already_used &&
         host.size<score_event>() == 1;
}

std::size_t visible_scores(dispatcher& host) { return host.size<score_event>(); }
