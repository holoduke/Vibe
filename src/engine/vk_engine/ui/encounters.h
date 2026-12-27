#pragma once
#include "game/island_dialogue.h"
#include "npc/npc.h"
#include <algorithm>
#include <vector>

namespace vibe::game::encounter {

inline bool eligible(const npc::View& v) {
    if (v.kind != npc::Kind::Person || v.id >= npc::kMaxViews || v.hidden ||
        v.act != npc::Act::None || v.pose == npc::Pose::Run || v.civic.performing ||
        (v.mood & 0x40) || npc::mood_of(v.mood) != npc::Mood::Calm || v.traffic.weight > 0) return false;
    const auto dress = npc::dress_of(v.look);
    return dress != npc::Dress::Soldier && dress != npc::Dress::Garrison && dress != npc::Dress::Medic;
}

struct Context {
    bool female = false, street = false, bus = false, rain = false;
};

inline Setting situation(const npc::View& v, Context c, float hour, uint32_t roll) {
    using npc::Pose;
    if (v.civic.line == 28) return Setting::Bump;
    if (v.civic.line == 18) return Setting::Space;
    if (v.civic.line == 17) return Setting::Repeat;
    if (v.civic.line == 19) return Setting::Greet;
    if (v.civic.line || v.civic.reaction == npc::town::Reaction::Talk ||
        v.civic.reaction == npc::town::Reaction::Listen) return Setting::None; // authored exchange
    const bool standing = v.pose == Pose::Stand;
    if ((standing || v.pose == Pose::Work) && v.style == 12) return Setting::Bar;
    if ((v.pose == Pose::Work && v.style == 1) ||
        (npc::is_shop_staff(v.look) && (standing || v.pose == Pose::Work))) return Setting::Shop;
    if ((v.item & 15) == int(npc::Item::Phone) && (standing || v.pose == Pose::Walk)) return Setting::Phone;
    if (standing && c.bus) return Setting::Bus;
    if (standing && v.style == 6) return Setting::Group;
    if (!c.street && npc::dress_of(v.look) == npc::Dress::Beach && (standing || v.pose == Pose::Walk))
        return Setting::Beach;
    if (v.pose != Pose::Walk || v.civic.dining || v.civic.atHome) return Setting::None;
    if (c.rain && roll % 3 != 0) return Setting::Rain;
    if (roll % 3 == 0) {
        if (hour >= 5 && hour < 10) return Setting::Morning;
        if (hour >= 21 || hour < 5) return Setting::Night;
    }
    return roll % 5 == 0 ? Setting::Greet : Setting::Walk;
}

inline uint32_t identity(const npc::View& v) {
    return v.civic.resident ? v.civic.resident : (0x80000000u | uint32_t(v.id) << 8 | v.look);
}

// One nearby speaker at a time. Follow its view slot for positioning, its resident
// for repeat suppression, and both residents for authored replies.
struct Conversation {
    explicit Conversation(uint32_t seed) : history(seed) {}
    History history;
    int line = 0, view = -1;
    unsigned resident = 0;
    bool woman = false;
    glm::vec3 mouth{};
    float end = 0;
    void stop(float now) {
        // A speaker lost during the audio lead-in should not silence the whole street.
        if (line && now < start + .125f) next = now + .3f;
        line = 0;
        reply = -1;
        end = 0;
    }

