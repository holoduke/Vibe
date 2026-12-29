#pragma once
// WHICH TEXTURE INDEX DRAWS ITSELF A WINDOW (shaders/interior_window.glsl, shaders/facade_glass.glsl): no picture, no levels of detail by a
// simplifier (the shader reads the pane's own texture coordinates).
//   -7           a pane with a room behind it, one quad a pane (the tower at home)
//   -92 .. -95   a curtain wall: one quad may be a whole side, x counts the bays and y the storeys. Which glass: -92 silver blue,
//                -93 bronze, -94 dark between stone piers, -95 clear (flats); fg_style has their numbers
namespace vibe::facade {
constexpr int  kFirst = -92, kLast = -95;
constexpr bool curtain_wall(int tex) { return tex <= kFirst && tex >= kLast; }
constexpr bool draws_itself(int tex) { return tex == -7 || curtain_wall(tex); }
}  // namespace vibe::facade
