#include "engine/town_voice.h"
#include "engine/world_sound.h"
#include "engine/log.h"
#include "game/island_dialogue.h"
#include <cstdlib>
#include <algorithm>
#include <atomic>
#include <cmath>
#include "game/dialog.h"
#include <array>
#include <chrono>
#include <future>
#include <string>
#include <vector>
#if defined(_WIN32) && defined(_MSC_VER)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sapi.h>
#include <wrl/client.h>
#pragma comment(lib,"sapi.lib")
#pragma comment(lib,"ole32.lib")
#endif

namespace vibe::town_voice {
static constexpr const char* lines[]{
    "", "Tell me about this place.", "Happy to. What do you want to know?",
    "Coffee before we go?", "Yes, and something sweet this time.",
    "Shall we take the long way back?", "Let's go past the water.",
    "Look at the colour of the sky.", "Give it a minute. It gets even better.",
    "Think this rain will pass?", "I'll wait here until it does.",
    "My hands are freezing.", "Come on, let's find somewhere warm.",
    "That queue wasn't there a minute ago.", "I'll save you a place.",
    "There you are! It's been ages.", "I was just thinking about you.",
    "Hey, good to see you again!", "A little space, please.", "Hey! How's it going?",
    "I was waiting here.", "Sorry, I thought this was the other line.",
    "About earlier, I overreacted.", "It's all right. We both had a long day.",
    "Do you know the way to the castle?", "Follow the river upstream.",
    "I found it. Thanks for your help!", "I'm glad you made it.", "Oops, sorry!",
    "They ran out before I got there.", "Try again after the delivery.",
    "They had some left at the counter.", "I'll check before I head home.",
    "Can you hear the music?", "Let's go see who's playing.",
    "Back at our usual spot!", "I saved you a place.",
    // (37 ..: what two people are to each other, and what they work at - npc/lives.h, Population::small_talk)
    "Dinner at home tonight?", "Only if you let me cook.",
    "I missed you today.", "Come here, you.",
    "I had a lovely time last night.", "So did I. Same time on Friday?",
    "Did you do something to your hair?", "You noticed!",
    "Are we going to talk about it?", "Not here. Later, all right?",
    "Oh. Hi.", "Hi. Well. Take care.",
    "I didn't expect to see you here.", "Likewise. Don't let me keep you.",
    "I've nearly saved enough, you know.", "You've been saying that for weeks!",
    "I think they'll give me that promotion.", "About time. You've earned it.",
    "Do you know anybody nice for me?", "Leave it with me.",
    "I walked all the way to the castle!", "In those shoes?",
    "I practised all evening again.", "It shows. You're getting good.",
    "What a week. I need a rest.", "Then sit down for a minute.",
    "Excuse me, are you following me?"      // (npc/unease.h)
};
namespace encounter = game::encounter;
static_assert(std::size(lines) <= encounter::first);
const char* text(int id) {
    if (const auto* clip=encounter::find(id)) return clip->text;
    return id>0 && id<int(std::size(lines)) ? lines[id] : "";
}

namespace {
constexpr int rate=22050;
using Samples=std::vector<float>;
Samples generate(int id) {
    // An authored mono recording overrides offline synthesis.
    int hz=0,ch=0;
    std::vector<int16_t> pcm;
    const auto path=encounter::find(id) ? encounter::path(id) : "assets/voice/town/"+std::to_string(id)+".ogg";
    const bool decoded=AudioEngine::decode_file(path.c_str(),hz,ch,pcm) ||
        (id==1 && AudioEngine::decode_file("assets/voice/hero/ask_place.ogg",hz,ch,pcm)) ||
        (id==2 && AudioEngine::decode_file("assets/voice/nadia/place.ogg",hz,ch,pcm));
    if (decoded && hz>0 && ch>0 && pcm.size()>=size_t(ch)) {
        const size_t frames=pcm.size()/ch;
        Samples result(std::min<size_t>(frames*rate/hz,rate*4));
        for (size_t i=0;i<result.size();++i) result[i]=pcm[(i*hz/rate)*ch]/32768.f;
        return result;
    }
    if (encounter::find(id)) return {};
#if defined(_WIN32) && defined(_MSC_VER)
    // Render installed local voices into memory. No speech device, network
    // service, process launch or blocking COM work on the game thread.
    if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return {};
    struct Exit { ~Exit(){ CoUninitialize(); } } exit;
    using Microsoft::WRL::ComPtr;
    ComPtr<ISpVoice> voice;
    ComPtr<ISpStream> stream;
    ComPtr<IStream> memory;
    if (FAILED(CoCreateInstance(CLSID_SpVoice,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(voice.GetAddressOf()))) ||
        FAILED(CoCreateInstance(CLSID_SpStream,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(stream.GetAddressOf()))) ||
        FAILED(CreateStreamOnHGlobal(nullptr,TRUE,memory.GetAddressOf()))) return {};
    WAVEFORMATEX format{WAVE_FORMAT_PCM,1,rate,rate*2,2,16,0};
    if (FAILED(stream->SetBaseStream(memory.Get(),SPDFID_WaveFormatEx,&format)) ||
        FAILED(voice->SetOutput(stream.Get(),FALSE))) return {};
    const std::string line=text(id);
    std::wstring speech(line.begin(),line.end());
    voice->SetRate(id%2 ? 1 : 0);
    if (FAILED(voice->Speak(speech.c_str(),SPF_IS_NOT_XML,nullptr))) return {};
    STATSTG stat{};
    if (FAILED(memory->Stat(&stat,STATFLAG_NONAME)) || stat.cbSize.QuadPart>rate*10 ||
        FAILED(memory->Seek({},STREAM_SEEK_SET,nullptr))) return {};
    pcm.resize(size_t(stat.cbSize.QuadPart/2));
    ULONG read=0;
    if (FAILED(memory->Read(pcm.data(),ULONG(pcm.size()*2),&read))) return {};
    Samples result(read/2);
    for (size_t i=0;i<result.size();++i) result[i]=pcm[i]/32768.f;
    return result;
#else
    return {};
#endif
}
struct Channel {
    std::array<Samples,encounter::limit> clips;
    std::array<bool,encounter::limit> loaded{};
    std::future<Samples> job;
    int loading=0,current=0,view=-1;
    bool reported=false;
    uint32_t handle=0;
    const Samples* audio=nullptr;
    unsigned resident=0;
    std::atomic<size_t> cursor{0};
    static size_t read(void* data,float* out,size_t count) {
        auto& self=*static_cast<Channel*>(data);
        const auto start=self.cursor.fetch_add(count,std::memory_order_relaxed);
        for (size_t i=0;i<count;++i) {
            const size_t t=start+i;
            const size_t lead=rate/8;
            out[i]=t>=lead && t-lead<self.audio->size() ? (*self.audio)[t-lead] : 0.f;
        }
        return count;
    }
};
}
// A whistled eight-bar phrase and a handclap on the off beats. The
// audio thread owns the cursor until stream_stop completes.
struct StreetMusic {
    uint32_t cursor=0,handle=0;
    static constexpr int eighth=6300; // 105 bpm at 22050 Hz
    static size_t read(void* data,float* out,size_t count) {
        auto& self=*static_cast<StreetMusic*>(data);
        constexpr float notes[]={523.25f,659.26f,783.99f,880.f,987.77f,1046.50f};
        constexpr int melody[]={0,1,2,-1,1,3,2,-1,1,0,-1,1,2,-1,1,-1,
                                2,3,4,3,2,-1,1,0,1,2,-1,3,2,1,0,-1};
        for (size_t i=0;i<count;++i) {
            uint32_t index=self.cursor++;
            const unsigned note=index/eighth%64;
            const int key=melody[note%32];
            const float t=float(index%eighth)/eighth;
            float v=0;
            if (key>=0) {
                const float freq=notes[key]*(note>=32 ? .890899f : 1.f);
                const float phase=6.283185f*freq*t*(2.f/7.f)+.17f*std::sin(10.f*t);
                v=.22f*std::sin(phase)*std::min(1.f,t*14.f)*std::min(1.f,(1.f-t)*6.f);
            }
            if (note%4==2 && t<.24f) {
                uint32_t h=index*747796405u+2891336453u;
                h=(h^(h>>16))*277803737u;
                v+=.48f*(float(h>>24)/127.5f-1.f)*std::exp(-20.f*t);
            }
            out[i]=v;
        }
        return count;
    }
};
void performance(WorldSound* sound,glm::vec3 source,float seconds) {
    static StreetMusic music;
    if (!sound) { music.handle=0; return; }
    if (seconds<0) {
        if (music.handle) sound->stream_stop(music.handle);
        music.handle=0; return;
    }
    if (!music.handle) {
        music.cursor=uint32_t(seconds*rate);
        music.handle=sound->stream_start("street music",StreetMusic::read,&music,rate,{3.f,12000.f,24.f});
    }
    if (music.handle) sound->stream_update(music.handle,source,glm::vec3(0),.55f);
}

static Channel channel;
int encounter_line(int view) {
    return channel.view==view && encounter::find(channel.current) ? channel.current : 0;
}
glm::vec2 mouth(int line,unsigned resident,float phase) {
    if (!*text(line)) return {};
    static const auto scripts=[]{
        std::array<std::string,encounter::limit> result;
        for (size_t i=0;i<result.size();++i) result[i]=text(int(i));
        return result;
    }();
    // Phase is local to this turn. During a long pause the lips stay closed.
    float t=phase, length=line==28 ? 1.25f : 2.7f;
    float strength=1.f;
    if (channel.current==line && channel.resident==resident && channel.handle && channel.audio) {
        const size_t cursor=channel.cursor.load(std::memory_order_relaxed);
        t=float(cursor)/rate-.125f;
        length=float(channel.audio->size())/rate;
        if (encounter::find(line)) {
            // Close the jaw during the lead-in, pauses and the subtitle's trailing hold.
            if (cursor<=rate/8 || cursor-rate/8>=channel.audio->size()) return {};
            const size_t end=cursor-rate/8, begin=end-std::min(end,size_t(rate/25));
            float peak=0.f;
            for (size_t i=begin;i<end;++i) peak=std::max(peak,std::abs((*channel.audio)[i]));
            strength=std::min(1.f,peak*9.f);
        }
    } else if (encounter::find(line)) return {};
    const auto& s=scripts[line];
    const auto m=game::dialog::mouth_at(s,game::dialog::text_clock(s,t,length));
    return {strength*m.open,strength*m.wide};
}
void update(WorldSound* sound,int id,glm::vec3 mouth,unsigned resident,int view) {
    auto& c=channel;
    if (!sound) { c.handle=0; c.current=0; return; }
    if (!*text(id)) id=0;
    if (id!=c.current || resident!=c.resident || view!=c.view) {
        c.view=view;
        c.reported=false;
        c.resident=resident;
        if (c.handle) sound->stream_stop(c.handle);
        c.handle=0;
        c.current=id;
    }
    if (c.job.valid() && c.job.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
        try { c.clips[c.loading]=c.job.get(); } catch (...) {}
        c.loaded[c.loading]=true;
    }
    if (!id) return;
    if (!c.loaded[id] && !c.job.valid()) {
        c.loading=id;
        try { c.job=std::async(std::launch::async,generate,id); } catch (...) { c.loaded[id]=true; }
    }
    if (!c.handle && !c.clips[id].empty()) {
        c.audio=&c.clips[id]; c.cursor=0;
        c.handle=sound->stream_start("town",Channel::read,&c,rate,{2.f,15000.f,12.f});
    }
    if (c.handle) {
        const auto heard=sound->stream_update(c.handle,mouth,glm::vec3(0),.7f);
        static const bool trace=std::getenv("VIBE_LOG_NPC")!=nullptr;
        if (trace && !c.reported && c.cursor.load(std::memory_order_relaxed)>rate/5) {
            log::infof("[npc] voice view %d line %d at %.2f m gain %.3f (%.2f s) %s",
                       view,id,heard.distance,heard.gain,double(c.audio->size())/rate,text(id));
            c.reported=true;
        }
    }
}
}
