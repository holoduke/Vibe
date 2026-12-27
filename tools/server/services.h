#pragma once
#include "engine/service_sites.h"
#include "engine/tower_access.h"
#include "engine/world_places.h"
#include "engine/airfield.h"
#include "engine/vk_engine/server_world.h"
#include "engine/net/net.h"
#include <fstream>
#include <memory>

namespace vibe::server {
class Services {
    npc::Medic medic;
    npc::Quarry quarry;
    npc::Works works;
    npc::TaxiNet apron;
    std::unique_ptr<npc::TaxiSim> taxi;
    bool hospital=false,mine=false,depot=false;
    int tick=0;
    static float ground(float x,float z) { return world_ground_height(x,z,20.9f,9); }
    template<class Fleet>
    static void send(net::Session& net,Fleet& fleet,int tag) {
        std::vector<uint8_t> bytes;
        std::vector<glm::vec3> positions;
        std::vector<typename Fleet::Unit> units;
        fleet.serialize(bytes);
        fleet.units(units);
        if constexpr(std::is_same_v<Fleet,npc::Works>) {
            for(auto& u:units) for(auto& c:u.car) positions.push_back(c.pos);
            std::vector<npc::Works::Tow> tows;
            fleet.tows(tows);
            for(auto& t:tows) positions.push_back(t.car.pos);
        } else for(auto& u:units) positions.push_back(u.pos);
        srv_send_fleet(net,tag,bytes,positions,600);
    }
public:
    Services() {
        const auto& home=places::home();
        srv().set_ground(ground);
        npc::shark::Sea sea{};
        sea.top=[](void*,float,float){return 20.9f;};
        sea.bed=[](void*,float x,float z){return ground(x,z);};
        srv().set_sea(sea,true);
        npc::MedicSite ward;
        std::string line;
        std::ifstream hospitalFile("levels/city/places/hospital/hospital.col");
        auto base=home.origin("hospital",{kHospitalX,kTowerH,kHospitalZ});
        while(std::getline(hospitalFile,line)) service_sites::hospital_line(ward,line.c_str(),base);
        if(highway::tower_road_line()>=0) tower::add_ambulance_access(ward,{kTowerX,kTowerH,kTowerZ});
        if((hospital=medic.set_site(ward))) {
            medic.set_ground(ground);
            medic.set_roads(service_sites::roads(nullptr,nullptr,true));
            medic.populate();
            srv().attach(&medic);
        }
        if(highway::quarry_road_line()>=0) {
            auto yard=service_sites::quarry_site([](float x,float z){return glm::vec3(x,ground(x,z),z);});
            auto lines=service_sites::roads(&yard);
            if((mine=quarry.set_site(yard))) {
                quarry.set_ground(ground);
                quarry.set_roads(lines);
                quarry.populate(0x5A11Du);
                srv().attach(&quarry);
            }
        }
        int road=highway::depot_road_line();
        if(road>=0) {
            npc::WorksSite yard;
            auto at=home.origin("works_depot",{works_depot::kOriginX,works_depot::kOriginY,works_depot::kOriginZ});
            std::ifstream file("levels/city/places/works_depot/depot.col");
            while(std::getline(file,line)) {
                glm::vec3 p; float yaw;
                if(std::sscanf(line.c_str(),"bay %f %f %f %f",&p.x,&p.y,&p.z,&yaw)==4)
                    yard.bays.emplace_back(at+p,yaw);
                else if(std::sscanf(line.c_str(),"gate %f %f %f",&p.x,&p.y,&p.z)==3) yard.gate=at+p;
            }
            service_sites::depot(yard,at,road,ground);
            if((depot=works.set_site(yard))) {
                works.set_ground(ground);
                works.set_roads(service_sites::roads());
                works.populate();
                srv().attach(&works);
            }
        }
        auto air=home.origin("airfield",{airfield::kOriginX,0,airfield::kOriginZ});
        if(apron.load("levels/city/airfield/taxi.net",{air.x,air.z}) && apron.check().empty()) {
            taxi=std::make_unique<npc::TaxiSim>(apron);
            taxi->set_ground([](float x,float){return airfield::level(x)+airfield::kPaveTop;});
            taxi->populate(0x7A21u,3);
            srv().attach(taxi.get());
        }
        std::printf("[server] fleets hospital=%d quarry=%d works=%d taxi=%d\n",hospital,mine,depot,int(taxi!=nullptr));
    }
    // What the roads' traffic keeps behind and goes round: the fleets' vehicles and the cones on or beside a road (the game's own list:
    // vehicles/car_crash.cpp npc_feed_obstacles). Every step, before the server's.
    void obstacles() const {
        std::vector<npc::Obstacle> out;
        const auto put=[&](uint32_t id,glm::vec3 at,float yaw,float speed,float hw,float hl) {
            if(highway::distance(at.x,at.z)>20.f) return;
            npc::Obstacle o;
            o.id=id; o.pos=at; o.yaw=yaw; o.half_w=hw; o.half_l=hl;
            o.vel=glm::vec3(std::sin(yaw),0,-std::cos(yaw))*speed;
            out.push_back(o);
        };
        if(hospital) {
            std::vector<npc::Medic::Unit> units; medic.units(units);
            for(size_t i=0;i<units.size();++i) put(60000u+uint32_t(i),units[i].pos,units[i].yaw,units[i].speed,1.02f,2.70f);
        }
        if(mine) {
            std::vector<npc::Quarry::Unit> units; quarry.units(units);
            for(size_t i=0;i<units.size();++i) put(61000u+uint32_t(i),units[i].pos,units[i].yaw,units[i].speed,1.02f,3.20f);
        }
        if(depot) {
            static constexpr float hl[3]={3.20f,2.25f,2.70f}, hw[3]={1.02f,.92f,1.02f};
            std::vector<npc::Works::Unit> units; works.units(units);
            for(size_t t=0;t<units.size();++t) {
                for(int v=0;v<npc::Works::kVehicles;++v) if(const auto& c=units[t].car[v]; !c.gone) put(62000u+uint32_t(t*4+size_t(v)),c.pos,c.yaw,c.speed,hw[v],hl[v]);
                for(int k=0;k<npc::Works::kCones;++k) if(units[t].cones&(1u<<k)) put(62100u+uint32_t(t*16+size_t(k)),units[t].cone[k],0,0,.25f,.25f);
            }
        }
        srv().set_obstacles(std::move(out));
    }
    void casualty(glm::vec3 at) {
        if(hospital) medic.report(at,npc::Medic::CaseKind::Dead);
    }
    void crater(glm::vec3 at,float size) {
        if(!depot || size<=0) return;
        float distance=0;
        if(works.roads().nearest(at,&distance)>=0 && distance<=6.f+size)
            works.report(at,size*1.15f,1);
    }
    void publish(net::Session& net) {
        if(tick%5==0) {
            if(hospital) send(net,medic,0);
            if(mine) send(net,quarry,1);
            if(depot) send(net,works,3);
        }
        if(taxi && tick%2==0) {
            std::vector<uint8_t> bytes;
            std::vector<glm::vec3> where;
            taxi->serialize(bytes);
            for(auto& p:taxi->planes()) where.push_back(p.pos);
            srv_send_fleet(net,2,bytes,where,800);
        }
        tick=(tick+1)%10;
        for(auto& b:srv().take_bites()) {
            net::Event hit{};
            hit.kind=net::Event::Hit;
            hit.from=hit.to=b.player;
            hit.v=std::clamp(b.damage,1.f,net::kMaxHitDamage);
            for(int i=0;i<3;++i) hit.a[i]=b.at[i];
            hit.b[1]=1;
            net.send_event(hit);
        }
    }
};
}
