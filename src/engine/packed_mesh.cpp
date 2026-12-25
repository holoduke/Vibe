#include "engine/packed_mesh.h"

#include <meshoptimizer.h>

#include <algorithm>
#include <cstring>

namespace vibe {

void PackedMesh::pack(const void* verts, size_t nv, size_t stride, const uint32_t* idx, size_t ni) {
    *this = PackedMesh{};
    verts_ = nv; idx_ = ni;
    if (nv) {
        std::vector<uint8_t> b(meshopt_encodeVertexBufferBound(nv, stride));
        const size_t n = meshopt_encodeVertexBuffer(b.data(), b.size(), verts, nv, stride);
        raw_v_ = !n || n >= nv * stride;
        const uint8_t* from = raw_v_ ? static_cast<const uint8_t*>(verts) : b.data();
        v_.assign(from, from + (raw_v_ ? nv * stride : n));      // (its own size: no slack is kept)
    }
    if (!ni) return;
    // The packer wants whole triangles over vertices that exist.
    bool ok = ni % 3 == 0 && nv > 0 && *std::max_element(idx, idx + ni) < nv;
    if (ok) {
        std::vector<uint8_t> b(meshopt_encodeIndexBufferBound(ni, nv));
        const size_t n = meshopt_encodeIndexBuffer(b.data(), b.size(), idx, ni);
        std::vector<uint32_t> back(ni);
        ok = n && meshopt_decodeIndexBuffer(back.data(), ni, sizeof(uint32_t), b.data(), n) == 0;
        std::vector<uint8_t> turn((ni / 3 + 3) / 4, 0);
        for (size_t t = 0; ok && t < ni / 3; ++t) {
            const uint32_t *a = idx + 3 * t, *c = back.data() + 3 * t;
            unsigned k = 0;
            while (k < 3 && !(a[0] == c[k] && a[1] == c[(k + 1) % 3] && a[2] == c[(k + 2) % 3])) ++k;
            ok = k < 3;
            turn[t / 4] = uint8_t(turn[t / 4] | (k & 3u) << (2 * (t % 4)));
        }
        if (ok) { i_.assign(b.data(), b.data() + n); turn_ = std::move(turn); }
    }
    if (!ok) {
        raw_i_ = true;
        i_.assign(reinterpret_cast<const uint8_t*>(idx), reinterpret_cast<const uint8_t*>(idx + ni));
    }
}

void PackedMesh::unpack(void* verts, size_t stride, uint32_t* idx) const {
    // (what pack() wrote in this very run is what is read here: the decoders cannot fail on it)
    if (verts_) {
        if (raw_v_) std::memcpy(verts, v_.data(), v_.size());
        else        meshopt_decodeVertexBuffer(verts, verts_, stride, v_.data(), v_.size());
    }
    if (!idx_) return;
    if (raw_i_) { std::memcpy(idx, i_.data(), i_.size()); return; }
    meshopt_decodeIndexBuffer(idx, idx_, sizeof(uint32_t), i_.data(), i_.size());
    for (size_t t = 0; t < idx_ / 3; ++t) {
        const unsigned k = (turn_[t / 4] >> (2 * (t % 4))) & 3u;
        if (k) std::rotate(idx + 3 * t, idx + 3 * t + k, idx + 3 * t + 3);
    }
}

}  // namespace vibe
