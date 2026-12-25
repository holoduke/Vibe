## Sound asset attribution

These four clips are picked from Kenney.nl's free sound packs (CC0 1.0
Universal — public domain). Original packs:

- `shot.ogg`   — from "Sci-Fi Sounds" (https://kenney.nl/assets/sci-fi-sounds), file `laserSmall_000.ogg`
- `impact.ogg` — from "Impact Sounds" (https://kenney.nl/assets/impact-sounds), file `impactPlate_medium_000.ogg`
- `jump.ogg`   — from "Impact Sounds", file `impactSoft_heavy_000.ogg`
- `land.ogg`   — from "Impact Sounds", file `impactPlank_medium_002.ogg`

Renamed to match the load_clip names in `src/engine/vk_engine.cpp::init`.
CC0 license text: https://creativecommons.org/publicdomain/zero/1.0/

`weapons/` (gunshot layers and bullet pass-bys, 2026-12-11) are made by the game's own code
(`src/engine/gunfire_synth.h`): no recordings, no third-party content.

`party/` (the party centre: ball, pins, machine, crowd, 2026-12-22) and `../music/afterglow_*.ogg` (its club, lanes and roof
music) were generated for this game: no recordings of others.

`impact_reports/` (what a bullet hits, 2026-12-25): generated from text descriptions for this game, then cut and levelled by
`tools/sound/bullet_hits.py`; the ricochets are computed there. No recordings of others.
