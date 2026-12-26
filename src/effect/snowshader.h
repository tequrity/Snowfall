// Drift shader: one quad per drift, every pixel decides whether it is snow and how it is lit.
// Local coordinates p: x = px from the edge's left end, y = px above the edge line (negative below it).
//
// Body is written in the common subset of GLSL and HLSL (vec*, mix and fract are #defined for HLSL), so the KWin
// effect (OpenGL) and the Windows overlay (Direct3D 11) draw exactly the same snow. When editing Body: no matrices,
// no single-argument vector constructors, no texture() (use SAMPLE_HEIGHTS), no GLSL-only or HLSL-only builtins.
#pragma once

namespace Snowfall::Shader
{

// ---- OpenGL (KWin) ----------------------------------------------------------------------------------------
inline constexpr const char *Vertex = R"(
uniform mat4 modelViewProjectionMatrix;
in vec4 position;
in vec4 texcoord;
out vec2 p;
void main()
{
    p = texcoord.st;
    gl_Position = modelViewProjectionMatrix * position;
}
)";

inline constexpr const char *GlslFragmentHead = R"(
uniform sampler2D heights;   // column heights, (R*255 + G)/2 px, texel i = column i
uniform float texWidth;      // texels in the heights texture
uniform float width;         // edge width, px
uniform float seed;
uniform float time;
uniform float opacity;
uniform vec3 tint;           // drift colour (white = plain snow)
uniform float emission;      // the drift's own light when the snow glows
in vec2 p;
out vec4 fragColor;
#define SAMPLE_HEIGHTS(uv) texture(heights, uv)
)";

inline constexpr const char *GlslFragmentMain = R"(
void main()
{
    fragColor = snowColor(p);
}
)";

// ---- Direct3D 11 (Windows overlay) ------------------------------------------------------------------------
// Vertices are in overlay pixels (origin top-left); the per-drift constants come in a cbuffer.
inline constexpr const char *HlslHead = R"(
#define vec2 float2
#define vec3 float3
#define vec4 float4
#define mix lerp
#define fract frac
#define noise snowNoise // noise() is an HLSL intrinsic name
cbuffer DriftParams : register(b0)
{
    float2 viewportSize; // px
    float texWidth;
    float width;
    float seed;
    float time;
    float opacity;
    float pad0;
    float3 tint;
    float emission;
};
Texture2D heights : register(t0);
SamplerState heightsSampler : register(s0);
#define SAMPLE_HEIGHTS(uv) heights.SampleLevel(heightsSampler, uv, 0)
struct VsIn { float2 pos : POSITION; float2 local : TEXCOORD0; };
struct VsOut { float4 pos : SV_Position; float2 p : TEXCOORD0; };
VsOut vsMain(VsIn v)
{
    VsOut o;
    float2 ndc = v.pos / viewportSize * 2.0 - 1.0;
    o.pos = float4(ndc.x, -ndc.y, 0.0, 1.0);
    o.p = v.local;
    return o;
}
)";

inline constexpr const char *HlslMain = R"(
float4 psMain(VsOut i) : SV_Target
{
    return snowColor(i.p);
}
)";

