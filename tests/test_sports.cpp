#include <catch2/catch_test_macros.hpp>
#include "npc/npc.h"
#include "npc/sports.h"
#include "npc/football.h"
#include "engine/football_audio.h"
#include "engine/tennis_audio.h"
#include "npc/town.h"
#include "npc/station_fleet.h"
#include "server/views.h"
#include "nav/nav_world.h"
#include <cstring>
#include <fstream>

namespace {
namespace sp=vibe::npc::sports;
namespace npc=vibe::npc;
TEST_CASE("Bruna anglers stream onto separate pier spots and keep their rhythm on a client", "[sports][fishing]") {
    const glm::vec3 origin(-2507,300.2f,5048);
    npc::World w;
    REQUIRE(w.load_site_text("node a 0 0 0\nnode b 10 0 0\nlink a b\n",glm::vec3(0)));
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/bruna_anglers/bruna_anglers.nav",origin));
    w.set_ground([](float,float){return 300.2f;},[](float,float){return true;});
    w.populate(10,0);
    w.set_eyes({origin});
    for (int i=0;i<30;++i) w.update(.1f);
    std::vector<npc::View> views;
    w.views(views);
    int seen=0,id=-1;
    for (auto v:views) {
        if (v.hidden || v.kind!=npc::Kind::Person || !sp::fishing(v.style)) continue;
        ++seen;
        REQUIRE_FALSE(sp::in_kit(v.style));
        CHECK(v.pose==npc::Pose::Stand);
        CHECK(v.item==0);
        const float side=v.style==sp::angling?-1.f:1.f;
        REQUIRE(glm::distance(v.pos,origin+glm::vec3(side*1.65f,0,-19.34f))<.035f);
        CHECK(side*v.yaw>0);
        if (side<0) id=v.id;
        using namespace vibe::server;
        v.act_t=11.95f;
        Ent e;
        pack_view(v,e);
        Shown s; s.cls=Cls::View; s.id=e.id; s.has_dyn=true; s.pos=e.pos; s.yaw=e.yaw;
        s.slow_n=e.slow_n; std::memcpy(s.slow,e.slow,kSlowMax);
        s.slow_tick=e.slow_tick; s.slow_age=.6f;
        npc::View result;
        REQUIRE(unpack_view(s,result));
        CHECK(result.style==v.style);
        CHECK(std::abs(result.act_t-(.6f*sp::clock_rate(v.style)-.05f))<.001f);
        CHECK(glm::distance(result.pos,v.pos)<.01f);
    }
    REQUIRE(seen==2);
    REQUIRE(id>=0);
    REQUIRE(w.hold(id,true,origin));
    for (int i=0;i<20;++i) w.update(.1f);
    w.views(views);
    CHECK_FALSE(sp::fishing(views[id].style));
    CHECK_FALSE(sp::in_kit(views[id].style));
    REQUIRE(w.hold(id,false));
    for (int i=0;i<60;++i) w.update(.1f);
    w.views(views);
    CHECK(views[id].style==sp::angling);
    w.set_eyes({glm::vec3(0)});
    for (int i=0;i<100;++i) w.update(.1f);
    w.views(views);
    CHECK(views[id].hidden);
}

TEST_CASE("Tennis playback stays on the server rally over the loop boundary", "[sports][server]") {
    using namespace vibe::server;
    npc::View player;
    player.style=sp::court+2;
    player.aim={1635.f,66.22f,4081.25f};
    player.act_t=11.85f;
    player.pos=sp::position(player.aim,0,player.style,player.act_t);
    Ent e;
    pack_view(player,e);
    Shown s; s.cls=Cls::View; s.id=e.id; s.has_dyn=true; s.pos=e.pos; s.yaw=e.yaw;
    s.slow_n=e.slow_n; std::memcpy(s.slow,e.slow,kSlowMax);
    s.slow_tick=e.slow_tick; s.slow_age=.47f;
    npc::View result;
    REQUIRE(unpack_view(s,result));
    CHECK(std::abs(result.act_t-.32f)<.001f);
    CHECK(glm::distance(result.pos,sp::position(player.aim,0,player.style,.32f))<.01f);
    // At the far end of the volley drill the player is several metres
    // forward of their station. Reconstruct both coordinates from the clock.
    player.yaw=3.14159265f;
    player.aim={1656.f,66.22f,4056.75f};
    player.act_t=4.2f;
    player.pos=sp::position(player.aim,player.yaw,player.style,player.act_t);
    pack_view(player,e);
    std::memcpy(s.slow,e.slow,kSlowMax);
    s.pos=e.pos; s.yaw=e.yaw; s.slow_tick=e.slow_tick; s.slow_age=.22f;
    REQUIRE(unpack_view(s,result));
    auto expected=sp::position(player.aim,player.yaw,player.style,4.42f);
    CHECK(glm::distance(result.pos,expected)<.01f);
    CHECK(result.pos.z>player.aim.z+5.f);
    for (const auto style:{sp::resting,sp::court_rest}) {
        player.style=style;
        pack_view(player,e);
        std::memcpy(s.slow,e.slow,kSlowMax);
        REQUIRE(unpack_view(s,result));
        CHECK(sp::in_kit(result.style));
        CHECK_FALSE(sp::active(result.style));
        CHECK(sp::court_kit(result.style)==(style==sp::court_rest));
    }
}

TEST_CASE("West Court rallies clear the net, bounce in court and meet the return", "[sports]") {
    for (int c=sp::court;c<sp::court+3;++c) for (int i=0;i<sp::count(c);++i) {
        const float t=i*sp::interval(c);
        auto s=sp::strike(c,i);
        if (!sp::swings(s.kind)) continue;
        const auto first=sp::hit(c,i);
        CAPTURE(c,i);
        REQUIRE(glm::distance(first,sp::ball(c,t))<.0001f);
        if (sp::bounced(c,i)) {
            const auto bounce=sp::ball(c,t+sp::bounce_time(c,i));
            REQUIRE(std::abs(bounce.y-sp::radius)<.00001f);
            REQUIRE(std::abs(bounce.x)<4.115f);
            REQUIRE(std::abs(bounce.z)<11.88f);
            REQUIRE(bounce.z*first.z<0.f);
            if (s.kind==sp::Shot::Serve) {
                CHECK(bounce.x*first.x<0.f);
                CHECK(std::abs(bounce.z)<6.4f);
            }
        } else {
            auto next=sp::strike(c,i+1);
            CHECK((next.kind==sp::Shot::Volley || next.kind==sp::Shot::Smash));
        }
        for (int j=0;j<=180;++j) {
            const auto ball=sp::ball(c,t+sp::interval(c)*j/180.f);
            REQUIRE(ball.y>=sp::radius-.00001f);
            if (std::abs(ball.z)<.15f) REQUIRE(ball.y>1.12f);
            if (!sp::bounced(c,i)) REQUIRE(ball.y>.65f);
        }
    }
    REQUIRE(std::abs(sp::blend(11.9f,.1f,.5f))<.001f);
}

TEST_CASE("Tennis drills keep a continuous ball through the catch, toss and loop", "[sports]") {
    for (int c=sp::court;c<=sp::net_court;++c) {
        float speed=0;
        auto prev=sp::ball(c,0);
        for (int i=1;i<=1440;++i) {
            const float t=i/120.f;
            auto p=sp::ball(c,t);
            speed=std::max(speed,glm::distance(p,prev)*120.f);
            prev=p;
        }
        CAPTURE(c);
        CHECK(speed<23.f);
    }
    constexpr int c=sp::serve_court;
    CHECK(glm::distance(sp::ball(c,9.f),sp::hit(c,6))<.0001f);
    CHECK(sp::ball(c,sp::release+.45f).y>sp::hit(c,0).y+.13f);
    CHECK(sp::ball(c,sp::loop-.04f).y>sp::hit(c,0).y);
}

TEST_CASE("Tennis sounds follow both ends through the serve pause and the volley drill", "[sports][tennis]") {
    namespace ta=vibe::tennis_audio;
    const glm::vec3 origin(1606,66.2f,4096);
    for (int c=0;c<3;++c) {
        const auto centre=origin+glm::vec3(8+21*c,.02f,-27);
        const int style=sp::court+c;
        CAPTURE(style);
        ta::Courts courts;
        npc::View pair[2];
        pair[1].yaw=3.14159265f;
        auto advance=[&](float clock) {
            for (auto& v:pair) {
                v.style=uint8_t(style);
                v.aim=centre+glm::vec3(0,0,sp::side(v.yaw)*sp::depth);
                v.act_t=sp::phase(clock);
                v.pos=sp::position(v.aim,v.yaw,style,v.act_t);
            }
        };
        auto female=[](const npc::View& v){ return v.yaw==0; };
        int count[ta::Count]{};
        auto hear=[&](ta::Event e) {
            const auto group=ta::clips[e.cue];
            CHECK(e.file>=group.first);
            CHECK(e.file<group.first+group.count);
            CHECK(e.gain>0.f);
            if (e.cue==ta::HardBounce || e.cue==ta::ClayBounce) {
                CHECK(std::abs(e.at.y-centre.y-sp::radius)<.001f);
                CHECK((e.cue==ta::ClayBounce)==(c==2));
            }
            if (e.cue==ta::Squeak || e.cue==ta::Slide) CHECK((e.cue==ta::Slide)==(c==2));
            if (e.cue==ta::Male || e.cue==ta::Female) CHECK((e.cue==ta::Female)==(e.at.z>centre.z));
            ++count[e.cue];
        };
        auto silent=[](ta::Event){ FAIL("replayed a sound without a new contact"); };
        for (int tick=0;tick<=480;++tick) {
            advance(tick/20.f);
            courts.tick(.05f,centre,origin,pair,female,hear);
            courts.tick(.01f,centre,origin,pair,female,silent);
        }
        CHECK(count[ta::Drive]+count[ta::Spin]+count[ta::Slice]+count[ta::Volley]+count[ta::Overhead]==
              2*(c==0?8:c==1?6:10));
        CHECK(count[ta::Overhead]==(c==0?0:2));
        CHECK(count[ta::Volley]==(c==2?8:0));
        CHECK(count[ta::Catch]==(c==1?2:0));
        CHECK(count[ta::HardBounce]+count[ta::ClayBounce]==2*(c==0?8:c==1?6:5));
        CHECK(count[ta::Squeak]+count[ta::Slide]>0);
        CHECK(count[ta::Male]+count[ta::Female]>0);
        advance(-.03f);
        courts.tick(.05f,centre,origin,pair,female,silent);
        advance(.02f);
        courts.tick(.05f,centre,origin,pair,female,silent);
        for (int tick=0;tick<260;++tick) {
            advance(tick/20.f);
            pair[1].hidden=true;
            courts.tick(.05f,centre,origin,pair,female,silent);
            pair[1].hidden=false;
            courts.tick(.05f,centre+glm::vec3(300,0,0),origin,pair,female,silent);
        }
        courts.tick(.05f,centre,origin,pair,female,silent);
    }
}

TEST_CASE("Tennis effects cover every stroke, surface and effort clip", "[sports][tennis]") {
    namespace ta=vibe::tennis_audio;
    int total=0;
    for (auto set:ta::clips) {
        REQUIRE(set.first==total);
        for (int i=0;i<set.count;++i,++total) {
            CAPTURE(total);
            std::ifstream wav(std::string(VIBE_SOURCE_DIR "/assets/sounds/tennis/")+
                (total<10?"0":"")+std::to_string(total)+".wav",std::ios::binary);
            char header[12]{};
            REQUIRE(wav.read(header,sizeof(header)).good());
            CHECK(std::memcmp(header,"RIFF",4)==0);
            CHECK(std::memcmp(header+8,"WAVE",4)==0);
        }
    }
    CHECK(total==ta::files);
}

TEST_CASE("West Court streams real gym members and three synchronized pairs", "[sports][npc]") {
    const glm::vec3 origin(1606,66.2f,4096);
    npc::World w;
    REQUIRE(w.load_site_text("node a 0 0 0\nnode b 10 0 0\nlink a b\n",glm::vec3(0)));
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/levels/city/places/sports/sports.nav",origin));
    w.set_ground([](float,float){return 66.2f;},[](float,float){return true;});
    w.set_time_of_day(14.f);
    w.populate(10,0);
    w.set_eyes({origin+glm::vec3(40,1,1)});
    std::vector<npc::View> views;
    for (int step=0;step<320;++step) {
        w.update(.05f);
        if (step<20) continue;
        w.views(views);
        int counts[6]{};
        float phase=-1;
        for (const auto& v:views) {
            if (v.hidden || v.kind!=npc::Kind::Person || !sp::active(v.style)) continue;
            CAPTURE(step,v.id,int(v.style),v.pos.x,v.pos.y,v.pos.z);
            ++counts[v.style-sp::treadmill];
            if (phase<0) phase=v.act_t;
            REQUIRE(std::abs(v.act_t-phase)<.001f);
            REQUIRE(glm::distance(sp::position(v.aim,v.yaw,v.style,v.act_t),v.pos)<.02f);
            if (v.style==sp::treadmill) REQUIRE(std::abs(v.pos.y-origin.y-.285f)<.005f);
        }
        CAPTURE(step,counts[0],counts[1],counts[2],counts[3],counts[4],counts[5]);
        REQUIRE(counts[0]==3);
        for (int i=1;i<6;++i) REQUIRE(counts[i]==2);
    }
    int player=-1;
    for (const auto& v:views) if (v.style==sp::court && !v.hidden) player=v.id;
    REQUIRE(w.hold(player,true,origin));
    auto players=[&](int court) {
        int n=0;
        w.views(views);
        for (const auto& v:views) if (!v.hidden && v.kind==npc::Kind::Person && v.style==court) ++n;
        return n;
    };
    for (int i=0;i<20;++i) w.update(.1f);
    CHECK(players(sp::court)==0);
    CHECK(players(sp::court_rest)==2);
    CHECK(players(sp::court+1)==2);
    REQUIRE(w.hold(player,false));
    for (int i=0;i<120;++i) w.update(.1f);
    CHECK(players(sp::court)==2);
}
TEST_CASE("A tennis player who was frightened off leaves and comes back through the gates, not the fence", "[sports][npc][nav]") {
    struct Mesh final : npc::NavQuery {      // (as the game asks it: vk_engine/people/nav_glue.cpp StrictNav)
        vibe::nav::NavWorld w;
        Mesh() { w.start(); w.add_package("sports", VIBE_SOURCE_DIR "/levels/city/places/sports/sports.navtiles", glm::dmat4(1.0)); REQUIRE(w.wait_idle()); }
        ~Mesh() override { w.stop(); }
        uint32_t request_path(glm::vec3 a, glm::vec3 b, float r) override { const auto id = w.request_path_strict(a, b, r); w.wait_idle(); return id; }
        bool path_ready(uint32_t id, std::vector<glm::vec3>& out) override { return w.path_ready(id, out); }
        bool raycast_walkable(glm::vec3 a, glm::vec3 b) override { return w.raycast_walkable(a, b); }
        bool line_clear(glm::vec3, glm::vec3) override { return true; }
        bool meshed(glm::vec3 p) override { return w.meshed(p); }
        void cover_candidates(glm::vec3, float, std::vector<npc::CoverPoint>&) override {}
    } mesh;
    npc::World w;
    const std::string file = VIBE_SOURCE_DIR "/levels/city/places/sports/sports.nav";
    REQUIRE(w.load_site_text("node a 300 0 0\nnode b 310 0 0\nlink a b\n", glm::vec3(0)));
    REQUIRE(w.add_site(file, glm::vec3(0)));
    w.set_ground([](float, float) { return 0.f; }, [](float, float) { return true; });
    w.set_nav(&mesh);
    REQUIRE(w.nav_site(file, true));
    w.set_time_of_day(14.f);
    w.populate(10, 0);
    w.set_eyes({ glm::vec3(29, 1, -27) });
    // the fences round the three courts (tools/sports/make_club.py): both ends, both sides with a gate at the net and one at each corner
    auto crossed = [](glm::vec3 a, glm::vec3 b) {
        for (float x : { 8.f, 29.f, 50.f }) {
            for (float s : { -1.f, 1.f }) {
                const float z = -27.f + s * 17.98f, side = x + s * 8.98f;
                if ((a.z - z) * (b.z - z) < 0) { const float q = a.x + (b.x - a.x) * (z - a.z) / (b.z - a.z); if (std::abs(q - x) < 9.f) return true; }
                if ((a.x - side) * (b.x - side) < 0) { const float q = a.z + (b.z - a.z) * (side - a.x) / (b.x - a.x); if (std::abs(std::abs(q + 27.f) - 10.15f) < 7.85f) return true; }
            }
        }
        return false;
    };
    std::vector<npc::View> v, was;
    for (int i = 0; i < 40; ++i) w.update(.05f);
    w.views(was);
    std::vector<uint16_t> players;
    for (const auto& p : was) if (p.kind == npc::Kind::Person && !p.hidden && sp::tennis(p.style)) players.push_back(p.id);
    REQUIRE(players.size() == 6);
    w.threat({ glm::vec3(29, 1.5f, -27), npc::crowd::kShotDb, npc::ThreatKind::Shot });
    int ran = 0, back = 0;
    float farthest = 0;
    for (int i = 0; i < 6000 && (i < 200 || back < 6); ++i) {
        w.update(.05f);
        w.views(v);
        back = 0;
        for (auto id : players) {
            const auto &a = was[id], &b = v[id];
            CAPTURE(i, id, a.pos.x, a.pos.z, b.pos.x, b.pos.z);
            if (glm::distance(a.pos, b.pos) < 1.f) REQUIRE_FALSE(crossed(a.pos, b.pos));
            else FAIL_CHECK("jumped");
            ran += i == 100 && !sp::tennis(b.style);
            back += sp::tennis(b.style);
            farthest = std::max(farthest, glm::distance(b.pos, glm::vec3(29, 0, -27)));
        }
        was = v;
    }
    CAPTURE(farthest);
    CHECK(ran >= 4);
    CHECK(back == 6);
}

TEST_CASE("Adding West Court teams preserves older town histories and compatible stays", "[sports][town]") {
    npc::town::Population before,after;
    before.init(29,2100,3);
    before.minute=420;
    before.history[1306].friend_id=402;
    before.history[1306].meetings=3;
    before.continuity.stays[26]={1306,1,3,7,9,0,3,true,1,2,-1,12.5f};
    before.continuity.stays[27]={27,1,3,7,9,0,3,true,1,2,-1,12.5f};
    after.init(29,2100,3);
    REQUIRE(after.restore(before.encode()));
    CHECK(after.history[1306].friend_id==402);
    CHECK(after.history[1306].meetings==3);
    CHECK_FALSE(after.continuity.stays.contains(26));
    CHECK(after.continuity.stays.contains(27));
}

TEST_CASE("Both matches share a complete football sound bank and leave gaps between calls", "[sports][football]") {
    namespace fa=vibe::football_audio;
    fa::Pitch pitch;
    int total=0;
    for (int i=0;i<fa::Count;++i) {
        const auto group=fa::clips[i];
        REQUIRE(group.first==total);
        for (int k=0;k<group.count;++k,++total) {
            CAPTURE(total);
            std::ifstream wav(std::string(VIBE_SOURCE_DIR "/assets/sounds/football/")+
                (total<10?"0":"")+std::to_string(total)+".wav",std::ios::binary);
            char header[12]{};
            REQUIRE(wav.read(header,sizeof(header)).good());
            CHECK(std::memcmp(header,"RIFF",4)==0);
            CHECK(std::memcmp(header+8,"WAVE",4)==0);
        }
    }
    CHECK(total==fa::files);
    CHECK(total>=50);
    fa::Calls calls;
    int a=pitch.pick(fa::Praise,true);
    int b=pitch.pick(fa::Warn,false);
    CHECK(calls.accept(a));
    CHECK_FALSE(calls.accept(b));
    calls.advance(2.f);
    CHECK_FALSE(calls.accept(a));
    CHECK(calls.accept(b));
    calls.advance(13.f);
    CHECK(calls.accept(a));
}

TEST_CASE("West Court sounds use one ball per pitch and follow live player contacts", "[sports][football]") {
    namespace fa=vibe::football_audio;
    namespace fb=vibe::npc::football;
    auto male=[](const auto&){ return false; };
    for (bool small:{false,true}) {
        const auto field=small?fb::training:fb::pitch;
        const glm::vec3 centre(1562,66.216f,small?4151.5f:4084.f);
        fb::Match match(0,field,centre,1771);
        std::vector<npc::View> views(match.side*2);
        fa::Pitch sounds;
        int events[fa::Count]{};
        auto hear=[&](fa::Event e) {
            ++events[e.cue];
            const auto group=fa::clips[e.cue];
            CHECK(e.file>=group.first);
            CHECK(e.file<group.first+group.count);
            CHECK(glm::distance(centre,e.at)<65.f);
        };
        for (int step=0;step<3600;++step) {
            match.step(1.f/60); match.step(1.f/60);
            for (int i=0;i<2*match.side;++i) {
                const auto& p=match.players[i];
                auto& v=views[i]; v.id=uint16_t(i); v.kind=npc::Kind::Person;
                v.pos=match.world(p.pos); v.aim=match.world(match.ball,match.height);
                v.speed=glm::length(p.vel); v.act_t=p.cue(); v.style=field;
                v.seat=uint8_t(i/match.side+(i%match.side==0?2:0));
            }
            sounds.tick(1.f/30,centre,centre,small,views,male,hear);
        }
        CAPTURE(small,match.passes,match.shots,events[fa::Pass],events[fa::Shot]);
        CHECK(events[fa::Pass]>0);
        CHECK(events[fa::Pass]<=match.passes+1);
        CHECK(events[fa::Shot]>0);
        CHECK(events[fa::Shot]<=match.shots+1);
        CHECK(events[fa::Touch]>0);
        CHECK(events[fa::Goal]==match.goals[0]+match.goals[1]);
        CHECK(events[fa::Bed]>=11);
        CHECK(events[fa::Offer]+events[fa::Warn]+events[fa::Praise]>10);
        auto silent=[](fa::Event){ FAIL("absent or out-of-range match made sound"); };
        sounds.tick(.1f,centre+glm::vec3(200,0,0),centre,small,views,male,silent);
        sounds.tick(.1f,centre,centre,!small,views,male,silent);
        for(auto& v:views) v.act_t=float(fb::Move::Rest);
        sounds.tick(.1f,centre,centre,small,views,male,silent);
        CHECK_FALSE(sounds.awake);
    }
}

TEST_CASE("West Court football teams build attacks, win possession and finish", "[sports][football]") {
    namespace fb=vibe::npc::football;
    for (auto style:{fb::pitch,fb::training}) {
        fb::Match m(0,style,{1562,66.216f,4084},97);
        bool has_ball[2]{},keep[2]{},passed=false;
        float worst=0,stuck=0,top=0;
        int previous=-1;
        for (int tick=0;tick<6000;++tick) {
            auto old=m.players;
            int player=m.owner;
            m.step(.05f);
            if (m.owner>=0) {
                has_ball[m.owner/m.side]=true;
                if (previous>=0 && m.owner!=previous && m.owner/m.side==previous/m.side) passed=true;
                previous=m.owner;
            }
            if (m.owner>=0 && m.owner==player) stuck+=.05f; else stuck=0;
            worst=std::max(worst,stuck);
            for (int i=0;i<2*m.side;++i) {
                const auto& p=m.players[i];
                if (std::abs(p.pos.x)>m.width || std::abs(p.pos.y)>m.length ||
                    !std::isfinite(p.pos.x+p.pos.y+m.yaw(i)+p.cue())) FAIL("Invalid player");
                top=std::max(top,glm::distance(p.pos,old[i].pos));
                if (i%m.side==0 && (p.move==fb::Move::DiveLeft || p.move==fb::Move::DiveRight)) keep[i/m.side]=true;
            }
            if (!(m.height>=fb::radius && m.height<8.f && glm::length(m.ball)<m.length*1.5f)) FAIL("Invalid ball");
        }
        CAPTURE(int(style),m.passes,m.shots,m.saves,m.interceptions,m.goals[0],m.goals[1],worst,top);
        CHECK((has_ball[0] && has_ball[1]));
        CHECK(passed);
        CHECK(m.passes>12);
        CHECK(m.interceptions>3);
        CHECK(m.shots>2);
        CHECK(m.interceptions<m.passes);
        CHECK(m.shots*2<m.passes); // no loop of saves and point-blank interceptions
        CHECK((keep[0] || keep[1]));
        CHECK(m.goals[0]+m.goals[1]>0);
        CHECK(worst<5.f);
        CHECK(top<.34f);
    }
}

TEST_CASE("West Court judges the ball at the line and protects the restart", "[sports][football]") {
    namespace fb=vibe::npc::football;
    for (bool high:{true,false}) {
        fb::Match m(0,fb::pitch,{},15);
        m.last=m.owner;
        m.owner=-1;
        m.ball={0,m.length-.1f};
        m.velocity={0,20};
        m.height=m.bar-fb::radius+(high?.05f:-.05f);
        m.vz=high?-4.f:4.f;
        m.step(.05f);
        REQUIRE(m.restart>0);
        CHECK(m.goals[0]==(high?0:1));
        CHECK(m.restart_team==1);
        while (m.restart>0) m.step(.05f);
        if (m.owner<0) {
            REQUIRE(m.receiver>=m.side);
            m.players[1].pos=m.ball;
            for (int i=0;i<200 && m.owner<0;++i) m.step(.05f);
        }
        REQUIRE(m.owner>=m.side);
    }
}

TEST_CASE("Football has real streamed players, a shared ball and live multiplayer cues", "[sports][football]") {
    namespace fb=vibe::npc::football;
    namespace net=vibe::server;
    npc::World w,standby;
    glm::vec3 origin{1606,66.2f,4096};
    for (auto* site:{&w,&standby}) {
        REQUIRE(site->load_site_text("node a 0 0 0\nnode b 10 0 0\nlink a b\n",glm::vec3(0)));
        REQUIRE(site->add_site(VIBE_SOURCE_DIR "/levels/city/places/sports/sports.nav",origin));
        site->set_ground([](float,float){return 66.2f;},[](float,float){return true;});
        site->set_time_of_day(14.f);
        site->populate(10,0);
        site->set_eyes({origin});
    }
    std::vector<npc::View> views;
    for (int i=0;i<36;++i) w.update(.1f);
    w.views(views);
    int target=-1;
    for (int style:{fb::pitch,fb::training}) {
        int team[4]{};
        glm::vec3 ball{};
        for (const auto& v:views) if (!v.hidden && v.kind==npc::Kind::Person && v.style==style) {
            if (ball.y>0) CHECK(glm::distance(v.aim,ball)<.002f);
            ball=v.aim;
            if (style==fb::training && v.seat==0) target=v.id;
            REQUIRE(v.seat<4);
            ++team[v.seat];
            CHECK(std::abs(v.pos.y-66.216f)<.01f);
            net::Ent e;
            net::pack_view(v,e);
            net::Shown s;
            s.cls=net::Cls::View; s.id=e.id; s.has_dyn=true; s.pos=e.pos; s.yaw=e.yaw;
            s.slow_n=e.slow_n; std::memcpy(s.slow,e.slow,net::kSlowMax);
            s.slow_tick=e.slow_tick;
            npc::View r;
            REQUIRE(net::unpack_view(s,r));
            CHECK(r.seat==v.seat);
            CHECK(r.style==style);
            CHECK(fb::action(v.act_t)==fb::action(r.act_t));
            CHECK(glm::distance(v.aim,r.aim)<.01f);
        }
        int n=style==fb::pitch?10:4;
        CHECK(team[0]==n); CHECK(team[1]==n);
        CHECK(team[2]==1); CHECK(team[3]==1);
    }
    REQUIRE(target>=0);
    standby.show({});
    REQUIRE(standby.resume_authority(w.save_handoff()));
    REQUIRE(w.step_count()==standby.step_count());
    for (int i=0;i<20;++i) {
        w.update(.1f);
        standby.update(.1f);
        for (auto& v:w.state()) if (v.kind==npc::Kind::Person && fb::playing(v.style)) {
            const auto& copy=standby.state()[v.id];
            CHECK(glm::distance(v.pos,copy.pos)<.002f);
            CHECK(glm::distance(v.aim,copy.aim)<.002f);
            CHECK(v.act_t==copy.act_t);
        }
    }
    REQUIRE(w.hold(target,true,origin));
    for (int i=0;i<10;++i) w.update(.1f);
    w.views(views);
    CHECK(views[target].style==fb::training);
    CHECK(fb::action(views[target].act_t)==fb::Move::Rest);
    REQUIRE(w.hold(target,false));
    for (int i=0;i<20;++i) w.update(.1f);
    w.views(views);
    CHECK(views[target].style==fb::training);
    CHECK(fb::action(views[target].act_t)!=fb::Move::Rest);
    w.set_eyes({glm::vec3(0)});
    for (int i=0;i<30;++i) w.update(.1f);
    w.views(views);
    CHECK(views[target].hidden);
}


TEST_CASE("West Court and roadside dining rooms still fill with island traffic and every site loaded", "[sports][npc][cafes]") {
    npc::World w;
    w.configure_town("",{},0);
    const std::string root=VIBE_SOURCE_DIR "/levels/city/";
    REQUIRE(w.load_site(root+"places/service_station/gasstation.nav",glm::vec3(0)));
    int index=0;
    for (auto file:{"office/office.nav","launch_site/site.nav","launch_gate/gate.nav","airfield/airfield.nav",
                   "quarry/quarry.nav","works_depot/depot.nav","shoreside/shoreside.nav","beach/beach.nav",
                   "power_station/station.nav","spotting/spotting.nav","mall/mall.nav","harbor/harbor.nav",
                   "quayside/quayside.nav","hospital/people.nav"}) {
        INFO(file);
        REQUIRE(w.add_site(root+"places/"+file,glm::vec3(1000.f*++index,0,0)));
    }
    REQUIRE(w.add_site(VIBE_SOURCE_DIR "/assets/police/station_people.nav",{15000,0,0}));
    REQUIRE(w.add_site(root+"places/gallery/gallery.nav",{16000,0,0}));
    REQUIRE(w.add_site(root+"places/recycling/recycling.nav",{17000,0,0}));
    REQUIRE(w.add_site(root+"places/gannet/gannet.nav",{18000,0,0}));
    const glm::vec3 club(1606,66.2f,4096);
    REQUIRE(w.add_site(root+"places/sports/sports.nav",club));
    const std::vector<glm::vec3> cafes{{-1827,56,175},{1188,61.07f,-2222},{2029,33.92f,4810}};
    size_t site=0;
    for (std::string id:{"poppy_cafe","pine_ember","tide_club"})
        REQUIRE(w.add_site(root+"places/"+id+"/"+id+".nav",cafes[site++]));
    const glm::vec3 pier(-2507,300.2f,5048);
    REQUIRE(w.add_site(root+"places/bruna_anglers/bruna_anglers.nav",pier));
    REQUIRE(w.add_site(root+"places/russet_point/russet_point.nav",{19000,0,0}));
    npc::Road road;
    road.length=12000.f;
    road.at=[](float s,glm::vec3& p,glm::vec2& d) {
        p={s,0,0}; d={1,0}; return true;
    };
    w.set_road(road);
    npc::station::Setup station;
    station.plan.ok=true;
    station.cars=10;
    station.plan.bays.resize(station.cars);
    w.set_police_station(station);
    w.set_run_path({{0,0,5},{1200,0,5}});
    w.set_ground([](float,float){return 66.2f;},[](float,float){return true;});
    std::vector<glm::vec3> stops{{100,0,0},{500,0,0},{900,0,0},{2000,0,0}};
    w.set_bus(stops,stops,3);
    npc::BeachCarSetup beach;
    beach.length=70;
    beach.way_in={{-30,0,0},{0,0,0}};
    beach.way_out={{0,0,0},{30,0,0}};
    for (int i=0;i<12;++i) beach.bays.emplace_back(5,0,-12-4*i,0);
    w.set_beach_cars(beach);
    w.populate(20261124u);
    w.set_eyes({club});
    for (int i=0;i<20;++i) w.update(.1f);
    int active=0;
    for (const auto& v:w.state())
        if (!v.hidden && v.kind==npc::Kind::Person && sp::active(v.style)) ++active;
    CAPTURE(w.agent_count());
    CHECK(active==13);
    int football=0;
    for (const auto& v:w.state())
        if (!v.hidden && v.kind==npc::Kind::Person && npc::football::playing(v.style)) ++football;
    CHECK(football==32);
    CHECK(w.agent_count()<npc::kMaxAgents);
    w.set_eyes({pier});
    for (int i=0;i<20;++i) w.update(.1f);
    int anglers=0;
    for (const auto& v:w.state())
        if (!v.hidden && v.kind==npc::Kind::Person && sp::fishing(v.style)) ++anglers;
    REQUIRE(anglers==2);
    // One guest in some thirty runs is at the till or the shelf instead of the table at this moment. Which run is chance, and moves
    // with every site's file (2026-12-26: about 80 seeds each with the station's old and new shop, 7 and 1 of them had one).
    int guests_seated=0;
    for (auto cafe:cafes) {
        CAPTURE(cafe.x);
        w.set_eyes({cafe});
        for (int i=0;i<20;++i) w.update(.1f);
        int people=0, seated=0;
        for (const auto& v:w.state()) {
            if (v.hidden || v.kind!=npc::Kind::Person || glm::distance(v.pos,cafe)>10.f) continue;
            ++people;
            if (v.pose==npc::Pose::Sit) ++seated;
        }
        CHECK(people==4); // A pair of diners, one clerk and one waiter.
        CHECK(seated>=1); CHECK(seated<=2);
        guests_seated+=seated;
    }
    CHECK(guests_seated>=5);
}
} // namespace
