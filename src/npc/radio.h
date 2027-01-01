#pragma once
// THE RADIO OF THE SECURITY SERVICES (2027-01-01, the owner: "we should have a central security centre. Later we can pick up a device to
// listen to communication. The system fits into that"). Everything the centre orders and its units answer is a message on one of two
// nets, the police's and the soldiers'. The centre writes them (security.h); who wants to hear reads on from his own mark:
//
//   uint64_t mark = log.end();                  // tuned in now
//   log.read(mark, [&](const radio::Message& m) { ... m.net, m.text, m.place ... });
//
// The log in the game's log file reads it so today; a receiver in the player's hands will do the same. Nobody listening costs nothing:
// a message is a few words made when something happens, and the oldest go when there are kKept.
// No engine types (tests/test_posts.cpp, [radio]).
#include <glm/glm.hpp>

#include <cmath>
#include <cstdint>
#include <deque>
#include <string>

#include "npc/response.h"

namespace vibe::npc::radio {

enum class Net : uint8_t { Police, Military };
enum class Say : uint8_t { Report,       // the centre: what happened, and where
                           Send,         // the centre: you, go there
                           Copy,         // a unit: on its way
                           Arrived,      // a unit: there
                           Sighted,      // he is in sight, and where
                           Lost,         // he is out of sight: searched for
                           Down,         // one of us is hit
                           Help,         // a unit: hurt and alone, it asks for more
                           Backup,       // the centre: more are sent
                           Over,         // the centre: it is over, everybody back
                           Back };       // a unit: on its post again
struct Message {
    double      at = 0.0;       // the centre's clock
    Net         net = Net::Police;
    Say         say = Say::Report;
    int         unit = -1;      // who speaks (-1: the centre)
    glm::vec3   place{0.0f};    // what it is about
    std::string text;
};

// What a unit is called: its kind and its number.
inline std::string callsign(Response type, int number) {
    return (type == Response::Armour ? "Hammer " : type == Response::MilitaryPolice ? "Watchdog " : "Car ") + std::to_string(number);
}
inline Net net_of(Response type) { return type == Response::Patrol ? Net::Police : Net::Military; }

// Which way, in words, as the map has it (north = +z, east = -x: the sun's side).
inline const char* heading(glm::vec3 v) {
    static const char* const n[8] = { "north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west" };
    const float a = std::atan2(-v.x, v.z);      // (0 north, a quarter turn east)
    return n[size_t(int(std::floor(a / 0.78539816f + 0.5f)) + 8) % 8u];
}

class Log {
public:
    static constexpr size_t kKept = 64;
    void say(Message m) {
        kept_.push_back(std::move(m));
        ++end_;
        if (kept_.size() > kKept) kept_.pop_front();
    }
    uint64_t end() const { return end_; }
    // The messages since `mark`, oldest first (those no longer kept are missed), and the mark moved on.
    template <class F>
    void read(uint64_t& mark, F&& f) const {
        const uint64_t first = end_ - kept_.size();
        for (uint64_t i = mark < first ? first : mark; i < end_; ++i) f(kept_[size_t(i - first)]);
        mark = end_;
    }
    const std::deque<Message>& kept() const { return kept_; }

private:
    std::deque<Message> kept_;
    uint64_t end_ = 0;
};

}  // namespace vibe::npc::radio
