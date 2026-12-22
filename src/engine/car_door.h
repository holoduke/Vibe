#pragma once
// A CAR'S FRONT DOORS AS SOLID THINGS (2026-12-22, the owner: "when we open doors of cars the side of the door is not
// there and we can see through"; "the a pillar is distorted or bended").
//
// The models are one hull: an outer skin and the cabin's lining a few centimetres inside it, with the doors only drawn
// on. jeep_load cuts the body along the door's box; before this file everything in the box went with the door:
//   * the hollow between skin and lining stood open at every cut, on the door and on the car;
//   * the box went up to the roof, so the outer part of the leaning windscreen pillar and of the roof's edge swung out
//     with the door while the rest of the same pillar stayed: a pillar in two halves, bent when the door moved;
//   * a pane leaning in past the box's inner side was cut lengthwise, and a lining just inside it stayed in the opening.
// Now, from the mesh alone (no model is changed, every kind with hinged doors gets it):
//   the waist    below the door's window everything in the box is the door; above it only the window's own pane is (a
//                door without a frame round its glass): pillar, roof edge and trim stay on the car.
//   the shell    the door's front, rear, bottom and top edges are closed between skin and lining; a lining is made where
//                the model has none. The opening in the body gets the same faces the other way round, with a rubber seal.
#include "engine/car_damage.h"
#include "game/level.h"

#include <functional>
#include <string>
#include <vector>

namespace vibe::car_door {

struct Box { float x, y0, y1, z0, z1; };      // |x| over x; the door's box in the car's frame (forward -z)
Box box_of(const car_damage::Shape& s);

struct Report {                               // (per side: 0 left, 1 right)
    bool  made[2] = {};
    float waist[2] = {};                      // the window's lower edge at the door's middle
    float thick[2] = {};                      // the mean distance from skin to lining
    float top[2] = {};                        // the highest thing in the door's box, the frame over the window with it (car_entry: the reach to the handle)
    int   edge[2] = {}, lining[2] = {};       // triangles made for the edges, for the lining
    int   kept[2] = {};                       // triangles in the box, over the waist, that stay on the car
    int   moved[2] = {};                      // lining triangles from inside the box's inner side that go with the door
    int   cut[2] = {};                        // triangles more, from cutting along the waist
    int   core[2] = {};                       // triangles of the unbroken sheet inside the door
};

// Takes the doors out of `body` (already cut along the box's planes) into `door[0 left, 1 right]` and closes both sides.
// `is_glass(name)`: the group is a window's. What is left in `body` holds no door any more.
Report take(std::vector<game::MeshGroup>& body, const car_damage::Shape& s, const std::function<bool(const std::string&)>& is_glass,
            std::vector<game::MeshGroup> door[2]);

}  // namespace vibe::car_door
