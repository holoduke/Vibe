#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace vibe::reactions {

// Preserve the original bank's file numbers. Each performer has two
// additional takes for a pull and a pause in the crawl.
enum class Cue { Wince, Cry, Grunt, Groan, Alarm, Pull, Breath };
constexpr int takes = 5, voices = 10, first_crawl = takes*voices, files = first_crawl+2*voices;
constexpr int recording(int voice, int cue) {
    return cue<takes ? voice*takes+cue : first_crawl+voice*2+(cue-takes);
}
constexpr uint32_t player = 0xffffffffu;
constexpr int performer(uint32_t person, bool female) {
    // Appearance codes carry dress in the low bits. Mix the full ID
    // so people wearing the same uniform don't all have the same voice.
    uint32_t n = person * 0x9e3779b9u;
    n = (n ^ (n >> 16)) * 0x85ebca6bu;
    return (female ? 5 : 0) + int((n ^ (n >> 13)) % 5u);
}

struct Take {
    int index = -1;
    float gain = 0, rate = 1, delay = 0, cutoff = 0;
};

class Bank {
    struct Actor { uint32_t key = 0; float until = -1; int last = -1; };
    std::array<Actor,32> actors_{};
    std::array<float,voices> busy_{};
    float now_ = 0, budget_ = 3;
    float health_ = -1.f;
    Actor* slot(uint32_t who) {
        auto* actor = &actors_.front();
        for (auto& a : actors_) {
            if (a.last >= 0 && a.key == who) { actor = &a; break; }
            if (a.until < actor->until) actor = &a;
        }
        return actor;
    }
public:
    void tick(float dt) {
        if (dt <= 0 || !std::isfinite(dt)) return;
        now_ += dt;
        budget_ = std::min(3.f, budget_+2.5f*dt);
    }
    // A respawn or a save being loaded shouldn't play an impact.
    float player_loss(float hp) {
        const float damage = hp > 0.f && health_ > hp ? health_ - hp : 0.f;
        health_ = hp;
        return damage;
    }
    Take pick(uint32_t who, bool female, Cue cue, float metres) {
        constexpr float range[] = {42, 105, 50, 36, 110, 28, 19};
        constexpr float level[] = {.74f, 1.f, .82f, .58f, .78f, .52f, .38f};
        const bool local = who == player;
        if (!std::isfinite(metres) || metres < 0 || metres >= range[int(cue)]) return {};
        const int voice = performer(who,female);
        // Keep one slot free for a direct hit while a crowd scatters.
        const float minimum = cue >= Cue::Groan ? 2.f : 1.f;
        if (!local && (budget_ < minimum || busy_[voice] > now_)) return {};
        auto* actor = slot(who);
        const bool same = actor->last >= 0 && actor->key == who;
        if (same && actor->until > now_) return {};
        if (same && actor->last == int(cue) && cue != Cue::Alarm && metres < 36.f) {
            if (cue>=Cue::Pull) cue = cue==Cue::Pull ? Cue::Breath : Cue::Pull;
            else cue = cue == Cue::Grunt ? Cue::Wince : Cue::Grunt;
        }
        const int k = int(cue);
        if (metres >= range[k]) return {};
        const float rangeK = metres/range[k];
        const float fade = 1.f-rangeK*rangeK;
        const float rate = .96f+.08f*float((who*0x85ebca6bu)>>24)/255.f;
        return {recording(voice,k),level[k]*fade,rate,metres/343.f,18000.f-14000.f*rangeK};
    }
    // Only reserve a voice after the clip has been found. The lock
    // follows the recording's duration, including delayed propagation.
    void started(uint32_t who, Take take, float seconds) {
        if (take.index < 0 || take.index >= files) return;
        auto* actor = slot(who);
        const float end = now_+take.delay+seconds/take.rate;
        const bool crawl = take.index>=first_crawl;
        const int voice = crawl ? (take.index-first_crawl)/2 : take.index/takes;
        const int cue = crawl ? takes+(take.index-first_crawl)%2 : take.index%takes;
        *actor = {who,end+.26f,cue};
        busy_[voice] = end+.08f;
        if (who != player) budget_ -= 1.f;
    }
};

} // namespace vibe::reactions
