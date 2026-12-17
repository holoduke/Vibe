#pragma once
#include "engine/startup_cache.h"
#include <algorithm>

namespace vibe::startup {
// Apply an edit to a disjoint rectangle once. Cache the sculpt and its
// reference together. Reads into scratch keep both inputs intact on a
// corrupt hit, so a failed read can never apply an edit twice.
struct HeightTile {
    int x, z, width, height;
    template<class Edit>
    bool apply(Key key, const std::string& path, int stride, std::vector<float>& sculpt,
               std::vector<float>* reference, Edit edit) const {
        const size_t count = size_t(width)*height;
        auto row = [&](int j) { return size_t(z+j)*stride+x; };
        key.add(x); key.add(z); key.add(width); key.add(height); key.add(stride);
        key.add(bool(reference));
        for (int j=0; j<height; ++j) {
            key.bytes(sculpt.data()+row(j),width*sizeof(float));
            if (reference) key.bytes(reference->data()+row(j),width*sizeof(float));
        }
        Entry entry("channel-v1",key);
        entry.path = path;
        std::vector<float> result(count), base(reference ? count : 0);
        const bool hit = entry.load({result,base});
        for (int j=0; j<height; ++j) {
            const size_t out=row(j), in=size_t(j)*width;
            if (!hit) for (int i=0; i<width; ++i) {
                const float h=sculpt[out+i];
                result[in+i]=edit(x+i,z+j,h);
                if (reference) {
                    const float b=(*reference)[out+i];
                    base[in+i]=b==h ? result[in+i] : edit(x+i,z+j,b);
                }
            }
            std::copy_n(result.data()+in,width,sculpt.data()+out);
            if (reference) std::copy_n(base.data()+in,width,reference->data()+out);
        }
        if (!hit) entry.save({result,base});
        return hit;
    }
};
} // namespace vibe::startup
