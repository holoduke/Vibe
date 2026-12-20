#pragma once
#include "engine/net/player_stream.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace vibe::net {

// Includes the host. Discovery advertises a byte, while the actual stream
// addresses players by 32-bit id. The four-bit delta dictionary is per link.
constexpr int kMaxPlayers = 240;
static_assert(kMaxPlayers <= 255 && kPsSlots == 16);

inline bool available_room(uint8_t role, unsigned occupants, uint32_t candidate, uint32_t me) {
    return occupants < kMaxPlayers && (role == 1 || (role == 0 && candidate < me));
}

// Assemble once per server tick. Sorted ids keep a receiver's round-robin
// cursor meaningful after join/leave and independent of vector order.
class PlayerRoster {
public:
    using Subject = PlayerFeed::Subject;
    struct Entry { Subject subject; PsView eye; };
    void clear() { count_ = 0; }
    void add(const Subject& s, const PsView& eye = {}) {
        if (s.id && s.alive && count_ < kMaxPlayers) all_[count_++] = {s, eye};
    }
    void finish() {
        std::sort(all_.begin(), all_.begin()+count_, [](const Entry& a, const Entry& b) {
            return a.subject.id < b.subject.id;
        });
    }
    int size() const { return count_; }
    const Entry& operator[](int i) const { return all_[i]; }
private:
    std::array<Entry,kMaxPlayers> all_{};
    int count_ = 0;
};

class PlayerInterest {
    // At 30 Hz reserve enough slots to refresh the entire background in
    // under 0.85 s, inside the existing one-second motion predictor.
    uint32_t cursor_ = 0;
    bool wrap_ = false;
    std::array<uint32_t,kPsSlots> previous_{};
    std::array<uint32_t,2*kPsSlots> retry_{};
    int pending_ = 0;
    // A burst can overflow retry_ or span the entire 16-packet receipt mask.
    // Revisit those identities while there is still time before expiry.
    std::unordered_map<uint32_t,double> repair_after_;
    void cancel_retry(uint32_t id) {
        if (!pending_) return;
        auto end = retry_.begin()+pending_;
        auto pos = std::find(retry_.begin(),end,id);
        if (pos == end) return;
        std::move(pos+1,end,pos);
        --pending_;
    }
    struct Rank { float score; int index; };
public:
    void confirmed(uint32_t id,double now) {
        repair_after_[id]=now+1.10;
        // A later packet in the same receipt mask can already have
        // refreshed a missed player. Give that slot back to the rotation.
        cancel_retry(id);
    }
    void forget(uint32_t id) {
        repair_after_.erase(id);
        cancel_retry(id);
        for (auto& old : previous_) if (old == id) old = 0;
    }
    void missed(uint32_t id) {
        if (id && pending_ < int(retry_.size()) &&
            std::find(retry_.begin(),retry_.begin()+pending_,id) == retry_.begin()+pending_)
            retry_[pending_++] = id;
    }
    struct Selection {
        PsView eye{};
        PlayerFeed::Subject subjects[kPsSlots]{};
        int count = 0;
    };
    void select(const PlayerRoster& list, uint32_t self, Selection& out, double receipt_time=-1) {
        out.count = 0;
        out.eye = {};
        int me = -1;
        for (int i=0; i<list.size(); ++i) {
            if (list[i].subject.id == self) { me=i; out.eye=list[i].eye; break; }
        }
        const int n = list.size() - (me>=0);
        if (n <= kPsSlots) {
            pending_ = 0;
            for (int i=0; i<list.size(); ++i)
                if (i!=me) out.subjects[out.count++] = list[i].subject;
            return;
        }
        const auto& eye = out.eye;
        // Slip one position after each sweep. Periodic packet loss must
        // not hit exactly the same group on every pass.
        // Leave margin for a second sweep after a dropped rotation, even in
        // a full room. At capacity at least four close contacts stay hot.
        const int fast = kPsSlots - std::max(2, (n+19)/20) + int(wrap_);
        wrap_=false;
        Rank ranks[kMaxPlayers];
        int nr = 0, start = 0;
        const float cp=std::cos(eye.pitch);
        const float f[3]={std::sin(eye.yaw)*cp,std::sin(eye.pitch),-std::cos(eye.yaw)*cp};
        for (int i=0; i<list.size(); ++i) {
            const auto& s = list[i].subject;
            if (s.id<=cursor_) start=i+1;
            if (i==me) continue;
            if(receipt_time>=0) {
                auto& due=repair_after_.try_emplace(s.id,receipt_time+1.10).first->second;
                if(receipt_time>=due) {
                    missed(s.id);
                    due=receipt_time+.23;
                }
            }
            float d2=0, next2=0, aim=0;
            for (int j=0; j<3; ++j) {
                const float d=s.s.p[j]-eye.p[j], ahead=d+1.5f*(s.s.v[j]-eye.v[j]);
                d2+=d*d; next2+=ahead*ahead; aim+=f[j]*d;
            }
            float score=std::min(d2,next2);
            // Fellow passengers, the person under the reticle, then the
            // closest approaches. Keep established deltas through small ties.
            if (eye.ride_key && eye.ride_key==s.s.ride_key) score=-2.f;
            else if (eye.known && aim>0 && d2<kPsMid*kPsMid && d2-aim*aim<2.25f)
                score=-1.f+d2/(kPsMid*kPsMid);
            else if (std::find(previous_.begin(),previous_.end(),s.id)!=previous_.end()) score*=.81f;
            ranks[nr++]={score,i};
        }
        std::nth_element(ranks,ranks+fast,ranks+nr,[](Rank a,Rank b) {
            return a.score==b.score ? a.index<b.index : a.score<b.score;
        });
        bool chosen[kMaxPlayers]{};
        previous_.fill(0);
        for (int j=0; j<fast; ++j) {
            const int i=ranks[j].index;
            chosen[i]=true;
            out.subjects[out.count++]=list[i].subject;
            previous_[j]=list[i].subject.id;
        }
        // Repair from the current roster, after the close group. Reserve at
        // least half of the rotation for new arrivals even on a bad link.
        if (pending_) {
            const int limit = fast + std::min(3, (kPsSlots-fast)/2);
            int used = 0;
            while (used < pending_ && out.count < limit) {
                const uint32_t id = retry_[used++];
                int lo = 0, hi = list.size();
                while (lo < hi) {
                    int mid = (lo + hi) / 2;
                    if (list[mid].subject.id < id) lo = mid + 1;
                    else hi = mid;
                }
                if (lo == list.size() || list[lo].subject.id != id || lo == me || chosen[lo]) continue;
                chosen[lo] = true;
                auto& s = out.subjects[out.count++];
                s = list[lo].subject;
                s.rotating = true;
            }
            if (used) {
                pending_ -= used;
                for (int i=0; i<pending_; ++i) retry_[i] = retry_[i+used];
            }
        }
        for (int j=0; j<list.size() && out.count<kPsSlots; ++j) {
            const int i=(start+j)%list.size();
            if (i==me || chosen[i]) continue;
            auto& s=out.subjects[out.count++];
            s=list[i].subject;
            s.rotating=true;
            if (s.id<=cursor_) wrap_=true;
            cursor_=s.id;
        }
    }
};

} // namespace vibe::net