// ---- shared body ------------------------------------------------------------------------------------------
inline constexpr const char *Body = R"(
float hash(vec2 q) { q = fract(q * vec2(127.1, 311.7)); q += dot(q, q + 34.53); return fract(q.x * q.y); }
float noise(vec2 q)
{
    vec2 i = floor(q), f = fract(q);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), u.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), u.x), u.y);
}
// rotations written out (matrix layouts differ between GLSL and HLSL)
vec2 rotA(vec2 q) { return vec2(0.8 * q.x + 0.6 * q.y, -0.6 * q.x + 0.8 * q.y); }
vec2 rotB(vec2 q) { return vec2(0.6 * q.x - 0.8 * q.y, 0.8 * q.x + 0.6 * q.y); }
// octaves rotated against each other so the value-noise grid never shows as straight streaks
float fbm(vec2 q)
{
    float v = 0.55 * noise(q);
    q = rotA(q) * 2.03 + 7.1;
    v += 0.3 * noise(q);
    q = rotA(q) * 1.97 + 3.7;
    return v + 0.15 * noise(q);
}
float column(float x)
{
    if (x < 0.0 || x > width) return 0.0;
    vec2 t = SAMPLE_HEIGHTS(vec2(x * 0.5 / texWidth, 0.5)).rg;
    return (t.r * 255.0 + t.g) * 0.5;
}
// Surface height: the settled layer plus lumps of clumped snow (bigger lumps on thicker snow).
float surface(float x)
{
    float h = column(x);
    if (h < 0.3) return h;
    float lumps = (fbm(vec2(x * 0.22, seed)) - 0.5) * min(2.6, 0.16 * h + 0.5)
                + (noise(vec2(x * 0.9, seed + 3.0)) - 0.5) * min(0.8, 0.06 * h + 0.2);
    return max(0.0, h + lumps);
}
// How far the snow hangs over the front edge: uneven, rounded drips.
float overhang(float x, float h)
{
    if (h < 1.5) return 0.0;
    float n = fbm(vec2(x * 0.16, seed + 9.0));
    float drips = pow(noise(vec2(x * 0.5, seed + 21.0)), 3.0);
    return min(6.0, 0.2 * h) * (0.35 + 0.65 * n) + drips * min(3.0, 0.12 * h);
}

vec4 snowColor(vec2 p)
{
    float h0 = column(p.x);
    float H = surface(p.x);
    float lip = overhang(p.x, h0);
    // grainy, slightly fuzzy outline
    float fuzz = (noise(p * 1.3 + seed) - 0.5) * 0.9;
    float top = H + fuzz * step(0.5, H);
    float bottom = -lip + fuzz * 0.7;

    float inside = clamp(top - p.y + 0.5, 0.0, 1.0) * clamp(p.y - bottom + 0.5, 0.0, 1.0);
    if (H < 0.2) inside = 0.0;

    // --- shading -----------------------------------------------------------------------------------------
    float d = H - p.y;                               // depth below the surface
    float R = clamp(0.55 * H, 1.5, 7.0);             // radius of the rounded crest
    float slope = (surface(p.x + 1.0) - surface(p.x - 1.0)) * 0.5;
    // the crest curves from facing up (d = 0) to facing the viewer (d >= R); the overhang faces down
    float up = p.y >= 0.0 ? clamp(1.0 - d / R, 0.0, 1.0) : -clamp(-p.y / max(lip, 0.5), 0.0, 1.0) * 0.8;
    // lumpy surface: bump-map a soft heightfield of snow clumps (~4 px) and fine grain onto the normal
    vec2 q = p * vec2(0.26, 0.32) + seed;
    float e = 0.35;
    float b0 = fbm(q), bx = fbm(q + vec2(e, 0.0)), by = fbm(q + vec2(0.0, e));
    vec2 bump = vec2(bx - b0, by - b0) / e;
    vec2 g = rotB(p) * 1.4 + seed * 2.0;
    float g0 = noise(g);
    bump += 0.35 * vec2(noise(g + vec2(0.3, 0.0)) - g0, noise(g + vec2(0.0, 0.3)) - g0) / 0.3;
    float bumpAmt = clamp(H / 6.0, 0.25, 1.0) * 0.55;
    vec3 n = normalize(vec3(-slope * up * 1.5 - bump.x * bumpAmt, up - bump.y * bumpAmt * 0.6,
                            sqrt(max(0.0, 1.0 - up * up)) + 0.35));
    vec3 L = normalize(vec3(-0.4, 0.8, 0.6));        // sun from the upper left, in front
    float diffuse = max(dot(n, L), 0.0);
    float wrap = clamp((dot(n, L) + 0.35) / 1.35, 0.0, 1.0); // snow scatters light: soft terminator

    float albedo = 0.95 + 0.05 * fbm(p * 1.7 + seed);
    float occl = mix(0.78, 1.0, smoothstep(0.0, 4.0, p.y + lip)); // contact with the surface below
    occl *= mix(0.93, 1.0, smoothstep(0.0, 2.0 + 0.2 * H, d));    // a touch of self shadow under the crest

    vec3 sky = vec3(0.80, 0.87, 1.0);                // cool ambient from the sky
    vec3 sun = vec3(1.0, 0.99, 0.96);
    vec3 col = albedo * (sky * 0.42 + sun * (0.25 * wrap + 0.55 * diffuse)) * occl;
    // light scattering inside the snow: thicker, deeper places glow blue
    float sss = smoothstep(1.0, 10.0, d) * smoothstep(3.0, 18.0, H);
    col = mix(col, vec3(0.62, 0.76, 0.96) * 0.95, 0.22 * sss);
    // grains near the surface catch the light and twinkle
    vec2 cell = floor(p / 2.0);
    float s = hash(cell + seed * 0.13);
    if (s > 0.975 && d < 0.6 * H && p.y > 0.0) {
        float tw = pow(max(0.0, sin(time * (0.7 + 2.0 * fract(s * 91.0)) + s * 60.0)), 18.0);
        float r = length(fract(p / 2.0) - 0.5);
        col += vec3(1.0, 1.0, 1.0) * tw * smoothstep(0.55, 0.0, r) * 0.9;
    }
    col = min(col * tint + tint * emission, vec3(1.0, 1.0, 1.0)); // coloured / glowing snow keeps its shading

    // --- contact shadow on the surface below ----------------------------------------------------------------
    float below = -(p.y + lip);                      // px below the snow's lowest point
    float shadow = h0 > 0.3 ? 0.34 * min(1.0, h0 / 5.0) * pow(clamp(1.0 - below / (2.0 + 0.4 * h0), 0.0, 1.0), 2.0) * step(0.0, below) : 0.0;

    vec4 snow = vec4(col, 1.0) * inside;
    vec4 shade = vec4(0.02, 0.03, 0.07, 1.0) * shadow;
    return (snow + shade * (1.0 - inside)) * opacity;
}
)";

