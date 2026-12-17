#include <catch2/catch_test_macros.hpp>
#include "engine/net/player_interest.h"
#include "server/views.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <memory>
#include <vector>

namespace {
using namespace vibe::net;

PlayerRoster crowd(int count, int tick = 0) {
    PlayerRoster roster;
    for (int i=count; i>=1; --i) {
        PackedState s{};
        s.p[0] = float(i) + tick*.05f;
        s.p[2] = 3.f;
        s.v[0] = 1.5f;
        if (i==count-1) { s.p[0]=1.f+tick*.05f; s.p[2]=-240.f; }
        if (i==1 || i==count) s.ride_key=17;
        PsView eye;
        eye.known=true;
        eye.ride_key=s.ride_key;
        std::copy_n(s.p,3,eye.p);
        std::copy_n(s.v,3,eye.v);
        roster.add({uint32_t(i),uint32_t(1000+tick*33),s},eye);
    }
    roster.finish();
    return roster;
}

TEST_CASE("Every viewer gets the full roster without self or duplicate slots", "[netint][interest]") {
    static_assert(kMaxPlayers>=200);
    for (int count : {2,17,18,24,80,kMaxPlayers}) {
        auto list=crowd(count);
        bool valid=true;
        for (int me=1; me<=count; ++me) {
            PlayerInterest link;
            PlayerInterest::Selection out;
            int last[kMaxPlayers+1]{};
            for (int tick=1; tick<=24; ++tick) {
                link.select(list,me,out);
                valid &= out.count==std::min(count-1,kPsSlots);
                for (int i=0; i<out.count; ++i) {
                    const auto id=out.subjects[i].id;
                    if (!id || id>uint32_t(count) || id==uint32_t(me) || last[id]==tick) { valid=false; break; }
                    last[id]=tick;
                }
                if (me==1 && count>2) valid &= last[count]==tick && last[count-1]==tick;
            }
            for (int j=1; j<=count; ++j) valid &= (j==me || last[j]>0);
        }
        CAPTURE(count);
        REQUIRE(valid);
    }
}

TEST_CASE("Full player stream survives packet and ack loss, sequence wrap and reconnects", "[netint][interest]") {
    PlayerInterest link;
    PlayerInterest::Selection sel;
    auto tx=std::make_unique<PlayerFeed>();
    auto rx=std::make_unique<PlayerRx>();
    std::vector<uint8_t> bytes;
    std::vector<PlayerRx::Got> got;
    std::vector<uint32_t> alive;
    uint32_t last[kMaxPlayers+1]{};
    size_t largest=0;
    int seen=0;
    for (int tick=1; tick<=760; ++tick) {
        const int count=(tick>300 && tick<=350) ? 9 : kMaxPlayers;
        const auto list=crowd(count,tick);
        link.select(list,1,sel);
        uint32_t now=1000+33*tick;
        if (!tx->build(now,now,sel.eye,sel.subjects,sel.count,false,0,bytes)) continue;
        largest=std::max(largest,bytes.size());
        if (tick%11==0) continue;
        REQUIRE(rx->read(bytes.data(),bytes.size(),now,got,alive));
        if (tick%7!=0) tx->acked(rx->ack());
        for (auto id:alive) {
            REQUIRE(id>1);
            REQUIRE(id<=uint32_t(count));
            if (!last[id]) ++seen;
            last[id]=tick;
        }
        if (tick==260 || tick==760) {
            REQUIRE(seen==kMaxPlayers-1);
            for (int id=2; id<=kMaxPlayers; ++id) REQUIRE(tick-int(last[id])<60);
        }
    }
    REQUIRE(largest+8<1200);
    std::printf("[interest] %d players, max %zu B of player data, %.1f kB/s per viewer\n",
                kMaxPlayers,largest,double(tx->stats().bytes)*.030/760.);
}
TEST_CASE("A walking greeting reaches clients with the correct partner and time", "[netint][npc][interest]") {
    using namespace vibe;
    using namespace npc::town;
    REQUIRE(face_to_face(0,0,-3,0,3.14159f));
    REQUIRE_FALSE(face_to_face(0,0,-3,0,0));
    REQUIRE_FALSE(face_to_face(0,2,-3,0,3.14159f));
    Passing nod{27,10.f};
    REQUIRE(nod.active(10.3f));
    REQUIRE_FALSE(nod.active(12.f));
    REQUIRE_FALSE(nod.ready(20.f));
    REQUIRE(nod.ready(33.f));
    npc::View a{}, b{};
    a.kind=npc::Kind::Person; a.pose=npc::Pose::Walk; a.id=8; a.hidden=false;
    a.civic.resident=1551; a.civic.partner=27; a.civic.reaction=Reaction::Greet;
    a.civic.reputation=-2; a.civic.phase=.5f;
    server::Ent e;
    server::pack_view(a,e);
    server::Shown s{};
    s.cls=e.cls; s.id=e.id; s.slow_n=e.slow_n; s.slow_tick=e.slow_tick; s.slow_age=.125f;
    std::copy_n(e.slow,e.slow_n,s.slow);
    REQUIRE(server::unpack_view(s,b));
    REQUIRE(b.civic.partner==27);
    REQUIRE(b.civic.resident==1551);
    REQUIRE(b.civic.reaction==Reaction::Greet);
    REQUIRE(b.civic.reputation==-2);
    REQUIRE(b.civic.phase==.625f);
    s.slow[11]=255;
    REQUIRE_FALSE(server::unpack_view(s,b));
    a.act=npc::Act::SitDown; a.aim={1,2,3};
    server::pack_view(a,e);
    REQUIRE_FALSE(e.slow[0]&0x40);
    std::copy_n(e.slow,e.slow_n,s.slow);
    REQUIRE(server::unpack_view(s,b));
    REQUIRE(b.aim==a.aim);
}
} // namespace
