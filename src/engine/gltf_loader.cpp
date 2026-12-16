#include "engine/gltf_loader.h"

#include "engine/log.h"

#include <tiny_gltf_v3.h>
#include <string_view>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <limits>

namespace vibe {

namespace {

std::string_view text(tg3_str str) {
    return str.data ? std::string_view(str.data, str.len) : std::string_view{};
}

glm::mat4 node_transform(const tg3_node& n) {
    if (n.has_matrix) return glm::mat4(glm::make_mat4(n.matrix));
    const auto t = glm::vec3(glm::make_vec3(n.translation));
    const auto r = glm::quat(glm::make_quat(n.rotation));
    const auto scale = glm::vec3(glm::make_vec3(n.scale));
    return glm::translate(glm::mat4(1.f), t) * glm::mat4_cast(r) * glm::scale(glm::mat4(1.f), scale);
}

struct Stream {
    const uint8_t* bytes = nullptr;
    size_t count = 0, stride = 0, width = 0;

    template<class T> T read(size_t i) const {
        T result{};
        std::memcpy(&result, bytes + i*stride, width);
        return result;
    }
};

Stream stream(const tg3_model& m, int idx, int type) {
    if (idx < 0 || uint32_t(idx) >= m.accessors_count) return {};
    const auto& a = m.accessors[idx];
    if (a.type != type || !a.count || a.count > UINT32_MAX ||
        a.buffer_view < 0 || uint32_t(a.buffer_view) >= m.buffer_views_count) return {};
    const auto& view = m.buffer_views[a.buffer_view];
    if (view.buffer < 0 || uint32_t(view.buffer) >= m.buffers_count) return {};
    const auto data = m.buffers[view.buffer].data;
    if (!data.data || view.byte_offset > data.count || view.byte_length > data.count - view.byte_offset ||
        a.byte_offset > view.byte_length) return {};
    size_t width = 0;
    if (type == TG3_TYPE_SCALAR) {
        switch (a.component_type) {
        case TG3_COMPONENT_TYPE_UNSIGNED_BYTE: width = 1; break;
        case TG3_COMPONENT_TYPE_UNSIGNED_SHORT: width = 2; break;
        case TG3_COMPONENT_TYPE_UNSIGNED_INT: width = 4; break;
        default: return {};
        }
    } else {
        if (a.component_type != TG3_COMPONENT_TYPE_FLOAT) return {};
        width = size_t(type) * sizeof(float);
    }
    const size_t stride = view.byte_stride ? view.byte_stride : width;
    const auto available = view.byte_length - a.byte_offset;
    if (stride < width || available < width || (a.count-1) > (available-width)/stride) return {};
    return {data.data + view.byte_offset + a.byte_offset, size_t(a.count), stride, width};
}

const tg3_value* property(const tg3_material& mat, std::string_view ext, std::string_view key) {
    for (uint32_t i = 0; i < mat.ext.extensions_count; ++i) {
        const auto& entry = mat.ext.extensions[i];
        if (text(entry.name) != ext) continue;
        for (uint32_t j = 0; j < entry.value.object_count; ++j) {
            const auto& field = entry.value.object_data[j];
            if (text(field.key) == key) return &field.value;
        }
    }
    return nullptr;
}

float number(const tg3_value& v, float fallback) {
    return v.type == TG3_VALUE_REAL ? float(v.real_val) :
           v.type == TG3_VALUE_INT ? float(v.int_val) : fallback;
}

void material(const tg3_material& mat, GltfPrimitive& p) {
    p.material = text(mat.name);
    p.base_color = glm::vec4(glm::make_vec4(mat.pbr_metallic_roughness.base_color_factor));
    const auto* diffuse = property(mat, "KHR_materials_pbrSpecularGlossiness", "diffuseFactor");
    if (diffuse && diffuse->array_count == 4)
        for (int c = 0; c < 4; ++c) p.base_color[c] = number(diffuse->array_data[c], p.base_color[c]);
    const auto* strength = property(mat, "KHR_materials_emissive_strength", "emissiveStrength");
    p.emissive = glm::vec3(glm::make_vec3(mat.emissive_factor)) *
                 (strength ? std::clamp(number(*strength, 1.f), 0.f, 3.f) : 1.f);
}

void walk_node(const tg3_model& m, int idx, const glm::mat4& parent,
               std::vector<uint8_t>& visited, std::vector<GltfPrimitive>& out, int depth = 0) {
    if (idx < 0 || uint32_t(idx) >= m.nodes_count || depth > 256 || visited[idx]) return;
    visited[idx] = 1;
    const auto& node = m.nodes[idx];
    const auto transform = parent * node_transform(node);
    if (node.mesh >= 0 && uint32_t(node.mesh) < m.meshes_count) {
        const auto& mesh = m.meshes[node.mesh];
        const glm::mat3 normal_matrix = glm::transpose(glm::inverse(glm::mat3(transform)));
        for (uint32_t i = 0; i < mesh.primitives_count; ++i) {
            const auto& prim = mesh.primitives[i];
            if (prim.mode != TG3_MODE_TRIANGLES) continue;
            Stream pos, normal, uv;
            for (uint32_t j = 0; j < prim.attributes_count; ++j) {
                const auto& a = prim.attributes[j];
                if (text(a.key) == "POSITION") pos = stream(m, a.value, TG3_TYPE_VEC3);
                if (text(a.key) == "NORMAL") normal = stream(m, a.value, TG3_TYPE_VEC3);
                if (text(a.key) == "TEXCOORD_0") uv = stream(m, a.value, TG3_TYPE_VEC2);
            }
            if (!pos.count) continue;
            const auto indices = stream(m, prim.indices, TG3_TYPE_SCALAR);
            const size_t count = prim.indices < 0 ? pos.count : indices.count;
            if (!count || count % 3) continue;
            GltfPrimitive p{};
            if (prim.material >= 0 && uint32_t(prim.material) < m.materials_count)
                material(m.materials[prim.material], p);
            p.indices.reserve(count);
            for (size_t j = 0; j < count; ++j) {
                const uint32_t index = prim.indices < 0 ? uint32_t(j) : indices.read<uint32_t>(j);
                if (index >= pos.count) break;
                p.indices.push_back(index);
            }
            if (p.indices.size() != count) continue;
            p.vertices.reserve(pos.count);
            for (size_t j = 0; j < pos.count; ++j) {
                const glm::vec3 point = transform * glm::vec4(pos.read<glm::vec3>(j), 1.f);
                glm::vec3 n(0,1,0);
                if (j < normal.count) {
                    const auto v = normal_matrix * normal.read<glm::vec3>(j);
                    if (glm::dot(v,v) > 1e-12f) n = glm::normalize(v);
                }
                p.vertices.push_back({point, n, j < uv.count ? uv.read<glm::vec2>(j) : glm::vec2(0)});
            }
            out.push_back(std::move(p));
        }
    }
    for (uint32_t i = 0; i < node.children_count; ++i)
        walk_node(m, node.children[i], transform, visited, out, depth+1);
}

} // namespace

GltfModel load_gltf(const std::string& path) {
    GltfModel out{};
    if (!std::filesystem::exists(path)) return out;
    tinygltf3::Model model;
    tinygltf3::ErrorStack errors;
    tg3_parse_options options;
    tg3_parse_options_init(&options);
    options.images_as_is = 1;
    options.validate_indices = 1;
    if (tinygltf3::parse_file(model, errors, path.c_str(), &options) != TG3_OK) {
        log::errorf("[gltf] failed to load %s", path.c_str());
        return out;
    }
    const uint32_t scene_idx = model->default_scene < 0 ? 0u : uint32_t(model->default_scene);
    if (scene_idx >= model->scenes_count) return out;
    const auto& scene = model->scenes[scene_idx];
    std::vector<uint8_t> visited(model->nodes_count);
    for (uint32_t i = 0; i < scene.nodes_count; ++i)
        walk_node(*model.get(), scene.nodes[i], glm::mat4(1.f), visited, out.primitives);
    if (out.primitives.empty()) return out;

    // AABB across all primitives — lets the caller normalize/scale to fit.
    glm::vec3 mn(std::numeric_limits<float>::max());
    glm::vec3 mx(std::numeric_limits<float>::lowest());
    for (const auto& p : out.primitives) {
        for (const auto& v : p.vertices) {
            mn = glm::min(mn, v.position);
            mx = glm::max(mx, v.position);
        }
    }
    out.aabb_min = mn;
    out.aabb_max = mx;

    size_t total_v = 0, total_i = 0;
    for (const auto& p : out.primitives) {
        total_v += p.vertices.size();
        total_i += p.indices.size();
    }
    log::infof("[gltf] loaded %s: %zu primitives, %zu verts, %zu indices, "
               "extent=(%.2f,%.2f,%.2f)",
               path.c_str(), out.primitives.size(), total_v, total_i,
               out.aabb_max.x - out.aabb_min.x,
               out.aabb_max.y - out.aabb_min.y,
               out.aabb_max.z - out.aabb_min.z);
    return out;
}

} // namespace vibe
