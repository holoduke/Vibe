#pragma once
// A SOLDIER'S KIT THAT FITS (2027-01-02; the owner: "why do these soldiers look a bit odd?"). The cooked vest was one size for everybody: it hung up to
// 7 cm off the jacket at the back and the sides, 51 cm wide at the waist, a bell with no shoulders over it; and the helmet sat on top of the
// skull like a bowl, 12 cm high, the ears and the neck bare. At load time, on the cooked files as they are (all three levels of detail):
//   the vest    each point comes in to a centimetre off the jacket behind it (what stood far off: two), or out to it; the pouches go with the
//               vest behind them, each in one piece; none of it over the shoulders
//   the helmet  a tenth wider, a centimetre and a half of air over the skull, and its rim comes down over the tops of the ears and the neck. In
//               front it stays over the brows.
//   the collar  what thinning left of a shirt's under the jacket, 20 - 170 points: splinters standing up beside the neck. Left out.
// A body without such a vest is left alone. docs/systems/characters.md "Soldiers".
#include "engine/mesh.h"
#include <cstdint>
#include <vector>

namespace vibe::kit_fit {
// `v`: a cooked body's points x `scale`, metres, uv.x = 4 x region + u. How many points moved.
int fit(std::vector<Vertex>& v, std::vector<uint32_t>& indices, float scale);
// A KNITTED TOP'S OWN PICTURE (2027-01-02). The cropped tops come in two cuts with other patterns, and the cook kept one picture a style, whichever cut it
// met first: four women's collars, cuffs and seams lay on the filler between another cut's pieces - dark smears at the neck. The cut shows in
// the pieces' places; each is put on a picture that has them there. Which cut was moved: 0 none, 1 the narrow one, 2 the straight one.
int own_picture(std::vector<Vertex>& v);
}
