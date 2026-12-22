// Test the final, displaced water point against the boat as drawn. Keep
// the mask inside the strakes so it never cuts a moat into the sea.
// Local +z runs aft. Dimensions and bow taper follow make_speedboat.py.
bool speedboat_dry(vec3 world, float ray_t) {
    int count=int(scene.boat_hulls[0].w);
    if (count==0 || ray_t<scene.boat_hulls[1].w || ray_t>scene.boat_hulls[2].w) return false;
    for (int i=0;i<count;++i) {
        vec3 delta=world-vec3(scene.boat_hulls[3*i]);
        if (dot(delta,delta)>16.0f) continue;
        vec3 right=vec3(scene.boat_hulls[3*i+1]);
        vec3 up=vec3(scene.boat_hulls[3*i+2]);
        float x=abs(dot(delta,right)), y=dot(delta,up), z=dot(delta,cross(right,up));
        if (y<-.08f || y>1.55f || z>3.44f || z< -3.4f || x>1.16f) continue;
        // The cockpit sole is 2 cm below the design waterline. The closed
        // foredeck starts 60 cm ahead of the origin and rises towards the bow.
        if (z<-.65f && y<.55f) continue;
        float bow=max(0.0f,(.552f-z)/4.002f);
        float chine=.95f*(1.0f-pow(bow,1.75f));
        float sheer=1.15f*(1.0f-pow(bow,2.35f));
        if (x<mix(chine,sheer,smoothstep(-.08f,.60f,y))) return true;
    }
    return false;
}
