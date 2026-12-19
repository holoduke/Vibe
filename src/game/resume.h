#pragma once
#include "game/inventory.h"
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>

namespace vibe::game {
// A safe stop, never a physics-engine dump. The vehicle index distinguishes
// cars sharing one model, and the model key guards against a reordered fleet.
struct Resume {
    float health=100;
    int slot=-1;
    uint32_t model=0;
    float x=0, y=0, z=0, yaw=0;
    bool driving=false;
    long long cash=-1;
    Inventory inventory;
    static uint32_t key(std::string_view name) {
        uint32_t result=2166136261u;
        for (unsigned char ch:name) result=(result^ch)*16777619u;
        return result;
    }
    bool valid() const {
        return !(inventory.taken & ~Inventory::stands) && cash>=-1 && cash<=1000000000000LL && health>0 && health<=100 && slot>=-1 && slot<65536 &&
            (slot>=0 ? model!=0 : !driving) && std::abs(x)<1000000 && std::abs(z)<1000000 &&
            std::abs(y)<100000 && std::abs(yaw)<=3.142f;
    }
    void write(std::ostream& out) const {
        if (!valid()) return;
        out<<"resume_v1 = "<<std::setprecision(9)<<health<<' '<<slot<<' '<<model<<' '
           <<x<<' '<<y<<' '<<z<<' '<<yaw<<' '<<driving<<' '<<cash<<' '<<!inventory.starter<<' '<<inventory.taken<<'\n';
    }
    static Resume read(std::istream& in) {
        std::string line;
        while (std::getline(in,line)) {
            constexpr std::string_view prefix="resume_v1 = ";
            if (!line.starts_with(prefix)) continue;
            std::istringstream s(line.substr(prefix.size()));
            Resume a;
            if (!(s>>a.health>>a.slot>>a.model>>a.x>>a.y>>a.z>>a.yaw>>a.driving)) break;
            if (!(s>>std::ws).eof() && !(s>>a.cash)) break;
            // Older saves end after driving or cash and have starter equipment.
            bool lost_kit = false;
            if (!(s>>std::ws).eof() && !(s>>lost_kit)) break;
            a.inventory.starter = !lost_kit;
            if (!(s>>std::ws).eof() && !(s>>a.inventory.taken)) break;
            if ((s>>std::ws).eof() && a.valid()) return a;
            break;
        }
        return {};
    }
    static Resume load(const char* path) {
        std::ifstream in(path);
        return read(in);
    }
};
}
