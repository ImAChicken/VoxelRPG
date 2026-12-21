// Caribbean shoreline, shared by voxel and surface-net terrain.
// uSubmerged: 1 the eye's under water and each surface fogs itself; 2 the screen passes do it (render/Underwater.h)
uniform int uSubmerged;
vec3 reefLight(vec3 base, float up, float sunlight) {
    if(uCoastal==0 || uSubmerged==2 || vDist>=96.0 || vWorld.y>162.0 || vWorld.y<138.0) return base;
    float weight=(1.0-smoothstep(56.0,96.0,vDist))*max(up,0.0);
    float depth=160.0-vWorld.y;
    float wet=smoothstep(-2.0,0.0,depth);
    base*=mix(vec3(1),vec3(0.70,0.83,0.88),weight*wet);
    if(depth>0.0 && sunlight>0.01) {
        vec2 p=vWorld.xz*1.35;
        p+=0.58*sin(p.yx*0.81+uTime*0.85);
        float ridge=abs(sin(p.x+uTime*0.4)+sin(p.y-uTime*0.52));
        base+=vec3(0.08,0.19,0.16)*(1.0-smoothstep(0.0,0.27,ridge))*weight*
              sunlight*smoothstep(0.0,1.5,depth)*exp(-depth*0.074);
    }
    return base;
}

vec3 reefFog(vec3 base) {
    if(uSubmerged!=1) return base;
    vec3 transmission=exp(-vec3(0.085,0.043,0.031)*vDist);
    return mix(vec3(0.012,0.28,0.54)*uSkyLight,base,transmission);
}
