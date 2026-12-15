// Cloud Lab, Copyright (c) 2026 Lovis Odin (MIT, see THIRD_PARTY.md).
// All distances are in kilometres. Camera angles are radians, artist controls degrees.
export const clouds = {
  cumulus: {kind:0, name:'Cumulus', span:[11.6, 7.5, 11.6], center:2, focus:[.17,1.94,0], distance:9.27, pitch:.035, fov:40.5, extinction:36},
  cumulonimbus: {kind:1, name:'Cumulonimbus', span:[21,14,17], center:5, focus:[-.35,5.18,0], distance:20, pitch:.025, fov:40, extinction:24},
  cirrus: {kind:2, name:'Cirrus', span:[24,9,17], center:3, focus:[0,2.86,0], distance:13.1, pitch:.25, fov:42, extinction:2.25},
  lenticular: {kind:3, name:'Lenticular', span:[16,8,12], center:2, focus:[0,2.12,0], distance:11.5, pitch:.16, fov:36, extinction:19},
  mammatus: {kind:4, name:'Mammatus', span:[21,9,21], center:2.2, focus:[0,2.13,-1.97], distance:6.45, pitch:.48, fov:59, extinction:19},
  stratocumulus: {kind:5, name:'Stratocumulus', span:[21,6,21], center:1.1, focus:[0,1.25,0], distance:7.6, pitch:-.39, fov:51, extinction:20},
  supercell: {kind:6, name:'Supercell', span:[23,12,21], center:3.3, focus:[0,3.85,0], distance:17.1, pitch:.079, fov:42, extinction:27},
  sea: {kind:7, name:'Sea of clouds', span:[24,7,24], center:1.3, focus:[0,1.94,0], distance:6.9, pitch:-.17, fov:50, extinction:21}
};
