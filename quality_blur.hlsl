// Remake-style centered shutter filter, adapted to Rebirth's existing PS bindings.
// Exact layout from ps_627E5599: 3 viewport blocks of 112 bytes, then mapping/context.
#ifndef BLUR_TAPS
#define BLUR_TAPS 8
#endif
cbuffer Globals : register(b0) {
    float4 G[23];
};
Texture2D<float4> ColorTexture : register(t0);
Texture2D<float4> VelocityFlatTexture : register(t1);
Texture2D<float4> VelocityTileTexture : register(t2);
int2 color_min() { return int2(asuint(G[2].xy)); }
int2 color_max() { return int2(asuint(G[2].zw)) - 1; }
float4 color_at(int2 p) { return ColorTexture.Load(int3(clamp(p,color_min(),color_max()),0)); }
float4 bilinear_color(float2 p) {
    float2 q = p - 0.5;
    int2 b = int2(floor(q)); float2 f = frac(q);
    return lerp(lerp(color_at(b),color_at(b+int2(1,0)),f.x),
                lerp(color_at(b+int2(0,1)),color_at(b+int2(1,1)),f.x),f.y);
}
float4 flat_at(float2 p) {
    float2 uv = p * G[0].zw * G[21].xy + G[21].zw;
    int2 lo = int2(asuint(G[9].xy)), hi = int2(asuint(G[9].zw))-1;
    return VelocityFlatTexture.Load(int3(clamp(int2(floor(uv*G[7].xy)),lo,hi),0));
}
float smooth01(float x) { x=saturate(x); return x*x*(3.0-2.0*x); }
float noise(float2 p) { return frac(52.9829189 * frac(dot(floor(p),float2(0.06711056,0.00583715)))); }

// Experimental v2.2 VFX protection for camera-induced smear.
// Transparent particles often inherit camera-derived velocity because they do
// not write the scene depth/velocity buffers. The pixel shader cannot recover
// Unreal emitter IDs, so use a broad emissive/high-contrast screen-space mask.
// A small neighborhood dilation also protects the soft particle halo.
float vfx_energy_score(float3 rgb) {
    float hi = max(rgb.r, max(rgb.g, rgb.b));
    float lo = min(rgb.r, min(rgb.g, rgb.b));
    float sat = (hi - lo) / max(hi, 1e-4);
    float luma = dot(rgb, float3(0.2126, 0.7152, 0.0722));
    float bright = smooth01((hi - 0.30) / 0.85);
    float chroma = smooth01((sat - 0.10) / 0.38);
    float saturated_energy = bright * (0.30 + 0.70 * chroma);
    float white_energy = smooth01((luma - 0.58) / 0.72) *
                         (1.0 - 0.65 * smooth01((sat - 0.08) / 0.30));
    return saturate(max(saturated_energy, white_energy));
}

float vfx_particle_mask(float2 p, float3 rgb) {
    float center = vfx_energy_score(rgb);
    float2 px = 1.0 / max(G[0].zw * G[0].xy, float2(1e-5, 1e-5));
    float n0 = vfx_energy_score(bilinear_color(p + float2(1.5 * px.x, 0.0)).rgb);
    float n1 = vfx_energy_score(bilinear_color(p - float2(1.5 * px.x, 0.0)).rgb);
    float n2 = vfx_energy_score(bilinear_color(p + float2(0.0, 1.5 * px.y)).rgb);
    float n3 = vfx_energy_score(bilinear_color(p - float2(0.0, 1.5 * px.y)).rgb);
    float halo = max(max(n0, n1), max(n2, n3));
    // Strongly protect the actual luminous pixel; softly dilate to its halo.
    return saturate(max(center, halo * 0.62));
}

