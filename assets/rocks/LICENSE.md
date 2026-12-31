# Where the stones and boulders come from

`stones_photo.bin` (and the shapes in `src/engine/stone_shapes.inl`) are made from photo-scanned stones of Poly Haven
(https://polyhaven.com), published under the Creative Commons CC0 1.0 Universal licence (public domain dedication, no
attribution required): Stone 01, Rock 07, Rock 09, Moon Rock 01 to 07, Namaqualand Stones 01, Namaqualand Rocks 01
(https://polyhaven.com/a/<name in lower case with underscores>).

They were measured and baked by `tools/rocks/make_stones.py` (`docs/systems/terrain.md`, "Small stones on every bare patch").

`boulders.rockf`, `boulders_bake.bin` and `boulders_photo.bin` (the boulders and rock formations) are made from
photo-scanned rocks of Poly Haven under the same CC0 1.0 licence: Boulder 01, Namaqualand Boulder 02, Namaqualand Boulder 03, Namaqualand Boulder 04, Namaqualand Boulder 05, Namaqualand Boulder 06, Rock Moss Set 01, Rock Moss Set 02. They were laid together by `tools/rocks/scan_boulders.py`
and baked by `tools/rocks/make_scan_cliffs.py` (`docs/systems/terrain.md`, "The boulders are photographed rock too").

`breaker_bake.bin` (the crack pattern on bare rock) is the project's own, made by `tools/rocks/make_formations.py`.
