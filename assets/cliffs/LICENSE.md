# Where the cliff walls come from

`scans.rockf`, `scans_bake.bin` and `scans_photo.bin` are made from photo-scanned cliffs of Poly Haven (https://polyhaven.com),
published under the Creative Commons CC0 1.0 Universal licence (public domain dedication, no attribution required):
Coastal Cliff 01, Coastal Cliff 02, Namaqualand Cliff 02, Mountainside, Rock Face 01; the fallen blocks
Boulder 01, Namaqualand Boulder 02, 03, 04 and 05
(https://polyhaven.com/a/<name in lower case with underscores>).

`vary.rockf` and `vary_bake.bin` (the mountains' walls) and `face_photo.bin` (their steep ground) are made from those by `tools/rocks/vary_cliffs.py` and `tools/rocks/mountain_face.py`.

They were cut, laid together and baked by `tools/rocks/scan_cliffs_compose.py` and `tools/rocks/make_scan_cliffs.py`
(`docs/systems/terrain.md`, "The cliffs are photographed rock").
