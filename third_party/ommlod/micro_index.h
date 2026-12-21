/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
// Modified for Vibe: extracted microtriangle indexing from ommlod_omm_bake_cpu.cpp
// at 2c1831f8f028f0319bb611658e59bcf6bd31ee90 into a standalone namespace.
#pragma once
#include <cmath>
#include <cstdint>

namespace ommlod {
inline uint32_t prefixEor(uint32_t x)
{
  x ^= x >> 1;
  x ^= x >> 2;
  x ^= x >> 4;
  x ^= x >> 8;
  return x;
}

inline uint32_t extractEvenBits(uint32_t x)
{
  x &= 0x55555555u;
  x = (x | (x >> 1)) & 0x33333333u;
  x = (x | (x >> 2)) & 0x0f0f0f0fu;
  x = (x | (x >> 4)) & 0x00ff00ffu;
  x = (x | (x >> 8)) & 0x0000ffffu;
  return x;
}

inline void index2dbary(uint32_t index, uint32_t& u, uint32_t& v, uint32_t& w)
{
  uint32_t b0 = extractEvenBits(index);
  uint32_t b1 = extractEvenBits(index >> 1);
  uint32_t fx = prefixEor(b0);
  uint32_t fy = prefixEor(b0 & ~b1);
  uint32_t t  = fy ^ b1;
  u           = (fx & ~t) | (b0 & ~t) | (~b0 & ~fx & t);
  v           = fy ^ b0;
  w           = (~fx & ~t) | (b0 & ~t) | (~b0 & fx & t);
}

/* micro2bary: the three barycentric (b1, b2) corners of micro-triangle `index`. */
inline void micro2bary(uint32_t index, uint32_t subdivisionLevel, float bary[3][2])
{
  if(subdivisionLevel == 0)
  {
    bary[0][0] = 0.f, bary[0][1] = 0.f;
    bary[1][0] = 1.f, bary[1][1] = 0.f;
    bary[2][0] = 0.f, bary[2][1] = 1.f;
    return;
  }

  uint32_t iu, iv, iw;
  index2dbary(index, iu, iv, iw);
  const uint32_t levelMask = (1u << subdivisionLevel) - 1u;
  iu &= levelMask;
  iv &= levelMask;
  iw &= levelMask;

  const uint32_t yFlipped = (iu & 1u) ^ (iv & 1u) ^ (iw & 1u) ^ 1u;
  const uint64_t literal  = (0x8888888888888888ull ^ 0xf000f000f000f000ull ^ 0xffff000000000000ull);
  uint32_t       xFlipped = uint32_t(literal >> (index & 63u)) & 1u;
  xFlipped ^= uint32_t(literal >> ((index >> 6) & 63u)) & 1u;

  const float levelScale = std::ldexp(1.0f, -int32_t(subdivisionLevel));
  const float u          = float(iu) * levelScale;
  const float v          = float(iv) * levelScale;
  bary[0][0]             = u + float(xFlipped) * levelScale;
  bary[0][1]             = v + float(yFlipped) * levelScale;
  bary[1][0]             = u + float(1u - xFlipped) * levelScale;
  bary[1][1]             = v + float(yFlipped) * levelScale;
  bary[2][0]             = u + float(yFlipped) * levelScale;
  bary[2][1]             = v + float(1u - yFlipped) * levelScale;
}
} // namespace ommlod
