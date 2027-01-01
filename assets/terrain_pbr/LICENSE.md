# Licences of the scanned material sets in this folder

Every set here but three (RockFace03, grass_path_2 and forest_leaves_04) comes from ambientCG (https://ambientcg.com), published under the
Creative Commons CC0 1.0 Universal licence (public domain dedication, no attribution
required: https://docs.ambientcg.com/license/). The folder name is the asset id on the site
(https://ambientcg.com/view?id=<id>). They are loaded by `load_terrain_pbr_overrides`
(`src/engine/vk_engine/world_textures.cpp`).

| Set | What | Used for |
|---|---|---|
| RockFace03 (2K) | weathered rock face | the landscape's rock (slot 7). From Poly Haven ("Rock Face 03", https://polyhaven.com/a/rock_face_03, CC0 1.0); made even and turned to grey by `tools/textures/make_rock_scan.py` |
| Grass004 | grass | slot 8 |
| Ground024 | forest ground | dirt (slot 9) |
| Ground027 | sand | slot 10 |
| Snow006 | snow | slot 11 |
| RoofingTiles012A | roof tiles | slot 13 |
| PavingStones142 (PavingStones131 kept) | cobbles | the castle road (slot 14) |
| Bark012 | bark | slot 16 |
| Asphalt031 | asphalt | the highway (slot 32) |
| Gravel040 | gravel | the highway's verge (slot 33) |
| Rocks024S (1K) | flat grey river-bed stones | the bed under running water (slot 43) |
| Ground083 (1K) | wet river sand / silt | the bed under slow and deep water (slot 44) |
| Rock046S (1K) | grey rock with moss | the bed where it is steep (slot 45) |
| Moss001 (1K) | ground moss | growth on submerged up-facing ground (slot 46) |
| Rock047 (2K) | weathered grey rock with lichen | the story intro's field stone, pebbles and gravel (`levels/city/story/lizard/tex/stone_*`, packed by `tools/story/make_lizard.py`; scene binding 79, not a slot) |
| grass_path_2 (1K) | trodden soil with small stones and grass coming in | a paved road's verge beyond the gravel (slot 94). From Poly Haven ("Grass Path 2", https://polyhaven.com/a/grass_path_2, CC0 1.0); height reworked by `tools/textures/make_verge_scan.py` |
| Concrete046 (1K) | the skin of a cast concrete wall: pinholes, board marks | the interchange's walls, flyovers and piers (slot 95). Its stains and green cast divided out by `tools/textures/make_cast_scan.py` |
| Ground023 (1K) | fallen leaves | the floor under broadleaf trees (slot 96); prepared by `tools/textures/make_forest_scans.py` |
| forest_leaves_04 (1K) | fallen needles and small leaves | the floor under conifers (slot 97). From Poly Haven ("Forest Leaves 04", https://polyhaven.com/a/forest_leaves_04, CC0 1.0); prepared by the same script |
| lane_wall (2K) | a dry-stone wall, 8 m of it, with its relief as triangles (`lane_wall.bin`) | the low wall beside narrow roads (slot 98). Made from Poly Haven's "Stone Wall" (https://polyhaven.com/a/stone_wall, CC0 1.0) by `tools/rocks/lane_wall.py` |

The four bed sets were downloaded 2026-11-26 as the site's `<id>_1K-JPG.zip` archives; only the
colour, GL normal, displacement, roughness and ambient-occlusion maps are kept.
