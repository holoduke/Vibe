#pragma once
// When a car kind's shared geometry goes to the card and when it is given back (vk_engine/jeep.cpp VehicleUpload).
// Pure: tests/test_vehicle_stream.cpp.
namespace vibe::vehicle_stream {

// The distances are for a picture 60 degrees high; `zoom` (a narrower one: a scope, binoculars, a wide screen) stretches them.
constexpr float kDraw = 300.0f;       // farther than this (m) a car is drawn as its miniature (below), not from its parts
constexpr float kLoad = 480.0f;       // a car of the kind this near: its parts are fetched ahead of their first picture (4 s at 45 m/s)
constexpr float kFar  = 600.0f;       // none this near: they may go
constexpr float kKeep = 20.0f;        // s without a car that shows it before it is given back

inline float stretch(float r, float zoom) { return r * (zoom > 1.0f ? zoom : 1.0f); }
inline bool within(float d2, float r, float zoom) { const float s = stretch(r, zoom); return d2 < s * s; }

// THE FAR VERSION: while every car of the kind is farther off than kWholeIn, the card holds a light one (mesh_lod.h
// far_version, within kFarErr of the whole: about a third of a pixel at kWholeIn). The whole one is asked for well before it
// is needed and shown once the card has it; it goes again beyond kWholeOut. `zoom` (a scope, binoculars) brings things nearer.
constexpr float kWholeIn = 140.0f, kWholeOut = 190.0f, kFarErr = 0.04f;
inline bool whole(bool whole_now, float nearest2, float zoom) { return within(nearest2, whole_now ? kWholeOut : kWholeIn, zoom); }
// Suddenly this near (a travel, a spawn) with only the far version there: the whole one in the same frame, not when its turn comes.
constexpr float kWholeNow = 60.0f;
inline bool whole_now(float d2, float zoom) { return within(d2, kWholeNow, zoom); }

// THE MINIATURE: one or two small meshes a kind (mesh_lod.h miniature_mesh), always on the card, for every car beyond kDraw -
// the players' cars and all of the traffic, whether a model is lent to it or not. A car without a lent model is shown
// so from kBare on (the pool ran out; nearer it would be seen for what it is).
constexpr float kMini = 2500.0f, kBare = 120.0f;      // to kMini (m): two pixels there
constexpr float kMiniBack = 0.92f;                    // from its miniature back to its parts at this share of kDraw
constexpr int   kMiniTris = 700;                      // of the painted skin, half as many of the rest; the wheels are plain cylinders
inline bool mini(bool mini_now, float d2, float zoom) { return !within(d2, mini_now ? kDraw * kMiniBack : kDraw, zoom); }
inline bool mini_shown(float d2, float zoom) { return within(d2, kMini, zoom < 3.0f ? zoom : 3.0f); }

inline bool drawn(float to_eye2, float zoom) { return within(to_eye2, kDraw, zoom); }

// Fetched ahead of its first picture. `nearest2`: the nearest car of the kind, squared metres.
inline bool fetch(bool loaded, bool has_kind, float nearest2, float zoom) { return !loaded && has_kind && within(nearest2, kLoad, zoom); }

// Given back: unused for `keep` seconds with none of the kind near. A part of no kind (the metal behind a piece,
// has_kind false) goes by its use alone. kFar > kLoad: a car that drives to and fro at the edge does not make it come and go.
inline bool give_back(bool loaded, bool has_kind, float nearest2, float zoom, double idle_s, double keep = kKeep) {
    return loaded && idle_s >= keep && !(has_kind && within(nearest2, kFar, zoom));
}

}  // namespace vibe::vehicle_stream
