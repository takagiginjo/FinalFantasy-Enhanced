// v1.3: native camera reprojection and segmentation, with user-controlled camera contribution.
cbuffer Globals : register(b0)
{
    float MotionBlur_AspectRatio;
    float MotionBlur_VelocityScale;
    float MotionBlur_VelocityScaleForTiles;
    float MotionBlur_VelocityMax;
    float MotionBlur_Segmentation;
    row_major float4x4 MotionBlur_ClipToPrevClip;

    float2 Velocity_Extent;
    float2 Velocity_ExtentInverse;
    float2 Velocity_ScreenPosToViewportScale;
    float2 Velocity_ScreenPosToViewportBias;
    uint2 Velocity_ViewportMin;
    uint2 Velocity_ViewportMax;
    float2 Velocity_ViewportSize;
    float2 Velocity_ViewportSizeInverse;
    float2 Velocity_UVViewportMin;
    float2 Velocity_UVViewportMax;
    float2 Velocity_UVViewportSize;
    float2 Velocity_UVViewportSizeInverse;
    float2 Velocity_UVViewportBilinearMin;
    float2 Velocity_UVViewportBilinearMax;

    float2 VelocityFlat_Extent;
    float2 VelocityFlat_ExtentInverse;
    float2 VelocityFlat_ScreenPosToViewportScale;
    float2 VelocityFlat_ScreenPosToViewportBias;
    uint2 VelocityFlat_ViewportMin;
    uint2 VelocityFlat_ViewportMax;
    float2 VelocityFlat_ViewportSize;
    float2 VelocityFlat_ViewportSizeInverse;
    float2 VelocityFlat_UVViewportMin;
    float2 VelocityFlat_UVViewportMax;
    float2 VelocityFlat_UVViewportSize;
    float2 VelocityFlat_UVViewportSizeInverse;
    float2 VelocityFlat_UVViewportBilinearMin;
    float2 VelocityFlat_UVViewportBilinearMax;

    float2 VelocityTile_Extent;
    float2 VelocityTile_ExtentInverse;
    float2 VelocityTile_ScreenPosToViewportScale;
    float2 VelocityTile_ScreenPosToViewportBias;
    uint2 VelocityTile_ViewportMin;
    uint2 VelocityTile_ViewportMax;
    float2 VelocityTile_ViewportSize;
    float2 VelocityTile_ViewportSizeInverse;
    float2 VelocityTile_UVViewportMin;
    float2 VelocityTile_UVViewportMax;
    float2 VelocityTile_UVViewportSize;
    float2 VelocityTile_UVViewportSizeInverse;
    float2 VelocityTile_UVViewportBilinearMin;
    float2 VelocityTile_UVViewportBilinearMax;

    // Added by the add-on, behind the game's 432 bytes.
    float camera_strength; // how much of the camera's motion goes in, 1 = as it is
    float max_length;      // longest blur, as a share of the screen height
    float near_cm;         // things nearer than this are kept sharp
    float debug;           // 1 = blur sideways as long as allowed, except what is kept sharp

};

// The View constants, only what is read here, as vectors:
//   73 = View_InvDeviceZToWorldZTransform
//   138 to 141 = View_ClipToPrevClip, 142 to 145 = View_ClipToPrevClipWithoutTranslation
cbuffer View : register(b1)
{
    float4 V[146];
};

Texture2D<float4> VelocityTexture : register(t0);
Texture2D<float4> DepthTexture : register(t1);
RWTexture2D<float4> DestinationVelocityFlatTexture : register(u0);
RWTexture2D<float4> DestinationVelocityTileTexture : register(u1);

groupshared float4 Tile[256];

float smooth01(float x)
{
    x = saturate(x);
    return x * x * (3.0 - 2.0 * x);
}

// The shorter and the longer blur of two threads, as the game keeps them: xy the
// shorter, zw the longer, each a length and an angle.
float4 merge(float4 a, float4 b)
{
    float4 r;
    r.xy = (a.x < b.x) ? a.xy : b.xy;
    r.zw = (b.z < a.z) ? a.zw : b.zw;
    return r;
}

