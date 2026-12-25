#pragma once
// GLSL 3.30 sources for the 3D viewport: one surface program (skin / cloth / normal visualisation / flat wireframe)
// and a floor program.
//
// Skin shading concepts studied in the ZD_ECN reference (prompt_motion_app/.../shaders/skin.vert, skin.frag):
// model + normal matrix vertex transform, wrapped diffuse, warm subsurface tint, skin specular, rim and hemisphere
// ambient. Independently re-derived here with these differences:
//   * all lighting in linear space; base colours arrive as sRGB and are linearised once; a filmic tone curve and a
//     single sRGB encode at the end (no double gamma);
//   * per-channel wrap (red scatters further than green/blue) instead of a single wrap plus an additive tint;
//   * back-light transmission term (view through the surface toward the light), scaled by a uniform because no
//     thickness map exists for the asset;
//   * two-lobe GGX specular with Schlick Fresnel (F0 = 0.028) instead of a fixed Blinn-Phong exponent;
//   * rim from Fresnel-weighted sky ambient instead of a constant additive colour.
// This is a visual approximation of skin, not a physically measured subsurface scattering model.
#include <string>

namespace clo3d::shaders {

inline const char* kSurfaceVertex = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;

uniform mat4 u_Model;
uniform mat4 u_ViewProj;
uniform mat3 u_NormalMatrix;   // inverse-transpose of the model matrix's upper 3x3

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vTexCoord;

void main() {
    vec4 world = u_Model * vec4(aPos, 1.0);
    vWorldPos = world.xyz;
    // Not normalised here: interpolating unnormalised normals and normalising per fragment is more stable.
    vNormal = u_NormalMatrix * aNormal;
    vTexCoord = aTexCoord;
    gl_Position = u_ViewProj * world;
}
)";

inline const char* kSurfaceFragment = R"(
#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
out vec4 FragColor;

uniform vec3 u_BaseColor;      // sRGB
uniform float u_Roughness;
uniform float u_Sheen;
uniform int u_Mode;            // 0 cloth, 1 skin, 2 normals, 3 flat colour (wireframe), 4 measured value (vTexCoord.x, 0-1) as colour
uniform vec3 u_CameraPos;
uniform vec3 u_KeyDir;         // towards the key light
uniform vec3 u_KeyColor;       // linear radiance
uniform vec3 u_FillDir;
uniform vec3 u_FillColor;
uniform vec3 u_SkyColor;
uniform vec3 u_GroundColor;
uniform float u_RimStrength;
uniform float u_Transmission;
uniform float u_Exposure;
uniform int u_WeaveType;       // 0 none, 1 knit, 2 twill, 3 plain (cloth mode only)
uniform float u_WeaveScale;    // weave repeat, millimetres
uniform float u_WeaveStrength;
// Saree design (SareeDesign.h): evaluated in the fabric's own (u, v) metres, so it is attached to the cloth.
uniform int u_SareeMode;       // 0 off, 1 saree surface
uniform int u_ClothPattern;    // 0 off, 1 diagonal stripes, 2 small check (UV metres; e.g. a school tie)
uniform vec3 u_ClothPatternColor;   // sRGB
uniform vec3 u_ClothPatternParams;  // stripe width, period (m), angle (radians)
uniform float u_FoldShading;   // 0 off; approximate cavity term from screen-space normal change (white fabric folds)
uniform int u_SareeFamily;     // 0 zari border, 1 floral, 2 geometric, 3 plain + contrast border, 4 contemporary
uniform vec4 u_SareeLayout;    // length, width, pallu start (u), upper edge tucked in below this u
uniform vec3 u_SareeBody, u_SareeSecondary, u_SareeBorder, u_SareePallu, u_SareeZari;   // sRGB
uniform vec4 u_SareeWidths;    // border width, inner border width, inner border gap, pallu end border
uniform vec4 u_SareeMotif;     // motif scale, motif spacing, zari strength, seed
uniform vec4 u_SareeOptions;   // pallu design, symmetry, show borders, show motifs
uniform sampler2D u_FabricTexture;   // optional fabric texture (render-only), sRGB
uniform int u_HasTexture;      // 0 none, 1 multiply albedo by the texture sampled in pattern space
uniform vec2 u_TextureXform;   // repeat size (m), rotation (radians)
// Studio rendering (StudioPass.h). 0: none of it is evaluated.
uniform int u_Studio;
uniform sampler2DShadow u_KeyMap;    // depth from the key light
uniform sampler2DShadow u_SkyMap;    // depth from above: how much of the sky a point sees
uniform mat4 u_KeyViewProj, u_SkyViewProj;
uniform vec2 u_ShadowRadii;          // filter radii in the two maps (texture coordinates)

