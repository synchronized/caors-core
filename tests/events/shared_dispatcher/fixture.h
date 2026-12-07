// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#pragma once

#include "caors/events/dispatcher.h"

struct score_event {
  int points;
};

using dispatcher = caors::events::dispatcher;
using score_declaration = dispatcher::shared_event<score_event>;

// 两个模块共用此测试协议，各自定义同名的私有事件。
struct plugin_events {
  virtual ~plugin_events() = default;
  virtual bool post(int points) = 0;
  virtual void post_private(int points) = 0;
  virtual void update_private() = 0;
};

#if defined(CAORS_EVENT_FIXTURE_EXPORT) && defined(_WIN32)
#define EVENT_FIXTURE_API __declspec(dllexport)
#elif defined(CAORS_EVENT_FIXTURE_EXPORT)
#define EVENT_FIXTURE_API __attribute__((visibility("default")))
#else
#define EVENT_FIXTURE_API
#endif

extern "C" EVENT_FIXTURE_API plugin_events* start_events(dispatcher& host, score_declaration shared,
                                                         int& public_sum, int& private_sum,
                                                         int& unloads);
extern "C" EVENT_FIXTURE_API bool check_prior_use(dispatcher& host, score_declaration shared);
extern "C" EVENT_FIXTURE_API std::size_t visible_scores(dispatcher& host);