    template<class Inspect>
    void tick(float now, float hour, glm::vec3 eye, const std::vector<npc::View>& views, Inspect inspect) {
        const auto head = [](const npc::View& v) { return v.pos + glm::vec3(0, 1.55f, 0); };
        if (line && now < end) {
            if (slot >= views.size()) { stop(now); return; }
            const auto& v = views[slot];
            mouth = head(v);
            if (v.id != view || v.look != look || v.civic.resident != resident ||
                !eligible(v) || glm::distance(mouth, eye) > 9.f) { stop(now); return; }
            if (now >= check) {
                Context c;
                if (!inspect(v, mouth, c, false)) stop(now);
                check = now + .25f;
            }
            return;
        }
        line = 0;
        if (now >= next) reply = -1;
        const bool quiet = now < next && reply < 0;
        if (now < check || (quiet && !ambient)) return;
        check = now + .25f;

        if (reply >= 0) {
            const auto* opener = by_id(views, view);
            if (!opener || opener->civic.resident != resident || opener->look != look ||
                opener->civic.partner != reply || !eligible(*opener)) {
                reply = -1;
                next = now + .3f;
                return;
            }
        }

        // Prefer live reactions and exchanges, then the nearest visible passer-by.
        int priority = 0;
        float nearest = 0;
        Setting setting = Setting::None;
        bool female = false;
        for (size_t i = 0; i < views.size(); ++i) {
            const auto& v = views[i];
            // A passing remark can finish just as two people start talking.
            // Only admit a fresh opening or greeting during the ambient pause.
            if (quiet && !fresh(v.civic)) continue;
            if (!eligible(v)) continue;
            const int rank = v.civic.line ? 2 : 1;
            if (rank < priority) continue;
            if (reply >= 0) {
                if (v.id != reply || identity(v) != listener || v.civic.line != expected ||
                    v.civic.partner != view || v.civic.phase > 1.25f) continue;
            } else if (v.civic.line) {
                // Entering earshot halfway through a turn must not start
                // an answer on its own or replay an opening over its answer.
                if (opening(v.civic.line - 1) ||
                    (opening(v.civic.line) && (v.civic.phase > 1.25f || v.civic.partner < 0))) continue;
            }
            const float distance = glm::distance(eye, head(v));
            if (distance > (v.civic.line ? 5.f : 3.8f) || (rank == priority && distance >= nearest)) continue;
            if (reply < 0 && history.cooling(identity(v), now)) continue;
            Context c;
            if (!inspect(v, head(v), c, true)) continue;
            const auto choice = situation(v, c, hour, history.roll());
            if (choice == Setting::None && !v.civic.line) continue;
            priority = rank;
            nearest = distance;
            slot = i;
            setting = choice;
            female = c.female;
        }
        if (!priority) return;
        const auto& v = views[slot];
        start = now;
        mouth = head(v);
        view = v.id;
        look = v.look;
        resident = v.civic.resident;
        woman = female;
        reply = -1;
        ambient = v.civic.line == 0;
        if (setting != Setting::None) {
            line = history.pick(setting, female, identity(v), now);
            end = now + std::max(1.7f, find(line)->seconds + .55f);
            next = now + 7.f + float(history.roll() % 5);
        } else {
            line = v.civic.line;
            end = now + 3.15f;
            next = now + 12.f;
            if (opening(line)) {
                // The latest authored turn starts at 4.05 s. Release the
                // reservation after its lead-in if the listener has gone.
                next = now + 5.5f;
                if (const auto* peer = by_id(views, v.civic.partner); peer && eligible(*peer)) {
                    reply = v.civic.partner;
                    listener = identity(*peer);
                    expected = line + 1;
                }
            }
        }
    }
private:
    static const npc::View* by_id(const std::vector<npc::View>& views, int id) {
        if (id < 0) return nullptr;
        if (size_t(id) < views.size() && views[id].id == id) return &views[id];
        for (const auto& v : views) if (v.id == id) return &v;
        return nullptr;
    }
    static bool opening(int id) {
        return (((id >= 1 && id <= 15) || (id >= 29 && id <= 61)) && id % 2) ||      // (37 .. 62: npc/lives.h - without them nobody answered)
               (id >= 20 && id <= 26 && !(id % 2));
    }
    static bool fresh(const npc::town::Cue& cue) {
        using npc::town::Reaction;
        if (!cue.line || cue.phase > 1.25f) return false;
        return (cue.reaction == Reaction::Greet && cue.partner < 0) ||
               (cue.reaction == Reaction::Talk && cue.partner >= 0 && opening(cue.line));
    }
    bool ambient = false;
    size_t slot = 0;
    uint32_t listener = 0;
    int look = 0, reply = -1, expected = 0;
    float start = 0, next = 0, check = 0;
};
}  // namespace vibe::game::encounter