const float PI = 3.14159265;

// Procedural fabric structure in pattern space (vTexCoord = pattern coordinates in metres, y = lengthwise grain).
// Thread-scale detail is faded out once a repeat approaches pixel size (fwidth) so it never aliases into moire; the
// longer-scale denim slub mottling stays visible at viewing distance.
float hash21(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float valueNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1, 0)), f.x), mix(hash21(i + vec2(0, 1)), hash21(i + vec2(1, 1)), f.x), f.y);
}
vec3 applyWeave(vec3 albedo, vec2 uv) {
    if (u_WeaveType == 0 || u_WeaveStrength <= 0.0) return albedo;
    vec2 p = uv * (1000.0 / max(u_WeaveScale, 0.05));
    float fw = max(fwidth(p.x), fwidth(p.y));
    float detail = 1.0 - smoothstep(0.12, 0.30, fw);   // full detail only with >= 8 px per repeat; gone below ~3 px
    float s = u_WeaveStrength;
    if (u_WeaveType == 1) {            // knit: vertical wales
        float wale = 0.5 + 0.5 * cos(2.0 * PI * p.x);
        return albedo * (1.0 - 0.5 * s * wale * detail);
    }
    if (u_WeaveType == 3) {            // plain weave: over-under checker
        float c = cos(2.0 * PI * p.x) * cos(2.0 * PI * p.y);
        return albedo * (1.0 - 0.5 * s * (0.5 + 0.5 * c) * detail);
    }
    // 3/1 twill (denim): indigo warp floats in diagonal ridges with the undyed weft showing between them, plus
    // warp-direction slub mottling (yarn thickness variation) at centimetre scale.
    float ridge = 0.5 + 0.5 * cos(2.0 * PI * (p.x + p.y) * 0.5);
    float weft = smoothstep(0.55, 1.0, ridge) * detail;
    vec3 weftColor = vec3(0.55, 0.56, 0.60);
    vec3 a = mix(albedo, weftColor, 0.45 * s * weft);
    float slub = valueNoise(vec2(uv.x * 140.0, uv.y * 9.0)) * 0.65 + valueNoise(vec2(uv.x * 420.0, uv.y * 30.0)) * 0.35;
    return a * (1.0 + 0.55 * s * (slub - 0.5));
}

// Thread relief in pattern space: tilts the normal by the slope of the weave's height, only where a repeat covers enough
// pixels to be seen (the same fade as applyWeave).
vec3 weaveNormal(vec3 N, vec2 uv) {
    if (u_WeaveType == 0 || u_WeaveStrength <= 0.0) return N;
    vec2 p = uv * (1000.0 / max(u_WeaveScale, 0.05));
    float detail = 1.0 - smoothstep(0.12, 0.30, max(fwidth(p.x), fwidth(p.y)));
    if (detail <= 0.0) return N;
    vec2 a = 2.0 * PI * p, slope;
    if (u_WeaveType == 1) slope = vec2(sin(a.x), 0.35 * sin(2.0 * a.y));
    else if (u_WeaveType == 3) slope = vec2(sin(a.x) * cos(a.y), cos(a.x) * sin(a.y));
    else slope = vec2(0.5 * sin(0.5 * (a.x + a.y)));
    // Directions of increasing u and v on the surface.
    vec3 dx = dFdx(vWorldPos), dy = dFdy(vWorldPos);
    vec2 ux = dFdx(uv), uy = dFdy(uv);
    vec3 T = cross(dy, N) * ux.x + cross(N, dx) * uy.x, B = cross(dy, N) * ux.y + cross(N, dx) * uy.y;
    float s = max(dot(T, T), dot(B, B));
    if (s <= 0.0) return N;
    return normalize(N + 0.9 * min(u_WeaveStrength, 1.0) * detail * inversesqrt(s) * (T * slope.x + B * slope.y));
}
const vec2 kDisc[16] = vec2[16](vec2(-0.942, -0.399), vec2(0.946, -0.769), vec2(-0.094, -0.929), vec2(0.345, 0.294), vec2(-0.916, 0.458), vec2(-0.815, -0.879),
    vec2(-0.383, 0.277), vec2(0.975, 0.756), vec2(0.443, -0.975), vec2(0.537, -0.474), vec2(-0.265, -0.418), vec2(0.792, 0.191), vec2(-0.242, 0.997), vec2(-0.814, 0.914),
    vec2(0.199, 0.786), vec2(0.144, -0.141));
