#pragma once

#include "core/math/Matrices.h"

namespace mdEngine
{
  constexpr float NEAR_PLANE = 0.1f;
  constexpr float FAR_PLANE = 1000.0f;

  struct CameraObj
  {
    Mat4 view{};
    float fov = 0.7853981634f; // 45 degrees in radians
  };
} // mdEngine