#pragma once
#include <array>
#include <cmath>
#include <algorithm>
#include <string_view>

namespace vibe::showcase {
enum Reel { Off, Drive, Rooms, Island, Launch, Impact, Action, Flight, Descent };
struct Choice { Reel id; const char* key; const char* name; const char* detail; };
inline constexpr Choice menu[] = {
    {Drive, "drive", "Road movie", "50 shots  /  Coast highway, castle road, hills and dirt circuit"},
    {Rooms, "rooms", "Inside Vibe", "Hotel, jazz lounge, penthouse and island interiors"},
    {Island, "island", "Island from above", "Aerial journeys over rivers, mountains and the city"},
    {Launch, "launch", "Last light", "Countdown and liftoff at dusk"},
    {Impact, "impact", "Impact", "Head-on collision and rollover"},
    {Action, "action", "In the action", "First and third person gameplay"},
    {Flight, "flight", "Cleared for takeoff", "Airfield, takeoff, cockpit and chase cameras"},
    {Descent, "descent", "From orbit", "From the edge of space to the castle lake"}
};
inline Reel active = Off;
bool play(const Choice& choice);
bool child_running();
void notify_parent();
bool playing();
inline bool launch_failed = false;
inline constexpr int shotsPerLeg = 5;
inline constexpr float shotSeconds = 4.f;
struct DriveLeg { int car; const char* route; float entrySpeed; bool slide=false; };
inline constexpr DriveLeg drives[] = {
    {0,"line:1:20100:20900:22",16}, {3,"line:0:11000:12000:31",22},
    {18,"track:2:24",16,true}, {10,"hill",8},
    {2,"line:3:70000:70420:23/2:40014:40600:25",17},
    {8,"line:1:21250:21800:21",15}, {1,"line:0:11040:12000:44",32},
    {9,"line:2:40120:40900:26",17}, {16,"track:2:29",20,true},
    {12,"line:1:20700:21500:24",17}
};
struct Angle { float yaw, pitch, radius, pivot; };
struct Move { Angle from, to; };
inline constexpr Move moves[] = {
    {{0,-.12f,6,1.3f},{.43f,-.27f,9,1.6f}},
    {{-1.08f,-.1f,5,.9f},{-1.78f,-.19f,7,1.1f}},
    {{3.25f,-.11f,6,1.1f},{2.69f,-.22f,8,1.3f}},
    {{.3f,-1.34f,23,1},{1.15f,-1.04f,19,1}},
    {{1.7f,-.35f,12,1.2f},{.16f,-.17f,7,1.4f}},
    {{-.22f,-.6f,19,1.6f},{-.5f,-.13f,7,1.1f}},
    {{2.55f,-.15f,8,1.2f},{3.55f,-.18f,6,1.2f}},
    {{-.65f,-.15f,7,1.3f},{-1.41f,-.48f,15,1.6f}},
    {{.85f,-.08f,6,.8f},{.12f,-.1f,5,1.1f}},
    {{-2.85f,-.39f,10,1.5f},{-3.52f,-.72f,18,1.8f}}
};
constexpr int driveShots = int(std::size(drives))*shotsPerLeg;
static_assert(driveShots >= 50);
inline bool frame_cues() {
    return active == Impact || active == Flight || active == Action;
}
inline float duration(Reel film = active) {
    switch (film) {
    case Drive: return shotSeconds * driveShots;
    case Flight: return 54;
    case Launch: return 29;
    case Descent: return 22;
    case Action: return 16;
    case Impact: return 19;
    default: return 0;
    }
}
inline Reel find(std::string_view key) {
    for (auto& c : menu) if (key == c.key) return c.id;
    return Off;
}

inline float elapsed = 0;
inline bool cut = false;
constexpr int cameraIndex(Reel film, float t) {
    switch (film) {
    case Drive: return int(t / shotSeconds);
    case Rooms: return int(t / 5.f);
    case Island: return int(t / 7.f);
    case Launch: return t >= 7.f;
    case Flight: return int(t / 6.f);
    default: return 0;
    }
}
inline int shot() { return std::clamp(int(elapsed / shotSeconds),0,driveShots-1); }
inline int leg() { return shot()/shotsPerLeg; }
inline Angle angle() {
    auto [a,b] = moves[(shot()+leg()*2)%std::size(moves)];
    const float t = std::clamp(elapsed/shotSeconds-shot(),0.f,1.f), u=t*t*(3-2*t);
    const float side = leg()%2 ? -1.f : 1.f;
    return {side*std::lerp(a.yaw,b.yaw,u),std::lerp(a.pitch,b.pitch,u),
            std::lerp(a.radius,b.radius,u),std::lerp(a.pivot,b.pivot,u)};
}
} // namespace vibe::showcase
