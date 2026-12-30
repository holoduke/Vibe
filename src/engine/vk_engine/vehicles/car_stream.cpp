// The cars' geometry coming and going: the read ahead, the parts on the card, the miniatures seen from afar.
// (One of the files of the cars: jeep.cpp is the driving itself, vehicles/car_shared.h what they share.)
#include "engine/vk_engine/vehicles/car_shared.h"
#include "engine/vk_engine/systems/car_stream.h"
#include "engine/vk_engine/systems/packages.h"
#include "engine/jobs.h"

namespace vibe {

// Decode the always-present fleet while Vulkan and terrain initialize.
// Optional vehicles remain demand-loaded. Only the main thread touches
// the vehicle registry, physics bodies, shared GPU parts and upload queue.
void CarStreamSys::prepare_vehicle_meshes() {
    if (std::getenv("VIBE_NO_BOOT_PREFETCH")) return;
    g_car_read_wait = 0;
    for (const char* dir : {"jeep","sportscar","saloon","pickup","hatchback","estate","suv","van",
                            "roadster","truck","ambulance","tipper","muscle","bus","towtruck","police","roller",
                            "strada","faro","quill","mesa","luma"}) {
        prefetch_vehicle_body(std::string("assets/")+dir);
    }
}
namespace {
// ... and in the miniatures' table: a fitted vehicle (assets/fleet: a camper on a pickup's chassis) is not its chassis.
int vehicle_mini_kind(const std::string& dir) {
    const int k = dir_kind(dir);
    const bool fitted = dir.rfind("assets/fleet/", 0) == 0 && k != npc::kMilitaryModel && k != npc::kArmourModel;
    return k >= 0 && k < 128 && !fitted ? k : vehicle_own_kind(dir);
}
// The kind whose shared parts it also uses (-1: none): the two response vehicles stand on the traffic's chassis.
int vehicle_base_kind(int k) { return k == npc::kMilitaryModel ? int(npc::kSuv) : k == npc::kArmourModel ? int(npc::kVan) : -1; }
double vehicle_now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
bool vehicle_no_far() { static const bool v = std::getenv("VIBE_CAR_NO_FAR") != nullptr; return v; }      // VIBE_CAR_NO_FAR=1: a car kind's geometry always whole, however far its cars (to compare)
float vehicle_keep() { static const float s = std::getenv("VIBE_CAR_KEEP_S") ? float(std::atof(std::getenv("VIBE_CAR_KEEP_S"))) : vehicle_stream::kKeep; return s; }      // VIBE_CAR_KEEP_S=<s>: how long a car kind's geometry stays on the card unused (20)
}  // namespace

VulkanEngine::CastleMeshGpu CarStreamSys::stage_vehicle_part(game::LevelMesh&& lm, int kind) {
    auto task=std::make_shared<VehicleUpload>();
    CastleMeshGpu g;
    g.bmin=g.bmax=glm::vec3(0.f,-20000.f,0.f); // hidden until jeep_place
    g.tex_albedo=lm.tex_albedo; g.tex_normal=lm.tex_normal;
    g.tint=lm.tint; g.fallback=lm.fallback;
    g.emissive=glm::vec4(lm.emissive,lm.full_emissive ? (lm.lit_by_day ? 2.f : 1.f) : 0.f);
    task->verts=std::move(lm.verts); task->idx=std::move(lm.idx);
    lm.verts.clear(); lm.idx.clear();
    task->look=std::move(lm);
    task->owner=eng.jeep_owned_.size();
    eng.vehicle_uploads_.push_back(task);
    g.vehicle_slot=uint32_t(eng.vehicle_uploads_.size());
    eng.jeep_owned_.emplace_back();
    task->kind=kind;
    if (kind>=0 && startup::preparation && task->has_lods() && !std::getenv("VIBE_NO_BOOT_PREFETCH")) {
        task->lods=startup::preparation->submit(3,24,[weak=std::weak_ptr(task)] {
            const auto keep=weak.lock();
            return keep ? build_mesh_lods_cached(reinterpret_cast<const Vertex*>(keep->verts.data()),keep->verts.size(),keep->idx.data(),keep->idx.size()) : MeshLods{};
        }).share();
    }
    return g;
}

// Packs what was staged since the last call, on a few workers; the answer is done when all of it is.
std::shared_future<void> CarStreamSys::pack_vehicle_parts() {
    if (!eng.vehicle_stream_) eng.vehicle_stream_ = std::make_shared<VehicleStream>();
    auto todo = std::make_shared<std::vector<std::shared_ptr<VehicleUpload>>>();
    for (auto& t : eng.vehicle_uploads_) if (!t->packing.valid()) todo->push_back(t);
    auto done = std::make_shared<std::promise<void>>();
    const std::shared_future<void> all = done->get_future().share();
    for (auto& t : *todo) t->packing = all;
    if (todo->empty()) { done->set_value(); return all; }
    const int n = std::clamp(int(std::thread::hardware_concurrency()) / 3, 1, 5);
    auto next = std::make_shared<std::atomic<size_t>>(0);
    auto left = std::make_shared<std::atomic<int>>(n);
    for (int i = 0; i < n; ++i)
        eng.vehicle_stream_->packers.push_back(std::async(std::launch::async, [todo, done, next, left] {
            for (size_t k; (k = next->fetch_add(1)) < todo->size();) {
                VehicleUpload& t = *(*todo)[k];
                t.kept->pack(t.verts, t.idx);
            }
            if (left->fetch_sub(1) == 1) done->set_value();
        }));
    return all;
}

bool CarStreamSys::vehicle_part_missing(const CastleMeshGpu& g) const {
    if (!g.vehicle_slot) return false;
    const uint32_t gen = eng.vehicle_uploads_[g.vehicle_slot-1]->gen;
    return !gen || g.vehicle_gen != gen;
}

// Onto the card now, the version its kind wants (or what is ready). A part already there gets its other version beside it.
void CarStreamSys::upload_vehicle_parts(const std::vector<uint32_t>& ids) {
    std::vector<uint32_t> todo;
    VehicleStream& S = *eng.vehicle_stream_;
    for (auto id : ids) if (id) {
        const auto& t = *eng.vehicle_uploads_[id-1];
        if (!t.gen || (t.ready.there && !t.coming)) todo.push_back(id);
    }
    std::sort(todo.begin(), todo.end());
    todo.erase(std::unique(todo.begin(), todo.end()), todo.end());
    if (todo.empty()) return;
    // (needed now and not ready: made here, on all cores)
    std::vector<uint32_t> cold;
    for (auto id : todo) if (!eng.vehicle_uploads_[id-1]->ready.there) cold.push_back(id);
    if (!cold.empty())
        jobs::parallel_for(int(cold.size()), 1, [&](int a, int b) {
            for (int i = a; i < b; ++i) {
                auto& t = *eng.vehicle_uploads_[cold[size_t(i)]-1];
                t.ready = t.make(t.kind < 0 || S.whole[size_t(t.kind)]);
            }
        });
    std::vector<CastleMeshGpu> made;
    GpuAsyncBatch batch(eng.device_,eng.graphics_queue_,eng.graphics_queue_family_);
    for (auto id : todo) {
        auto& t=*eng.vehicle_uploads_[id-1];
        game::LevelMesh m=t.look;
        m.verts=std::move(t.ready.verts); m.idx=std::move(t.ready.idx);
        if (t.has_lods())
            stash_mesh_lods(reinterpret_cast<const Vertex*>(m.verts.data()),m.verts.size(),m.idx.data(),m.idx.size(),std::move(t.ready.lods));
        made.push_back(eng.sys<PackagesSys>().make_mesh_part(m));
        made.back().lod_whole=t.ready.whole_idx;
    }
    S.loads += todo.size();
    eng.sys<PackagesSys>().build_mesh_part_blas(made, true);      // (compacted once built: state/part_blas.h - the cars that draw it copy its blas_id: resolve_vehicle_part, car_damage.cpp use_car_geometry)
    const double now = vehicle_now();
    for (size_t i=0; i<made.size(); ++i) {
        auto& t=*eng.vehicle_uploads_[todo[i]-1];
        if (t.gen) { t.next=made[i]; t.coming=true; t.coming_whole=t.ready.whole; S.coming.push_back(todo[i]); }
        else { eng.jeep_owned_[t.owner]=made[i]; t.gen=++S.gen; t.whole=t.ready.whole; t.used=now; }
        t.ready={};
    }
}

void CarStreamSys::resolve_vehicle_part(CastleMeshGpu& g) {
    if (!vehicle_part_missing(g)) return;
    const auto id=g.vehicle_slot;
    const auto& task=*eng.vehicle_uploads_[id-1];
    // An unexpected spawn, teleport or wreck must be complete on its
    // first draw, even when the speculative budget was exhausted.
    upload_vehicle_parts({id});
    const auto& src=eng.jeep_owned_[task.owner];
    g.mesh=src.mesh;
    g.blas=src.blas; g.blas_buf=src.blas_buf; g.blas_alloc=src.blas_alloc; g.blas_addr=src.blas_addr;
    g.blas_id=src.blas_id; g.blas_live_gen=0;      // (the kind's structure is compacted: partblas::addr finds the copy by its number)
    g.relief=src.relief; g.uv_per_m=src.uv_per_m;
    if (g.tex_normal != car_plate::material) g.uv_scale=src.uv_scale;
    g.triplanar=src.triplanar; g.sway=src.sway; g.clean=src.clean; g.ssdm=src.ssdm;
    g.show_m=src.show_m; g.point_lamp=src.point_lamp;
    g.lod_levels=src.lod_levels; g.lod_whole=src.lod_whole;
    for (int i=0;i<g.lod_levels;++i) {
        g.lod_first[i]=src.lod_first[i]; g.lod_count[i]=src.lod_count[i]; g.lod_error[i]=src.lod_error[i];
    }
    g.lod_shown=g.lod_from=-2;
    g.vehicle_gen=task.gen;
}

// How much larger than in a picture 60 degrees high things are (a scope, binoculars; a wide screen's low picture).
float CarStreamSys::vehicle_zoom() const { return std::abs(eng.current_frame_view_.proj[1][1])*std::tan(glm::radians(30.f)); }

// Which kind's geometry a car of the NPC world is shown with.
static int view_stream_kind(const npc::View& v) {
    static const int fire=vehicle_stream_kind("assets/crashtender");
    return v.look==npc::kFireLook ? fire : (v.style & npc::kCarBus) ? npc::kBus :
           (v.style & npc::kCarPolice) ? police_model_kind(v.look) : npc::car_show_kind(v.look);
}

// The miniatures: a kind's is asked for when its first car is there, from the packed copies, one kind at a time.
void CarStreamSys::make_car_miniatures() {
    VehicleStream& S = *eng.vehicle_stream_;
    if (!S.mini_making.empty()) {
        auto& [kind, f] = S.mini_making.front();
        if (f.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        VehicleStream::MiniMade made = f.get();
        VehicleStream::Mini& M = S.mini[size_t(kind)];
        GpuAsyncBatch batch(eng.device_, eng.graphics_queue_, eng.graphics_queue_family_);
        for (int p = 0; p < 2; ++p) {
            game::LevelMesh& m = made.mesh[p];
            if (m.idx.empty()) continue;
            M.lo[p] = glm::vec3(1e9f); M.hi[p] = glm::vec3(-1e9f);
            for (const auto& v : m.verts) { M.lo[p] = glm::min(M.lo[p], v.p); M.hi[p] = glm::max(M.hi[p], v.p); }
            stash_mesh_lods(reinterpret_cast<const Vertex*>(m.verts.data()), m.verts.size(), m.idx.data(), m.idx.size(), std::move(made.lods[p]));
            M.part[p] = eng.sys<PackagesSys>().make_mesh_part(m); M.part[p].car_mini = true;      // (no ray-tracing structure: beyond kDraw no ray needs it)
            M.has[p] = true;
            eng.jeep_owned_.push_back(M.part[p]);
        }
        M.there = M.has[0] || M.has[1];
        S.mini_making.erase(S.mini_making.begin());
        return;
    }
    const auto ask = [&](const JeepState& J) {
        const int kind = vehicle_mini_kind(J.dir);
        if (kind < 0 || S.mini[size_t(kind)].asked) return false;
        struct Piece { std::shared_ptr<VehicleUpload> t; glm::vec3 at; bool paint; };
        std::vector<Piece> pieces;
        std::vector<glm::vec3> hubs;
        const float wr = J.wheel_radius, ww = std::max(J.wheel_width, 0.12f);
        size_t caps = J.n_body + 4 * J.n_wheel + J.n_steer + J.n_door[0] + J.n_door[1];
        for (int p = 3; p < car_damage::kPieces; ++p) caps += J.n_piece[p];
        size_t caps_end = caps;
        for (auto n : J.n_cap) caps_end += n;
        const size_t n = std::min(J.n_parts(), J.local.size());
        const size_t x0 = J.n_parts() - J.n_front - 2 * J.n_xaxle * J.n_xwheel, x1 = J.n_parts() - J.n_front;      // (the third axle's wheels: jeep_place)
        for (size_t i = 0; i < n; ++i) {
            const size_t w0 = J.n_body, w1 = w0 + 4 * J.n_wheel;
            if ((i >= w1 && i < w1 + J.n_steer) || (i >= caps && i < caps_end)) continue;      // (the steering wheel, the metal behind a piece)
            const uint32_t slot = eng.jeep_draw_[J.draw_first + i].vehicle_slot;
            if (!slot) {
                if (i < w0 || (i < J.painted.size() && J.painted[i])) return false;      // (a dented one, with a body of its own: another car of the kind)
                continue;
            }
            const auto& t = eng.vehicle_uploads_[slot-1];
            if (!t->packed()) return false;      // (later)
            glm::vec3 at(0.0f);
            if (i >= w0 && i < w1) at = J.wheel_pos[(i - w0) / J.n_wheel];
            else if (i >= x0 && i < x1) {
                const size_t k = (i - x0) / J.n_xwheel;
                at = J.wheel_pos[2 + k % 2] + glm::vec3(0.0f, 0.0f, J.xaxle_dz[k / 2]);
            }
            if (wr >= 0.08f && ((i >= w0 && i < w1) || (i >= x0 && i < x1))) {      // (a wheel: a cylinder, below)
                if (hubs.empty() || glm::distance(hubs.back(), at) > 0.01f) hubs.push_back(at);
                continue;
            }
            pieces.push_back({ t, at, i < J.painted.size() && J.painted[i] != 0 });
        }
        if (pieces.empty()) return false;
        S.mini[size_t(kind)].asked = true;
        S.mini_making.emplace_back(kind, std::async(std::launch::async, [kind, pieces, hubs, wr, ww] {
            const jobs::LowPriority low;
            VehicleStream::MiniMade out; out.kind = kind;
            for (int p = 0; p < 2; ++p) {
                std::vector<Vertex> v; std::vector<uint32_t> ix;
                glm::dvec3 colour(0.0); double area = 0.0;
                for (const auto& q : pieces) if (q.paint == (p == 0)) {
                    std::vector<game::LevelVertex> pv; std::vector<uint32_t> pi;
                    q.t->kept->unpack(pv, pi);
                    const uint32_t base = uint32_t(v.size());
                    double a = 0.0;
                    for (size_t i = 0; i + 2 < pi.size(); i += 3)
                        a += 0.5 * double(glm::length(glm::cross(pv[pi[i+1]].p - pv[pi[i]].p, pv[pi[i+2]].p - pv[pi[i]].p)));
                    const auto& L = q.t->look;
                    colour += a * glm::dvec3(L.tex_albedo == -3 ? glm::vec3(0.02f) : L.full_emissive ? glm::vec3(0.3f) : L.fallback);      // (a window from afar: dark)
                    area += a;
                    for (const auto& x : pv) { Vertex y; std::memcpy(&y, &x, sizeof(y)); y.position += q.at; v.push_back(y); }
                    for (uint32_t i : pi) ix.push_back(base + i);
                }
                std::vector<Vertex> mv; std::vector<uint32_t> mi;
                miniature_mesh(v, ix, size_t(vehicle_stream::kMiniTris / (p + 1)), mv, mi);
                if (p == 1) for (const glm::vec3& hub : hubs) {
                    constexpr int kSides = 12;
                    const float side = hub.x < 0.0f ? -1.0f : 1.0f;
                    const auto put = [&](const glm::vec3& q, const glm::vec3& nrm) { mi.push_back(uint32_t(mv.size())); mv.push_back({ hub + q, nrm, glm::vec2(0.0f) }); };
                    const auto tri = [&](glm::vec3 q0, glm::vec3 q1, glm::vec3 q2, glm::vec3 nrm) {
                        if (glm::dot(glm::cross(q1 - q0, q2 - q0), nrm) < 0.0f) std::swap(q1, q2);
                        put(q0, nrm); put(q1, nrm); put(q2, nrm);
                    };
                    for (int s = 0; s < kSides; ++s) {
                        const float a0 = 6.2831853f * float(s) / kSides, a1 = 6.2831853f * float(s + 1) / kSides, am = 0.5f * (a0 + a1), x = 0.5f * ww;
                        const glm::vec3 r0(0.0f, wr * std::cos(a0), wr * std::sin(a0)), r1(0.0f, wr * std::cos(a1), wr * std::sin(a1)), X(x, 0.0f, 0.0f), nr(0.0f, std::cos(am), std::sin(am));
                        tri(r0 - X, r1 - X, r1 + X, nr); tri(r0 - X, r1 + X, r0 + X, nr);
                        tri(X * side, r0 + X * side, r1 + X * side, glm::vec3(side, 0.0f, 0.0f));      // (the outer face; the inner is never seen)
                    }
                }
                game::LevelMesh& m = out.mesh[p];
                m.verts.resize(mv.size());
                if (!mv.empty()) std::memcpy(m.verts.data(), mv.data(), mv.size() * sizeof(Vertex));
                m.idx = std::move(mi);
                m.tex_albedo = m.tex_normal = -14;      // (matte; the skin's finish is the car's own)
                m.tint = m.fallback = area > 0.0 ? glm::vec3(colour / area) : glm::vec3(0.1f);
                if (p == 1) m.tint = m.fallback = glm::min(m.tint, glm::vec3(0.035f));      // (windows and tyres are what is seen of it, not the seats behind them)
                m.relief = 0.0f; m.clean = true;      // (no ground dust up its sides: as a car's own parts)
                if (!m.idx.empty()) out.lods[p] = build_mesh_lods(mv.data(), mv.size(), m.idx.data(), m.idx.size());
            }
            return out;
        }));
        return true;
    };
    for (const JeepState* c : eng.jeep_all_) if (ask(*c)) return;
    for (const NpcCar& c : eng.npc_cars_) if (ask(*c.car)) return;
}

// Its parts are all on the card (what no worker fetches - the metal behind a piece - does not count).
bool CarStreamSys::vehicle_parts_ready(const JeepState& J) const {
    const size_t end = std::min(J.draw_first + J.n_parts(), eng.jeep_draw_.size());
    for (size_t i = J.draw_first; i < end; ++i)
        if (const uint32_t slot = eng.jeep_draw_[i].vehicle_slot; slot && !eng.vehicle_uploads_[slot-1]->gen && eng.vehicle_uploads_[slot-1]->kind >= 0) return false;
    return true;
}

// Every car beyond kDraw as its miniature - and one beyond kBare until its parts are there: nothing far off is loaded in one frame. `instead`: which of jeep_draw_ are not to be drawn from their parts.
void CarStreamSys::show_car_miniatures(std::vector<uint8_t>& instead) {
    VehicleStream& S = *eng.vehicle_stream_;
    instead.assign(eng.jeep_draw_.size(), 0);
    S.far_out.clear();
    static const bool off = std::getenv("VIBE_NO_CAR_MINI") != nullptr;      // VIBE_NO_CAR_MINI=1: no car beyond the distance its parts are drawn to (to compare)
    if (S.far_recs.empty()) {
        S.far_recs.resize(2 * VehicleStream::kFarCars);
        for (uint32_t i = VehicleStream::kFarCars; i-- > 0;) S.far_free.push_back(i);
    }
    const glm::vec3 a = eng.player_.eye_position(), b = eng.current_frame_view_.eye_pos;
    const float zoom = vehicle_zoom();
    static const float nearer = [] { const char* e = std::getenv("VIBE_CAR_MINI_FROM"); const float r = e ? vehicle_stream::kDraw / std::max(1.0f, float(std::atof(e))) : 1.0f; return r * r; }();      // VIBE_CAR_MINI_FROM=<m>: cars as their miniatures from this distance on, instead of 300 m (to look at them)
    const auto near2 = [&](const glm::vec3& c) { return std::min(glm::dot(c - a, c - a), glm::dot(c - b, c - b)); };
    // one car: true, it is drawn (its two records placed)
    const auto show = [&](uintptr_t key, int kind, const glm::mat4& xf, const glm::vec3& paint, int finish) {
        if (kind < 0 || !S.mini[size_t(kind)].there) return false;
        auto it = S.far_cars.find(key);
        const bool known = it != S.far_cars.end() && it->second.seen + 1 >= eng.frame_number_;
        if (it == S.far_cars.end()) {
            if (S.far_free.empty()) return false;
            it = S.far_cars.emplace(key, VehicleStream::Far{ S.far_free.back() }).first;
            S.far_free.pop_back();
        }
        VehicleStream::Far& F = it->second;
        const glm::vec3 step = glm::vec3(xf[3]) - glm::vec3(F.xf[3]);
        const glm::mat4 prev = known && glm::dot(step, step) < 100.0f ? F.xf : xf;      // (the engine's coordinates moved, or the car was put elsewhere)
        F.xf = xf; F.seen = eng.frame_number_;
        const VehicleStream::Mini& M = S.mini[size_t(kind)];
        for (int p = 0; p < 2; ++p) if (M.has[p]) {
            CastleMeshGpu& g = S.far_recs[2 * F.rec + size_t(p)];
            if (!known || g.mesh.vertex_buffer != M.part[p].mesh.vertex_buffer) g = M.part[p];
            if (p == 0) { g.tint = g.fallback = paint; g.tex_albedo = g.tex_normal = finish; }
            g.xf = xf; g.xf_prev = prev;
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (int k = 0; k < 8; ++k) {
                const glm::vec3 w(xf * glm::vec4((k & 1) ? M.hi[p].x : M.lo[p].x, (k & 2) ? M.hi[p].y : M.lo[p].y, (k & 4) ? M.hi[p].z : M.lo[p].z, 1.0f));
                lo = glm::min(lo, w); hi = glm::max(hi, w);
            }
            g.bmin = lo; g.bmax = hi;
            S.far_out.push_back(&g);
        }
        return true;
    };
    const auto model = [&](const JeepState& J) {
        if (J.shuttle_slot >= 0 && !J.shuttle_hit) return;      // (a bus as it left the works: levels/city/code/rocket.cpp draws it, this is only its body for the physics)
        if (J.st.body[3].y < -5000.0f || J.draw_first >= eng.jeep_draw_.size()) return;
        const float d2 = near2(glm::vec3(J.st.body[3])) * nearer;
        const uintptr_t key = reinterpret_cast<uintptr_t>(&J);
        const auto it = S.far_cars.find(key);
        const bool far_off = vehicle_stream::mini(it != S.far_cars.end() && it->second.seen + 1 >= eng.frame_number_, d2, zoom);
        const bool bare = !vehicle_stream::within(d2, vehicle_stream::kBare, 1.0f);
        if (!far_off && !bare) return;
        const bool ready = vehicle_parts_ready(J);
        if (!far_off && ready) return;
        const size_t end = std::min(J.draw_first + J.n_parts(), eng.jeep_draw_.size());
        glm::vec3 paint(0.4f); int finish = -14;      // (as its skin is now: painted over, scorched)
        for (size_t i = 0; i < J.painted.size() && J.draw_first + i < end; ++i)
            if (J.painted[i]) { const auto& g = eng.jeep_draw_[J.draw_first + i]; paint = g.fallback; finish = g.tex_albedo; break; }
        const bool gone = off || !vehicle_stream::mini_shown(d2 / nearer, zoom);
        const bool shown = !gone && show(key, vehicle_mini_kind(J.dir), J.st.body, paint, finish);
        if (gone || shown || !ready)      // (no miniature of it: its parts, when they are there)
            std::fill(instead.begin() + std::ptrdiff_t(J.draw_first), instead.begin() + std::ptrdiff_t(end), uint8_t(1));
    };
    for (const JeepState* c : eng.jeep_all_) model(*c);
    static std::vector<uint8_t> lent;
    lent.assign(eng.npc_views_.size(), 0);
    for (const NpcCar& c : eng.npc_cars_) if (c.agent >= 0) {
        model(*c.car);
        if (size_t(c.agent) < lent.size()) lent[size_t(c.agent)] = 1;
    }
    if (!off) for (size_t i = 0; i < eng.npc_views_.size(); ++i) {
        const npc::View& v = eng.npc_views_[i];
        if (v.kind != npc::Kind::Car || v.hidden || lent[i] || (v.style & npc::kCarBus)) continue;      // (a bus has its own model at any distance: levels/city/code/rocket.cpp)
        const float d2 = near2(v.pos);
        if (vehicle_stream::within(d2, vehicle_stream::kBare, 1.0f) || !vehicle_stream::mini_shown(d2, zoom)) continue;
        int finish = -6;
        const glm::vec3 paint = v.look == npc::kFireLook ? glm::vec3(.76f,.028f,.012f) :
            npc_paint_of(v.look, (v.style & npc::kCarPolice) != 0, (v.style & npc::kCarAmbulance) != 0, finish);
        show(uintptr_t(i) + 1, view_stream_kind(v), glm::translate(glm::mat4(1.0f), v.pos) * glm::rotate(glm::mat4(1.0f), -v.yaw, glm::vec3(0.0f, 1.0f, 0.0f)), paint, finish);
    }
    // (a place not used this frame is free again after a few: a frame in flight may still name it)
    if (eng.frame_number_ % 16 == 0)
        std::erase_if(S.far_cars, [&](const auto& kv) {
            if (kv.second.seen + 8 > eng.frame_number_) return false;
            S.far_free.push_back(kv.second.rec);
            return true;
        });
    if (static const bool lg = std::getenv("VIBE_LOG_CAR_STREAM") != nullptr; lg && eng.frame_number_ % 300 == 0) {
        size_t kinds = 0, tris = 0;
        for (const auto& m : S.mini) if (m.there) { ++kinds; for (int p = 0; p < 2; ++p) if (m.has[p]) tris += m.part[p].mesh.index_count / 3; }
        log::infof("[cars] miniatures: %zu cars far off, %zu kinds made, %zu triangles a kind", S.far_cars.size(), kinds, kinds ? tris / kinds : 0);
    }
}

// The cars' parts to draw this frame, their geometry in and up to date.
void CarStreamSys::show_vehicle_parts(std::vector<const CastleMeshGpu*>& out) {
    const glm::vec3 a = eng.player_.eye_position(), b = eng.current_frame_view_.eye_pos;      // (either: in a travel's first frame the picture's eye is still the old one)
    const double now = vehicle_now();
    std::vector<uint32_t> missing, blunt;
    const float zoom = vehicle_zoom();
    VehicleStream& S = *eng.vehicle_stream_;
    S.shown.fill(1e30f);
    show_car_miniatures(S.instead);
    out.insert(out.end(), S.far_out.begin(), S.far_out.end());
    const size_t first = out.size();
    // (most of the 20 000 parts belong to cars waiting under the ground: a look at each, over all cores, a stretch of 1024 at a time)
    constexpr size_t kStretch = 1024;
    static std::vector<std::vector<uint32_t>> here;
    const size_t stretches = (eng.jeep_draw_.size() + kStretch - 1) / kStretch;
    if (here.size() < stretches) here.resize(stretches);
    jobs::parallel_for(int(stretches), 1, [&](int s0, int s1) {
        for (int s = s0; s < s1; ++s) {
            auto& list = here[size_t(s)];
            list.clear();
            for (size_t i = size_t(s) * kStretch, e = std::min(i + kStretch, eng.jeep_draw_.size()); i < e; ++i)
                if (eng.jeep_draw_[i].bmax.y > -5000.0f && !S.instead[i]) list.push_back(uint32_t(i));
        }
    });
    for (size_t s = 0; s < stretches; ++s) for (const uint32_t at : here[s]) {
        auto& g = eng.jeep_draw_[at];
        const glm::vec3 c = 0.5f * (g.bmin + g.bmax);
        const float d2 = std::min(glm::dot(c - a, c - a), glm::dot(c - b, c - b));
        if (g.vehicle_slot) {
            VehicleUpload& t = *eng.vehicle_uploads_[g.vehicle_slot-1];
            if (t.kind >= 0) S.shown[size_t(t.kind)] = std::min(S.shown[size_t(t.kind)], d2);
            if (t.gen && !t.whole && !t.no_far && vehicle_stream::whole_now(d2, 1.0f)) blunt.push_back(g.vehicle_slot);
            if (vehicle_part_missing(g)) missing.push_back(g.vehicle_slot);
            else t.used = now;
        }
        out.push_back(&g);
    }
    if (missing.empty() && blunt.empty()) return;
    for (size_t k = 0; k < S.whole.size(); ++k) S.whole[k] = S.whole[k] || vehicle_stream::whole(false, S.shown[k], zoom);      // (suddenly there, and near: the whole one at once)
    if (!blunt.empty()) {      // (the far version stands beside the player: out with it)
        std::sort(blunt.begin(), blunt.end()); blunt.erase(std::unique(blunt.begin(), blunt.end()), blunt.end());
        std::vector<CastleMeshGpu> dead;
        for (auto id : blunt) {
            auto& t = *eng.vehicle_uploads_[id-1];
            if (t.coming && t.coming_whole) continue;      // (on its way already: a frame or two)
            if (t.coming) { dead.push_back(t.next); t.next = {}; t.coming = false; std::erase(S.coming, id); }
            dead.push_back(eng.jeep_owned_[t.owner]); eng.jeep_owned_[t.owner] = CastleMeshGpu{};
            t.gen = 0; if (!t.ready.whole) t.ready = {};
            missing.push_back(id);
        }
        S.frees += dead.size();
        if (!dead.empty()) eng.sys<PackagesSys>().destroy_mesh_parts(dead);
    }
    upload_vehicle_parts(missing);
    for (size_t i = first; i < out.size(); ++i) resolve_vehicle_part(const_cast<CastleMeshGpu&>(*out[i]));      // (all of them jeep_draw_'s)
}

// What no car showed for a while goes from the card; its packed copy stays.
void CarStreamSys::release_vehicle_parts(double now) {
    const auto& nearest = eng.vehicle_stream_->nearest;
    const float zoom = vehicle_zoom();
    if (eng.cdmg_) for (const auto& kv : eng.cdmg_->cars) for (const auto& g : kv.second->orig)      // (a damaged car goes back to these when it is mended)
        if (g.vehicle_slot) eng.vehicle_uploads_[g.vehicle_slot-1]->used = now;
    std::vector<CastleMeshGpu> dead;
    for (auto& tp : eng.vehicle_uploads_) {
        VehicleUpload& t = *tp;
        const float near2 = t.kind >= 0 ? nearest.at(size_t(t.kind)) : 1e30f;
        // (unpacked for an upload that is not wanted any more: the kind went out of reach, or turned back)
        if (t.ready.there && (t.gen ? t.ready.whole == t.whole || (t.kind >= 0 && t.ready.whole != eng.vehicle_stream_->whole[size_t(t.kind)]) : !vehicle_stream::within(near2, vehicle_stream::kFar, zoom))) t.ready = {};
        if (!vehicle_stream::give_back(t.gen != 0, t.kind >= 0, near2, zoom, now - t.used, double(vehicle_keep())) || !t.packed() || t.coming) continue;
        dead.push_back(eng.jeep_owned_[t.owner]);
        eng.jeep_owned_[t.owner] = CastleMeshGpu{};
        t.gen = 0; t.whole = false; t.ready = {};
    }
    if (dead.empty()) return;
    eng.vehicle_stream_->frees += dead.size();
    if (static const bool lg = std::getenv("VIBE_LOG_CAR_STREAM") != nullptr; lg)      // VIBE_LOG_CAR_STREAM=1: the car kinds' geometry coming and going
        log::infof("[cars] stream: %zu parts given back (%zu loaded and %zu given back so far, of %zu)", dead.size(), eng.vehicle_stream_->loads, eng.vehicle_stream_->frees, eng.vehicle_uploads_.size());
    eng.sys<PackagesSys>().destroy_mesh_parts(dead);      // (freed once the frames that may still use them are done)
}

bool CarStreamSys::stream_vehicle_parts(startup::FrameBudget& budget) {
    if (eng.vehicle_uploads_.empty() || !eng.vehicle_stream_) return false;
    VehicleStream& S = *eng.vehicle_stream_;
    const double now = vehicle_now();
    if (eng.frame_number_%8==0 || eng.frame_number_<=1) {
        S.nearest.fill(1e30f);
        const auto eye=eng.player_.eye_position();
        const auto see=[&](int k, glm::vec3 p) {
            if (unsigned(k)>=S.nearest.size()) return;
            const auto d=p-eye;
            S.nearest[size_t(k)]=std::min(S.nearest[size_t(k)],glm::dot(d,d));
            if (const int b=vehicle_base_kind(k); b>=0) S.nearest[size_t(b)]=std::min(S.nearest[size_t(b)],glm::dot(d,d));
        };
        // (the simulation sees vehicles outside the 700 m model pool: they are on their way)
        for (const auto& v:eng.npc_views_) {
            if (v.kind!=npc::Kind::Car || v.hidden) continue;
            see(view_stream_kind(v), v.pos);
        }
        for (const JeepState* c : eng.jeep_all_) if (c->posed) see(vehicle_stream_kind(c->dir), glm::vec3(c->st.body[3]));
    }
    const float zoom=vehicle_zoom();
    for (size_t k=0;k<S.nearest.size();++k) S.whole[k]=vehicle_stream::whole(S.whole[k],std::min(S.nearest[k],S.shown[k]),zoom) || vehicle_no_far();
    if (eng.frame_number_%64==0) {
        for (const auto& t:eng.vehicle_uploads_) if (!t->packing.valid()) { pack_vehicle_parts(); break; }      // (a car that was read during play)
        release_vehicle_parts(now);
    }
    // (what start-up read: the packed copy will do; not while the worker reads it; a few a frame - all at once was 40 ms)
    if (eng.frame_number_>300 && !S.unpacking.valid())
        for (int n=0, tried=0; n<16 && tried<256; ++tried) {
            auto& t=eng.vehicle_uploads_[S.dropping++%eng.vehicle_uploads_.size()];
            if (t->raw() && t->packed()) { t->drop_raw(); ++n; }
        }
    // the other version is on the card: it takes over, the old one goes once the frames that use it are done
    if (!S.coming.empty()) {
        std::vector<CastleMeshGpu> dead;
        std::erase_if(S.coming,[&](uint32_t id) {
            auto& t=*eng.vehicle_uploads_[id-1];
            if (partblas::pending(t.next) || gpu_async_as_pending(uint64_t(t.next.mesh.vertex_buffer)) || gpu_async_as_pending(uint64_t(t.next.mesh.index_buffer))) return false;
            dead.push_back(eng.jeep_owned_[t.owner]);
            eng.jeep_owned_[t.owner]=t.next; t.next={};
            t.gen=++S.gen; t.whole=t.coming_whole; t.coming=false;
            return true;
        });
        S.frees+=dead.size();
        if (!dead.empty()) eng.sys<PackagesSys>().destroy_mesh_parts(dead);
    }
    if (eng.frame_number_>120) make_car_miniatures();
    if (S.unpacking.valid() && S.unpacking.wait_for(std::chrono::seconds(0))==std::future_status::ready)
        for (auto& u:S.unpacking.get()) 
            if (!u.task->ready.there && !(u.task->gen && u.task->whole==u.made.whole)) u.task->ready=std::move(u.made);      // (the same version again: it has no far one)
    // WANTED: not there at all, or there in the other version (never for the metal behind a piece: kind -1)
    std::vector<uint32_t> want;
    for (size_t i=0;i<eng.vehicle_uploads_.size();++i) {
        const auto& t=*eng.vehicle_uploads_[i];
        if (t.kind<0 || t.coming) continue;
        const bool whole=S.whole[size_t(t.kind)];
        if (vehicle_stream::fetch(t.gen!=0,true,S.nearest[size_t(t.kind)],zoom) || (t.gen && t.whole!=whole && !t.no_far)) want.push_back(uint32_t(i+1));
    }
    if (want.empty()) return false;
    std::stable_sort(want.begin(),want.end(),[&](uint32_t a,uint32_t b) {
        return S.nearest[size_t(eng.vehicle_uploads_[a-1]->kind)]<S.nearest[size_t(eng.vehicle_uploads_[b-1]->kind)]; });
    std::vector<uint32_t> ids;
    std::vector<std::pair<std::shared_ptr<VehicleUpload>,bool>> unpack;
    bool room=budget.limit>0;
    for (auto id:want) {
        const auto& t=eng.vehicle_uploads_[id-1];
        const bool whole=S.whole[size_t(t->kind)];
        if (t->ready.there && t->ready.whole!=whole && !t->no_far) t->ready={};      // (made for the other wish: the car turned round)
        if (!t->ready.there) { if (unpack.size()<96) unpack.push_back({t,whole}); continue; }
        if (room && (room=budget.take(t->ready.verts.size()*sizeof(Vertex)+t->ready.idx.size()*sizeof(uint32_t)))) ids.push_back(id);
    }
    if (!unpack.empty() && !S.unpacking.valid())
        S.unpacking=std::async(std::launch::async,[unpack] {
            const jobs::LowPriority low;
            std::vector<VehicleStream::Unpacked> out;
            for (const auto& [t,whole]:unpack) out.push_back({t,t->make(whole)});
            return out;
        });
    upload_vehicle_parts(ids);
    return true;
}

}  // namespace vibe
