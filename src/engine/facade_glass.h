#pragma once
// WHICH TEXTURE INDEX DRAWS ITSELF A WINDOW (shaders/interior_window.glsl, shaders/facade_glass.glsl): no picture, no levels of detail by a
// simplifier (the shader reads the pane's own texture coordinates).
//   -7           a pane with a room behind it, one quad a pane (the tower at home)
//   -92 .. -95   a curtain wall: one quad may be a whole side, x counts the bays and y the storeys. Which glass: -92 silver blue,
//                -93 bronze, -94 dark between stone piers, -95 clear (flats); fg_style has their numbers
//   -96 .. -99   a wall of light (shaders/media_wall.glsl): liquid light, a sign's writing, koi, running lines - drawn by the wall, moving
//   -100 .. -107  a wall of light that plays a film (systems/live_screens.h): in a manifest the place's first film (`film <file>`), its second ..;
//                in the game the film's number there (live_screens::slot_of)
namespace vibe::facade {
constexpr int  kFirst = -92, kLast = -95;
constexpr bool curtain_wall(int tex) { return tex <= kFirst && tex >= kLast; }
constexpr int  kMedia = -96, kFilm = -100, kMediaLast = -107;
constexpr bool media_wall(int tex) { return tex <= kMedia && tex >= kMediaLast; }
constexpr bool film_wall(int tex) { return tex <= kFilm && tex >= kMediaLast; }
constexpr bool draws_itself(int tex) { return tex == -7 || curtain_wall(tex) || media_wall(tex); }
}  // namespace vibe::facade
