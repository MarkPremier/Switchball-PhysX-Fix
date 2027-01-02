// Turns the drops into one liquid surface: 1 nearest depth + thickness, 2 smooth the depth, 3 shade it over a copy of the scene.
cbuffer cb_frame : register(b0) {              // the game's own per-frame block
    row_major float4x4 view_mtx, proj_mtx, vp_mtx;
    float4 sun_dir, sun_color, sun_spec_color, ambient_color, fill_dir, fill_color, eye_pos, jitter_xy, glass_color_start, glass_color_end, sky_tint;
    float4 proj_light_pos[4], proj_light_color[4]; row_major float4x4 proj_light_mtx[4]; uint4 proj_light_count; float4 time_fog_pad;      // y: how thick the fog is
};
cbuffer mine : register(b1) { float drop_size, ahead, screen_w, screen_h; float4 tint; float4 glow; float clock; float2 along; float ripple; float bend07, blue07, real, many; };
struct Drop { float3 pos; float life; float3 vel; float density; };   // density here: twice a number that stays with the drop, plus 1 if it came from a cannon
StructuredBuffer<Drop> drops : register(t0);
// HD fades everything beyond 15 units into its picture of the sky (its world shader). The same formula for water and glass, which are drawn after that.
static const uint SKY = 6144;      // every buffer begins with the sky picture, 6 sides of 32 x 32; the same number as in render.cpp
float3 SkyAt(float3 d) {
    float3 a = abs(d); float m = max(a.x, max(a.y, a.z)); uint side; float2 q;
    if (a.x == m) { side = d.x > 0 ? 0 : 1; q = float2(d.x > 0 ? -d.z : d.z, -d.y); } else if (a.y == m) { side = d.y > 0 ? 2 : 3; q = float2(d.x, d.y > 0 ? d.z : -d.z); } else { side = d.z > 0 ? 4 : 5; q = float2(d.z > 0 ? d.x : -d.x, -d.y); }
    float2 t = clamp((q / m * 0.5 + 0.5) * 32 - 0.5, 0, 31), f = frac(t); uint2 p = uint2(t), e = min(p + 1, 31); uint at = side * 1024;
    return lerp(lerp(drops[at + p.y * 32 + p.x].pos, drops[at + p.y * 32 + e.x].pos, f.x), lerp(drops[at + e.y * 32 + p.x].pos, drops[at + e.y * 32 + e.x].pos, f.x), f.y);
}
float3 Fogged(float3 c, float3 place) {      // c: as the scene holds it, a third of HD's light
    float3 to = place - eye_pos.xyz; float far = length(to), fog = min(saturate(time_fog_pad.y) * max(far - 15, 0), 0.95) * drops[0].life; if (!(fog > 0)) return c;
    const float3 eye = float3(0.299, 0.587, 0.114); float3 sky = pow(SkyAt(to / far), 4) * sky_tint.rgb; sky = lerp(sky, dot(sky, eye), 0.25);
    return lerp(lerp(c, dot(c, eye), fog), sky * 1.2 * 0.33333, fog);
}
struct V { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float2 vel : TEXCOORD1; float foam : TEXCOORD2; float fade : TEXCOORD3; float z : TEXCOORD4; float flat : TEXCOORD5; };
V vs_drop(uint v : SV_VertexID, uint i : SV_InstanceID) {
    uint n = (uint)many, copy = i / n; Drop d = drops[SKY + i % n]; uint pack = (uint)(d.life * 0.5); d.life -= pack * 2.0; float flat = (pack & 31) / 31.0, wide = 0.08 + (pack >> 5) * 0.01;      // setting "puddle": how much this drop is part of a thin sheet on a floor, and how wide it is drawn then (Puddles in render.cpp)
    V o; float gun = fmod(d.density, 2); float3 p = d.pos + d.vel * ahead;
    float3 c = mul(float4(p, 1), view_mtx).xyz, w = mul(float4(d.vel, 0), view_mtx).xyz;
    float s = length(w.xy); float2 ax = s > 0.3 ? w.xy / s : float2(1, 0);
    float2 uv = float2(v & 1, v >> 1) * 2 - 1; float r = drop_size * (gun > 0.5 ? 0.6 : 1);      // a cannon jet was half as wide as the tank water in 2007
    if (copy > 0) {                             // the realistic look: up to three droplets of fine spray around a fast drop
        float3 h = frac(sin((floor(d.density * 0.5) + copy * 4111.0) * float3(0.12989, 0.78233, 0.37719)) * float3(43758.5, 24634.6, 35791.1)); float fast = saturate((length(d.vel) - 2.0) / 5), g = frac(h.x * 91.7 + h.z);
        float turn = h.x * 6.2832, up = h.y * 2 - 1; float3 way = float3(cos(turn) * sqrt(1 - up * up), up, sin(turn) * sqrt(1 - up * up)); c += mul(float4(way * (0.10 + 0.17 * h.z * h.z) - d.vel * 0.02 * g, 0), view_mtx).xyz;
        r = lerp(0.009, 0.024, g * g); if (h.z * 0.6 + g * 0.4 > fast * 0.75) c.z = 0;
    }
    float l = r + min(s * 0.012, r * 1.2);
    float2 q = uv.x * l * ax + uv.y * r * float2(-ax.y, ax.x);
    float3 at = float3(c.xy + q, c.z - r * 0.4); o.z = c.z; o.flat = copy > 0 ? 0 : flat;
    if (o.flat > 0) { float3 lie = c + mul(float4(uv.x, 0, uv.y, 0), view_mtx).xyz * wide; at = lerp(at, lie - normalize(lie) * 0.03, flat); o.z = lerp(c.z, lie.z, flat); }      // lies flat on the floor and reaches its neighbours
    o.pos = mul(float4(at, 1), proj_mtx); o.uv = uv; o.vel = w.xy;
    o.foam = saturate((length(d.vel) - 3.5) / 8); o.foam = gun > 0.5 ? 0.4 + 0.6 * o.foam : 0.3 * o.foam; o.foam = lerp(o.foam, min(o.foam, 0.35), o.flat); o.fade = saturate(d.life * 2.5);
    if (copy > 0) { o.pos = mul(float4(c.xy + uv.x * (r + min(s * 0.004, r * 2)) * ax + uv.y * r * float2(-ax.y, ax.x), c.z, 1), proj_mtx); o.foam = 0.5; o.z = c.z + drop_size * 0.4; }
    if (c.z < 0.15) o.pos = float4(0, 0, -1, 1);
    return o;
}
struct Two { float z : SV_TARGET0; float4 f : SV_TARGET1; };
Two ps_drop(V i) {                              // target 0 keeps the nearest value, target 1 adds up
    float q = dot(i.uv, i.uv); if (q > 1) discard; float k = (1 - q) * lerp(1 - q, 0.2, i.flat) * i.fade; Two o;
    o.z = i.z - drop_size * lerp(0.8, 0.12, i.flat) * sqrt(1 - q) * i.fade; o.f = float4(i.vel * k, i.foam * k, k); return o;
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
// The realistic look (setting "real"): clear water that swallows red first, mirrors what is around it at flat angles, and turns white where it is fast and torn.
float4 Real(float3 back, float2 uv, float4 f, float3 nw, float3 smooth_n, float3 vw, float3 l, float3 cv, float3 pa, float3 pb, float3 flow, float mix2, float thick, float foam, float day, float edge, float per_px) {
    float3 n = normalize(smooth_n + (nw - smooth_n) * 0.55), nv = mul(n, (float3x3)view_mtx); float3 all = ambient_color.rgb + sun_color.rgb * 0.55;
    float jet = smoothstep(0.30, 0.38, foam), deep = thick * 1.6; float3 lit = back * exp(-lerp(float3(1.05, 0.30, 0.18), float3(5.0, 2.0, 0.45), jet) * deep)      // the 2007 jets were a deep blue, darker where they pile up
        + (glow.rgb * 0.20 + float3(0.01, 0.045, 0.06)) * all * 0.33333 * (1 - exp(-deep * 0.9));      // glow keeps each world's own hue
    // What it mirrors: the picture itself, looked up in the direction of the reflection, over a plain sky and ground.
    float3 r = reflect(-vw, n), rv = mul(r, (float3x3)view_mtx); float3 sky = all * lerp(float3(0.20, 0.23, 0.26), float3(0.95, 1.0, 1.08), smoothstep(-0.25, 0.75, r.y)) * 0.33333;
    float2 at = uv + rv.xy * float2(1, -1) * float2(screen_h / screen_w, 1) * 0.28; float in_view = saturate(8 * min(min(at.x, 1 - at.x), min(at.y, 1 - at.y))) * saturate(rv.z * 2 + 0.6);
    float3 mirror = lerp(sky, scene.SampleLevel(smp, saturate(at), 0).rgb, 0.55 * in_view); float fres = 0.02 + 0.98 * pow(1 - saturate(dot(n, vw)), 5); lit = lerp(lit, mirror, fres * saturate(f.w * 1.4));
    // White water: streaks drawn out along the current, more of them the faster it is and at thin torn rims.
    float3 go = flow / max(length(flow), 0.01); float drawn = lerp(0.02, 0.075, saturate(length(flow) / 4)), sa = 0, sb = 0, fine = 0.45 * saturate(2.2 - per_px * 140);
    [unroll] for (int k = -2; k <= 2; k++) { float3 o = go * (k * drawn); sa += (Noise((pa + o) * 14) - 0.5) * 0.55 + (Noise((pa + o) * 41 + 9) - 0.5) * fine; sb += (Noise((pb + o) * 14) - 0.5) * 0.55 + (Noise((pb + o) * 41 + 9) - 0.5) * fine; }
    float streak = lerp(sa, sb, mix2) / 5 * 1.9 / sqrt(mix2 * mix2 + (1 - mix2) * (1 - mix2)) * 0.8 + 0.5, rim = 1 - smoothstep(0.3, 1.3, f.w);
    float white = smoothstep(0.56, 1.0, streak + foam * 0.30 - 0.12 + rim * foam * 0.22) * saturate(foam * 2.2) * lerp(0.72, 0.20, jet); float wrap = 0.55 + 0.45 * day;
    lit = lerp(lit, (ambient_color.rgb + sun_color.rgb * wrap) * float3(0.90, 0.95, 1.0) * 0.30, white);
    float3 h = normalize(l + vw); float s = saturate(dot(normalize(smooth_n + (nw - smooth_n) * 0.8), h)); lit += sun_spec_color.rgb * (pow(s, 90) * 0.12 + pow(s, 500) * 1.6) * (1 - white * 0.7) * saturate(f.w) * 0.33333;
    return float4(max(lit, 0), edge);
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
    float4 look = Real(back, uv, f, nw, smooth_n, vw, l, cv, pa, pb, flow, mix2, thick, foam, day, edge, per_px); return float4(Fogged(look.rgb, pw), look.a);
}
// ---- The 2007 look, drawn the way that game did it (its fluid.fx and distort.fx). Every drop is one picture that faces the camera, always the same one and always upright: a round patch of
// crinkles (ren_waterdrop3). The drops only add up how far they bend the scene behind them. One step over the whole picture then bends it, takes red away and adds blue, more where drops
// pile up. There is no surface, no foam and no light on it: over an even floor the water hardly shows, at every edge behind it the picture breaks up into specks.
Texture2D<float2> crinkle : register(t4); Texture2D<float4> shine : register(t5); SamplerState wrap : register(s1);
struct V7 { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float fade : TEXCOORD1; float z : TEXCOORD2; float blue : TEXCOORD3; };
V7 vs_drop07(uint v : SV_VertexID, uint i : SV_InstanceID) {
    Drop d = drops[SKY + i]; d.life -= (uint)(d.life * 0.5) * 2.0; bool gun = fmod(d.density, 2) > 0.5; float3 p = d.pos + d.vel * ahead; if (!gun) p.y += 0.1;      // 2007 lifts its drops by 0.1; not done for a jet, which would leave the barrel off its middle
    V7 o; float3 c = mul(float4(p, 1), view_mtx).xyz; o.uv = float2(v & 1, v >> 1); o.z = c.z; o.fade = saturate(d.life * 2.5); o.blue = gun ? 1 : 0.35;      // measured: in the troughs the footage shows far less blue than in the jets
    float r = drop_size * (gun ? 0.7 : 1);      // the jets in the 2007 footage are narrower than one tank drop
    o.pos = mul(float4(c.xy + (o.uv * 2 - 1) * float2(1, -1) * r, c.z - (gun ? r * 0.5 : 0), 1), proj_mtx); if (c.z < 0.15) o.pos = float4(0, 0, -1, 1); return o;
}
Two ps_drop07(V7 i) {
    float2 n = crinkle.Sample(wrap, i.uv) * 2 - 1; float a = abs(n.x) + abs(n.y); if (a < 5 / 255.0) discard;      // its alpha test
    Two o; o.z = i.z; o.f = float4(n * 0.5 * bend07, 0.10, a * i.blue) * i.fade; return o;
}
float4 ps_full07(float4 at : SV_POSITION) : SV_TARGET {
    float2 px = 1 / float2(screen_w, screen_h), uv = at.xy * px; float4 f = field.Load(int3(at.xy, 0)); if (f.w < 0.004) discard; float2 d = f.xy;
    #define MIRRORED(k) (1 - abs(1 - abs(uv + d * (k))))
    float3 back = float3(scene.SampleLevel(smp, MIRRORED(1.05), 0).r, scene.SampleLevel(smp, MIRRORED(1.0), 0).g, scene.SampleLevel(smp, MIRRORED(0.95), 0).b), was = ToScreen(back);
    float z = Z(int2(at.xy)), fog = z > NONE ? 0 : min(saturate(time_fog_pad.y) * max(length(Place(at.xy, z)) - 15, 0), 0.95) * drops[0].life;
    float i = min(50 * abs(d.x + d.y), 1); float3 env = shine.SampleLevel(wrap, d * 4.5 + 0.5, 0).rgb * (0.7 + min(f.z, 0.5));      // 0.5: what its ps_blob hands over however many drops there are
    float3 now = was + (i * (env - 0.03) * 0.20 + (i * 0.70 + 0.30) * float3(-0.20, 0, 0.10) * f.w * blue07) * (1 - fog); now = clamp(now, 0, max(was, 1));
    return float4(max(back + ToLight(now) - ToLight(was), 0), 1);
}
// ---- The water cannon's glass bowl as 2007 drew it: only its nearest skin, which bends the picture behind it and tints it blue. HD's two skins with pale edges are
// taken out in bulb.cpp. Colours are worked out as they look on screen, like the 2007 shaders did, then turned back into HD's light values.
// The domes on the water tanks and the glass tubes get the same glass. Here drops holds one line for each glass (its middle), then corners: position, vel the normal, density which glass it belongs to.
// ahead is where the corners being drawn start. tint is twice the 2007 g_glass_color, glow.xyz its g_light_color.
struct G { float4 pos : SV_POSITION; float3 n : TEXCOORD0; float3 p : TEXCOORD1; nointerpolation uint own : TEXCOORD2; };
G vs_globe(uint v : SV_VertexID) { Drop d = drops[SKY + v + (uint)ahead]; G o; o.own = (uint)d.density; float3 c = mul(float4(d.pos, 1), view_mtx).xyz; if (d.life > 0.5) c *= 0.997; o.pos = mul(float4(c, 1), proj_mtx); o.n = d.vel; o.p = d.pos; return o; }
float3 Seen(float3 c) { c = max(c, 0) * 2.6; return saturate(pow(c / (1 + c), 0.39) * 1.4 - 0.23); }                      // HD's tone curve
float3 Light(float3 s) { float3 y = pow((saturate(s) + 0.23) / 1.4, 1 / 0.39); return y / (1 - y) / 2.6; }                // and back
struct Lay { float4 c : SV_TARGET0; float4 cover : SV_TARGET1; };      // the second only says how much of the first counts
float2 Fold(float2 p) { return 1 - abs(1 - abs(p)); }      // past the edge of the screen the picture is mirrored, as in 2007
// This is glass.fx (technique refractive_geometry_single, then highlights_and_fog) and distort.fx, number for number. The one thing the files do not say is that the view direction 2007 fed them was
// worked out without the glass's place in the level: as if it stood at the level's origin. So the picture is taken from well beside the glass and turns over towards its rim. Measured in
// recording 6Zg90sw3wAw (test/lit07.py): with the real view direction the likeness is 0.29, with this one 0.77.
Lay ps_globe(G i) {
    Drop own = drops[SKY + i.own]; float3 n = normalize(i.n), e = normalize(eye_pos.xyz - i.p); float face = dot(n, e);
    bool flat = glow.w > 0.5;      // globe = 2: the original's own triangles, seen and hidden as whole triangles, and its normal as it runs between the corners
    if (flat) { float3 g = cross(ddx(i.p), ddy(i.p)); if (dot(g, i.n) * dot(g, e) <= 0) discard; face = saturate(face); } else if (face <= 0) discard;
    float2 a = mul(float4(flat ? i.n : n, 0), view_mtx).xy, v = normalize(mul(float4(i.p - own.pos - eye_pos.xyz, 0), view_mtx).xyz).xy, at = i.pos.xy / float2(screen_w, screen_h);
    float2 shift = clamp((v - 2 * dot(v, a) * a) * 0.6, -0.6, 0.6) * 0.1 * float2(16.0 / 9 * screen_h / screen_w, 1) * proj_mtx[1][1] / 2.144;      // 2.144: the lens of 2007, 50 degrees; HD's is wider
    float3 c = 0; float2 dx = ddx(shift) + float2(1 / screen_w, 0), dy = ddy(shift) + float2(0, 1 / screen_h);      // eight samples a dot: the bend squeezes a lot of picture into some dots, which would flicker
    for (int k = 0; k < 8; k++) { float2 o = dx * ((k + 0.5) / 8 - 0.5) + dy * (frac(k * 0.375 + 0.0625) - 0.5), q = at + o, s = shift; c += Seen(float3(scene.SampleLevel(smp, Fold(q + s * 1.09), 0).r, scene.SampleLevel(smp, Fold(q + s), 0).g, scene.SampleLevel(smp, Fold(q + s * 0.91), 0).b)); }
    c /= 8;
    float3 sun = -normalize(sun_dir.xyz); float lit = saturate(dot(n, sun)), shine = lit > 0 ? pow(saturate(dot(n, normalize(e + sun))), 48) : 0;
    c = saturate(saturate(c * tint.rgb) + (glow.rgb * shine + pow(1 - face, 3.5) * lit) * 2) * lerp(tint.rgb * 0.15, 1, saturate(lit + pow(face, 1.5) + 0.5));
    Lay o; o.c = float4(Fogged(Light(c), i.p), saturate((length(eye_pos.xyz - i.p) - 5) / 25)); o.cover = flat ? 1 : saturate(face / max(fwidth(face), 1e-4));      // soft outline; HD softens far things by the alpha
    if (many > 0 && Z(int2(i.pos.xy)) < i.pos.w - 0.05) o.cover *= 1 - 0.6 * smoothstep(0.22, 0.6, field.SampleLevel(smp, at, 0).w);      // water in front of the glass stays visible
    return o;
}
