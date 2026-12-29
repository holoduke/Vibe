#!/bin/bash
# Once, on the player's own settings: what costs much on a laptop's GPU for little to see (measured 2026-12-29) goes off or
# lower. The file as it was stays beside it; that copy also says it has been done, so what is chosen in the menu later stays.
cfg=$1; before=$cfg.before-light
[ -f "$cfg" ] && [ ! -f "$before" ] || exit 0
cp "$cfg" "$before" || exit 1
for kv in gi_samples=0 irradiance_cache=0 grass_raymarch_distance=40 grass_density=0.4 veg_lod_bias=0.3 \
          render_scale=0.45 terrain_raymarch_scale=0.5 terrain_rm_temporal=1 sun_shaft_intensity=0 film_grain=0 ltm_strength=0 glare_strength=0 motion_blur=0 ground_debris=0; do
    sed -i '' -E "s/^${kv%%=*} = .*/${kv%%=*} = ${kv#*=}/" "$cfg" || { cp "$before" "$cfg"; exit 1; }
done
echo "Lighter graphics set for this Mac (the settings as they were: $before)."
