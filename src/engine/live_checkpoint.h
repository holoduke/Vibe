#pragma once
#include "engine/jobs.h"
#include "game/live_archive.h"
#include <functional>
#include <future>
#include <utility>

namespace vibe::live {
// One writer per world. Only the game thread touches the future and the
// recovery flag. The worker owns its snapshot, including the traffic bytes.
class CheckpointWriter {
    std::future<bool> pending;
public:
    bool recovered=false;
    enum class Result { Ready, Busy, Failed };

    Result finish(bool wait) {
        if (!pending.valid()) return Result::Ready;
        if (!wait && pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready)
            return Result::Busy;
        try {
            if (!pending.get()) return Result::Failed;
        } catch (...) { return Result::Failed; }
        recovered=false;
        return Result::Ready;
    }

    bool write(Snapshot&& state,const std::string& path,bool autosave,
               std::function<std::string()> traffic={}) {
        // The previous result must have been collected before rotating the backup.
        if (pending.valid()) return false;
        if (!autosave) {
            if (traffic) state.traffic=traffic();
            if (!state.save(path,recovered)) return false;
            recovered=false;
            return true;
        }
        pending=std::async(std::launch::async,
            [path,keep_backup=recovered,s=std::move(state),encode=std::move(traffic)]() mutable {
                jobs::Background bg;
                // Release the large routes and encoded bytes on this thread too.
                auto snapshot=std::move(s);
                auto routes=std::move(encode);
                if (routes) snapshot.traffic=routes();
                routes={};
                return snapshot.save(path,keep_backup);
            });
        return true;
    }
};
} // namespace vibe::live
