// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/meta/cap/associative/contract.h"
#include "caors/meta/cap/enumeration/contract.h"
#include "caors/meta/cap/identity_reference/contract.h"
#include "caors/meta/cap/optional/contract.h"
#include "caors/meta/cap/owned_object/contract.h"
#include "caors/meta/cap/representation/contract.h"
#include "caors/meta/cap/scalar/contract.h"
#include "caors/meta/cap/sequence/contract.h"
#include "caors/meta/cap/sequence_identity/contract.h"
#include "caors/meta/cap/set/contract.h"
#include "caors/meta/cap/tuple/contract.h"
#include "caors/meta/cap/variant/contract.h"
#include "p03_module_domain.h"

#include <exception>
#include <tuple>

namespace p03 {
using namespace caors::meta::cap;

template <class... Contracts> struct contract_keys {
  std::tuple<shared_key<Contracts>...> keys;
  explicit contract_keys(domain& authority) : keys{authority.declare_shared<Contracts>()...} {}

  CAORS_LOCAL void install(domain& target) const {
    if (!((target.bind(std::get<shared_key<Contracts>>(keys)) == binding::added) && ...))
      std::terminate();
  }
};

using meta_keys =
    contract_keys<associative, enumeration, identity_reference, optional, owned_object,
                  representation, scalar, sequence, sequence_identity, set, tuple, variant>;

CAORS_API const meta_keys& runtime_meta_keys();
#if defined(CAORS_BUILDING_LIBRARY)
const meta_keys& runtime_meta_keys() {
  // 独立的签发域避免首次构造模块域时递归进入自身。
  static domain authority;
  static const meta_keys keys{authority};
  return keys;
}
#endif

domain& module_domain() {
  struct module_state {
    domain types;
    module_state() { runtime_meta_keys().install(types); }
  };
  static module_state state;
  return state.types;
}
} // namespace p03