// Share of the light that reaches the point (percentage-closer filtering over a disc turned per pixel).
float lightReaching(sampler2DShadow map, mat4 viewProj, float radius, vec3 P) {
    vec3 c = (viewProj * vec4(P, 1.0)).xyz * 0.5 + 0.5;
    if (any(lessThan(c, vec3(0.0))) || any(greaterThan(c, vec3(1.0)))) return 1.0;
    float turn = 6.2831853 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    mat2 R = mat2(cos(turn), sin(turn), -sin(turn), cos(turn));
    float lit = 0.0;
    for (int i = 0; i < 16; ++i) lit += texture(map, vec3(c.xy + R * kDisc[i] * radius, c.z));
    return lit / 16.0;
}

vec3 srgbToLinear(vec3 c) { return pow(c, vec3(2.2)); }
vec3 linearToSrgb(vec3 c) { return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)); }
// Narkowicz 2015 ACES filmic fit.
vec3 tonemap(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }

float ggx(float NdotH, float a) {
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}
float smithVisibility(float NdotV, float NdotL, float a) {
    float k = a * 0.5;
    return 0.25 / ((NdotV * (1.0 - k) + k) * (NdotL * (1.0 - k) + k));
}
float schlick(float f0, float cosTheta) { return f0 + (1.0 - f0) * pow(1.0 - cosTheta, 5.0); }

vec3 specularLobe(vec3 N, vec3 V, vec3 L, float roughness, float f0) {
    vec3 H = normalize(L + V);
    float NdotL = max(dot(N, L), 0.0), NdotV = max(dot(N, V), 1e-3), NdotH = max(dot(N, H), 0.0);
    float a = max(roughness * roughness, 0.02);
    return vec3(ggx(NdotH, a) * smithVisibility(NdotV, NdotL, a) * schlick(f0, max(dot(H, V), 0.0)) * NdotL);
}

vec3 skinLight(vec3 albedo, vec3 N, vec3 V, vec3 L, vec3 radiance) {
    float NdotL = dot(N, L);
    // Per-channel wrapped diffuse: wider wrap in red softens the terminator with a warm band.
    vec3 wrap = vec3(0.42, 0.22, 0.16);
    vec3 diffuse = clamp((vec3(NdotL) + wrap) / (1.0 + wrap), 0.0, 1.0);
    // Light passing through thin regions when lit from behind (ears, fingers, silhouettes).
    float back = pow(clamp(dot(V, -normalize(L + N * 0.35)), 0.0, 1.0), 4.0);
    vec3 transmission = vec3(1.0, 0.32, 0.18) * back * u_Transmission;
    vec3 spec = 0.75 * specularLobe(N, V, L, u_Roughness, 0.028) + 0.25 * specularLobe(N, V, L, u_Roughness * 0.55, 0.028);
    // Radiance is expressed so that a Lambertian surface reflects albedo * NdotL * radiance.
    return radiance * (albedo * (diffuse + transmission) + spec);
}

vec3 clothLight(vec3 albedo, vec3 N, vec3 V, vec3 L, vec3 radiance) {
    float NdotL = dot(N, L);
    float diffuse = clamp((NdotL + 0.15) / 1.15, 0.0, 1.0);
    // Fabric sheen: grazing-angle forward scattering from fibres.
    float sheen = u_Sheen * pow(1.0 - min(abs(dot(N, V)), 1.0), 4.0) * clamp(NdotL + 0.3, 0.0, 1.0);
    vec3 spec = 0.25 * specularLobe(N, V, L, max(u_Roughness, 0.5), 0.04);
    return radiance * (albedo * diffuse + vec3(sheen) * mix(albedo, vec3(1.0), 0.5) + spec);
}

