// Included in race_game.cpp inside namespace vibe. A clip
// owns no GPU resources, physics bodies, or references to a streamed mesh.
namespace {
struct ReviewPart {
    size_t index;
    glm::mat4 pose;
    glm::vec3 lo,hi;
};
struct ReviewFrame {
    float time;
    glm::vec3 centre,forward;
    float speed;
    std::vector<ReviewPart> parts;
    struct Damage { const void* owner; uint32_t revision; };
    std::vector<Damage> damage;
    car_measure::Snapshot structure;
    glm::vec3 velocity{0};
};
struct Review {
    std::deque<ReviewFrame> live, clip;
    std::vector<ReviewPart> restore;
    std::vector<glm::mat4> previous;
    std::vector<std::pair<size_t,glm::mat4>> last_draw;
    glm::vec3 position{},prev_position{},velocity{};
    glm::vec3 incoming{0},clipIncoming{0};
    float yaw=0,pitch=0,clock=0,impact=-100,clipImpact=-100,kmh=0;
    uint32_t revision=0;
    car_review::Cursor head;
    bool playing=false, crash=false, use_clip=false, wheels=false;
    int camera=0,speed=0;
    const void* subject=nullptr;
    size_t meshes=0;
    float rate() const { return speed==0 ? .25f : speed==1 ? .5f : 1.f; }
    const auto& frames() const { return use_clip ? clip : live; }
    float marker() const { return use_clip ? clipImpact:impact; }
} review;

// The diagram is deliberately in the car's own frame. A camera
// change or a rollover must not look like additional deformation.
void review_instruments(ImDrawList* dl,ImVec2 display,ImFont* normal,ImFont* large,float scale,
                        const Review& r,const std::vector<glm::vec3>& rest) {
    const auto& frames=r.frames();
    if (frames.size()<2 || frames.back().time<=frames.front().time) return;
    const auto& now=frames[r.head.index(frames)];
    const auto& shape=now.structure;
    if (!shape.available || rest.size()!=32) return;
    const float s=std::min(scale,display.x/1210.f);
    const float left=.5f*display.x-550*s,top=display.y-248*s;
    auto p=[&](float x,float y){return ImVec2(left+x*s,top+y*s);};
    constexpr ImU32 mint=IM_COL32(105,230,202,255),amber=IM_COL32(255,176,77,255);
    auto label=[&](float x,float y,ImU32 col,const char* t,float size=19.f) {
        hud::text(dl,normal,size*s,p(x,y),col,t);
    };
    hud::panel(dl,p(0,0),p(1100,212),s,1,IM_COL32(11,17,22,222));
    dl->AddLine(p(354,22),p(354,190),hud::kLine,1);
    label(25,18,hud::kText,r.wheels ? "WHEELS":"CHASSIS",22);
    label(242,21,hud::kSoft,"< FRONT",17);
    std::array<glm::vec2,16> original{};
    glm::vec2 lo(1.e6f),hi(-1.e6f);
    for (int i=0;i<16;++i) {
        const auto v=rest[4*(i/2)+i%2];
        original[i]={v.z,v.x};
        lo=glm::min(lo,glm::min(original[i],shape.floor[i]));
        hi=glm::max(hi,glm::max(original[i],shape.floor[i]));
    }
    if (r.wheels) for (const auto& hub:shape.hubs) {
        lo=glm::min(lo,hub.centre);
        hi=glm::max(hi,hub.centre);
    }
    const auto centre=.5f*(lo+hi);
    const float zoom=std::min(290.f/std::max(.1f,hi.x-lo.x),(r.wheels ? 91.f:108.f)/std::max(.1f,hi.y-lo.y));
    auto map=[&](glm::vec2 v){return p(177+zoom*(v.x-centre.x),108-zoom*(v.y-centre.y));};
    for (int i=0;i<16;++i) {
        auto join=[&](int j) {
            if (!r.wheels) dl->AddLine(map(original[i]),map(original[j]),hud::kMute,1.3f*s);
            const float length=glm::distance(original[i],original[j]);
            const float change=length-glm::distance(shape.floor[i],shape.floor[j]);
            const auto ink=hud::mix(mint,hud::kBad,change/std::max(.04f,.3f*length));
            dl->AddLine(map(shape.floor[i]),map(shape.floor[j]),r.wheels ? hud::kMute:ink,(j==i+1 ? 2:3)*s);
        };
        if (i%2==0) join(i+1);
        if (i+2<16) join(i+2);
    }
    if (r.wheels) {
        label(25,174,mint,"Contact");
        label(139,174,amber,"Air");
        label(224,174,hud::kBad,"Damage");
        const char* names[]{"Front L","Front R","Rear L","Rear R"};
        const char* faults[]{"Intact","Puncture","Joint","Tie rod","Strut","Brake line","Shaft","Bent hub","Detached"};
        label(379,19,hud::kSoft,"WHEEL");
        label(505,19,hud::kSoft,"TYRE");
        label(616,19,hud::kSoft,"TRAVEL");
        label(750,19,hud::kSoft,"ANGLE");
        label(852,19,hud::kSoft,"BEND");
        label(950,19,hud::kSoft,"FAULT");
        for (int i=0;i<4;++i) {
            const auto& hub=shape.hubs[i];
            const auto point=map(hub.centre);
            const bool missing=hub.fault==car_measure::Hub::Missing;
            const bool failed=hub.fault!=car_measure::Hub::None;
            const auto ink=failed ? hud::kBad:hub.contact ? mint:amber;
            auto segment=[&](float dx,float dy,ImU32 colour,float width) {
                dl->AddLine({point.x-dx*s,point.y-dy*s},{point.x+dx*s,point.y+dy*s},colour,width*s);
            };
            if (missing) {
                segment(7,7,ink,4);
                segment(7,-7,ink,4);
            } else {
                const float dx=14*std::cos(hub.angle),dy=-14*std::sin(hub.angle);
                segment(dx,dy,IM_COL32(0,0,0,255),14);
                segment(dx,dy,ink,9);
            }
            const float y=57.f+36*i;
            dl->AddLine(p(379,y-8),p(1074,y-8),hud::kLine,1);
            label(379,y,ink,names[i],20);
            auto number=[&](float x,float v,const char* fmt) {
                char text[32];
                std::snprintf(text,sizeof(text),fmt,double(std::abs(v)<.05f ? 0.f:v));
                label(x,y,hud::kText,missing ? "-":text,20);
            };
            number(505,hub.psi,"%.1f psi");
            number(616,1000*hub.travel,"%+.0f mm");
            number(750,glm::degrees(hub.angle),"%+.1f deg");
            number(852,100*hub.bend,"%.0f%%");
            label(950,y,failed ? amber:hud::kSoft,faults[hub.fault],20);
        }
        return;
    }
    dl->AddLine(p(686,22),p(686,190),hud::kLine,1);
    for (auto v:shape.floor) dl->AddCircleFilled(map(v),3.1f*s,hud::kText);
    label(25,174,hud::kMute,"Original");
    label(131,174,mint,"Current");
    label(233,174,hud::kBad,"Folded");
    label(379,18,hud::kText,"COMPRESSION",22);
    auto gauge=[&](float y,const char* name,float metres) {
        label(379,y,hud::kSoft,name);
        char value[32];
        std::snprintf(value,sizeof(value),"%.0f mm",double(1000*metres));
        hud::text(dl,large,23*s,{p(660,y).x-hud::size(large,23*s,value).x,p(660,y-2).y},
            metres>.12f ? amber:hud::kText,value);
        dl->AddRectFilled(p(380,y+26),p(660,y+30),hud::kLine,2*s);
        if (metres>.001f) dl->AddRectFilled(p(380,y+26),p(380+280*std::min(1.f,metres/.6f),y+30),
                                          hud::mix(mint,hud::kBad,metres/.32f),2*s);
    };
    gauge(59,"Front",shape.crush.front);
    gauge(109,"Cabin",shape.crush.cabin);
    gauge(159,"Rear",shape.crush.rear);
    const float start=frames.front().time,end=frames.back().time;
    const bool marked=r.marker()>=start && r.marker()<=end;
    const auto entry=marked ? (r.use_clip ? r.clipIncoming:r.incoming):frames.front().velocity;
    const float delta=glm::distance(now.velocity,entry)*3.6f;
    label(711,18,hud::kText,"SPEED",22);
    char value[64];
    std::snprintf(value,sizeof(value),"%.0f km/h",double(now.speed*3.6f));
    hud::text(dl,large,23*s,{p(1076,18).x-hud::size(large,23*s,value).x,p(1076,18).y},hud::kText,value);
    float peak=1;
    for (auto& f:frames) peak=std::max(peak,f.speed);
    const auto window=car_review::Window::around(start,end,now.time,r.marker());
    const float span=window.last-window.first;
    auto x=[&](float t){return 712+362*(t-window.first)/span;};
    auto chart=[&](const auto& f){return p(x(f.time),154-90*f.speed/peak);};
    for (int i=0;i<3;++i) dl->AddLine(p(712,64+45*i),p(1074,64+45*i),hud::kLine,1);
    dl->PushClipRect(p(711,50),p(1076,165),true);
    for (size_t i=1;i<frames.size();++i) if (frames[i].time>=window.first && frames[i-1].time<=window.last)
        dl->AddLine(chart(frames[i-1]),chart(frames[i]),frames[i].time<=now.time ? mint:hud::kMute,2.4f*s);
    if (marked) dl->AddLine(p(x(r.marker()),54),p(x(r.marker()),160),amber,2*s);
    dl->PopClipRect();
    dl->AddLine(p(x(now.time),54),p(x(now.time),160),hud::kText,1.4f*s);
    dl->AddCircleFilled(chart(now),5*s,hud::kText);
    if (marked && now.time<r.marker()) std::snprintf(value,sizeof(value),"Before impact");
    else std::snprintf(value,sizeof(value),"Velocity change    %.1f km/h",double(delta));
    label(711,174,hud::kSoft,value);
    std::snprintf(value,sizeof(value),"%.0f ms",double(span*1000));
    hud::text(dl,normal,18*s,{p(1075,175).x-hud::size(normal,18*s,value).x,p(1075,175).y},hud::kMute,value);
}

bool pressed(GLFWwindow* window,int key) {
    static bool held[GLFW_KEY_LAST+1]{};
    const bool down=window && glfwGetKey(window,key)==GLFW_PRESS;
    const bool edge=down && !held[key];
    held[key]=down;
    return edge;
}

glm::mat4 review_pose(const glm::mat4& a,const glm::mat4& b,float t) {
    // Mirrors, collapsed panes and scaled accessories can be non-rigid.
    glm::mat3 A(a),B(b);
    if (std::abs(glm::determinant(A)-1)>.01f || std::abs(glm::determinant(B)-1)>.01f)
        return t<.5f ? a:b;
    auto xf=glm::mat4_cast(glm::slerp(glm::quat_cast(A),glm::quat_cast(B),t));
    xf[3]=glm::mix(a[3],b[3],t);
    return xf;
}
}

