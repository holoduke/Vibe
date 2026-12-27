// The HUD's set per view (engine/vk_engine/hud_mode.h): what each mode shows - since the 2026-12-07
// restyle also the wallet's amount (top right), which every playing view shows and the full-screen
// and rocket views hide.
#include <catch2/catch_test_macros.hpp>

#include "engine/vk_engine/hud_mode.h"
#include "engine/ar_focus.h"
#include "engine/car_access.h"
#include "engine/vk_engine/ui/encounters.h"
#include <filesystem>
#include <fstream>
#include <set>

using namespace vibe;

TEST_CASE("hud: the cash shows in every playing view, not over a map or the rocket's camera", "[hud]") {
    for (HudMode m : { HudMode::OnFoot, HudMode::Driving, HudMode::Riding, HudMode::Boarding }) CHECK(hud_set_for(m).cash);
    CHECK_FALSE(hud_set_for(HudMode::FullScreen).cash);
    CHECK_FALSE(hud_set_for(HudMode::RocketView).cash);
}

TEST_CASE("hud: the weapon bar only where a weapon can be in the hand", "[hud]") {
    CHECK(hud_set_for(HudMode::OnFoot).weapon);
    CHECK(hud_set_for(HudMode::Riding).weapon);
    CHECK_FALSE(hud_set_for(HudMode::Driving).weapon);
    CHECK_FALSE(hud_set_for(HudMode::Boarding).weapon);
    CHECK_FALSE(hud_set_for(HudMode::FullScreen).weapon);
    // (health and minimap stay at the wheel)
    CHECK(hud_set_for(HudMode::Driving).health);
    CHECK(hud_set_for(HudMode::Driving).minimap);
}

TEST_CASE("AR ranks centred candidates and bounds visibility queries", "[hud][ar]") {
    arhud::Scan scan{{},glm::mat4(1.f),1.78f};
    scan.consider({0,0,33},-1,1,0);
    scan.consider({.5f,0,4},1,-1,0);
    scan.consider({0,0,0},1,-1,0);
    REQUIRE(scan.count==0);
    for (int i=10;i>0;--i) scan.consider({0,0,float(i)},-1,i,0);
    REQUIRE(scan.count==6);
    for (int i=0;i<6;++i) CHECK(scan.targets[i].person==i+1);
    arhud::Scan close{{},glm::mat4(1.f),1.78f};
    close.consider({0,-.43f,2},1,-1,0);
    CHECK(close.count==1);
    glm::mat4 projection(1.f);
    projection[2].w=1.f;
    projection[3].w=0.f;
    arhud::Scan row{{},projection,1.78f};
    row.consider({0,0,6},1,-1,0);
    row.consider(row.car_point(glm::mat4(1.f),{.5f,-.5f,3},{.8f,.68f,1.5f}),2,-1,0);
    CHECK(row.targets[0].model==2);
    scan.vp[3].w=-1;
    scan.consider({0,0,.8f},1,-1,0);
    CHECK(scan.targets[0].person==1);
}

TEST_CASE("AR keeps fleet and NPC identities separate after sorting", "[ar][hud]") {
    arhud::Scan scan{{},glm::mat4(1.f),1.78f};
    scan.consider({0,0,9},2,-1,0,false,-1,4);
    scan.consider({0,0,2},2,-1,0,false,-1,-1,4);
    scan.consider({0,0,4},2,-1,0);
    REQUIRE(scan.count == 3);
    CHECK(scan.targets[0].fleet == 4);
    CHECK(scan.targets[0].vehicle_id == -1);
    CHECK(scan.targets[1].fleet == -1);
    CHECK(scan.targets[1].vehicle_id == -1);
    CHECK(scan.targets[2].vehicle_id == 4);
    CHECK(scan.targets[2].fleet == -1);
}

