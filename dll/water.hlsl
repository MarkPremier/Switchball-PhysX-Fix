// Turns the drops into one liquid surface: 1 nearest depth + thickness, 2 smooth the depth, 3 shade it over a copy of the scene.
cbuffer cb_frame : register(b0) {              // the game's own per-frame block
    row_major float4x4 view_mtx, proj_mtx, vp_mtx;
    float4 sun_dir, sun_color, sun_spec_color, ambient_color, fill_dir, fill_color, eye_pos;
};
cbuffer mine : register(b1) { float drop_size, ahead, screen_w, screen_h; float4 tint; float4 glow; float clock; float2 along; float ripple; float clear, pile; };
struct Drop { float3 pos; float life; float3 vel; float density; };   // density here: 1 = from a cannon, 0 = from a tank
StructuredBuffer<Drop> drops : register(t0);
struct V { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float2 vel : TEXCOORD1; float foam : TEXCOORD2; float fade : TEXCOORD3; float z : TEXCOORD4; };
V vs_drop(uint v : SV_VertexID, uint i : SV_InstanceID) {
    Drop d = drops[i]; V o; float3 p = d.pos + d.vel * ahead;
    float3 c = mul(float4(p, 1), view_mtx).xyz, w = mul(float4(d.vel, 0), view_mtx).xyz;
    float s = length(w.xy); float2 ax = s > 0.3 ? w.xy / s : float2(1, 0);
    float2 uv = float2(v & 1, v >> 1) * 2 - 1; float r = drop_size, l = r + min(s * 0.012, r * 1.2);
    float2 q = uv.x * l * ax + uv.y * r * float2(-ax.y, ax.x);
    o.pos = mul(float4(c.xy + q, c.z - r * 0.4, 1), proj_mtx); o.uv = uv; o.vel = w.xy; o.z = c.z;
    o.foam = saturate((length(d.vel) - 3.5) / 8); o.foam = d.density > 0.5 ? 0.4 + 0.6 * o.foam : 0.3 * o.foam; o.fade = saturate(d.life * 2.5);
    if (c.z < 0.15) o.pos = float4(0, 0, -1, 1);
    return o;
}
struct Two { float z : SV_TARGET0; float4 f : SV_TARGET1; };
Two ps_drop(V i) {                              // target 0 keeps the nearest value, target 1 adds up
    float q = dot(i.uv, i.uv); if (q > 1) discard; float k = (1 - q) * (1 - q) * i.fade; Two o;
    o.z = i.z - drop_size * 0.8 * sqrt(1 - q) * i.fade; o.f = float4(i.vel * k, i.foam * k, k); return o;
}
Texture2D<float4> field : register(t1); Texture2D<float4> scene : register(t2); SamplerState smp : register(s0);
#ifdef MSAA
Texture2DMS<float> near_z : register(t3);
float Z(int2 p) { return near_z.Load(p, 0); }
#else
Texture2D<float> near_z : register(t3);
float Z(int2 p) { return near_z.Load(int3(p, 0)); }
#endif
static const float NONE = 1e5;
float4 vs_full(uint v : SV_VertexID) : SV_POSITION { return float4(v == 1 ? 3 : -1, v == 2 ? 3 : -1, 0, 1); }
// Smooths along one direction, over a width that stays the same in the level whatever the distance. Water further back is left out, so separate streams keep their edges.
float ps_smooth(float4 at : SV_POSITION) : SV_TARGET {
    int2 p = int2(at.xy); float c = Z(p); if (c > NONE) discard;
    float wide = clamp(drop_size * 1.5 * proj_mtx[1][1] * screen_h * 0.5 / c, 2, 72), stride = max(1, wide / 12), sum = c, w = 1; bool fine = along.x + along.y > 1.5; if (fine) { stride = 1; wide = min(wide, 12); }   // the last two passes skip no pixel, which removes the grid the wide ones leave
    int2 hi = int2(screen_w, screen_h) - 1;
    for (int i = 1; i <= 12; i++) {
        float o = i * stride; if (o > wide) break; float g = exp(-3 * o * o / (wide * wide)); int2 d = int2(round(saturate(along) * o));
        float a = Z(clamp(p + d, 0, hi)), b = Z(clamp(p - d, 0, hi)); bool x = a < c + drop_size * 1.6, y = b < c + drop_size * 1.6;
        if (x && y) { sum += (max(a, c - drop_size) + max(b, c - drop_size)) * g; w += 2 * g; }          // in pairs, so slopes are not pulled to one side
        else if (x || y) { sum += max(x ? a : b, c - drop_size) * g * 0.5; w += g * 0.5; }                       // at a rim only one side has water
    }
    return sum / w;
}
float Hash(float3 p) { p = frac(p * 0.3183099 + 0.1); p *= 17; return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float Noise(float3 x) {
    float3 i = floor(x), f = frac(x); f = f * f * (3 - 2 * f);
    return lerp(lerp(lerp(Hash(i), Hash(i + float3(1, 0, 0)), f.x), lerp(Hash(i + float3(0, 1, 0)), Hash(i + float3(1, 1, 0)), f.x), f.y), lerp(lerp(Hash(i + float3(0, 0, 1)), Hash(i + float3(1, 0, 1)), f.x), lerp(Hash(i + float3(0, 1, 1)), Hash(i + float3(1, 1, 1)), f.x), f.y), f.z);
}
float3 Wave(float3 p) { float a = Noise(p); return (float3(Noise(p + float3(0.35, 0, 0)), Noise(p + float3(0, 0.35, 0)), Noise(p + float3(0, 0, 0.35))) - a) * 2.2; }
float3 Place(float2 at, float z) { return float3((at.x / screen_w * 2 - 1) / proj_mtx[0][0], (1 - at.y / screen_h * 2) / proj_mtx[1][1], 1) * z; }
// HD keeps the scene as light and turns it into screen colours last (its rein() function). The 2007 game worked in screen colours, so its water formula needs this step and its reverse.
float3 ToScreen(float3 x) { x = max(x, 0) * 2.6; return pow(x / (1 + x), 0.39) * 1.4 - 0.23; }
float3 ToLight(float3 c) { float3 u = pow(clamp((c + 0.23) / 1.4, 0, 0.9), 1 / 0.39); return u / (1 - u) / 2.6; }
float3 Mirror2007(float2 d) {                   // what its little reflection picture (ren_fluid_env) shows: violet, bright blue in the middle, one white spot
    float2 q = clamp(d, -0.5, 0.5), s = q - float2(0.15, -0.25); return lerp(float3(0.22, 0.16, 0.41), float3(0.30, 0.50, 1.0), exp(-dot(q, q) * 16)) + exp(-dot(s, s) * 700) * 0.7;
}
float4 ps_full(float4 at : SV_POSITION) : SV_TARGET {
    int2 p = int2(at.xy); float2 px = 1 / float2(screen_w, screen_h), uv = at.xy * px; float4 f = field.SampleLevel(smp, uv, 0); float z = Z(p);
    if (f.w < 0.22 || z > NONE) discard;
    float3 c = Place(at.xy, z), dx, dy; const int D = 3;
    float zr = Z(p + int2(D, 0)), zl = Z(p - int2(D, 0)), zd = Z(p + int2(0, D)), zu = Z(p - int2(0, D));
    dx = abs(zr - z) < abs(zl - z) ? Place(at.xy + float2(D, 0), zr) - c : c - Place(at.xy - float2(D, 0), zl);
    dy = abs(zu - z) < abs(zd - z) ? Place(at.xy - float2(0, D), zu) - c : c - Place(at.xy + float2(0, D), zd);
    float3 nv = abs(dx.z) > 1 || abs(dy.z) > 1 ? float3(0, 0, -1) : normalize(cross(dx, dy)); if (nv.z > 0) nv = -nv;
    float3x3 back_to_world = transpose((float3x3)view_mtx); float3 nw = mul(nv, back_to_world), ray = normalize(c), vw = -mul(ray, back_to_world), pw = eye_pos.xyz + mul(c, back_to_world);
    // Fine crinkles carried along by the current; two copies half a beat apart hide the restart. The 2007 drops used a crinkled picture (ren_waterdrop3) for this.
    float2 v2 = f.xy / f.w; float3 flow = mul(float3(v2, 0), back_to_world); float t0 = frac(clock * 1.7), t1 = frac(clock * 1.7 + 0.5), speed = saturate(length(v2) / 2.5), mix2 = abs(t0 * 2 - 1);
    float per_px = z / (proj_mtx[1][1] * screen_h * 0.5); float3 pa = pw - flow * t0 * 0.6, pb = pw - flow * t1 * 0.6 + 3.7; float3 crink = 0; float got = 0;
    [unroll] for (int o = 0; o < 3; o++) {      // three sizes; the ones too small to see at this distance drop out, so nothing flickers
        float q = 10 * (1 << o), w = saturate(2.2 - per_px * q * 7) * (o + 1); if (o == 0) w = max(w, 0.4);
        crink += lerp(Wave(pa * q), Wave(pb * q), mix2) * w; got += w;
    }
    crink /= got; float dens = f.w * saturate(f.w * 2.5); float3 cv = mul(crink, (float3x3)view_mtx);
    float3 smooth_n = nw; nw = normalize(nw + crink * ripple * 2.4); nv = mul(nw, (float3x3)view_mtx);
    float edge = smoothstep(0.22, 0.45, f.w + cv.x * 0.5), thick = min(f.w, 6.0) * drop_size, foam = saturate(f.z / f.w);   // ragged, like spray
    float2 bend = (cv.xy * 0.13 * ripple * saturate(dens) + mul(smooth_n, (float3x3)view_mtx).xy * 0.018 * saturate(thick * 3)) * float2(1, -1) * clamp(6 / z, 0.25, 1.6); bend.x *= screen_h / screen_w;
    float3 back = float3(scene.SampleLevel(smp, saturate(uv - bend * 1.1), 0).r, scene.SampleLevel(smp, saturate(uv - bend), 0).g, scene.SampleLevel(smp, saturate(uv - bend * 0.9), 0).b);   // 1.1, 1, 0.9: the 2007 colour split
    float3 l = normalize(sun_dir.xyz); if (l.y < 0) l = -l; float day = saturate(dot(nw, l)); float3 light = ambient_color.rgb + sun_color.rgb * (0.30 + 0.5 * day);
    float3 lit = back * exp(-tint.rgb * thick * tint.w * (1 - clear));
    lit += glow.rgb * light * (1 - exp(-thick * glow.w)) * 0.33333 * (1 - clear);
    // The colour is the 2007 formula (ps_distort in distort.fx): red goes down and blue goes up, more where drops overlap and at crinkles.
    float2 d = cv.xy * float2(1, -1) * 0.055 * saturate(dens); float i = min(abs(d.x + d.y) * 50, 1), heap = smoothstep(2.5, 7.0, f.w + (lerp(Noise(pa * 3.1), Noise(pb * 3.1), mix2) - 0.5) * 5) * smoothstep(0.3, 0.4, foam), boost = lerp(0.7, 1.5, pile) * saturate(dens) + 3 * heap * pile;   // one drop gave 1.5; piled-up drops added up, in patches
    float3 seen = ToScreen(lit) + i * (Mirror2007(d * 4.5) * 1.2 - 0.03) * 0.20 * lerp(0.6, 1, pile) + (i * 0.70 + 0.30) * float3(-0.20, 0, 0.10) * boost;
    lit = lerp(lit, ToLight(seen), clear);
    float3 r = reflect(-vw, nw), sky = (ambient_color.rgb * 1.3 + sun_color.rgb * 0.25) * lerp(float3(0.30, 0.36, 0.42), float3(1, 1.02, 1.06), smoothstep(-0.3, 0.8, r.y));
    float fres = 0.02 + 0.98 * pow(1 - saturate(dot(smooth_n, vw)), 5); float3 h = normalize(l + vw); float s = saturate(dot(nw, h));
    lit = lerp(lit, sky * 0.33333, fres * lerp(0.65, 0.28, clear) * saturate(f.w));
    lit += sun_spec_color.rgb * (pow(s, 48) * 0.10 + pow(s, 300) * 0.9) * saturate(f.w) * 0.33333;                 // the wide one is the 2007 shader's, the sharp one gives the glints
    lit = lerp(lit, sky * 0.45, saturate(foam * lerp(0.55, 0.12, clear)));
    return float4(max(lit, 0), edge);
}
