// Half-height and bounding sphere of each resting shape, shared with the mesh tests.
// Order follows the species after the wild flora in plant_lists.glsl.
#ifdef __cplusplus
inline
#endif
float floor_centre(int k) {
    if (k>=5) return 0.106f;
    return k==0 ? 0.18f : k==1 ? 0.26f : k==2 ? 0.13f : 0.075f;
}
#ifdef __cplusplus
inline
#endif
float floor_radius(int k) {
    if (k>=5) return 0.48f;
    return k==0 ? 1.21f : k==1 ? 0.82f : k==2 ? 0.79f : k==3 ? 0.51f : 0.39f;
}


// Each parent group gets one opportunity for a trunk or stump. The
// smaller material collects in pockets and the litter deepens in autumn.
#ifdef __cplusplus
inline
#endif
int floor_pick(float cover, float root, float slope2, float bend, float pocket,
               float autumn, bool pine, bool anchor, float roll, float fine) {
    if (cover<=0.0f || slope2>0.34f || bend>0.32f) return -1;
    if (anchor && root<0.52f && cover>0.32f && slope2<0.158f && bend<0.22f) {
        if (roll<0.095f*cover && bend<0.155f) return 0;
        if (roll<0.157f*cover) return 1;
    }
    if (root<0.74f && slope2<0.19f && bend<0.21f && roll>0.87f && fine<0.72f*cover) return 2;
    float drift=cover*(0.37f+0.63f*pocket);
    if (fine<drift*(0.12f+0.085f*autumn) && pocket>0.38f) return 4;
    if (fine<drift*(pine ? 0.225f : 0.54f+0.26f*autumn)) {
        // Trade some leaf drifts for living colonies. Keep the same number
        // of placements. The pocket field changes over several metres.
        if (root<0.74f && pocket>0.32f && bend<0.21f && slope2<0.24f) {
            if (pine && roll<0.74f) return 6;
            if (!pine && roll<0.61f-0.44f*autumn) return 5;
            if (!pine && pocket>0.54f && roll>0.68f) return 6;
        }
        return 3;
    }
    return -1;
}
