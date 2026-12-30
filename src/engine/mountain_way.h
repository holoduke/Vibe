#pragma once
// A ROAD OVER A MOUNTAIN (2026-12-28, the owner: "make a realistic road that curves through the mountain"). sector_link.h asks for it when
// the land between two places climbs more than a road goes straight up.
//
// A road builder's rules, in two steps:
//   1. WHICH PASS: over a coarse map of the whole land between the two, where a metre up costs as many metres of road as it takes to
//      climb it (kGrade). That says which valley and which saddle, not where the road lies in it.
//   2. THE LINE: along that way (kBeside either side) a search over positions AND headings, its steps the arcs a road is made of: from
//      straight to a hairpin of 15 m. A step costs the time it takes to drive (a tight bend is slow), what has to be dug where the land
//      lies steep across it, and dearly what it climbs beyond kGrade. So the road follows the contour, swings into the side valleys, and
//      turns back on itself where the slope leaves it nothing else, on the most level spot it can find for that.
//   A TUNNEL is a step too: straight or in a wide curve into a slope that rises before it, out again where the land comes down to it on
//      the other side. It costs what kTunnel says, so there is one where it saves a climb worth more than that, and through a spur the
//      road would otherwise have to be cut into deep.
//      Then it is moved sideways, some metres up or down the slope, wherever that saves digging (kAside), but not before a tunnel's mouth (kStraightIn).
//      And it is pulled straight, as far as its cuttings and banks allow: long bends through rolling land, tight ones only on a mountain's side.
//   A BRIDGE is a step as well: straight over a river from bank to bank.
//   3. ITS HEIGHTS: the land's, evened out, no steeper than kSteep (kSteepBend in a tight bend), no crest or dip sharper than a car takes.
//
// Pure (no planet, no files): tests/test_mountain_way.cpp. It is a tool's: nothing of it runs in the game.
#include <glm/glm.hpp>

#include <functional>
#include <string>
#include <vector>

namespace vibe::mountain_way {

constexpr double kGrade = 0.090, kSteep = 0.105, kSteepBend = 0.065;      // what it is planned for; the most it has; in a bend under 35 m
constexpr double kTightest = 15.0;                                         // m, the radius of a hairpin's middle line
constexpr double kApart = 36.0;                                            // m, between the middle lines of two of its legs
constexpr double kDeepest = 9.0;                                           // m, of cutting or bank while it is planned
constexpr double kBeside = 1000.0, kStep = 2.5, kTurnBack = 45.0;      // (kTurnBack: metres of road an arc of a hairpin costs besides)
constexpr double kCover = 9.5;                                              // m of land over the road: from there on it is a tunnel, not a cutting
constexpr double kLongest = 1500.0, kShortest = 45.0;                      // m, of a tunnel
constexpr double kHillock = 170.0, kHillockHigh = 24.0;                      // m long, m of land: what is less than both is gone over, not under
constexpr double kStraightIn = 40.0;                                       // m before its mouths that stay as they were planned: the way straight in
constexpr double kTunnelOnce = 5000.0, kTunnel = 3.0;                      // metres of road a tunnel costs: once (the second three times over: one good tunnel, not a string of them), and each metre of it
constexpr int    kAside = 48;                                              // times it is moved so and its heights worked out again
constexpr int    kPasses = 6;                                              // that are tried
// ROLLING LAND (2026-12-29): how steep the country lies over 300 m round, where it is that and where it is a mountain; the tightest bend there, what turning costs (m a radian),
// how far the line may lie over or under the land before it is moved (kBand..), and how long the wiggles are that are pulled out of it a round (kStiff..; m)
constexpr double kRolling = 0.23, kSteepLand = 0.40, kGoesOn = 0.13, kGoesOnUp = 0.24, kTightLow = 105.0, kTurn = 260.0;
constexpr double kBandLow = 3.2, kBandHigh = 2.6, kStiffLow = 85.0, kStiffHigh = 20.0;
// OVER THE HILLS (2026-12-30, the owner: "nice to have the road go up to the top of a hill, then down again"): in rolling land a metre of road on a hill's top costs so much less than one
// on the level, and one in a hollow so much more; how far round a place its height is measured against the land's (m), and how far over that it is all of a top (m)
constexpr double kOnTop = 0.30, kTopRound = 650.0, kTopHigh = 30.0;
// ... and how much less a metre costs that climbs or falls half as fast as it may: it goes over the hills one after another, not along the foot of them
constexpr double kWave = 0.30;
// A BRIDGE: the longest river, how high over the water it lies, how far onto the land it goes, what it costs (metres of road): once, and each metre
constexpr double kBridgeLongest = 95.0, kOverWater = 6.4, kOnLand = 7.0, kBridgeOnce = 700.0, kBridge = 45.0;

struct Ask {
    glm::dvec2 a{0.0}, b{0.0};              // from, to: metres on a flat map
    glm::dvec2 da{1.0, 0.0}, db{1.0, 0.0};  // the way out of the road it joins at a and at b (unit)
    double ya = 0.0, yb = 0.0;              // the heights it has there
    std::function<double(double, double)> height;
    std::function<bool(double, double)>   shut;
    std::function<double(double, double)> river;      // the level of a river's water where it stands (and its wet bank); -1e9: none there. Unset: no rivers
    double water = -1e9, half = 3.25;
};
struct Way {
    std::vector<glm::dvec2> p;              // its middle line, a point every kStep metres, in its bends twice as many
    std::vector<double>     y;              // its height
    double metres = 0.0, up = 0.0, highest = 0.0, steepest = 0.0, tightest = 1e9, cut = 0.0, fill = 0.0, crest = 1e9;      // crest: the sharpest rounding of its heights (m)
    std::vector<double>     off;            // how much land lies over it (negative: how high it is banked); in a tunnel 0
    std::vector<glm::dvec2> tunnels;        // from, to: metres along it
    std::vector<glm::dvec2> bridges;        // ... over rivers
    std::vector<double>     waters;         // ... how high the water stands under each
    int    hairpins = 0;
    double mouths = 1e9;                    // the tightest bend in its tunnels and 40 m before them (m)
    struct Pass { double top = 0.0, cost = 0.0; };
    std::vector<Pass> tried;
};
bool find(const Ask& q, Way& out, std::string* error = nullptr);
// Nothing is searched: dead straight from a to b, its heights the land's, evened out, no steeper than kSteepStraight. False: no land for it there (somebody's place, water).
constexpr double kSteepStraight = 0.118;
bool straight(const Ask& q, Way& out, std::string* error = nullptr);
// Where two stretches meet, `at` metres along it: no edge in its heights there, evened out over kEase metres either side.
constexpr double kEase = 60.0;
void ease(Way& w, double at);
// `b` goes on where `a` ends (the same point, the same way, the same height): one way of the two.
void append(Way& a, const Way& b);
// The bend's radius at each point of a line (1e9: straight), over `reach` points to either side.
std::vector<double> radii(const std::vector<glm::dvec2>& p, int reach);

}  // namespace vibe::mountain_way
