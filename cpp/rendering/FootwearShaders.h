#pragma once
// Surface response for footwear only (FOOTWEAR_MATERIALS_AND_RENDERING.md). Registered and used by FootwearRenderer; the skin and garment shaders are
// not changed. Same lights, tone curve and vertex stage as the character surface shader, so footwear sits in the same image. What differs is that the
// garment model holds specular roughness at 0.5 or above, which cannot show patent leather or metal.
//
// Finishes are visual approximations, not measured BRDFs. There is no environment map: "reflection" is the lights' specular plus a sky-to-ground
// gradient. Surface relief is procedural (a height from value noise, applied to the shading normal) and carries no geometry.
namespace clo3d::shaders {

inline const char* kFootwearFragment = R"(
#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vTexCoord;
out vec4 FragColor;

uniform vec3 u_BaseColor;      // sRGB
uniform float u_Roughness;
uniform float u_Metallic;
uniform float u_Sheen;
uniform int u_Mode;            // 2 normals, 3 flat colour (wireframe); otherwise lit
uniform vec3 u_CameraPos;
uniform vec3 u_KeyDir;
uniform vec3 u_KeyColor;
uniform vec3 u_FillDir;
uniform vec3 u_FillColor;
uniform vec3 u_SkyColor;
uniform vec3 u_GroundColor;
uniform float u_RimStrength;
uniform float u_Exposure;
uniform int u_WeaveType;
uniform float u_WeaveScale;
uniform float u_WeaveStrength;
uniform int u_Finish;          // FootwearFinish: 0 cloth, 1 rubber, 2 leather, 3 suede, 4 patent, 5 metal
uniform float u_BumpStrength;
uniform float u_BumpScale;     // relief feature size, millimetres

const float PI = 3.14159265;
vec3 srgbToLinear(vec3 c) { return pow(c, vec3(2.2)); }
vec3 linearToSrgb(vec3 c) { return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)); }
vec3 tonemap(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
float hash21(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float valueNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1, 0)), f.x), mix(hash21(i + vec2(0, 1)), hash21(i + vec2(1, 1)), f.x), f.y);
}
float ggx(float NdotH, float a) { float a2 = a * a; float d = NdotH * NdotH * (a2 - 1.0) + 1.0; return a2 / (PI * d * d); }
float vis(float NdotV, float NdotL, float a) { float k = a * 0.5; return 0.25 / ((NdotV * (1.0 - k) + k) * (NdotL * (1.0 - k) + k)); }
vec3 specular(vec3 N, vec3 V, vec3 L, float roughness, vec3 f0) {
    vec3 H = normalize(L + V);
    float NdotL = max(dot(N, L), 0.0), NdotV = max(dot(N, V), 1e-3), NdotH = max(dot(N, H), 0.0);
    float a = max(roughness * roughness, 0.004);
    vec3 F = f0 + (vec3(1.0) - f0) * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    return ggx(NdotH, a) * vis(NdotV, NdotL, a) * F * NdotL;
}
vec3 applyWeave(vec3 albedo, vec2 uv) {
    if (u_WeaveType == 0 || u_WeaveStrength <= 0.0) return albedo;
    vec2 p = uv * (1000.0 / max(u_WeaveScale, 0.05));
    float fw = max(fwidth(p.x), fwidth(p.y));
    float detail = 1.0 - smoothstep(0.12, 0.30, fw);
    float s = u_WeaveStrength;
    if (u_WeaveType == 1) return albedo * (1.0 - 0.5 * s * (0.5 + 0.5 * cos(2.0 * PI * p.x)) * detail);
    if (u_WeaveType == 3) return albedo * (1.0 - 0.5 * s * (0.5 + 0.5 * cos(2.0 * PI * p.x) * cos(2.0 * PI * p.y)) * detail);
    return albedo * (1.0 - 0.5 * s * smoothstep(0.55, 1.0, 0.5 + 0.5 * cos(PI * (p.x + p.y))) * detail);
}
vec3 relief(vec3 N, vec2 uv) {
    if (u_BumpStrength <= 0.0) return N;
    vec2 q = uv * (1000.0 / max(u_BumpScale, 0.05));
    float fade = 1.0 - smoothstep(0.25, 0.7, max(fwidth(q.x), fwidth(q.y)));
    if (fade <= 0.0) return N;
    float h = (valueNoise(q) + 0.5 * valueNoise(q * 2.1)) * u_BumpScale * 0.001 * u_BumpStrength * fade;
    vec3 dpx = dFdx(vWorldPos), dpy = dFdy(vWorldPos);
    float hx = dFdx(h), hy = dFdy(h);
    vec3 r1 = cross(dpy, N), r2 = cross(N, dpx);
    float det = dot(dpx, r1);
    vec3 g = sign(det) * (hx * r1 + hy * r2);
    return normalize(abs(det) * N - g);
}
vec3 lightOne(vec3 albedo, vec3 N, vec3 V, vec3 L, vec3 radiance) {
    float NdotL = dot(N, L);
    float diffuse = clamp((NdotL + 0.15) / 1.15, 0.0, 1.0);
    float grazing = pow(1.0 - max(dot(N, V), 0.0), 4.0);
    if (u_Finish == 5) return radiance * specular(N, V, L, max(u_Roughness, 0.08), albedo);
    if (u_Finish == 4) return radiance * (albedo * diffuse + specular(N, V, L, max(u_Roughness, 0.05), vec3(0.05)));
    if (u_Finish == 3) return radiance * (albedo * diffuse + vec3(u_Sheen * grazing * clamp(NdotL + 0.5, 0.0, 1.0)) * mix(albedo, vec3(1.0), 0.35));
    if (u_Finish == 2) return radiance * (albedo * diffuse + specular(N, V, L, max(u_Roughness, 0.25), vec3(0.04)));
    if (u_Finish == 1) return radiance * (albedo * diffuse + 0.6 * specular(N, V, L, max(u_Roughness, 0.45), vec3(0.04)));
    // Cloth: the garment model.
    float sheen = u_Sheen * grazing * clamp(NdotL + 0.3, 0.0, 1.0);
    return radiance * (albedo * diffuse + vec3(sheen) * mix(albedo, vec3(1.0), 0.5) + 0.25 * specular(N, V, L, max(u_Roughness, 0.5), vec3(0.04)));
}
void main() {
    if (u_Mode == 3) { FragColor = vec4(u_BaseColor, 1.0); return; }
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;
    if (u_Mode == 2) { FragColor = vec4(N * 0.5 + 0.5, 1.0); return; }
    N = relief(N, vTexCoord);
    vec3 V = normalize(u_CameraPos - vWorldPos);
    vec3 albedo = applyWeave(srgbToLinear(u_BaseColor), vTexCoord);
    if (u_Finish == 3) albedo *= 0.88 + 0.24 * valueNoise(vTexCoord * (1000.0 / max(u_BumpScale * 3.0, 0.05)));   // suede nap
    vec3 color = lightOne(albedo, N, V, normalize(u_KeyDir), u_KeyColor) + lightOne(albedo, N, V, normalize(u_FillDir), u_FillColor);
    float hemi = N.y * 0.5 + 0.5;
    vec3 ambient = mix(u_GroundColor, u_SkyColor, hemi);
    float fres = pow(1.0 - max(dot(N, V), 0.0), 5.0);
    if (u_Finish == 5) {
        vec3 R = reflect(-V, N);
        color += albedo * mix(u_GroundColor, u_SkyColor * 2.2, R.y * 0.5 + 0.5);
    } else {
        color += albedo * ambient;
        if (u_Finish == 4) {
            vec3 R = reflect(-V, N);
            color += (0.05 + 0.95 * fres) * mix(u_GroundColor, u_SkyColor * 2.0, smoothstep(-0.2, 0.6, R.y));   // clear coat
        }
    }
    color += u_RimStrength * fres * u_SkyColor * (u_Finish == 3 ? 0.4 : 1.0);
    FragColor = vec4(linearToSrgb(tonemap(color * u_Exposure)), 1.0);
}
)";

} // namespace clo3d::shaders
