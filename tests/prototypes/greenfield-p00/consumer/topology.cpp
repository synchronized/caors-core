// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "no_glm.h"
#include "snapshot.h"

#include <cstdio>

extern "C" void plugin_a(snapshot*);
extern "C" void plugin_b(snapshot*);

int main() {
  // 错开首次登记顺序，避免多个私有表碰巧发放相同的编号。
  (void)caors::type_id_of<char>();
  const auto host = sample();
  snapshot a{}, b{};
  plugin_a(&a);
  plugin_b(&b);
  std::printf("resource=%p/%p/%p type=%llu/%llu/%llu\n", host.resource, a.resource, b.resource,
              static_cast<unsigned long long>(host.type), static_cast<unsigned long long>(a.type),
              static_cast<unsigned long long>(b.type));
#ifdef P00_PRIVATE_COPIES
  return host.resource != a.resource && host.resource != b.resource && a.resource != b.resource &&
                 host.name != a.name && host.name != b.name && a.name != b.name &&
                 host.type != a.type && host.type != b.type
             ? 0
             : 1;
#else
  return host.resource == a.resource && host.resource == b.resource && host.name == a.name &&
                 host.name == b.name && host.type && host.type == a.type && host.type == b.type
             ? 0
             : 1;
#endif
}
