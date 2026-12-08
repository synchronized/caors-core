// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/containers/slot_map.h"

bool slot_map_peer_rejects(caors::containers::slot_map<int>::handle host) {
  caors::containers::slot_map<int> peer;
  peer.emplace(20);
  return !peer.get(host);
}