float3 dispersed_color(float2 p,float3 center) {
#if defined(ENABLE_CA) || defined(LENS)
    float2 lo=float2(color_min()), hi=float2(color_max())+1.0;
    float2 size=max(hi-lo,1.0);
    float2 r=(p-lo)/size-0.5;
    #ifdef ENABLE_CA
    float2 o=r*dot(r,r)*0.003*size;
    float3 a=bilinear_color(p+o).rgb,b=bilinear_color(p-o).rgb;
    center=float3(a.r,center.g,b.b);
#endif
#ifdef LENS
    float k=smoothstep(.30,.68,length(r)); float2 d=float2(1.35,1.35)*k;
    return lerp(center,.25*(bilinear_color(p+(d)).rgb+bilinear_color(p+(-d)).rgb+bilinear_color(p+(float2(d.x,-d.y))).rgb+bilinear_color(p+(float2(-d.x,d.y))).rgb),.65*k);
#endif
#endif
    return center;
}
float4 main(noperspective float4 tex : TEXCOORD0, noperspective float4 pos : SV_Position) : SV_Target0 {
    float2 p = pos.xy;
    float2 colorScale = G[0].zw * G[0].xy;
    float2 colorP = p * colorScale;
    float4 center = color_at(int2(floor(colorP)));
    float4 v = flat_at(p);
    // Width-normalized clip displacement -> color pixels. Use integer viewport
    // bounds (the native shader uses these to clamp all color samples), not the
    // independent floating viewport-size constant from a particular permutation.
    float width = float(max(color_max().x - color_min().x + 1, 1));
    float2 delta = max(v.x,0.0) * 0.5 * width * float2(cos(v.y),sin(v.y));
#ifdef FORCE_PIXEL_BLUR
    // Diagnostic visualization, not an additional blur. R/G represent absolute
    // horizontal/vertical pixel motion; B is gathered tile magnitude. Brightness
    // reaches saturation at 12 pixels. No temporal accumulation or depth rejection.
    float2 flatUV = p * G[0].zw * G[21].xy + G[21].zw;
    float2 flatP = floor(flatUV * G[7].xy) + 0.5 - float2(asuint(G[9].xy));
    int2 tileLo = int2(asuint(G[16].xy)), tileHi = int2(asuint(G[16].zw))-1;
    int2 tileP = clamp(int2(floor(flatP / 16.0)), tileLo, tileHi);
    float4 tile = VelocityTileTexture.Load(int3(tileP,0));
    return float4(saturate(abs(delta)/12.0), saturate(length(tile.zw)*width*0.5/12.0),0.0);
#endif
    float3 dispersedCenter=dispersed_color(colorP,center.rgb);

    // Keep the particle's own luminous core sharp. This is evaluated before the
    // shutter gather, so particle pixels do not acquire long camera-motion trails.
    float centerParticle = vfx_particle_mask(colorP, center.rgb);
    if (centerParticle > 0.52)
        return float4(max(0.0,dispersedCenter),0.0);

    if (!all(isfinite(delta)) || length(delta) < 0.1) return float4(max(0.0,dispersedCenter),0.0);
    float jitter = noise(p) - 0.5;
    float centerDepth = abs(v.z);
    float3 sum = 0.0; float weight = 0.0;
    [loop] for (int i=0;i<BLUR_TAPS;++i) {
        float t = (float(i)+0.5+jitter)/float(BLUR_TAPS)-0.5;
        float2 tap = p + delta*t / max(abs(colorScale), float2(1e-6,1e-6));
        float4 tv=flat_at(tap);
        float d = abs(tv.z);
        // Reject substantially nearer foreground colors. The flatten pass already
        // applies the user's absolute near-distance protection to the center.
        float w = 1.0;
        if (isfinite(centerDepth) && isfinite(d) && centerDepth > 0.0)
            w = smooth01((d-centerDepth+max(25.0,centerDepth*0.15))/max(25.0,centerDepth*0.15));
        float2 neighbor=max(tv.x,0.0)*0.5*width*float2(cos(tv.y),sin(tv.y));
        if(all(isfinite(neighbor))){
            float tolerance=1.5+0.20*max(length(delta),length(neighbor));
            w*=1.0-smooth01((length(neighbor-delta)-tolerance)/(2.0*tolerance));
        }
        float2 tapColorP=tap*colorScale;
        float3 tapColor=bilinear_color(tapColorP).rgb;
        // Do not pull bright Mako/cyan-green energy pixels into the background
        // shutter average. A soft rejection avoids hard holes at particle edges.
        float tapParticle=vfx_particle_mask(tapColorP, tapColor);
        w *= 1.0 - 0.98 * tapParticle;
        w*=1.0-0.9*abs(t);
        sum += dispersed_color(tapColorP,tapColor)*w; weight += w;
    }
    return float4(max(0.0,weight > 1e-5 ? sum/weight : dispersedCenter),0.0);
}
