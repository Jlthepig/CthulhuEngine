#pragma once

#include "OctoGui/Color.h"
#include "OctoGui/Vec2.h"

namespace octogui {

struct LinearGradient {
  Color start = Color::transparent();
  Color end = Color::transparent();
  Vec2 direction{0.0f, 1.0f};
  bool enabled = false;
  f32 startStop = 0.0f;
  f32 endStop = 1.0f;

  friend constexpr bool operator==(const LinearGradient &,
                                   const LinearGradient &) noexcept = default;
};

} // namespace octogui