void RaceGameCity::car_replay_record(float dt) {
    auto& r=review;
    if (!eng.jeep_ || !eng.jeep_->driving || (eng.net_ && eng.net_->role()!=net::Role::Solo)) {
        if (r.subject) r={};
        return;
    }
    if (dt<=0 || eng.state_!=State::Playing) return;
    auto& J=*eng.jeep_;
    if (r.subject!=eng.jeep_ || r.meshes!=eng.jeep_draw_.size()) {
        r={}; r.subject=eng.jeep_; r.meshes=eng.jeep_draw_.size(); r.velocity=J.st.velocity;
    }
    r.clock+=dt;
    const glm::vec3 p(J.st.body[3]);
    if (!r.live.empty() && glm::distance(p,r.live.back().centre)>24.f) {
        r.live.clear(); r.crash=false; r.impact=-100;
    }
    // A launch from rest changes velocity too. A stationary victim
    // records an impact when the blow also changes the body.
    auto* body=eng.cdmg_ ? eng.cdmg_->car(J,false):nullptr;
    const uint32_t revision=body ? body->changes:0u;
    const float dv=glm::distance(J.st.velocity,r.velocity);
    const bool hit=(revision!=r.revision && dv>2.f) || (dv>4.5f && glm::length(r.velocity)>4.5f);
    const bool first=!r.live.empty() && !r.crash && hit;
    if (first) {
        r.impact=r.clock; r.crash=true;
        r.incoming=r.velocity;
        if (body) body->replay_from=r.revision+1;
    }
    r.velocity=J.st.velocity; r.revision=revision;
    if (!first && !r.live.empty() && r.clock-r.live.back().time<(r.crash ? .015f:.033f)) return;
    r.live.push_back({r.clock,p,-glm::vec3(J.st.body[2]),glm::length(J.st.velocity),{}});
    auto& frame=r.live.back();
    frame.velocity=J.st.velocity;
    std::vector<glm::vec3> nodes;
    PhysicsWorld::VehicleState physical;
    if (eng.physics_ && eng.physics_->vehicle_cage_nodes(nodes) && eng.physics_->vehicle_state(physical)) {
        frame.structure.read(J.tune.cage_nodes,nodes,J.tune.structure,physical.body);
        for (int i=0;i<4;++i) {
            const bool lost=body && (body->st.lost&(1u<<(car_damage::kWheelBit+i)));
            const bool flat=body && (body->st.flat&(1u<<i));
            const auto history=body ? body->st.history[i]:WheelHistory{};
            const float bend=body ? glm::length(body->st.hub_bend[i]):0;
            frame.structure.hubs[i].read(physical.body,physical.wheel[i],J.tune.suspension_rest-physical.suspension[i],
                                         physical.wheel_contact[i],history,bend,flat,lost);
        }
    }
    for (auto* other:eng.jeep_all_) {
        if (!other->posed || glm::distance(glm::vec3(other->st.body[3]),p)>85.f) continue;
        auto* car=eng.cdmg_ ? eng.cdmg_->car(*other,false):nullptr;
        frame.damage.push_back({other,car ? car->changes:0u});
        for (size_t j=0;j<other->local.size();++j) {
            size_t index=other->draw_first+j;
            if (index>=eng.jeep_draw_.size()) break;
            auto& m=eng.jeep_draw_[index];
            frame.parts.push_back({index,m.xf,m.bmin,m.bmax});
        }
    }
    while (r.clock-r.live.front().time>5.f) r.live.pop_front();
    if (r.crash && r.clock-r.impact>=2) {
        r.clip=r.live; r.clipImpact=r.impact; r.clipIncoming=r.incoming; r.crash=false;
        if (log_on()) log::infof("[race] crash recorded, %zu samples",r.clip.size());
    }
}

