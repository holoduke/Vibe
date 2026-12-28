#pragma once
// CODE HOT RELOAD (docs/systems/build-and-release.md "Without a build"): save a .cpp while the game runs and the running game takes
// the new functions - you stand where you stood, the cars drive on. With VIBE_HOT=1, dev build only (the ship build has none of it).
//
// The same for a level's own code (levels/city/code, engine/level_code.h): its library is a second program in the game, and swapped alike.
//
// How: a thread sees that a file under src/ was saved and compiles it with the build's own command. The object file is loaded into
// the running game (code_hot.cpp is a small linker): its functions go into memory beside the exe, what they call and every VARIABLE
// that exists already is the running game's own (so nothing is reset), and between two frames the first bytes of each old function
// become a jump to the new one.
//
// What it takes:   any change inside functions; new functions; new variables; changed const tables;
//                  a header in which only function DECLARATIONS or comments changed (a function added to a system's
//                  header): the next .cpp that is saved knows them.
// What it does not, and says so (the game goes on with the old code):   a change of what a struct holds (also one in a .cpp), or
//                  of anything else in a header - and then no .cpp that includes this header, until it is as it was; an array
//                  that got another size; a new variable that needs code to be made at the start; a new thread_local.
// Good to know:    the value a variable was given at the start stays (a changed `float x = 3;` at file level counts from the next
//                  start, a `const float x = 3;` at once); code already waiting in a job or a callback finishes as it was;
//                  an exception thrown by the new code is not caught. The next build makes the change permanent.
#include <string>

namespace vibe::hot {

void code_start();                                  // no-op without VIBE_HOT=1 or without the build's folder beside the exe
void code_tick();                                   // once a frame on the main thread, between frames: takes in what is ready
void code_stop();
int  code_swaps();                                  // how many reloads were taken in (tests, log)

// The part of a header a running game can take a change of: every function declaration and comment taken out. Two versions of a
// header with the same rest lay out the same things in memory (tests [code_hot]).
std::string header_rest(const std::string& text);
// ... and of a .cpp: what its structs hold (their functions taken out). While it is the same, the variables of the running game fit.
std::string struct_layouts(const std::string& text);

void notice(const std::string& text, bool error);   // shader_hot.cpp: the message on the screen and in the log

} // namespace vibe::hot