TEST_CASE("AR civilian locks are stable across views and all outcomes occur", "[ar][hud]") {
    using namespace car_access;
    int open = 0, hack = 0, locked = 0;
    for (unsigned i = 0; i < 200; ++i) {
        const Mode mode = civilian(i,3);
        CHECK(civilian(i,3) == mode);
        open += mode == Mode::Open;
        hack += mode == Mode::Hackable;
        locked += mode == Mode::Locked;
    }
    CHECK(open > 110);        // (most cars can simply be driven: the owner, 2026-12-25)
    CHECK(hack > 20);
    CHECK(locked > 5);
    CHECK(open + hack + locked == 200);
}

TEST_CASE("AR requires one continuous Use press on one accessible lock", "[ar][hud]") {
    using namespace car_access;
    const Target car{Mode::Hackable,4,-1,42,2.f};
    Hold hold;
    CHECK(hold.step(car,false,true,1.f) == Action::Idle);
    CHECK_FALSE(hold.active());
    REQUIRE(hold.step(car,true,true,.05f) == Action::Begin);
    for (int i = 0; i < 14; ++i) CHECK(hold.step(car,false,true,.1f) == Action::Idle);
    CHECK(hold.progress() > .9f);
    CHECK(hold.step(car,false,true,.1f) == Action::Complete);
    CHECK_FALSE(hold.active());
    CHECK(hold.step(car,false,true,.1f) == Action::Idle);
    for (const Target& other : {Target{}, Target{Mode::Locked,4,-1,42,2.f},
                                Target{Mode::Moving,4,-1,42,2.f},Target{Mode::Hackable,4,-1,42,kReach},
                                Target{Mode::Hackable,5,-1,42,2.f},Target{Mode::Hackable,4,-1,43,2.f},
                                Target{Mode::Hackable,-1,4,42,2.f}}) {
        REQUIRE(hold.step(car,true,true,.05f) == Action::Begin);
        hold.step(car,false,true,8.f);
        CHECK(hold.progress() < .1f);
        CHECK(hold.step(other,false,true,.1f) == Action::Idle);
        CHECK_FALSE(hold.active());
        CHECK(hold.step(car,false,true,.1f) == Action::Idle);
        CHECK_FALSE(hold.active());
    }
    hold.step(car,true,true,.01f);
    hold.step(car,false,false,.01f);
    CHECK_FALSE(hold.active());
    for (Mode mode : {Mode::Open,Mode::Locked,Mode::Moving,Mode::Unavailable,Mode::Passenger}) {
        hold.step({mode,4,-1,42,2.f},true,true,.05f);
        CHECK_FALSE(hold.active());
    }
}

TEST_CASE("AR host requires a recent start for the same car and consumes it once", "[ar][net]") {
    using namespace car_access;
    const Target car{Mode::Hackable,-1,7,5,2.f};
    RemoteHold hold;
    CHECK_FALSE(hold.finish(car,1.5));
    for (double age : {.2, 1., 5.}) {
        hold = {car,10.};
        CHECK_FALSE(hold.finish(car,10.+age));
    }
    hold = {car,10.};
    CHECK_FALSE(hold.finish({Mode::Hackable,-1,8,5,2.f},11.5));
    hold = {car,10.};
    CHECK_FALSE(hold.finish({Mode::Locked,-1,7,5,2.f},11.5));
    hold = {car,10.};
    CHECK(hold.finish(car,11.5));
    CHECK_FALSE(hold.finish(car,11.6));
}

#include "engine/harbor_crane.h"
TEST_CASE("Port shuttles keep their loads attached and reset without jumping", "[place][harbor]") {
    using namespace harbor_crane;
    for (int n=0;n<3600;++n) {
        const float t=float(n);
        const auto lift=shuttle(Part::LiftA,t), cargo=shuttle(Part::PalletA,t);
        REQUIRE(lift.south==cargo.south);
        REQUIRE(cargo.south>=-50.f);
        REQUIRE(cargo.south<=0.f);
        if (cargo.south<0.f && cargo.south>-50.f) REQUIRE(cargo.up==.54f);
    }
    REQUIRE(shuttle(Part::LiftB,0).south==0.f);
}