// ---- saree pattern engine -------------------------------------------------------------------------------------
float aaStep(float edge, float x) { float w = fwidth(x) * 0.75 + 1e-5; return smoothstep(edge - w, edge + w, x); }
float aaBand(float x, float a, float b) { return aaStep(a, x) * (1.0 - aaStep(b, x)); }
float shapeFlower(vec2 q) { float a = atan(q.y, q.x); return 1.0 - aaStep(0.30 + 0.17 * cos(5.0 * a), length(q)); }
float shapeDiamond(vec2 q, float r) { return 1.0 - aaStep(r, abs(q.x) + abs(q.y)); }
float shapeDot(vec2 q, float r) { return 1.0 - aaStep(r, length(q)); }
float shapeRing(vec2 q, float r, float w) { return aaBand(length(q), r - w, r + w); }
// Teardrop (mango / paisley-like) motif, text-free ornament.
float shapeMango(vec2 q) { vec2 c = q - vec2(0.0, -0.08); float r = length(c); float a = atan(c.x, -c.y); return 1.0 - aaStep(0.26 * (0.55 + 0.45 * cos(0.5 * a)), r); }
// Motif grid: cell index, local coordinates in motif units (motif spans about [-0.5, 0.5]); half-drop / mirror symmetry.
vec2 motifCell(vec2 uv, float spacing, float scale, int symmetry, out vec2 cell) {
    vec2 g = uv / spacing;
    cell = floor(g);
    if (symmetry == 2 && mod(cell.x, 2.0) > 0.5) { g.y += 0.5; cell = floor(g); }
    vec2 q = (fract(g) - 0.5) * spacing / max(scale, 1e-4);
    if (symmetry == 1) q.x = abs(q.x);
    return q;
}
// Linear albedo of the saree at (u, v); `zari` returns the metallic (gold-like) coverage.
vec3 sareeSurface(vec2 uv, out float zari) {
    float L = u_SareeLayout.x, W = u_SareeLayout.y, palluU = u_SareeLayout.z;
    float bw = u_SareeWidths.x, iw = u_SareeWidths.y, ig = u_SareeWidths.z, endB = u_SareeWidths.w;
    float scale = u_SareeMotif.x, spacing = u_SareeMotif.y, zs = u_SareeMotif.z, seed = u_SareeMotif.w;
    int palluDesign = int(u_SareeOptions.x + 0.5), sym = int(u_SareeOptions.y + 0.5);
    bool showB = u_SareeOptions.z > 0.5, showM = u_SareeOptions.w > 0.5;
    vec3 body = srgbToLinear(u_SareeBody), sec = srgbToLinear(u_SareeSecondary), bord = srgbToLinear(u_SareeBorder);
    vec3 pal = srgbToLinear(u_SareePallu), zc = srgbToLinear(u_SareeZari) * 0.55;
    float u = uv.x, v = uv.y;
    // Border distance: the upper edge counts only where it is not tucked in at the waist.
    float topVisible = aaStep(u_SareeLayout.w, u);
    float dEdge = mix(v, min(v, W - v), topVisible);
    float inPallu = aaStep(palluU, u);
    vec3 c = body;
    zari = 0.0;
    vec2 cell;
    // Body.
    if (u_SareeFamily == 4) c = mix(body, sec, smoothstep(0.0, L, u));                     // contemporary gradient
    if (showM) {
        if (u_SareeFamily == 0) {                                                              // sparse zari butis
            vec2 q = motifCell(uv, spacing * 1.6, scale * 0.5, sym, cell);
            float m = shapeDiamond(q, 0.35) * step(0.35, hash21(cell + seed));
            zari = max(zari, m);
        } else if (u_SareeFamily == 1) {                                                       // floral repeat
            vec2 q = motifCell(uv, spacing, scale, sym, cell);
            float h = hash21(cell + seed * 0.37);
            float m = h > 0.5 ? shapeFlower(q) : shapeMango(q);
            c = mix(c, sec, m);
            zari = max(zari, shapeDot(q, 0.07) * m);
        } else if (u_SareeFamily == 2) {                                                       // diamond lattice
            vec2 g = uv / spacing;
            float d = min(abs(fract(g.x + g.y) - 0.5), abs(fract(g.x - g.y) - 0.5));
            float line = 1.0 - aaStep(0.06, d);
            vec2 q = motifCell(uv, spacing, scale, sym, cell);
            c = mix(c, sec, max(line, shapeDiamond(q, 0.18)));
        } else if (u_SareeFamily == 4) {                                                       // abstract rings
            vec2 q = motifCell(uv, spacing, scale, 0, cell);
            float h = hash21(cell + seed * 0.71);
            float m = shapeRing(q + vec2(h - 0.5, fract(h * 7.0) - 0.5) * 0.4, 0.28 + 0.12 * h, 0.04) * step(0.3, h);
            c = mix(c, mix(sec, body * 0.4, 0.5), m);
        }
    }
    // Pallu.
    if (inPallu > 0.0) {
        vec3 pc = (u_SareeFamily == 4) ? mix(pal, sec, smoothstep(palluU, L, u)) : pal;
        float pz = 0.0;
        float pu = u - palluU;
        if (showM) {
            if (palluDesign == 1) {                                                            // stripes across the pallu
                float t = fract(pu / (spacing * 0.8));
                pz = aaBand(t, 0.10, 0.22) + aaBand(t, 0.30, 0.34);
            } else if (palluDesign == 2) {                                                     // lattice of blocks
                vec2 q = motifCell(vec2(pu, v), spacing * 0.7, scale * 0.8, 1, cell);
                pz = shapeDiamond(q, 0.42) * (1.0 - shapeDiamond(q, 0.25));
            } else {                                                                           // large motifs
                vec2 q = motifCell(vec2(pu, v), spacing * 1.4, scale * 2.0, sym, cell);
                pz = u_SareeFamily == 1 ? shapeFlower(q) : max(shapeMango(q), shapeRing(q, 0.42, 0.03));
            }
        }
        // End border.
        float endBand = aaStep(L - endB, u);
        float endMotif = aaBand(fract((L - u) / (endB * 0.25)), 0.2, 0.8) * shapeDiamond(vec2(fract(v / (endB * 0.5)) - 0.5, 0.0), 0.3);
        pz = max(pz, endBand * (0.55 + 0.45 * endMotif));
        c = mix(c, pc, inPallu);
        if (u_SareeFamily == 1 || u_SareeFamily == 4) c = mix(c, sec, pz * inPallu * 0.8);
        else zari = max(zari, pz * inPallu);
    }
    // Borders along both long edges, thin inner border.
    if (showB) {
        float inBorder = 1.0 - aaStep(bw, dEdge);
        float t = dEdge / max(bw, 1e-4);
        float bz = 0.0;
        if (u_SareeFamily == 0) {                     // temple teeth + twin lines, zari
            float tri = abs(fract(u / (bw * 0.6)) - 0.5) * 2.0;
            bz = aaBand(t, 0.30 + 0.30 * tri, 0.70) + aaBand(t, 0.78, 0.84) + aaBand(t, 0.90, 0.95);
        } else if (u_SareeFamily == 1) {              // floral vine
            vec2 q = vec2(fract(u / (bw * 0.9)) - 0.5, t - 0.5) * vec2(bw * 0.9 / (bw * 0.6), 1.0 / 0.6);
            float m = shapeFlower(q);
            bz = aaBand(t, 0.86, 0.92);
            c = mix(c, mix(bord, sec, m), inBorder);
        } else if (u_SareeFamily == 2) {              // chevrons
            float ch = abs(fract(u / (bw * 0.5) + t) - 0.5);
            bz = aaBand(ch, 0.0, 0.12) * aaBand(t, 0.15, 0.85);
        } else if (u_SareeFamily == 3) {              // solid with a single zari line
            bz = aaBand(t, 0.78, 0.88);
        } else {                                      // bold modern stripes
            float st = aaBand(t, 0.0, 0.35) + aaBand(t, 0.55, 0.65);
            c = mix(c, mix(bord, sec, aaBand(t, 0.55, 0.65)), inBorder * st);
            bz = 0.0;
        }
        if (u_SareeFamily != 1 && u_SareeFamily != 4) c = mix(c, bord, inBorder);
        else if (u_SareeFamily == 1) c = mix(c, c, inBorder);
        zari = max(zari, bz * inBorder);
        if (iw > 0.0) zari = max(zari, aaBand(dEdge, bw + ig, bw + ig + iw));
    }
    zari = clamp(zari * zs, 0.0, 1.0);
    return mix(c, zc, zari);
}

