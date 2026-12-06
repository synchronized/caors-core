// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/slot_map.h"

bool slot_map_peer_rejects(caors::containers::slot_map<int>::handle host);

int main() {
  caors::containers::slot_map<int> host;
  return slot_map_peer_rejects(host.emplace(10)) ? 0 : 1;
}