TEST_CASE("encounters: all fifty voices are mono recordings with unique subtitles", "[encounters][hud]") {
    using namespace game::encounter;
    std::set<std::string> captions;
    int women = 0;
    for (int id = first; id < limit; ++id) {
        const auto& line = *find(id);
        CAPTURE(id, line.text);
        women += int(line.female);
        CHECK(captions.insert(line.text).second);
        CHECK(line.seconds > .4f);
        CHECK(line.seconds < 4.f);
        std::ifstream f(std::string(VIBE_SOURCE_DIR) + "/" + path(id), std::ios::binary);
        std::string header(64, '\0');
        REQUIRE(f.read(header.data(), header.size()).good());
        CHECK(header.substr(0, 4) == "OggS");
        const auto codec = header.find("vorbis");
        REQUIRE(codec != std::string::npos);
        REQUIRE(codec + 14 < header.size());
        CHECK(header[codec + 10] == 1);
        CHECK((uint8_t(header[codec + 11]) + (uint8_t(header[codec + 12]) << 8)) == 22050);
    }
    CHECK(captions.size() == 50);
    CHECK(women == 25);
    History history{37};
    for (int s = 1; s < int(Setting::Count); ++s) for (bool female : {false, true}) {
        int id = history.pick(Setting(s), female, 1, 0);
        REQUIRE(find(id));
        CHECK(find(id)->setting == Setting(s));
        CHECK(find(id)->female == female);
        if (Setting(s) == Setting::Walk) CHECK(history.pick(Setting(s), female, 2, 1) != id);
    }
}

TEST_CASE("town voices: every line the residents say is recorded in each of the eight voices", "[encounters][voice]") {
    std::ifstream f(VIBE_SOURCE_DIR "/src/engine/town_voice.cpp");
    int lines = 0;
    bool in = false;
    for (std::string s; std::getline(f, s);) {
        if (s.find("lines[]{") != std::string::npos) { in = true; continue; }
        if (in && s.starts_with("};")) break;
        if (in) lines += int(std::count(s.begin(), s.begin() + long(std::min(s.find("//"), s.size())), '"')) / 2;
    }
    REQUIRE(lines > 60);                       // (with the empty one in front)
    for (const char* who : { "m1", "m2", "m3", "m4", "w1", "w2", "w3", "w4" })
        for (int i = 1; i < lines; ++i) {
            CAPTURE(who, i);
            CHECK(std::filesystem::file_size(std::string(VIBE_SOURCE_DIR "/assets/voice/town/") + who + "/" + std::to_string(i) + ".ogg") > 2000);
        }
}

TEST_CASE("encounters: roles, props, weather and time limit what someone can say", "[encounters][hud]") {
    using namespace game::encounter;
    npc::View v;
    v.look = uint8_t(npc::Dress::Civilian) << 4;
    v.pose = npc::Pose::Walk;
    Context c;
    CHECK(situation(v, c, 6, 3) == Setting::Morning);
    CHECK(situation(v, c, 23, 3) == Setting::Night);
    CHECK(situation(v, c, 11, 3) == Setting::Walk);
    c.rain = true;
    CHECK(situation(v, c, 11, 1) == Setting::Rain);
    v.item = uint8_t(npc::Item::Phone);
    CHECK(situation(v, c, 11, 1) == Setting::Phone);
    v.item = 0;
    v.pose = npc::Pose::Stand;
    CHECK(situation(v, c, 11, 1) == Setting::None);
    c.bus = true;
    CHECK(situation(v, c, 11, 1) == Setting::Bus);
    c.bus = false;
    v.style = 6;
    CHECK(situation(v, c, 11, 1) == Setting::Group);
    v.civic.reaction = npc::town::Reaction::Talk;
    CHECK(situation(v, c, 11, 1) == Setting::None);
    v.civic.reaction = npc::town::Reaction::Greet;
    v.civic.line = 19;
    CHECK(situation(v, c, 11, 1) == Setting::Greet);
    v.civic = {};
    v.style = 12;
    CHECK(situation(v, c, 11, 1) == Setting::Bar);
    v.pose = npc::Pose::Work;
    v.style = 1;
    CHECK(situation(v, c, 11, 1) == Setting::Shop);
    v.pose = npc::Pose::Stand;
    v.style = 0;
    v.look = (uint8_t(npc::Dress::Office) << 4) | npc::kLookPolice;
    CHECK(situation(v, c, 11, 1) == Setting::Shop);
    v.look = uint8_t(npc::Dress::Beach) << 4;
    CHECK(situation(v, c, 11, 1) == Setting::Beach);
    c.street = true;
    CHECK(situation(v, c, 11, 1) == Setting::None);
    v.civic.line = 17;
    CHECK(situation(v, c, 11, 1) == Setting::Repeat);
    v.civic.line = 18;
    CHECK(situation(v, c, 11, 1) == Setting::Space);
    v.civic.line = 19;
    CHECK(situation(v, c, 11, 1) == Setting::Greet);
    v.civic.line = 28;
    CHECK(situation(v, c, 11, 1) == Setting::Bump);
    v.mood = uint8_t(npc::Mood::Flee);
    CHECK_FALSE(eligible(v));
    v.mood = 0;
    v.look = uint8_t(npc::Dress::Soldier) << 4;
    CHECK_FALSE(eligible(v));
}

