// SPDX-License-Identifier: MIT
// Copyright (c) 2026 CAORS contributors

#include "caors/math.h"

#include <array>
#include <iostream>

namespace {

struct render_item {
  const char* name = "";
  caors::transform local{};
};

void print_vec3(const char* label, caors::math::vec3 value) {
  std::cout << label << ": (" << value.x << ", " << value.y << ", " << value.z << ")\n";
}

} // namespace

int main() {
  using caors::math::clip_depth;

  const caors::math::vec3 eye{0.0F, 2.0F, 6.0F};
  const caors::math::vec3 target{0.0F, 0.0F, 0.0F};
  constexpr float aspect = 16.0F / 9.0F;

  const caors::math::mat4 view_projection =
      caors::math::perspective_view_projection(eye, target, caors::math::direction::up,
                                               caors::math::radians(60.0F), aspect, 0.1F, 100.0F);

  caors::math::mat4 inverse_view_projection{0};
  if (!caors::math::try_inverse(view_projection, inverse_view_projection)) {
    std::cerr << "view-projection 矩阵不可逆\n";
    return 1;
  }

  const caors::math::frustum camera_frustum =
      caors::math::extract_frustum<clip_depth::zero_to_one>(view_projection);
  const caors::math::rect viewport{{0.0F, 0.0F}, {1920.0F, 1080.0F}};

  const caors::math::aabb unit_bounds{caors::vec3{-0.5F}, caors::vec3{0.5F}};
  const std::array<render_item, 3> items{{
      {"actor", {.scale = {1, 2, 1}}},
      {"prop", {.translation = {2, 0, -3}}},
      {"far_left", {.translation = {-60, 0, -5}, .scale = {2, 2, 2}}},
  }};

  for (const render_item& item : items) {
    const auto bounds = caors::math::transform_aabb(caors::math::to_matrix(item.local), unit_bounds);
    const bool visible = caors::math::intersects(camera_frustum, bounds);
    std::cout << item.name << ": " << (visible ? "visible" : "culled") << '\n';

    if (!visible) {
      continue;
    }

    const caors::math::vec3 world = bounds.center();
    const caors::math::vec3 screen =
        caors::math::project_point<clip_depth::zero_to_one>(view_projection, viewport, world);

    caors::math::vec3 unprojected{0};
    if (caors::math::try_unproject_point<clip_depth::zero_to_one>(inverse_view_projection, viewport,
                                                                  screen, unprojected)) {
      print_vec3("  world", world);
      print_vec3("  screen", screen);
      print_vec3("  unprojected", unprojected);
    }
  }
}
