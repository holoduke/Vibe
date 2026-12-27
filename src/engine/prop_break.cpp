// The game's one list of what stands broken at the roadside (engine/prop_break.h). In a .cpp: a level's own library has a copy
// of every variable of a header, and a post broken in its race must be broken for the rest of the game.
#include "engine/prop_break.h"

namespace vibe::prop_break {
Session& session() { static Session s; return s; }
namespace { thread_local const Session* t_view = nullptr; }
void view_session(const Session* copy) { t_view = copy; }
const Session& session_read() { return t_view ? *t_view : session(); }
} // namespace vibe::prop_break