bool RaceGameCity::car_replay_tick(float dt) {
    auto& r=review;
    const bool enabled=eng.window_ && eng.state_==State::Playing && !animlab_active() && eng.rebind_action_<0 &&
        !(eng.imgui_initialized_ && ImGui::GetIO().WantTextInput) && (!eng.net_ || eng.net_->role()==net::Role::Solo);
    auto* w=enabled ? eng.window_->handle():nullptr;
    const bool demo=north_test() && std::string_view(test_mode())=="northbank-review";
    // VIBE_TEST_CAR_REVIEW=<frame> opens a staged collision at its
    // impact marker, then advances four recorded samples for capture.
    static const int capture=[] {
        const char* s=std::getenv("VIBE_TEST_CAR_REVIEW");
        return s ? std::atoi(s):0;
    }();
    const int shot=capture>0 ? int(eng.frame_number_)-capture:-1;
    const bool toggle=pressed(w,GLFW_KEY_F5) || (demo && eng.frame_number_==2200) || shot==0;
    if (!enabled || !eng.jeep_ || !eng.jeep_->driving || r.subject!=eng.jeep_ || r.meshes!=eng.jeep_draw_.size()) {
        r.playing=false; return false;
    }
    if (toggle && !r.playing) {
        r.use_clip=!r.crash && !r.clip.empty();
        if (r.frames().size()<2) return false;
        r.playing=true; r.head={r.frames().front().time}; r.last_draw.clear();
        r.wheels=shot==0 && std::getenv("VIBE_TEST_CAR_WHEELS")!=nullptr;
        if (log_on()) log::infof("[race] replay started, %zu samples",r.frames().size());
    } else if (toggle || !r.playing) { r.playing=false; return false; }
    if (pressed(w,GLFW_KEY_F8) || shot==0 || (demo && (eng.frame_number_==2390 || eng.frame_number_==2650))) r.camera=(r.camera+1)%3;
    if (pressed(w,GLFW_KEY_F4)) r.speed=(r.speed+1)%3;
    const auto& frames=r.frames();
    const bool back=pressed(w,GLFW_KEY_LEFT);
    const bool forwardStep=pressed(w,GLFW_KEY_RIGHT) || (shot>0 && shot<=32 && shot%8==0);
    const bool jump=pressed(w,GLFW_KEY_HOME) || shot==0;
    const int step=int(forwardStep)-int(back);
    if (!r.head.update(frames,dt*r.rate(),pressed(w,GLFW_KEY_SPACE),step,jump,r.marker())) {
        r.playing=false; return false;
    }
    if (pressed(w,GLFW_KEY_END) && r.head.paused) r.wheels=!r.wheels;
    if (jump || step) r.last_draw.clear();
    const size_t k=r.head.index(frames);
    const auto& a=frames[k]; const auto& b=frames[std::min(k+1,frames.size()-1)];
    // Store revision numbers, never GPU buffer handles. A reused or
    // uploading slot cannot show a dent before the recorded contact.
    if (eng.cdmg_) for (auto* other:eng.jeep_all_) {
        auto* car=eng.cdmg_->car(*other,false);
        if (!car || car->cur<0) continue;
        for (const auto& damage:a.damage) if (damage.owner==other) {
            const int slot=car->revision_at(damage.revision);
            if (slot!=car->cur) {
                car->replay_geometry(eng.jeep_draw_,other->draw_first,slot);
                car->replay_slot=slot;
                ++eng.cdmg_->uploads;
            }
            break;
        }
    }
    const float t=b.time>a.time ? (r.head.time-a.time)/(b.time-a.time):0.f;
    r.kmh=3.6f*glm::mix(a.speed,b.speed,t);
    size_t j=0,draw=0;
    if (r.last_draw.size()<a.parts.size()) r.last_draw.resize(a.parts.size(),{size_t(-1),glm::mat4(1)});
    for (const auto& part:a.parts) {
        while (j<b.parts.size() && b.parts[j].index<part.index) ++j;
        const auto& next=j<b.parts.size() && b.parts[j].index==part.index ? b.parts[j]:part;
        auto& m=eng.jeep_draw_[part.index];
        r.restore.push_back({part.index,m.xf,m.bmin,m.bmax});
        r.previous.push_back(m.xf_prev);
        m.xf=review_pose(part.pose,next.pose,t);
        // Supply real motion vectors even though the simulation is frozen.
        // A chase camera cancels most of the subject's world-space motion.
        auto& last=r.last_draw[draw++];
        m.xf_prev=last.first==part.index ? last.second:m.xf;
        last={part.index,m.xf};
        m.bmin=glm::min(part.lo,next.lo); m.bmax=glm::max(part.hi,next.hi);
    }
    r.last_draw.resize(draw);
    r.position=eng.player_.position; r.prev_position=eng.prev_player_position_;
    r.yaw=eng.player_.yaw; r.pitch=eng.player_.pitch;
    const auto centre=glm::mix(a.centre,b.centre,t)+glm::vec3(0,.6f,0);
    glm::vec3 forward=glm::mix(a.forward,b.forward,t); forward.y=0;
    forward=glm::length(forward)>.1f ? glm::normalize(forward):glm::vec3(0,0,-1);
    glm::vec3 eye=centre-forward*8.f+glm::vec3(0,2.1f,0);
    if (r.camera==1) {
        const auto& ref=frames[frames.size()*3/5];
        eye=ref.centre+glm::vec3(-ref.forward.z*10,2.2f,ref.forward.x*10);
    } else if (r.camera==2) {
        float angle=(r.head.time-frames.front().time)*1.25f;
        eye=centre+glm::vec3(std::cos(angle)*6,2.7f,std::sin(angle)*6);
    }
    eye.y=std::max(eye.y,eng.sys<CarGroundSys>().car_ground(eye.x,eye.z)+.75f);
    const auto aim=centre-eye;
    eng.player_.position=eye-(eng.player_.eye_position()-eng.player_.position);
    // The renderer interpolates between the last two physics positions.
    // The clip already interpolated this sample, so use it at both ends.
    eng.prev_player_position_=eng.player_.position;
    eng.player_.yaw=std::atan2(aim.x,-aim.z);
    eng.player_.pitch=std::atan2(aim.y,std::hypot(aim.x,aim.z));
    return true;
}

void RaceGameCity::car_replay_restore() {
    auto& r=review;
    if (eng.cdmg_) for (auto* other:eng.jeep_all_) {
        auto* car=eng.cdmg_->car(*other,false);
        if (!car || car->replay_slot==-2) continue;
        car->replay_geometry(eng.jeep_draw_,other->draw_first,car->cur);
        car->replay_slot=-2;
        ++eng.cdmg_->uploads;
    }
    eng.player_.position=r.position; eng.prev_player_position_=r.prev_position;
    eng.player_.yaw=r.yaw; eng.player_.pitch=r.pitch;
    for (size_t i=0;i<r.restore.size();++i) {
        const auto& part=r.restore[i];
        if (part.index>=eng.jeep_draw_.size()) continue;
        auto& m=eng.jeep_draw_[part.index];
        m.xf=part.pose; m.xf_prev=r.previous[i]; m.bmin=part.lo; m.bmax=part.hi;
    }
    r.restore.clear(); r.previous.clear();
}
