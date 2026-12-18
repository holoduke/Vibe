#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace vibe::game::encounter {
enum class Setting { None, Walk, Greet, Morning, Night, Rain, Bus, Beach, Shop, Bar, Bump, Group, Phone, Repeat, Space, Count };

struct Line {
    Setting setting;
    bool female;
    float seconds;
    const char* text;
};

// One-based recording numbers. The town's authored exchanges keep their own IDs.
inline constexpr int first = 64;
inline constexpr Line lines[] = {
    {Setting::Walk, false, 1.303f, "Hey, how's it going?"},  // 01 Holden
    {Setting::Walk, true , 2.459f, "Hey, you dropped... oh, it's a leaf!"},  // 02 Brielle
    {Setting::Walk, false, 1.532f, "You taking the long way too?"},  // 03 Cillian
    {Setting::Walk, true , 2.160f, "Sorry, I thought you were somebody else."},  // 04 Isla
    {Setting::Walk, false, 1.321f, "First time on the island?"},  // 05 Marcus
    {Setting::Walk, true , 1.680f, "I love those shoes!"},  // 06 Nora
    {Setting::Walk, false, 1.760f, "I think I missed my turn."},  // 07 Evan
    {Setting::Walk, true , 1.485f, "Excuse me, I'm in a bit of a hurry."},  // 08 Tamsin
    {Setting::Walk, false, 2.728f, "I swear that hill gets steeper every week."},  // 09 Fraser
    {Setting::Walk, true , 1.966f, "Have we met at the hotel?"},  // 10 Elodie
    {Setting::Greet, false, 1.497f, "Hey there, you all right?"},  // 11 Archie
    {Setting::Greet, true , 2.075f, "Oh, hey! How've you been?"},  // 12 Ginger
    {Setting::Greet, false, 0.640f, "Take care, yeah?"},  // 13 Alden
    {Setting::Greet, true , 1.563f, "Hi! Enjoy the island."},  // 14 Raina
    {Setting::Morning, false, 1.308f, "Morning! Off to work?"},  // 15 Desmond
    {Setting::Morning, true , 2.560f, "Good morning! You're up early."},  // 16 Maya
    {Setting::Night, false, 1.774f, "Still out this late, huh?"},  // 17 Reid
    {Setting::Night, true , 2.092f, "Evening! Stay safe out there."},  // 18 Helena
    {Setting::Rain, false, 1.767f, "Looks like we're both getting soaked."},  // 19 Ian
    {Setting::Rain, true , 1.647f, "Mind the puddle by the curb."},  // 20 Delia
    {Setting::Bus, false, 1.884f, "Did the last bus just leave?"},  // 21 Grady
    {Setting::Bus, true , 1.867f, "I left my glasses on the bus again."},  // 22 Emily
    {Setting::Bus, false, 2.201f, "Been waiting here nearly half an hour."},  // 23 Miles
    {Setting::Bus, true , 2.135f, "Is this the bus for the hotel?"},  // 24 Faye
    {Setting::Beach, false, 1.920f, "I found sand in my wallet."},  // 25 Barrett
    {Setting::Beach, true , 3.148f, "I could listen to those waves all day."},  // 26 Celine
    {Setting::Beach, false, 1.692f, "That water's colder than it looks."},  // 27 Julian
    {Setting::Beach, true , 1.988f, "Watch your step on the wet sand."},  // 28 Romy
    {Setting::Shop, false, 1.346f, "Let me know if you need a hand."},  // 29 Sterling
    {Setting::Shop, true , 2.480f, "Hi, are you looking for anything in particular?"},  // 30 Chloe
    {Setting::Bar, false, 1.360f, "Try the house special."},  // 31 John
    {Setting::Bar, true , 1.514f, "Can I get you something to drink?"},  // 32 Maeve
    {Setting::Bar, false, 0.690f, "What'll it be?"},  // 33 Jasper
    {Setting::Bar, true , 1.898f, "Take a seat anywhere you like."},  // 34 Ines
    {Setting::Bump, false, 1.476f, "Whoa, sorry! Didn't see you."},  // 35 Benji
    {Setting::Bump, true , 1.473f, "Oops, sorry about that!"},  // 36 Kaia
    {Setting::Group, false, 1.280f, "You still owe me lunch."},  // 37 Landon
    {Setting::Group, true , 1.685f, "Guess who I ran into at the market."},  // 38 Zoe
    {Setting::Group, false, 2.123f, "They've got a new drummer at Solstice."},  // 39 Arthur
    {Setting::Group, true , 2.464f, "She beat my lap time by half a second."},  // 40 Livia
    {Setting::Group, false, 2.756f, "Two hours in line for one stamp!"},  // 41 Andre
    {Setting::Group, true , 1.840f, "My brother's flying in on Friday."},  // 42 Talia
    {Setting::Group, false, 1.734f, "He keeps calling it a shortcut."},  // 43 Harrison
    {Setting::Group, true , 2.887f, "My keys were in the fridge the whole time!"},  // 44 Sienna
    {Setting::Phone, false, 1.427f, "Yeah, I'll call you when I get there."},  // 45 Callum
    {Setting::Phone, true , 2.704f, "No, the little place behind the hotel."},  // 46 Giselle
    {Setting::Repeat, false, 1.826f, "There you are! It's been ages."},  // 47 Dylan
    {Setting::Repeat, true , 1.840f, "Hey, good to see you again!"},  // 48 Naomi
    {Setting::Space, false, 2.320f, "Give me a little room, please."},  // 49 Knox
    {Setting::Space, true , 2.000f, "Hey, a little space, please."},  // 50 Vera
};
inline constexpr int limit = first + int(std::size(lines));
inline constexpr const Line* find(int id) {
    return id >= first && id < limit ? &lines[id - first] : nullptr;
}

inline std::string path(int id) {
    const int n = id - first + 1;
    return "assets/voice/island/" + std::string(n < 10 ? "0" : "") + std::to_string(n) + ".ogg";
}

// Keep the last take for each situation and voice group out of the next draw
// when there is another recording. Remember residents even if their view slot changes.
class History {
    struct Heard { uint32_t who = 0; float until = 0; };
    std::array<Heard, 10> recent{};
    unsigned head = 0;
    int last[int(Setting::Count)][2]{};
    uint32_t state;
public:
    explicit History(uint32_t seed) : state(seed) {}
    uint32_t roll() {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    }
    bool cooling(uint32_t who, float now) const {
        for (const auto& h : recent) if (h.who == who && h.until > now) return true;
        return false;
    }
    int pick(Setting setting, bool female, uint32_t who, float now) {
        if (setting == Setting::None || setting == Setting::Count) return 0;
        int& prev = last[int(setting)][female];
        int options[std::size(lines)], count = 0;
        for (int id = first; id < limit; ++id) {
            const auto& line = *find(id);
            if (id != prev && line.female == female && line.setting == setting) options[count++] = id;
        }
        if (count) prev = options[roll() % count];
        if (prev) recent[head++ % recent.size()] = {who, now + 65.f};
        return prev;
    }
};
}  // namespace vibe::game::encounter
