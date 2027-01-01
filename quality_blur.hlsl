// Remake-style centered shutter filter, adapted to Rebirth's existing PS bindings.
// Exact layout from ps_627E5599: 3 viewport blocks of 112 bytes, then mapping/context.
#ifndef BLUR_TAPS
#define BLUR_TAPS 8
#endif
cbuffer Globals : register(b0) {
    float4 G[23];
};
// G[22] is the game's MotionBlurContext, which this filter does not read. The
// add-on writes the lens settings there for each draw of this filter:
//   x = peripheral defocus intensity 0..1, y = its radius 0..1 (the size of the clear
//   centre), z = chromatic aberration intensity 0..1, w = LENS_MAGIC.
// Without the magic number the values are the game's own, and the effects stay off.
#define LENS_MAGIC 1234.5
static const bool lens_valid = (G[22].w == LENS_MAGIC);
static const float lens_amount = lens_valid ? saturate(G[22].x) : 0.0;
static const float lens_radius = lens_valid ? saturate(G[22].y) : 0.5;
static const float ca_amount = lens_valid ? saturate(G[22].z) : 0.0;
// G[3] is also unread by this filter. The add-on writes the particle trail suppression there, 0..1.
static const float trail_amount = lens_valid ? saturate(G[3].x) : 0.0;
float lum(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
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
float3 dispersed_color(float2 p,float3 center) {
    [branch] if (lens_amount <= 0.0 && ca_amount <= 0.0) return center;
    float2 lo=float2(color_min()), hi=float2(color_max())+1.0;
    float2 size=max(hi-lo,1.0);
    float2 r=(p-lo)/size-0.5;
    // Chromatic aberration: red and blue pulled apart along the radius, more at the edges.
    // 50% is the strength of the old on/off setting, 100% twice that.
    [branch] if (ca_amount > 0.0) {
        float2 o=r*dot(r,r)*0.006*ca_amount*size;
        float3 a=bilinear_color(p+o).rgb,b=bilinear_color(p-o).rgb;
        center=float3(a.r,center.g,b.b);
    }
    // Peripheral defocus: a soft blur that starts at the radius and grows to the corners.
    // The radius is where it starts: 0% blurs from the centre, 100% only the far corners.
    // 50% is the old fixed start (0.30 of the screen's half-diagonal span).
    [branch] if (lens_amount > 0.0) {
        float edge0 = 0.60 * lens_radius;
        float k=smoothstep(edge0, edge0 + 0.38, length(r));
        float2 d=float2(1.8,1.8)*k*lens_amount;
        return lerp(center,.25*(bilinear_color(p+(d)).rgb+bilinear_color(p+(-d)).rgb+bilinear_color(p+(float2(d.x,-d.y))).rgb+bilinear_color(p+(float2(-d.x,d.y))).rgb),.65*k*lens_amount);
    }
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
    if (!all(isfinite(delta)) || length(delta) < 0.1) return float4(max(0.0,dispersedCenter),0.0);
    float jitter = noise(p) - 0.5;
    float centerDepth = abs(v.z);
    // Particle trails. Particles are drawn after the depth buffer, so the blur takes them for the
    // background behind them and drags them along the camera's motion. Two things limit that:
    // a tap may not be much brighter than the pixel it is blurred into (a bright speck then no
    // longer streaks over its neighbours), and a pixel that is itself a bright outlier against what
    // it would blur into keeps its own colour (the speck stays a speck).
    const float centerLum = lum(dispersedCenter);
    float trailCap = 1e30;
    [branch] if (trail_amount > 0.0)
        trailCap = max(centerLum, 0.02) * (1.0 + 16.0 * pow(0.15 / 16.0, trail_amount));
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
            w = smooth01((d-centerDepth+max(35.0,centerDepth*0.25))/max(35.0,centerDepth*0.25));
        float2 neighbor=max(tv.x,0.0)*0.5*width*float2(cos(tv.y),sin(tv.y));
        if(all(isfinite(neighbor))){
            float tolerance=2.5+0.35*max(length(delta),length(neighbor));
            float align21=saturate(dot(neighbor,delta)/max(length(neighbor)*length(delta),0.001));
            w=lerp(w,1.0,0.35*pow(align21,8.0)*w);
            w*=1.0-smooth01((length(neighbor-delta)-tolerance)/(2.0*tolerance));
        }
        // Bounded foreground sweep: accept only near taps whose motion reaches this pixel.
        {
            float2 sweep22 = neighbor;
            float2 offset22 = delta * t;
            float depth22 = centerDepth;
            float sample22 = d;
            if (depth22 > sample22 && sample22 > 0.0 && isfinite(depth22) && all(isfinite(sweep22))) {
                float speed22 = length(sweep22);
                float2 dir22 = sweep22 / max(speed22,0.001);
                float proj22 = dot(offset22,dir22);
                float cross22 = length(offset22-dir22*proj22);
                float cover22 = saturate(1.0-cross22/1.5)*saturate(0.5*speed22-abs(proj22)+0.5);
                cover22 *= smooth01((speed22-1.0)/3.0)*saturate((depth22-sample22)/max(depth22*0.15,0.001));
                w=max(w,0.22*cover22*1.0);
            }
        }
        w*=1.0-0.9*abs(t);
        float2 tapColorP=tap*colorScale;
        float3 tapColor = dispersed_color(tapColorP,bilinear_color(tapColorP).rgb);
        [branch] if (trail_amount > 0.0) { float tapLum = lum(tapColor); if (tapLum > trailCap) tapColor *= trailCap / tapLum; }
        sum += tapColor*w; weight += w;
    }
    float3 blurred = weight > 1e-5 ? sum/weight : dispersedCenter;
    [branch] if (trail_amount > 0.0) {
        float outlier = saturate((centerLum / max(lum(blurred), 0.02) - 2.0) / 4.0);
        blurred = lerp(blurred, dispersedCenter, trail_amount * outlier);
    }
    return float4(max(0.0,blurred),0.0);
}
