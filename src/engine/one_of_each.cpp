// WHAT THE GAME HAS ONE OF, for itself and for a level's own library (engine/level_code.h). A library gets a copy of its own of every
// `inline` variable and every `static` of an inline function in a header: a post broken in the city's race would still stand for the
// rest of the game. What both sides write to or read is made here, once; the build lists what is not (build_<x>/level_code/city.txt).
#include "engine/ground_cover.h"
#include "engine/platform_carry.h"
#include "engine/prop_break.h"
#include "engine/smoke_volume.h"
#include "engine/solstice.h"
#include "engine/stream_director.h"

namespace vibe::prop_break {
Session& session() { static Session s; return s; }
namespace { thread_local const Session* t_view = nullptr; }
void view_session(const Session* copy) { t_view = copy; }
const Session& session_read() { return t_view ? *t_view : session(); }
} // namespace vibe::prop_break

namespace vibe::cover {
Footprints& home() { static Footprints f; return f; }
Footprints& site() { static Footprints f; return f; }
Footprints& carried() { static Footprints f; return f; }
} // namespace vibe::cover

namespace vibe::director {
Director& the() { static Director d; return d; }
} // namespace vibe::director

namespace vibe::platform {
Pending& pending() { static Pending p; return p; }
} // namespace vibe::platform

namespace vibe::solstice {
Room& room() { static Room r; return r; }
} // namespace vibe::solstice

namespace vibe::smokevol {
Inputs& inputs() { static Inputs in; return in; }
glm::vec4& outer_corner() { static glm::vec4 c(0.0f); return c; }
glm::vec4& field_corner() { static glm::vec4 c(0.0f); return c; }
} // namespace vibe::smokevol

namespace vibe::lights {
float& black_light() { static float k = 0.0f; return k; }      // (state/lights.h)
} // namespace vibe::lights
