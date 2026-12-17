// Optional one-frame history for the split full-screen water draw only.
// Cache the unlit terrain material or terrain-only sun visibility. Current
// intersections, normals, lighting, object motion and foam always stay live.
// One invocation per covered pixel. No sampling of neighbouring records.
#include "water_history_rules.glsl"

struct WaterRecord {
    vec3 position;
    uint stamp;
    vec3 value;
    uint normal;
};
layout(buffer_reference, std430, buffer_reference_align=16) buffer WaterHistory {
    WaterRecord records[];
};

// Read or write exactly one of the two kinds per pixel. The CPU invalidates
// on camera, projection, resolution, sunlight or full height texture changes.
int water_slot(bool shadow) {
    uint flags = scene.water_history.w;
    if ((flags & (shadow ? 2u : 1u)) == 0u || gl_HelperInvocation) return -1;
    uvec2 pixel = uvec2(gl_FragCoord.xy);
    return water_history_slot(pixel.x, pixel.y, scene.water_history.z, flags >> 2u);
}

bool water_writing() {
    return water_history_write(uint(gl_FragCoord.x), uint(gl_FragCoord.y), uint(scene.rt_flags.w));
}

void water_publish(int slot, bool shadow, vec3 position, vec3 normal, vec3 value) {
    if (slot < 0 || !water_writing()) return;
    WaterHistory dest = WaterHistory(scene.water_history.xy);
    dest.records[slot] = WaterRecord(position, water_history_stamp(uint(scene.rt_flags.w), shadow),
                                    value, packSnorm4x8(vec4(normal, 0.0)));
}

bool water_previous(int slot, bool shadow, vec3 position, vec3 normal, float tolerance, out vec3 value) {
    if (slot < 0 || water_writing()) return false;
    WaterHistory src = WaterHistory(scene.water_history.xy);
    WaterRecord r = src.records[slot];
    if (!water_history_match(r.stamp, uint(scene.rt_flags.w), shadow, position, r.position, tolerance))
        return false;
    if (!shadow && packSnorm4x8(vec4(normal, 0.0)) != r.normal) return false;
    value = r.value;
    return true;
}
