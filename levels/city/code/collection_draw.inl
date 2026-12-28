// Inside quarry_place_loads. Reuse its chassis transforms, previous-frame
// transforms, GPU ownership and culling. Only one mesh per joint/material,
// shared between trucks and between all instances of the wheelie bin.
if (Q.collection.ready) vibe::fn_part([&] {
    namespace cc=npc::collection;
    const auto& trucks=Q.collection.trucks;
    const JeepState* chassis[cc::fleet]{};
    bool needed=false;
    if (home) {
        for (const NpcCar& c:eng.npc_cars_) {
            int id=c.agent-int(Q.collection.first);
            if (id>=0 && id<cc::fleet && c.car && c.car->posed && is_tipper(c.car)) {
                chassis[id]=c.car;
                needed=true;
            }
        }
        if (!needed && !Q.collection_made) {
            for (const auto& t:trucks) for (const auto& b:t.route.bins)
                needed|=glm::distance(eng.player_.position,b.at)<185.f;
        }
    }
    if (!Q.collection_made && needed) {
        Q.collection_made=true;
        const auto path=res::resolve("pkg:recycling/collection.mesh");
        auto groups=game::load_mesh_groups(path.c_str());
        if (groups.empty()) log::warnf("[collection] cannot load %s",path.c_str());
        std::vector<CastleMeshGpu> made;
        std::vector<int> joints;
        for (auto& g:groups) {
            size_t split=g.name.find('.');
            int j=0;
            while (j<cc::JointCount && g.name.substr(0,split)!=cc::names[j]) ++j;
            if (j==cc::JointCount || split==std::string::npos) continue;
            const auto m=g.name.substr(split+1);
            auto& mesh=g.mesh;
            tip_dress(mesh,"s_paint_dark");
            if (m=="metal") tip_dress(mesh,"s_metal");
            else if (m=="iron") tip_dress(mesh,"s_carbon");
            else {
                glm::vec3 col(.024f,.028f,.031f);
                if (m=="green") col={.028f,.26f,.169f};
                if (m=="orange" || m=="amber") col={1.f,.374f,.034f};
                if (m=="yellow") col={1.f,.773f,.104f};
                if (m=="white" || m=="paper") col={.925f,.953f,.88f};
                if (m=="red") col={.80f,.023f,.009f};
                if (m=="lid") col={.082f,.451f,.102f};
                if (m=="plastic") col={.036f,.105f,.088f};
                mesh.tint=mesh.fallback=col;
            }
            mesh.clean=true;
            joints.push_back(j);
            made.push_back(eng.sys<PackagesSys>().make_mesh_part(mesh));
        }
        if (made.empty()) return;
        eng.sys<PackagesSys>().build_mesh_part_blas(made);
        for (size_t j=0;j<made.size();++j) {
            auto g=made[j];
            eng.jeep_owned_.push_back(g);
            g.articulated=true;
            g.xf=g.xf_prev=away;
            for (int id=0;id<cc::fleet;++id) {
                int count=joints[j]>=cc::BinBody ? int(trucks[id].route.bins.size()):1;
                for (int k=0;k<count;++k) {
                    const auto& mesh=groups[j].mesh;
                    if (groups[j].name=="bin.plastic") Q.bin_shells.push_back(eng.jeep_draw_.size());
                    Q.joints.push_back({eng.jeep_draw_.size(),id,joints[j]>=cc::BinBody?k:-1,joints[j],mesh.bmin,mesh.bmax});
                    if (joints[j]==cc::Lid) {
                        g.tint=g.fallback=(k+id)%2?glm::vec3(.023f,.205f,.568f):glm::vec3(.086f,.452f,.093f);
                    }
                    g.bmin=g.bmax=kAway;
                    eng.jeep_draw_.push_back(g);
                }
            }
        }
    }
    if (Q.joints.empty()) return;
    cc::Rig rigs[cc::fleet];
    for (int i=0;i<cc::fleet;++i) {
        if (chassis[i]) rigs[i].truck(trucks[i],chassis[i]->st.body,i);
        else if (home && trucks[i].elapsed>trucks[i].route.unloadAt+.715f*cc::unloadTime)
            rigs[i].truck(trucks[i],glm::mat4(1),i);
    }
    for (const auto& part:Q.joints) {
        auto& g=eng.jeep_draw_[part.draw];
        const auto& t=trucks[part.truck];
        const auto& pose=t.pose;
        const auto& rig=rigs[part.truck];
        const bool present=chassis[part.truck]!=nullptr;
        glm::mat4 transform=away;
        if (home && part.joint==cc::Load && t.elapsed>t.route.unloadAt+.715f*cc::unloadTime) {
            const auto& deposit=rig.xf[cc::Load];
            if (glm::distance(glm::vec3(deposit[3]),eng.player_.position)<160.f) transform=deposit;
        } else if (part.bin<0 && present) {
            bool show=part.joint!=cc::Load || pose.collected>0;
            if (part.joint==cc::FlashA || part.joint==cc::FlashB) {
                float beat=std::fmod(Q.flash+(part.joint==cc::FlashA?.5f:0.f),1.f);
                bool on=t.elapsed>=0 && t.elapsed<t.route.duration && (beat<.105f || (beat>.16f && beat<.25f));
                g.emissive=on?glm::vec4(7.7f,2.4f,.042f,1.f):glm::vec4(0.f);
            }
            if (show) transform=rig.xf[part.joint];
        } else if (home && part.bin>=0) {
            const auto& bin=t.route.bins[part.bin];
            const bool held=present && pose.bin==part.bin;
            const auto& ids=Q.bin_id[part.truck];
            const bool up=size_t(part.bin)>=ids.size() || roadside::street_bin_stands(ids[size_t(part.bin)]);      // (knocked over: it lies elsewhere now)
            if (up && (held || glm::distance(eng.player_.position,bin.at)<160.f)) {
                if (held) {
                    if (part.joint!=cc::Bag || pose.cycle<.558f) transform=rig.xf[part.joint];
                } else if (part.joint!=cc::Bag) {
                    transform=cc::standing(bin);
                    if (part.joint==cc::Lid && !t.empty(part.bin))
                        transform*=cc::pivot({.309f,.982f,0},-.105f,{0,0,1});
                } else if (!t.empty(part.bin)) transform=cc::standing(bin)*cc::move({0,.733f,0});
            }
        }
        if (transform==away && g.xf==away) continue;
        set(g,transform,part.lo,part.hi);
    }
});
