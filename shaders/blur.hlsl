// Motion blur for Final Fantasy VII Remake (Unreal Engine 4, Direct3D 11).
//
// It stands in for the game's own motion blur filter, and is built the way the
// ones in the Assassin's Creed add-ons are, so the same settings mean the same
// thing. It reads the scene colour (t0), the velocity buffer (t1, R16G16_UNORM,
// with the camera's motion added by the other shader of this add-on) and the
// depth (t2):
//
//  - Each pixel is averaged along its own velocity, from half a blur behind to
//    half ahead, as if the shutter had stayed open for `shutter` of a frame,
//    with taps spread by noise.
//  - The blur is never longer than `max_length` of the screen height.
//  - Things near the camera are kept sharp, and do not lend their colour to the
//    blur of things behind them: the player's character, when the camera turns
//    round it, is the reason. The distance comes from the depth the way
//    Unreal's shaders do it, with View.InvDeviceZToWorldZTransform (b1, vector
//    57 of the View constants): d * x + y + 1 / (d * z - w), in centimetres.
//
// The velocity is decoded the way Unreal's shaders do: (enc - 0.499992) *
// 4.008016, in clip space (2 across the screen, y up), and is the current
// position minus the previous one.

cbuffer constants : register(b0)
{
    float shutter;    // the part of a frame's motion that is blurred
    float max_length; // longest blur, as a fraction of the screen height
    float samples;    // taps along the blur
    float frame;      // changes every frame, moves the noise
    float near_cm;    // distance below which things are kept sharp
    float debug;      // 1 = show the velocity instead of the image
    float ca_strength;
    float viewport_fix;
    float4 output_rect; // actual raster viewport: x,y,width,height
    float dilate;
    float lens; float2 padding;
};

cbuffer depth_params : register(b1)
{
    float4 inv_z; // View.InvDeviceZToWorldZTransform
};

cbuffer render_view : register(b2)
{
    float4 unused114_120[7];
    float4 view_min; // c121
    float4 view_size; // c122
};

Texture2D<float4> color_tex : register(t0);
Texture2D<float4> vel_tex : register(t1);
Texture2D<float4> depth_tex : register(t2);
SamplerState linear_clamp : register(s0);
RWTexture2D<float4> target : register(u0);

float2 scene_uv(float2 uv,float4 rect,float2 extent)
{
    return (rect.xy+clamp(uv*rect.zw,0.5,rect.zw-0.5))/extent;
}
float4 scene_at(float2 uv,float4 rect,float2 extent)
{
    float4 c = color_tex.SampleLevel(linear_clamp, scene_uv(uv,rect,extent), 0.0);
    if (ca_strength <= 0.0 && lens<=0) return c;
    float2 radial = uv - 0.5;
    if(ca_strength>0){float2 offset = radial * dot(radial, radial) * (0.006 * ca_strength);
    float3 a=color_tex.SampleLevel(linear_clamp,scene_uv(uv+offset,rect,extent),0).rgb;
    float3 b=color_tex.SampleLevel(linear_clamp,scene_uv(uv-offset,rect,extent),0).rgb;
    c.rgb=float3(a.r,c.g,b.b);}
    if(lens<=0)return c;
    float k=smoothstep(.30,.68,length(radial)); float2 d=1.8*k*lens/max(rect.zw,1.0);
    c.rgb=lerp(c.rgb,.25*(color_tex.SampleLevel(linear_clamp,scene_uv(uv+(d),rect,extent),0).rgb+color_tex.SampleLevel(linear_clamp,scene_uv(uv+(-d),rect,extent),0).rgb+color_tex.SampleLevel(linear_clamp,scene_uv(uv+(float2(d.x,-d.y)),rect,extent),0).rgb+color_tex.SampleLevel(linear_clamp,scene_uv(uv+(float2(-d.x,d.y)),rect,extent),0).rgb),.65*k);
    return c;
}

float smooth01(float x)
{
    x = saturate(x);
    return x * x * (3.0 - 2.0 * x);
}

// Map normalized view UV to the active render rectangle, not its allocation.
float4 guide_rect(float2 extent)
{
    bool valid=viewport_fix>0.5 && all(isfinite(view_min.xy)) && all(isfinite(view_size.xy))
        && all(view_min.xy>=0) && all(view_size.xy>=1)
        && all(view_min.xy+view_size.xy<=extent+0.5);
    return valid?float4(round(view_min.xy),round(view_size.xy)):float4(0,0,extent);
}
int2 guide_pixel(float2 uv,float4 rect)
{
    return int2(clamp(floor(rect.xy+uv*rect.zw),rect.xy,rect.xy+rect.zw-1));
}
float distance_at(float2 uv,float4 rect,bool foreground)
{
    int2 p=guide_pixel(uv,rect);
    float d=depth_tex.Load(int3(p,0)).x;
    // UE4 reverse Z: the largest device depth belongs to the closest surface.
    // Only expand the center protection at reduced resolution; taps stay cheap.
    [branch] if(foreground){
        int2 lo=int2(rect.xy),hi=int2(rect.xy+rect.zw)-1;
        d=max(d,depth_tex.Load(int3(clamp(p+int2(-1,0),lo,hi),0)).x);
        d=max(d,depth_tex.Load(int3(clamp(p+int2(1,0),lo,hi),0)).x);
        d=max(d,depth_tex.Load(int3(clamp(p+int2(0,-1),lo,hi),0)).x);
        d=max(d,depth_tex.Load(int3(clamp(p+int2(0,1),lo,hi),0)).x);
    }
    return abs(d*inv_z.x+inv_z.y+1.0/(d*inv_z.z-inv_z.w));
}