void main() {
    if (u_Mode == 3) { FragColor = vec4(u_BaseColor, 1.0); return; }
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;   // two-sided cloth and open mesh regions
    if (u_Mode == 2) { FragColor = vec4(N * 0.5 + 0.5, 1.0); return; }

    vec3 V = normalize(u_CameraPos - vWorldPos);
    vec3 albedo = srgbToLinear(u_BaseColor);
    vec3 color;
    vec3 keyColor = u_KeyColor;
    float sky = 1.0;
    if (u_Studio == 1) {
        // Offsets along the normal keep a surface from shading itself; the sky map's filter is wide, so its offset is too.
        vec3 G = dot(N, V) < 0.0 ? -N : N;
        keyColor *= lightReaching(u_KeyMap, u_KeyViewProj, u_ShadowRadii.x, vWorldPos + 0.004 * (dot(N, u_KeyDir) < 0.0 ? -N : N));
        sky = mix(0.30, 1.0, lightReaching(u_SkyMap, u_SkyViewProj, u_ShadowRadii.y, vWorldPos + 0.012 * G + vec3(0.0, 0.006, 0.0)));
        if (u_Mode == 0) N = weaveNormal(N, vTexCoord);
    }
    if (u_Mode == 4) {   // grey (0) - yellow (0.5) - red (1), lit like plain cloth
        float t = clamp(vTexCoord.x, 0.0, 1.0);
        albedo = srgbToLinear(t < 0.5 ? mix(vec3(0.72, 0.76, 0.80), vec3(0.98, 0.80, 0.15), t * 2.0) : mix(vec3(0.98, 0.80, 0.15), vec3(0.80, 0.05, 0.08), t * 2.0 - 1.0));
        color = albedo * keyColor * (0.35 + 0.65 * max(dot(N, normalize(u_KeyDir)), 0.0)) + albedo * u_FillColor;
    } else if (u_Mode == 1) {
        color = skinLight(albedo, N, V, normalize(u_KeyDir), keyColor) +
                skinLight(albedo, N, V, normalize(u_FillDir), u_FillColor);
    } else {
        float zari = 0.0;
        if (u_SareeMode == 1) albedo = sareeSurface(vTexCoord, zari);
        if (u_HasTexture == 1) {
            // Fabric texture tiled in pattern space (cloth UVs are metres): one repeat every u_TextureXform.x metres.
            float ct = cos(u_TextureXform.y), st = sin(u_TextureXform.y);
            vec2 tr = vec2(ct * vTexCoord.x - st * vTexCoord.y, st * vTexCoord.x + ct * vTexCoord.y) / max(u_TextureXform.x, 1e-3);
            albedo *= srgbToLinear(texture(u_FabricTexture, tr).rgb);
        }
        albedo = applyWeave(albedo, vTexCoord);
        if (u_ClothPattern > 0) {
            // Stripes / check in pattern space (attached to the cloth, anti-aliased with the same band as the saree engine).
            float ca = cos(u_ClothPatternParams.z), sa = sin(u_ClothPatternParams.z);
            vec2 r = vec2(ca * vTexCoord.x - sa * vTexCoord.y, sa * vTexCoord.x + ca * vTexCoord.y);
            float period = max(u_ClothPatternParams.y, 1e-3), w = clamp(u_ClothPatternParams.x / period, 0.0, 1.0);
            float m = aaBand(fract(r.x / period), 0.0, w);
            if (u_ClothPattern == 2) m = max(m, aaBand(fract(r.y / period), 0.0, w));
            albedo = mix(albedo, srgbToLinear(u_ClothPatternColor), m);
        }
        color = clothLight(albedo, N, V, normalize(u_KeyDir), keyColor) +
                clothLight(albedo, N, V, normalize(u_FillDir), u_FillColor);
        if (zari > 0.0) {
            // Metallic gold-like response: tinted specular (F0 from the zari colour), lower roughness.
            vec3 zl = srgbToLinear(u_SareeZari);
            float zr = 0.32;
            vec3 spec = specularLobe(N, V, normalize(u_KeyDir), zr, 0.9) * keyColor + specularLobe(N, V, normalize(u_FillDir), zr, 0.9) * u_FillColor;
            color += zari * zl * (1.6 * spec + 0.25 * mix(u_GroundColor, u_SkyColor, N.y * 0.5 + 0.5));
        }
    }
    float hemi = N.y * 0.5 + 0.5;
    vec3 ambient = mix(u_GroundColor, u_SkyColor, hemi) * sky;
    color += albedo * ambient;
    // Studio: a weak light at the camera, so that cloth in full shade (dark colours seen from behind) still shows its folds.
    if (u_Studio == 1 && u_Mode == 0) color += albedo * 0.45 * max(dot(N, V), 0.0) * max(dot(N, V), 0.0);
    // Rim: Fresnel-weighted sky reflection at grazing angles. The interpolated normal of a tight fold can point away from the
    // viewer; its angle still counts (clamping it to grazing lit single dark pixels inside folds).
    float fres = pow(1.0 - min(abs(dot(N, V)), 1.0), 5.0);
    // Rough cloth scatters it instead of reflecting it, in its own colour (studio only).
    vec3 rim = u_Studio == 1 && u_Mode == 0 ? mix(albedo, vec3(1.0), 0.3) * (1.0 - 0.8 * clamp(u_Roughness, 0.0, 1.0)) : vec3(1.0);
    color += rim * u_RimStrength * sky * fres * u_SkyColor * (u_Mode == 1 ? vec3(1.0, 0.85, 0.75) : vec3(1.0));
    if (u_Mode == 0 && u_FoldShading > 0.0) {
        // Fold cavity (cloth only): high screen-space normal change marks gathers, folds and seams; darken them gently so
        // white fabric keeps readable fold shading under flat ambient light. Off (0) for every existing material.
        float cav = clamp(length(fwidth(N)) * 4.0, 0.0, 1.0);
        color *= 1.0 - u_FoldShading * 0.45 * cav;
    }
    FragColor = vec4(linearToSrgb(tonemap(color * u_Exposure)), 1.0);
}
)";

