# Cloud Lab in Vibe

Enable the physical sky and Clouds, then select **Cloud Lab** in the Clouds panel.
The saved setting `cloud_lab` selects Classic (0), Cumulus (1, default),
Cumulonimbus (2), Cirrus (3), Lenticular (4), Mammatus (5), Stratocumulus (6),
Supercell (7) or Sea of clouds (8). Weather still controls coverage, thickness
and wind. For a comparison, turn weather off and set cover to 0.5. Wind at zero
freezes advection. The independent high cirrus layer stays above the main volume.

## Assets

The game reads both files under `assets/clouds` and falls back to Classic if either
is missing or has the wrong length. Node is only needed to regenerate these files.

```sh
node tools/cloud_lab/noise.mjs
node tools/cloud_lab/bake.mjs
```

The 96³ RGBA noise texture repeats. The R8 atlas stacks eight 112 × 80 × 112
distance fields along Z. Keep the order, extents and seed (18) in sync with
`shaders/cloud_lab.glsl`. The seed determines the shader's noise offset.

## Rendering

Mode 4 bakes a 160 × 112 × 160 field when the formation or erosion changes.
Modes 5 and 6 update a 128 × 40 × 128 density and lighting grid spanning 24.576 km
around the camera. Beyond the grid the renderer blends into direct sun sampling.
The ground shadow pass samples the same advected field as the camera. Vibe handles
temporal filtering, fog, exposure and sky lighting. The extra volumes occupy
about 23 MiB before driver overhead, including when Classic is selected.

Each isolated cloud uses a single horizontal transform per cell, preserving the
atlas aspect ratio. Weather changes the density within a formation. Changing
the height at each sample or warping the cell grid can stretch the same lobe
into parallel streaks. For a regression check, use Cumulus with 0.53 coverage
and zero wind at the flight view (1600, 700, 600), yaw 2.4, pitch 0.2, hour 15.

For a visual check, look toward the sun at low elevation and compare Classic
with Cumulus. Check terrain, water and fog as the wind moves the cloud bank.
The terrain debug mask 2097152 shows cloud transmission. At zero coverage the
map should be white. Change the sun direction with wind stopped to check that
the shadow moves independently of the formation.

## Temporal updates

Cloud Lab measures cloud detail against the window size and caps the result
at the internal sky resolution and the 1920 by 1080 pixel budget. At 50%
render scale and 50% cloud detail, a 1280 by 720 window gets a 640 by 360
layer. Classic and the VIBE_CLOUD_RES test override use internal pixels.

With `cloud_temporal` enabled, mode 7 reprojects the previous view into an
RGBA16F scratch image. It adds 8 bytes per cloud pixel, about 15.8 MiB at
1920×1080. Every visible pixel is marched each frame. Similar opacity and
lighting allow a filtered history sample to stabilize the result. At low
camera speed, the shadow map alternates blocks and the local lighting
grid refreshes every other frame. A change of chart or formation, a resize,
a large turn, fast motion or proximity to cloud base triggers full updates.
The shadow map is published before terrain and foliage draw.

See [renderer verification](../../docs/renderer_acceleration.md) for the
paired benchmark and the limitations of the static test.
