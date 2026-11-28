#pragma once

#include <cstdint>

#include "core/data/Color3.h"

namespace mdEngine
{
  struct FrameReceiver
  {
    virtual ~FrameReceiver() = default;
    virtual void receiveFrame(const uint32_t* rgbaBuffer, const float* depthBuffer, const Color3* idBuffer, int width, int height) = 0;
  };
} // mdEngine
