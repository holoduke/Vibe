#pragma once
// A mesh kept for later. Some meshes are drawn from the card and needed again in main memory only now and
// then: a car's body at its first blow, a rock's level of detail when somebody walks up to it. Such a copy
// waits here losslessly packed, in about a third of its size, and is unpacked (a millisecond per ~2 MB) when it
// is asked for: the very same vertices and indices, bit for bit, so whatever is cached by a mesh's contents
// (levels of detail, baked maps) still finds it. packed_mesh.cpp; tests/test_packed_mesh.cpp.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace vibe {

class PackedMesh {
public:
    bool   empty() const { return !verts_ && !idx_; }
    size_t vertices() const { return verts_; }
    size_t indices() const { return idx_; }
    size_t triangles() const { return idx_ / 3; }
    size_t bytes() const { return v_.capacity() + i_.capacity() + turn_.capacity(); }

    // V: plain data whose size is a multiple of 4 (floats). A mesh the packer cannot take is kept as it is.
    template <class V> void pack(const std::vector<V>& verts, const std::vector<uint32_t>& idx) {
        static_assert(sizeof(V) % 4 == 0 && sizeof(V) <= 256);
        pack(verts.data(), verts.size(), sizeof(V), idx.data(), idx.size());
    }
    template <class V> void unpack(std::vector<V>& verts, std::vector<uint32_t>& idx) const {
        static_assert(sizeof(V) % 4 == 0 && sizeof(V) <= 256);
        verts.resize(verts_); idx.resize(idx_);
        unpack(verts.data(), sizeof(V), idx.data());
    }

private:
    void pack(const void* verts, size_t nv, size_t stride, const uint32_t* idx, size_t ni);
    void unpack(void* verts, size_t stride, uint32_t* idx) const;

    size_t verts_ = 0, idx_ = 0;
    bool   raw_v_ = false, raw_i_ = false;      // (kept as they were)
    std::vector<uint8_t> v_, i_;
    std::vector<uint8_t> turn_;                 // two bits a triangle: the index packer may start a triangle at another corner
};

}  // namespace vibe