// Interleaved gradient noise: spreads the taps so a few of them don't band.
float noise(uint2 p, float f)
{
    return frac(52.9829189 * frac(dot(float2(p) + f * 5.588238, float2(0.06711056, 0.00583715))));
}

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint width, height;
    target.GetDimensions(width, height);
    if (id.x >= width || id.y >= height)
        return;

    float2 extent=float2(width,height);
    float4 rect=viewport_fix>0.5?output_rect:float4(0,0,extent);
    if(any(float2(id.xy)<rect.xy)||any(float2(id.xy)>=rect.xy+rect.zw))return;
    float2 size=rect.zw;
    float2 uv=(float2(id.xy)-rect.xy+0.5)/size;
    uint vw,vh,dw,dh;
    vel_tex.GetDimensions(vw,vh);
    depth_tex.GetDimensions(dw,dh);
    float4 vr=guide_rect(float2(vw,vh)),dr=guide_rect(float2(dw,dh));
    bool reduced=viewport_fix>0.5&&any(dr.zw+1.0<size);
    bool foreground=reduced&&dilate>0.5&&near_cm>0;
    int2 vp=guide_pixel(uv,vr);
    float2 enc = vel_tex.Load(int3(vp, 0)).xy;
    float2 v_clip = (enc - 0.499992) * 4.008016;
    // Clip space to UV: half as long, and y runs the other way.
    float2 mv = float2(v_clip.x * 0.5, v_clip.y * -0.5);

    float4 here = scene_at(uv,rect,extent);
    if(debug>1.5){float m=1.0-smooth01((distance_at(uv,dr,foreground)-near_cm)/(0.4*near_cm+1.0));target[id.xy]=float4(m,m,m,1);return;}

    if (debug > 0.5)
    {
        // Red and green: how far the pixel moved sideways and up or down.
        target[id.xy] = float4(saturate(abs(mv) * 20.0), 0.0, 1.0);
        return;
    }

    // The blur's length: the velocity, the shutter, and the fade that keeps
    // near things sharp.
    float fade = smooth01((distance_at(uv,dr,foreground) - near_cm) / (0.4 * near_cm + 1.0));
    float2 v = mv * shutter * fade;

    float aspect = size.x / size.y;
    float len = length(v * float2(aspect, 1.0));
    if (len > max_length)
    {
        v *= max_length / len;
        len = max_length;
    }

    // Less than a pixel of motion: nothing to blur.
    if (len * size.y < 1.0)
    {
        target[id.xy] = here;
        return;
    }

    const int n = samples >= 12.0 ? 16 : 8;
    float jitter = noise(id.xy, frame) - 0.5;
    // Adaptive reconstruction: compare motion in output pixels and relative depth.
    float z0 = distance_at(uv,dr,false);
    float2 motion0 = mv * size;
    float3 sum = here.rgb * 0.40;
    float weight = 0.40;
    [loop]
    for (int i = 0; i < n; ++i)
    {
        // From half a blur behind to half ahead, each tap moved a little by the
        // noise inside its own slot.
        float t = (float(i) + 0.5 + jitter) / float(n) - 0.5;
        float2 tap_uv = uv + v * t;
        // A near tap does not count: it would drag the near thing into the
        // blur of what is behind it.
        if (any(tap_uv < 0.0) || any(tap_uv > 1.0)) continue;
        float z1 = distance_at(tap_uv,dr,false);
        float2 e1 = vel_tex.Load(int3(guide_pixel(tap_uv,vr),0)).xy;
        float2 motion1 = (e1 - 0.499992) * float2(2.004008,-2.004008) * size;
        float delta = length(motion1-motion0);
        float tolerance = 2.5 + 0.35 * max(length(motion0),length(motion1));
        float velocity_weight = 1.0-smooth01((delta-tolerance)/(2.0*tolerance));
        float depth_weight = 1.0;
        if (isfinite(z0) && isfinite(z1)) {
            float relative_depth = abs(z1-z0)/max(min(z0,z1),10.0);
            depth_weight = 1.0-smooth01((relative_depth-0.05)/0.25);
        }
        // Depth alone must not freeze scenery during coherent camera motion.
        float compatibility = velocity_weight * lerp(depth_weight,1.0,velocity_weight*0.95);
        float near_weight = smooth01((z1-near_cm)/(0.4*near_cm+1.0));
        if (!isfinite(near_weight)) near_weight = 1.0;
        float shutter_weight = 1.0-0.45*abs(t)*2.0;
        float w = compatibility * near_weight * shutter_weight;
        // Bounded foreground sweep: accept only near taps whose motion reaches this pixel.
        {
            float2 sweep22 = motion1 * shutter;
            float2 offset22 = v * size * t;
            float depth22 = z0;
            float sample22 = z1;
            if (depth22 > sample22 && sample22 > 0.0 && isfinite(depth22) && all(isfinite(sweep22))) {
                float speed22 = length(sweep22);
                float2 dir22 = sweep22 / max(speed22,0.001);
                float proj22 = dot(offset22,dir22);
                float cross22 = length(offset22-dir22*proj22);
                float cover22 = saturate(1.0-cross22/1.5)*saturate(0.5*speed22-abs(proj22)+0.5);
                cover22 *= smooth01((speed22-1.0)/3.0)*saturate((depth22-sample22)/max(depth22*0.15,0.001));
                w=max(w,0.22*cover22*shutter_weight);
            }
        }
        sum += scene_at(tap_uv,rect,extent).rgb * w;
        weight += w;
    }
    // Every tap near: nothing to blur with.
    float3 color = weight > 0.0 ? sum / weight : here.rgb;
    target[id.xy] = float4(color, here.a);
}
