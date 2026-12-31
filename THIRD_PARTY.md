# Third-party material

The MIT licence in `LICENSE` covers the source code and shaders written for this project.
Third-party material keeps its own licence; see "Credits" in README.md. In
particular:

- Microtriangle indexing, the progressive simplifier and the motion-aware skeleton scheduler from [OMMLOD](https://github.com/nvpro-samples/vk_forest_ray_tracing/tree/2c1831f8f028f0319bb611658e59bcf6bd31ee90/libs/ommlod),
  copyright 2026 NVIDIA CORPORATION & AFFILIATES, Apache-2.0. The indexing header is extracted. The scheduler, simplifier and headers
  are unmodified. See the [licence](third_party/ommlod/LICENSE).
- The [collapse-recording meshoptimizer fork](https://github.com/nvpro-samples/vk_forest_ray_tracing/tree/2c1831f8f028f0319bb611658e59bcf6bd31ee90/external/meshoptimizer)
  supplies the header and simplifier for forest geometry. Copyright 2016–2026 Arseny Kapoulkine and 2026 NVIDIA CORPORATION & AFFILIATES.
  See the [MIT licence](third_party/ommlod/meshoptimizer/LICENSE.md) and [Apache-2.0 licence](third_party/ommlod/LICENSE) for the modifications.
- Motion capture data (assets/character/soldier.qanim): derived from the 100STYLE
  dataset by Ian Mason, Sebastian Starke and Taku Komura, CC BY 4.0. Every clip in
  the file carries its source take, frame range and licence.
- Dance motion in assets/character/dance_motion.qanim (the clips named dancer_*): adapted from the AIST++ Dance Motion
  Dataset, annotations by Google LLC, https://google.github.io/aistplusplus_dataset, licensed under CC BY 4.0
  (https://creativecommons.org/licenses/by/4.0/). Changes: retargeted to the Vibe soldier's skeleton, smoothed, straightened,
  cut into closed loops of eight beats, feet pinned, compressed. Papers: Li, Yang, Ross, Kanazawa, "AI Choreographer",
  ICCV 2021; Tsuchida, Fukayama, Hamasaki, Goto, "AIST Dance Video Database", ISMIR 2019.
- Motion capture data, also in assets/character/soldier.qanim (the clips named cmu_*): the
  CMU Graphics Lab Motion Capture Database, http://mocap.cs.cmu.edu. "The data used in this
  project was obtained from mocap.cs.cmu.edu. The database was created with funding from NSF
  EIA-0196217." Free to use and to include in products; not to be resold as data.
- Motion capture data, also in assets/character/soldier.qanim (the clips named loco_*): adapted from the
  Bandai-Namco-Research-Motiondataset (datasets 1 and 2) by Bandai Namco Research Inc.,
  https://github.com/BandaiNamcoResearchInc/Bandai-Namco-Research-Motiondataset, licensed under CC BY-NC 4.0
  (https://creativecommons.org/licenses/by-nc/4.0/). Changes: retargeted to the Vibe soldier's skeleton, resampled,
  joint ranges eased, foot contacts labelled, a standing start cut into a clip of its own, compressed. Non-commercial
  use only (Vibe is non-commercial). Every such clip carries its source file, frame range and licence.
- LaFAN1 dataset (Ubisoft La Forge), CC BY-NC-ND 4.0, used unmodified; adapted locally at run time.
  https://github.com/ubisoft/ubisoft-laforge-animation-dataset. NOT in the repository and not in soldier.qanim: a release
  ships assets/lafan/lafan1.zip exactly as published (with license.txt and NOTICE.txt), or the game downloads it; the
  game retargets it on the player's machine into its cache folder and never distributes the result (docs/animation/lafan.md,
  docs/credits.md). Never commit a cooked soldier_lafan_*.qanim.
- ozz-animation (skeleton and clip runtime, fetched at build time): Guillaume Blanc, MIT.
- NVIDIA MotionBricks weights (assets/mbricks, made by tools/anim/mbricks_weights.sh from huggingface.co/nvidia/MotionBricks;
  the player's own body's motion): NVIDIA Corporation, the NVIDIA Open Model Agreement - "Licensed by NVIDIA Corporation
  under the NVIDIA Open Model Agreement." (the text: third_party/motionbricks_cpp/NVIDIA_Open_Model_Agreement.txt, also in
  assets/mbricks). Run by motion-bricks.cpp (LocalAI, Apache-2.0) and GGML (MIT), fetched at build time.
- Action and death clips in assets/character/soldier.qanim (the clips not from 100STYLE or CMU), and since 2026-12-13
  the strafe set (`loco_strafe_*`: walking while aiming, 8 directions; docs/animation/locomotion_data.md):
  generated with Tencent HY-Motion 1.0 (text to motion) under the Tencent HY-Motion 1.0 Community
  License, which does not grant use in the EU, the UK and South Korea.
- Car engine sounds (assets/sounds/engines): rendered with engine-sim by Ange Yaghi, MIT.
- Sea wave function: after "Seascape" by Alexander Alekseev (TDM),
  CC BY-NC-SA 3.0 (non-commercial, share-alike).
- Character assets: MakeHuman / MPFB community assets (CC0, CC BY); the women's clothes and skin from the MakeHuman system assets (CC0).
- Textures, sky and models under assets/: the licences of their sources.
- NVIDIA DLSS / Streamline and AMD FidelityFX binaries shipped with releases:
  the licences of NVIDIA and AMD.
- bc7enc (tools/third_party/bc7enc, Richard Geldreich, Jr.): MIT or public domain - the BC7
  encoder of the release packer (tools/texpack), not linked into the game.

## Cloud Lab

[Cloud Lab](https://github.com/lovisdotio/cloud-lab) at ca81df11147cdfc32b9a65cac83fc8c7dc6e5ba3.
Formation and noise generators in tools/cloud_lab, baked data in assets/clouds and
the Vulkan adaptations of volume.glsl, bake.glsl and trace.glsl in shaders/cloud_lab.glsl.

MIT License

Copyright (c) 2026 Lovis Odin

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

## TinyGLTF 3.1.0

```text
MIT License

Copyright (c) 2017 Syoyo Fujita, Aurélien Chatelain and many contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## TinyEXR 3.5.0

```text
BSD 3-Clause License

Copyright (C) 2014 - Present, Syoyo Fujita and many contributors.
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its
   contributors may be used to endorse or promote products derived from
   this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

```text
TinyEXR
Copyright (c) 2014-2026 Syoyo Fujita and TinyEXR authors

This product includes software developed by third parties, as listed below.
The full text of each license is reproduced in the LICENSE file and/or in the
header of the corresponding source file.

--------------------------------------------------------------------------------
1. fpnge - https://github.com/veluca93/fpnge
--------------------------------------------------------------------------------
The fpnge-derived DEFLATE literal encoder in src/exr_fpnge.c (the constrained
Huffman-table construction and code-length encoding) and its PSHUFB per-byte
Huffman-table lookup kernel in src/exr_simd_x86.c are derived from fpnge and
have been modified (ported from C++ intrinsics to pure C11, reduced to a
generic literal-only DEFLATE encoder, and the bit-packing reimplemented).

    Copyright 2021 Google LLC

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        https://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.

--------------------------------------------------------------------------------
2. fpng - https://github.com/richgel999/fpng
--------------------------------------------------------------------------------
Portions of the DEFLATE encoder (Huffman table construction and bitstream
emission) in src/exr_deflate.c are derived from fpng, which is released into
the public domain under the Unlicense.

    fpng - Copyright (C) 2021 Richard Geldreich, Jr.
    This is free and unencumbered software released into the public domain.
    For more information, see <http://unlicense.org/>.

    fpng's low-level DEFLATE/Huffman routines are themselves derived from the
    original 2011 Google Code release of miniz (public domain, Richard
    Geldreich, Jr.) and the minimum-redundancy Huffman code-length function by
    Alistair Moffat and Jyrki Katajainen (November 1996, public domain).

--------------------------------------------------------------------------------
3. Safe C annotations header (safec.h) - https://github.com/safe-c-project/safe-c
--------------------------------------------------------------------------------
src/safec.h is copied verbatim from the Safe C compiler (clang/lib/Headers/
safec.h) so the Safe C annotations are available (and are no-ops) on compilers
that do not understand them. No code is taken; it is a header of macros.

    Part of the LLVM Project, under the Apache License v2.0 with LLVM
    Exceptions. See https://llvm.org/LICENSE.txt for license information.
    SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
```

## Zstandard in TinyEXR

```text
BSD License

For Zstandard software

Copyright (c) Meta Platforms, Inc. and affiliates. All rights reserved.

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

 * Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

 * Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

 * Neither the name Facebook, nor Meta, nor the names of its contributors may
   be used to endorse or promote products derived from this software without
   specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

## miniz

[miniz 3.1.2](https://github.com/richgel999/miniz/tree/3.1.2) supplies ZIP and deflate support
for packed assets, multiplayer checkpoints and offline animation import.

```text
Copyright 2013-2014 RAD Game Tools and Valve Software
Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC

All Rights Reserved.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

## stb image readers and writers

```text
The software libraries in this repository are in the public domain. Most
of them are also available under the MIT license -- choose whichever you prefer.
------------------------------------------------------------------------------
ALTERNATIVE A - MIT License
Copyright (c) 2017 Sean Barrett
Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:
The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.
THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
------------------------------------------------------------------------------
ALTERNATIVE B - Public Domain (www.unlicense.org)
This is free and unencumbered software released into the public domain.
Anyone is free to copy, modify, publish, use, compile, sell, or distribute this
software, either in source code form or as a compiled binary, for any purpose,
commercial or non-commercial, and by any means.
In jurisdictions that recognize copyright laws, the author or authors of this
software dedicate any and all copyright interest in the software to the public
domain. We make this dedication for the benefit of the public at large and to
the detriment of our heirs and successors. We intend this dedication to be an
overt act of relinquishment in perpetuity of all present and future rights to
this software under copyright law.
THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```