inline const char* kFloorVertex = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
uniform mat4 u_ViewProj;
out vec3 vWorldPos;
void main() { vWorldPos = aPos; gl_Position = u_ViewProj * vec4(aPos, 1.0); }
)";

// Floor concepts studied in ZD_ECN floor.frag (grid, soft contact shadow under the pelvis, radial fade into the
// clear colour); re-implemented in linear space with the same tone curve as the surfaces.
inline const char* kFloorFragment = R"(
#version 330 core
in vec3 vWorldPos;
out vec4 FragColor;
uniform vec2 u_ShadowCenter;   // pelvis projected onto the floor (xz)
uniform float u_ShadowRadius;
uniform vec3 u_Background;     // sRGB clear colour
uniform vec2 u_Focus;
uniform int u_Studio;
uniform sampler2DShadow u_KeyMap;
uniform sampler2DShadow u_SkyMap;
uniform mat4 u_KeyViewProj, u_SkyViewProj;
float reaching(sampler2DShadow map, mat4 viewProj, float radius) {
    vec3 c = (viewProj * vec4(vWorldPos + vec3(0.0, 0.004, 0.0), 1.0)).xyz * 0.5 + 0.5;
    if (any(lessThan(c, vec3(0.0))) || any(greaterThan(c, vec3(1.0)))) return 1.0;
    float lit = 0.0;
    for (int i = -3; i <= 3; ++i) for (int j = -3; j <= 3; ++j) lit += texture(map, vec3(c.xy + radius * vec2(i, j) / 3.0, c.z));
    return lit / 49.0;
}
void main() {
    vec2 p = vWorldPos.xz;
    vec2 g = abs(fract(p * 2.0) - 0.5);
    float line = 1.0 - smoothstep(0.475, 0.5, max(g.x, g.y));
    vec3 base = mix(vec3(0.050, 0.056, 0.066), vec3(0.030, 0.034, 0.042), line);
    float r = length(p - u_ShadowCenter);
    float shadow = (1.0 - smoothstep(0.0, u_ShadowRadius, r)) * 0.6;
    if (u_Studio == 1) base *= mix(0.35, 1.0, 0.65 * reaching(u_KeyMap, u_KeyViewProj, 0.012) + 0.35 * reaching(u_SkyMap, u_SkyViewProj, 0.04));
    else base *= 1.0 - shadow;
    vec3 c = pow(clamp(base, 0.0, 1.0), vec3(1.0 / 2.2));
    float fade = 1.0 - smoothstep(2.0, 6.0, length(p - u_Focus));
    FragColor = vec4(mix(u_Background, c, fade), 1.0);
}
)";

} // namespace clo3d::shaders
