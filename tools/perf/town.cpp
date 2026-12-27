// Run from the repository root. Supply the GLM include directory.
// c++ -O2 -std=c++20 -DGLM_ENABLE_EXPERIMENTAL -Isrc -I"$GLM" tools/perf/town.cpp src/npc/{town,housing,daily_life,community}.cpp -o build/bench-town
// Timings exclude file I/O. Check that each restored world encodes byte-for-byte.
#include "npc/town.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
using namespace vibe::npc::town;
using Clock=std::chrono::steady_clock;
int main(){
    for(int count:{1300,100000}) {
        Population p;
        p.init(42,count,16);
        if(count==1300){p.housing=read_housing("levels/city/places/shoreside");p.housing.shoreZone=2;p.assign_homes({});}
        p.minute=23*60;
        for(int i=0;i<count;++i) p.settle(i,p.minute);
        const int n=count==1300?100:4;
        auto start=Clock::now();
        std::string data;
        for(int i=0;i<n;++i) data=p.encode();
        auto end=Clock::now();
        printf("%d: %.3f ms encode, %zu bytes, History %zu bytes\n",count,std::chrono::duration<double,std::milli>(end-start).count()/n,data.size(),sizeof(History));
        Population restored; restored.init(42,count,16);
        start=Clock::now();
        for(int i=0;i<n;++i) if(!restored.restore(data)) abort();
        end=Clock::now();
        printf("%d: %.3f ms restore\n",count,std::chrono::duration<double,std::milli>(end-start).count()/n);
        if(restored.encode()!=data) abort();

        // Simulate ten-minute background updates over a day, including
        // changes to routines and settlement of crossed deadlines.
        start=Clock::now();
        for(int tick=0;tick<144;++tick) {
            const float hour=tick/6.f;
            do { p.advance(hour,.8f); } while(p.cursor);
        }
        end=Clock::now();
        uint32_t checksum=0;
        for(auto r:p.routine) checksum=checksum*31+unsigned(r);
        for(unsigned char c:p.encode()) checksum=checksum*31+c;
        printf("%d: %.3f ms/sweep, checksum %u\n",count,
            std::chrono::duration<double,std::milli>(end-start).count()/144,checksum);
    }
    Windows w; std::array<bool,kFlats> o{}; o.fill(true);
    auto start=Clock::now();
    for(int i=0;i<100000;++i)w.update(20,o,42);
    printf("lights: %.3f us/tick, %d flats\n",std::chrono::duration<double,std::micro>(Clock::now()-start).count()/100000,w.count);
    start=Clock::now();
    uint32_t checksum=0;
    for(int tick=0;tick<100000;++tick) {
        if(tick%20==0) o[(tick/20)%kFlats]=!o[(tick/20)%kFlats];
        w.update(20.f+tick/60000.f,o,42);
        checksum=checksum*31+w.count;
    }
    printf("changing occupancy: %.3f us/tick, checksum %u\n",
        std::chrono::duration<double,std::micro>(Clock::now()-start).count()/100000,checksum);
}