// ---- flakes ---------------------------------------------------------------------------------------------
// One sprite: uv 0..1 over the square, tint = straight colour, alpha = strength, halo > 0.5 = the glow behind a
// flake. Common GLSL/HLSL subset like Body (vec3 / mix are #defined for HLSL). Output is premultiplied. The halo
// writes light with little alpha, so blended (ONE, ONE_MINUS_SRC_ALPHA) it mostly adds to what lies below: windows
// under a glowing flake get lighter, the way a light lights things up.
inline constexpr const char *FlakeBody = R"(
vec4 flakeColor(vec2 uv, vec3 tint, float alpha, float halo)
{
    vec2 d = uv * 2.0 - 1.0;
    float r = sqrt(dot(d, d));
    if (halo > 0.5) {
        float f = clamp(1.0 - r, 0.0, 1.0);
        f = f * f * (0.35 + 0.65 * f);
        return vec4(tint * (f * alpha), f * alpha * 0.25);
    }
    vec3 c1 = vec3(240.0, 245.0, 255.0) / 255.0;
    vec3 c2 = vec3(235.0, 242.0, 255.0) / 255.0;
    float a;
    vec3 c;
    if (r < 0.35) { a = mix(1.0, 215.0 / 255.0, r / 0.35); c = vec3(1.0, 1.0, 1.0); }
    else if (r < 0.7) { float t = (r - 0.35) / 0.35; a = mix(215.0 / 255.0, 70.0 / 255.0, t); c = mix(vec3(1.0, 1.0, 1.0), c1, t); }
    else if (r < 1.0) { float t = (r - 0.7) / 0.3; a = mix(70.0 / 255.0, 0.0, t); c = mix(c1, c2, t); }
    else { a = 0.0; c = c2; }
    return vec4(c * tint * a, a) * alpha;
}
)";

} // namespace Snowfall::Shader
