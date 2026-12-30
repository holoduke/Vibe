#pragma once
// THE CHARTER BETWEEN HOME'S AIRFIELD AND NEO CITY'S (2026-12-30; no engine types; tests/test_charter.cpp; docs/systems/charter.md)
//
// The owner: "we also need an airport near Neo City, with charter flights to Vibe City; three airplanes going to and from; and make
// sure the airplane has super nice physics when taking off and landing."
//
// Three GH-08, always there somewhere: at a stand, on the taxiways, on a runway, over the mountains. In the air and on the runways
// each is a body moved by its forces alone (npc/jet_body.h) with a pilot at the levers (npc/jet_pilot.h); on the taxiways it follows
// the painted lines (npc/ground_way.h) and sits on its springs; at the stand it stands still and its passengers have it (npc/regional.h).
//
// Who may go: home has one stand and one way to it, so an aircraft comes down only when no other is on the ground there; until then it
// flies rings over the land north of the field. Neo City has three stands, and sends the next one off so that home will be free when it
// gets there. A runway that somebody stands on: the landing is broken off and flown again.
#include "npc/ground_way.h"
#include "npc/jet_pilot.h"
#include "npc/regional.h"
#include <vector>

namespace vibe::npc {

struct Aerodrome {
    Runway runway;
    float  exit_at = 900;                      // m along it: at walking speed there
    double from = 0;                           // m along it: the way in begins
    std::vector<GroundWay> in, out;            // for each stand
    AirWay arrive, circuit;                    // from the other end's runway to this one; once round and down again
    double ring_at = 0;                        // m on `arrive`: the last moment to stay up
};

// Where they fly, and the lines on the ground. Made once.
struct CharterMap {
    Aerodrome field[2];                        // Regional::Home, Regional::Neo
    CharterMap();
    static const CharterMap& the();
    static JetGround ground(float x, float z);
};

class CharterJet : public Regional {
public:
    enum State : uint8_t { Parked, TaxiOut, Flying, TaxiIn };
    State    state = Parked;
    JetBody  body;
    JetPilot pilot;
    Field    from = Home, to = Neo;            // of the flight (parked: `to` is where it goes next)
    float    s = 0, pace = 0, pull = 0;        // on the ground's way: m along it, m/s, m/s2
    float    going = 0;                        // s since it left the stand
    bool     committed = false;                // it comes down now
    bool     go = true;                        // room at the other end (its passengers may board)
    int      rings = 0;
    float    wheels = 1, flaps = 0, brakes = 0;                  // gear, flaps, spoilers: 0 in .. 1 out
    const AirWay* way() const { return ringing ? &ring : round ? &CharterMap::the().field[to].circuit : &CharterMap::the().field[to].arrive; }
    double left() const;                       // m to the runway it flies to
    float  eta() const;                        // s until it lands

    void park(Field f, int stand);
    void fly(double along);                    // to `to`, already so far on its way
    void show();                               // Regional's half: where it is, what it does

private:
    friend class CharterLine;
    AirWay ring; bool ringing = false, round = false;
    glm::dvec2 off{0}; float off_yaw = 0;      // rolling off the runway: beside its line by so much still
    float hang = 0;                            // s it has stood at its stand
};

// WHO MOVES THEM ON. In home's town that is the town's own traffic (npc/taxi.h: they share its runway); where that does not run, the frame does.
// Never both: until 2026-12-30 the one came before the other in every frame, each saw that it had not been done yet, and every jet and every
// passenger went at twice his speed (the owner: "people walking to the plane are sliding too much, moving too fast").
struct CharterTurn {
    uint64_t town = 0, last = ~0ull;      // the frame the town did it last; the frame anybody did
    // How many of this frame's seconds are this caller's.
    float share(uint64_t frame, bool by_town, float dt) {
        if (by_town) town = frame;
        else if (town && frame <= town + 1) return 0.f;
        const bool again = last == frame;
        last = frame;
        return again ? 0.f : dt;
    }
};

class CharterLine {
public:
    static constexpr int kJets = 3;
    CharterJet jet[kJets];
    int  shown = 0;                            // the one the player has to do with: aboard, or the nearest
    glm::vec3 wind{0};                         // m/s, over the land
    struct Clear { bool runway = true, way = true; };      // at home: the runway is nobody else's; the connector to the stand is free
    Clear home;

    CharterLine() { begin(); }
    void begin();                              // one at home's stand, one at Neo City's, one in the air to there
    void step(float dt);
    void choose(glm::vec3 player);             // `shown`
    Regional& seen() { return jet[shown]; }
    const Regional& seen() const { return jet[shown]; }
    int aboard() const { for (int k = 0; k < kJets; ++k) if (jet[k].passenger) return k; return -1; }

    // For whoever else uses home's field (npc/airfield_service.h).
    bool home_moving() const;                  // one rolls on the runway, the connector or the apron there
    bool home_final() const;                   // one is about to land
    bool home_leaves() const;                  // one wants to go
    bool home_holds() const;                   // the runway is theirs now

private:
    float acc_ = 0; unsigned seed_ = 1; glm::vec3 gust_{0};
    void one(CharterJet& j, float h);
    void drive(CharterJet& j, const GroundWay& w, bool stop, float h);
    bool room_at_home(const CharterJet& me) const;
    bool runway_free(Regional::Field f, const CharterJet& me) const;
    bool ahead_free(const CharterJet& me, const GroundWay& w) const;
};

}  // namespace vibe::npc