[numthreads(16, 16, 1)]
void main(uint3 tid : SV_DispatchThreadID, uint3 gid : SV_GroupID, uint gi : SV_GroupIndex)
{
    uint2 p = min(max(tid.xy + Velocity_ViewportMin, Velocity_ViewportMin), Velocity_ViewportMax - 1);

    float4 vel = VelocityTexture.Load(int3(p, 0));
    float depth = DepthTexture.Load(int3(p, 0)).x;

    // The pixel's clip position, y up.
    float2 ndc;
    ndc.x = (float(p.x - Velocity_ViewportMin.x) + 0.5) * 2.0 * Velocity_ViewportSizeInverse.x - 1.0;
    ndc.y = -((float(p.y - Velocity_ViewportMin.y) + 0.5) * 2.0 * Velocity_ViewportSizeInverse.y - 1.0);

    // Where it was last frame: with the camera's translation when there is
    // something there, without it for the sky.
    float3 prev;
    if (depth > 0.0)
        prev = ndc.x * V[138].xyw + ndc.y * V[139].xyw + depth * V[140].xyw + V[141].xyw;
    else
        prev = ndc.x * V[142].xyw + ndc.y * V[143].xyw + V[145].xyw;
    float2 cam = abs(prev.z) > 1.0e-6 ? ndc - prev.xy / prev.z : float2(0.0, 0.0);
    cam = all(isfinite(cam)) ? clamp(cam, -2.0, 2.0) : float2(0.0, 0.0); // the camera's motion, clip space, current minus previous

    // Something wrote a velocity here: an object.
    bool written = vel.x > 0.0;
    float2 obj = clamp((vel.xy - 0.5000076294) * 4.00018310546875, -2.0, 2.0);

    // A is the motion the blur follows, B the motion of an object against the camera.
    float2 A = written ? obj : cam;
    float2 B = written ? (obj - cam) : float2(0.0, 0.0);

    // Lengths in the width's units: y is brought to them by the aspect ratio.
    float ay = MotionBlur_AspectRatio * A.y;
    float by = MotionBlur_AspectRatio * B.y;
    float len1 = length(float2(A.x, ay));
    float len2 = length(float2(B.x, by));
    float angle = len1 > 1.0e-6 ? atan2(-ay, A.x) : 0.0;

    // The distance from the camera, as the game works it out (ConvertFromDeviceZ).
    float lin = depth * V[73].x + V[73].y + 1.0 / (depth * V[73].z - V[73].w);
    float dist = (depth > 1.0e-7) ? lin : 1.0e9; // the sky is far

    // Near things are kept sharp, and do not lend their motion to what is behind.
    float sharp = near_cm <= 0.0 ? 1.0 : smooth01((dist - near_cm) / (0.4 * near_cm + 1.0));

    // Restore the part of total screen motion removed by native segmentation.
    // Zero strength leaves the native length (before optional protection/cap).
    // Also works if static geometry has a written camera-inclusive velocity.
    float native_len = lerp(len1, min(len1, len2), saturate(MotionBlur_Segmentation));
    float cap = max_length * 2.0 * MotionBlur_AspectRatio;
    float len = min(native_len + max(len1 - native_len, 0.0) * camera_strength, max(native_len, cap));
    // Quality renderer consumes full shutter-scaled clip displacement, not
    // native segmentation. Retain the polar encoding and linear depth.
    if (camera_strength < 0.0)
        len = min(len1 * max(-camera_strength - 1.0, 0.0), cap);
    len *= sharp;
    if (debug > 0.5)
    {
        len = cap * sharp;
        angle = 0.0;
    }

    bool inside = all(tid.xy < uint2(Velocity_ViewportSize));
    if (inside)
        {
        // The quality PS consumes the angle directly. Keep it nonnegative so
        // unsigned packed float render targets cannot discard negative angles.
        // Native consumers use the length/depth; tile reduction retains signed angle.
        float stored_angle = camera_strength < 0.0 && angle < 0.0 ? angle + 6.28318530718 : angle;
        DestinationVelocityFlatTexture[p] = float4(len, stored_angle, lin, 0.0);
    }

    // The shortest and the longest blur of the 16x16 tile, found by halving.
    float scale = max(MotionBlur_VelocityScale, 1.0e-6);
    float tile_len = min(scale * len, max(MotionBlur_VelocityMax, 0.0) * 0.036) / scale;
    Tile[gi] = float4(inside ? tile_len : 2.0, angle, inside ? tile_len : 0.0, angle);
    GroupMemoryBarrierWithGroupSync();

    [unroll]
    for (uint halving = 0; halving < 8; ++halving)
    {
        const uint stride = 128u >> halving; // 128, 64, ... 1
        if (gi < stride)
            Tile[gi] = merge(Tile[gi], Tile[gi + stride]);
        GroupMemoryBarrierWithGroupSync();
    }

    if (gi == 0)
    {
        float4 t = Tile[0];
        float2 shortest = t.x * float2(cos(t.y), sin(t.y));
        float2 longest = t.z * float2(cos(t.w), sin(t.w));
        DestinationVelocityTileTexture[gid.xy] = float4(shortest, longest);
    }
}
