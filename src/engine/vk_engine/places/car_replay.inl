// Included in race_game.cpp inside namespace vibe. Save poses only. A clip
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
    std::vector<ReviewPart> parts;
};
struct Review {
    std::deque<ReviewFrame> live, clip;
    std::vector<ReviewPart> restore;
    std::vector<glm::mat4> previous;
    std::vector<std::pair<size_t,glm::mat4>> last_draw;
    glm::vec3 position{},prev_position{},velocity{};
    float yaw=0,pitch=0,clock=0,impact=-100,head=0;
    bool playing=false, crash=false, use_clip=false;
    int camera=0,speed=0;
    const void* subject=nullptr;
    size_t meshes=0;
    float rate() const { return speed==0 ? .25f : speed==1 ? .5f : 1.f; }
    const auto& frames() const { return use_clip ? clip : live; }
} review;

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

void VulkanEngine::car_replay_record(float dt) {
    auto& r=review;
    if (!jeep_ || !jeep_->driving || (net_ && net_->role()!=net::Role::Solo)) {
        if (r.subject) r={};
        return;
    }
    if (dt<=0 || state_!=State::Playing) return;
    auto& J=*jeep_;
    if (r.subject!=jeep_ || r.meshes!=jeep_draw_.size()) {
        r={}; r.subject=jeep_; r.meshes=jeep_draw_.size(); r.velocity=J.st.velocity;
    }
    r.clock+=dt;
    const glm::vec3 p(J.st.body[3]);
    if (!r.live.empty() && glm::distance(p,r.live.back().centre)>24.f) {
        r.live.clear(); r.crash=false;
    }
    if (!r.live.empty() && !r.crash && glm::distance(J.st.velocity,r.velocity)>4.5f) {
        r.impact=r.clock; r.crash=true;
    }
    r.velocity=J.st.velocity;
    if (!r.live.empty() && r.clock-r.live.back().time<.033f) return;
    r.live.push_back({r.clock,p,-glm::vec3(J.st.body[2]),{}});
    auto& frame=r.live.back();
    for (auto* other:jeep_all_) {
        if (!other->posed || glm::distance(glm::vec3(other->st.body[3]),p)>85.f) continue;
        for (size_t j=0;j<other->local.size();++j) {
            size_t index=other->draw_first+j;
            if (index>=jeep_draw_.size()) break;
            auto& m=jeep_draw_[index];
            frame.parts.push_back({index,m.xf,m.bmin,m.bmax});
        }
    }
    while (r.clock-r.live.front().time>5.f) r.live.pop_front();
    if (r.crash && r.clock-r.impact>=2) {
        r.clip=r.live; r.crash=false;
        if (log_on()) log::infof("[race] crash recorded, %zu samples",r.clip.size());
    }
}

bool VulkanEngine::car_replay_tick(float dt) {
    auto& r=review;
    const bool enabled=window_ && state_==State::Playing && !animlab_active() && rebind_action_<0 &&
        !(imgui_initialized_ && ImGui::GetIO().WantTextInput) && (!net_ || net_->role()==net::Role::Solo);
    auto* w=enabled ? window_->handle():nullptr;
    const bool demo=north_test() && std::string_view(test_mode())=="northbank-review";
    const bool toggle=pressed(w,GLFW_KEY_F5) || (demo && frame_number_==2200);
    if (!enabled || !jeep_ || !jeep_->driving || r.subject!=jeep_ || r.meshes!=jeep_draw_.size()) {
        r.playing=false; return false;
    }
    if (toggle && !r.playing) {
        r.use_clip=!r.crash && !r.clip.empty();
        if (r.frames().size()<2) return false;
        r.playing=true; r.head=r.frames().front().time; r.last_draw.clear();
        if (log_on()) log::infof("[race] replay started, %zu samples",r.frames().size());
    } else if (toggle || !r.playing) { r.playing=false; return false; }
    if (pressed(w,GLFW_KEY_F8) || (demo && (frame_number_==2390 || frame_number_==2650))) r.camera=(r.camera+1)%3;
    if (pressed(w,GLFW_KEY_F4)) r.speed=(r.speed+1)%3;
    const auto& frames=r.frames();
    r.head+=dt*r.rate();
    if (r.head>=frames.back().time) { r.playing=false; return false; }
    size_t k=1;
    while (k+1<frames.size() && frames[k].time<r.head) ++k;
    const auto& a=frames[k-1]; const auto& b=frames[k];
    const float t=(r.head-a.time)/(b.time-a.time);
    size_t j=0,draw=0;
    if (r.last_draw.size()<a.parts.size()) r.last_draw.resize(a.parts.size(),{size_t(-1),glm::mat4(1)});
    for (const auto& part:a.parts) {
        while (j<b.parts.size() && b.parts[j].index<part.index) ++j;
        const auto& next=j<b.parts.size() && b.parts[j].index==part.index ? b.parts[j]:part;
        auto& m=jeep_draw_[part.index];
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
    r.position=player_.position; r.prev_position=prev_player_position_;
    r.yaw=player_.yaw; r.pitch=player_.pitch;
    const auto centre=glm::mix(a.centre,b.centre,t)+glm::vec3(0,.6f,0);
    glm::vec3 forward=glm::mix(a.forward,b.forward,t); forward.y=0;
    forward=glm::length(forward)>.1f ? glm::normalize(forward):glm::vec3(0,0,-1);
    glm::vec3 eye=centre-forward*8.f+glm::vec3(0,2.1f,0);
    if (r.camera==1) {
        const auto& ref=frames[frames.size()*3/5];
        eye=ref.centre+glm::vec3(-ref.forward.z*10,2.2f,ref.forward.x*10);
    } else if (r.camera==2) {
        float angle=(r.head-frames.front().time)*1.25f;
        eye=centre+glm::vec3(std::cos(angle)*6,2.7f,std::sin(angle)*6);
    }
    eye.y=std::max(eye.y,car_ground(eye.x,eye.z)+.75f);
    const auto aim=centre-eye;
    player_.position=eye-(player_.eye_position()-player_.position);
    // The renderer interpolates between the last two physics positions.
    // The clip already interpolated this sample, so use it at both ends.
    prev_player_position_=player_.position;
    player_.yaw=std::atan2(aim.x,-aim.z);
    player_.pitch=std::atan2(aim.y,std::hypot(aim.x,aim.z));
    return true;
}

void VulkanEngine::car_replay_restore() {
    auto& r=review;
    player_.position=r.position; prev_player_position_=r.prev_position;
    player_.yaw=r.yaw; player_.pitch=r.pitch;
    for (size_t i=0;i<r.restore.size();++i) {
        const auto& part=r.restore[i];
        if (part.index>=jeep_draw_.size()) continue;
        auto& m=jeep_draw_[part.index];
        m.xf=part.pose; m.xf_prev=r.previous[i]; m.bmin=part.lo; m.bmax=part.hi;
    }
    r.restore.clear(); r.previous.clear();
}