TEST_CASE("encounters: a passerby's phone call leaves room for a new conversation", "[encounters][hud]") {
    using namespace game::encounter;
    using npc::town::Reaction;
    std::vector<npc::View> people(3);
    for (int i = 0; i < 3; ++i) {
        auto& v = people[i];
        v.id = uint16_t(20 + i);
        v.look = uint8_t(npc::Dress::Civilian) << 4;
        v.pose = npc::Pose::Stand;
        v.pos.x = float(i + 1);
        v.civic.resident = 100 + i;
    }
    people[0].item = uint8_t(npc::Item::Phone);
    Conversation chat{4};
    auto tick = [&](float t) {
        chat.tick(t, 12, {0, 1.6f, 0}, people,
                  [](const npc::View&, glm::vec3, Context&, bool) { return true; });
    };
    tick(0);
    REQUIRE(find(chat.line));
    REQUIRE(find(chat.line)->setting == Setting::Phone);
    const float end = chat.end;
    auto& a = people[2].civic;
    auto& b = people[1].civic;
    a.partner = 21;
    b.partner = 22;
    a.reaction = Reaction::Talk;
    b.reaction = Reaction::Listen;
    a.line = 3;
    tick(end - .4f);
    CHECK(chat.view == 20);
    SECTION("late openers and stray replies stay silent") {
        a.phase = 2.5f;
        tick(end + .1f);
        CHECK(chat.line == 0);
        a.phase = .1f;
        a.line = 4;
        tick(end + 1.f);
        CHECK(chat.line == 0);
    }
    SECTION("the listener gets the reply even with a closer greeting") {
        a.phase = .5f;
        tick(end + .1f);
        REQUIRE(chat.line == 3);
        CHECK(chat.view == 22);
        a.line = 0;
        a.reaction = Reaction::Listen;
        b.reaction = Reaction::Talk;
        b.line = 4;
        people[0].civic.reaction = Reaction::Greet;
        people[0].civic.line = 19;
        tick(end + 3.6f);
        REQUIRE(chat.line == 4);
        CHECK(chat.view == 21);
        tick(end + 7.f);
        CHECK(chat.line == 0);
    }
    SECTION("a personal greeting beats a generic group remark") {
        a.reaction = Reaction::Greet;
        a.partner = -1;
        a.line = 19;
        people[2].style = 6;
        tick(end + .1f);
        REQUIRE(find(chat.line));
        CHECK(find(chat.line)->setting == Setting::Greet);
        CHECK(chat.view == 22);
    }
}

