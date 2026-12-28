# Area ownership

Use one writer per area in a shared checkout. The role follows the files across sessions. Roles identify responsibilities across sessions. Check the current diff and coordinate overlapping work before editing a shared file.

| Owner | Primary paths | Responsibility |
| --- | --- | --- |
| Story | `levels/city/story`, `levels/city/code/story*`, `levels/city/code/hotel_arrival.h`, `src/game/story_seq.*`, `src/engine/vk_engine/story` (its pictures), `tools/story` | Sequencing, cameras, audio cues, narrative |
| Places | `levels/city/places`, `tools/tower`, `src/engine/vk_engine/places` | Place generators, models, collisions, anchors, lifts and doors |
| Crashes | `src/engine/car_*`, `src/engine/cage_car*`, `src/engine/crumple*`, `src/engine/vk_engine/car_*` | Deformation, vehicle contact and damage |
| Driving | `src/engine/vk_engine/jeep.cpp`, `tools/jeep` | Vehicle handling and integration with crashes |
| Terrain | `shaders/terrain*`, `src/engine/vk_engine/terrain` | Height, ground materials, patch geometry, terrain passes |
| Rendering | Remaining `shaders`, `src/engine/vk_engine/render`, `scene_ubo.h`, `core/descriptors.cpp` | GPU contracts, pipelines, lighting |
| Animation | `src/anim`, `tools/character`, `src/engine/vk_engine/player_body.cpp` | Rigs, outfits, posing |
| Simulation | `src/npc`, `src/nav`, `src/engine/vk_engine/npc_world.cpp` | People, traffic and navigation |
| Network | `src/engine/net`, `src/server` | Protocol compatibility, replication |
| Engine | `src/engine/vk_engine.h`, `src/engine/vk_engine/settings_types.h`, `src/engine/vk_engine/game_settings.h`, `src/engine/vk_engine/core` | Shared state, frame scheduling and settings |
| Build and release | `CMakeLists.txt`, `build.ps1`, `tools/cmake`, `tools/dev`, `tools/deploy`, `tools/release` | Build performance, distribution and verification |

The most specific path wins. Each owner maintains the corresponding tests and system documentation. Keep generated assets with the generator change. For work crossing areas, have the owner of the shared file integrate the change. Network and rendering own both ends of a data layout change.
