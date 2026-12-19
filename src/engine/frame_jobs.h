#pragma once
#include "engine/jobs.h"

namespace jobs {

// Declare after the locals captured by reference. An explicit wait marks
// the first consumer. Early exits and exceptions still join the workers.
// Use plain Group for long or streaming jobs that outlive the current scope.
struct FrameJobs {
    Group group;
    ~FrameJobs() { if (group.busy()) wait(group); }
};

} // namespace jobs