TEST_CASE("encounters: a reply belongs to two residents, even when a view is reused", "[encounters][hud]") {
    using namespace game::encounter;
    using npc::town::Reaction;
    std::vector<npc::View> people(2);
    for (int i = 0; i < 2; ++i) {
        auto& v = people[i];
        v.id = uint16_t(20 + i);
        v.look = uint8_t(npc::Dress::Civilian) << 4;
        v.pose = npc::Pose::Stand;
        v.pos.x = float(i + 1);
        v.civic.resident = 100 + i;
        v.civic.partner = int16_t(21 - i);
    }
    Conversation chat{4};
    auto tick = [&](float t) {
        chat.tick(t, 12, {0, 1.6f, 0}, people,
                  [](const npc::View&, glm::vec3, Context&, bool) { return true; });
    };
    auto& a = people[0].civic;
    auto& b = people[1].civic;
    a.reaction = Reaction::Talk;
    b.reaction = Reaction::Listen;
    a.line = 24;
    SECTION("arrival during the answer does not start a conversation") {
        a.line = 0;
        a.reaction = Reaction::Listen;
        b.line = 25;
        b.reaction = Reaction::Talk;
        tick(0);
        CHECK(chat.line == 0);
    }
    SECTION("a late arrival misses the opening") {
        a.phase = 2.5f;
        tick(0);
        CHECK(chat.line == 0);
    }
    SECTION("the opener was heard") {
        tick(0);
        REQUIRE(chat.line == 24);
        a.line = 0;
        a.reaction = Reaction::Listen;
        b.line = 25;
        b.reaction = Reaction::Talk;
        bool same = false;
        SECTION("new listener in the same slot") { ++b.resident; }
        SECTION("new opener in the same slot") { a.resident = 500; }
        SECTION("the opener has left") { people[0].hidden = true; }
        SECTION("the original residents can answer after reordering") {
            std::swap(people[0], people[1]);
            same = true;
        }
        tick(3.8f);
        if (same) {
            CHECK(chat.line == 25);
            CHECK(chat.resident == 101);
        } else {
            CHECK(chat.line == 0);
            // A missed reply must not keep an unrelated new greeting waiting for 12 seconds.
            b = {};
            b.resident = 302;
            b.reaction = Reaction::Greet;
            b.line = 19;
            tick(6.f);
            REQUIRE(find(chat.line));
            CHECK(find(chat.line)->setting == Setting::Greet);
        }
    }
}

TEST_CASE("encounters: follow the nearest visible speaker and preserve paired replies", "[encounters][hud]") {
    using namespace game::encounter;
    std::vector<npc::View> people(3);
    for (int i = 0; i < 3; ++i) {
        auto& v = people[i];
        v.id = uint16_t(20 + i);
        v.look = uint8_t(npc::Dress::Civilian) << 4;
        v.pose = npc::Pose::Walk;
        v.pos.x = float(3 - i);
        v.civic.resident = 100 + i;
    }
    Conversation chat{4};
    auto tick = [&](float t) {
        chat.tick(t, 12, {0, 1.6f, 0}, people, [](const npc::View& v, glm::vec3, Context& c, bool) {
            c.female = v.id == 21;
            return v.id != 22;
        });
    };
    tick(0);
    REQUIRE(find(chat.line));
    CHECK(find(chat.line)->female);
    CHECK(chat.view == 21);
    people[1].pos.x = 4;
    tick(.3f);
    CHECK(chat.mouth.x == 4);
    people[1].hidden = true;
    tick(.5f);
    CHECK(chat.line == 0);
    people[1].hidden = false;
    people[1].pos.x = 1;
    tick(13);
    CHECK(chat.view == 20);
    people[0].civic.line = 3;
    people[0].civic.partner = 21;
    tick(85);
    REQUIRE(chat.line == 3);
    people[0].civic.line = 0;
    people[1].civic.line = 4;
    people[1].civic.partner = 20;
    tick(88.6f);
    CHECK(chat.view == 21);
    CHECK(chat.line == 4);

    // A view change before the stream reaches its first sample leaves the channel free.
    chat = Conversation{4};
    people[1].civic.line = 0;
    tick(0);
    REQUIRE(chat.view == 21);
    people[1].pos.x = 23;
    tick(.05f);
    CHECK(chat.line == 0);
    tick(.5f);
    CHECK(chat.view == 20);
    CHECK(chat.line != 0);
}
