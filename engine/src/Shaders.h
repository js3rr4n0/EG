#pragma once
// GLSL sources for the Ember renderer (OpenGL 3.3 core).
namespace ember::shaders {

// ---------------------------------------------------------------- common ----
static const char* kFrameBlock = R"(
layout(std140) uniform Frame {
  mat4 uViewProj; mat4 uView; mat4 uProj; mat4 uInvViewProj;
  mat4 uCascadeMat[4];
  vec4 uCascadeSplits;
  vec4 uCamPos;       // w = time
  vec4 uSunDir;       // xyz = direction light travels, w = shadows on
  vec4 uSunColor;     // rgb * intensity, w = cascade count
  vec4 uSkyTop;       // w = ambient intensity
  vec4 uSkyHorizon;   // w = fog density
  vec4 uAmbient;      // w = fog height falloff
  vec4 uFogColor;     // w = wind strength
  vec4 uScreen;       // xy size, zw 1/size
  vec4 uShadowParams; // x atlas texel, y soft, z point count, w clouds
  vec4 uPointPos[32]; // w = range; below 0: light that falls off as real light does
  vec4 uPointColor[32]; // w = its shadow tile + 1
  vec4 uCascadeTexel;
  vec4 uWindDir;      // xy direction, z strength, w time
  vec4 uWeather;      // x wetness, y snow, z lightning, w night
  vec4 uSkyParams;    // x cloud cover, y underwater, z rain
  vec4 uClouds;       // x base height, y thickness, z volumetric on, w density
  vec4 uCloudDrift;   // xy wind offset (metres), z slow change, w unused
  vec4 uPointDir[32]; // xyz where a cone points, w cosine of its edge (-2 = all around)
  mat4 uLampMat[16];  // lamps with shadows
  vec4 uLampInfo[16]; // near, far, tangent of half the cone, size of the lamp (metres)
  vec4 uLampRect[16]; // its tile in the atlas: x, y, width; w texel
};
)";

static const char* kCommon = R"(
const float PI = 3.14159265;
vec3 ToLinear(vec3 c) { return pow(max(c, vec3(0.0)), vec3(2.2)); }
// Kills NaN / Inf (bit test survives fast-math) and clamps to the fp16 range.
vec3 SafeColor(vec3 c) {
  bvec3 bad = equal(floatBitsToUint(c) & uvec3(0x7f800000u), uvec3(0x7f800000u));
  return any(bad) ? vec3(0.0) : clamp(c, vec3(0.0), vec3(60000.0));
}
vec3 SafeNorm(vec3 v, vec3 fallback) { float l = dot(v, v); return l > 1e-20 ? v * inversesqrt(l) : fallback; }
float Hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * .1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
float VNoise(vec2 p) {
  vec2 i = floor(p), f = fract(p); vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(Hash12(i), Hash12(i + vec2(1,0)), u.x), mix(Hash12(i + vec2(0,1)), Hash12(i + vec2(1,1)), u.x), u.y);
}
float FbmN(vec2 p) { return VNoise(p) * 0.5 + VNoise(p * 2.03) * 0.25 + VNoise(p * 4.01) * 0.125 + VNoise(p * 8.1) * 0.0625; }
// Raindrop rings: every cell of two rotated grids holds one drop that lands, spreads as a ring and fades.
// Returns xy surface slope and z a tiny splash highlight.
vec3 RainRings(vec2 p, float t, float amount) {
  vec3 acc = vec3(0.0);
  for (int l = 0; l < 3; ++l) {
    float sc = l == 0 ? 1.7 : l == 1 ? 2.6 : 3.7;
    float an = float(l) * 2.1;
    mat2 rot = mat2(cos(an), sin(an), -sin(an), cos(an));
    vec2 q = rot * p * sc + float(l) * 13.7;
    vec2 cell = floor(q);
    float h = Hash12(cell + float(l) * 31.0);
    if (h > amount * 0.9 + 0.05) continue;
    float ph = fract(t * (0.9 + 0.5 * h) + h * 7.0);
    vec2 c = cell + 0.5 + (vec2(Hash12(cell + 3.1), Hash12(cell + 7.7)) - 0.5) * 0.3;
    vec2 dv = q - c;
    float d = length(dv);
    float x = (d - ph * 0.4) * 30.0;
    float env = (1.0 - ph) * (1.0 - ph) * (1.0 - smoothstep(2.0, 3.14, abs(x)));
    acc.xy += (transpose(rot) * (dv / max(d, 1e-3))) * cos(x) * env * 0.5;
    acc.z += (1.0 - smoothstep(0.0, 0.06, d)) * (1.0 - smoothstep(0.0, 0.12, ph));
  }
  return acc;
}

vec3 SkyColor(vec3 dir) {
  float t = clamp(dir.y, 0.0, 1.0);
  vec3 c = mix(uSkyHorizon.rgb, uSkyTop.rgb, pow(t, 0.55));
  if (dir.y < 0.0) c = mix(uSkyHorizon.rgb, uSkyHorizon.rgb * 0.45, clamp(-dir.y * 2.5, 0.0, 1.0));
  return c;
}

)";

static const char* kLighting = R"(
uniform sampler2DShadow uShadow;
float gSoft = 1.0;   // grass rings far away use a single shadow tap
float ShadowFactor(vec3 world, vec3 N, float viewDepth) {
  if (uSunDir.w < 0.5) return 1.0;
  int count = int(uSunColor.w);
  int ci = count;
  for (int i = 0; i < 4; ++i) { if (i < count && viewDepth < uCascadeSplits[i]) { ci = i; break; } }
  if (ci >= count) return 1.0;
  vec3 p = world + N * uCascadeTexel[ci] * 1.8;
  vec4 lp = uCascadeMat[ci] * vec4(p, 1.0);
  vec3 s = lp.xyz / lp.w * 0.5 + 0.5;
  if (s.z > 1.0) return 1.0;
  vec2 offset = vec2(float(ci % 2), float(ci / 2)) * 0.5;
  float texel = uShadowParams.x;
  vec2 lo = offset + vec2(texel * 2.0), hi = offset + vec2(0.5 - texel * 2.0);
  vec2 uv = offset + s.xy * 0.5;
  float bias = 0.0004 * float(ci + 1);
  float sum = 0.0;
  if (uShadowParams.y > 0.5 && gSoft > 0.5) {
    for (int x = -1; x <= 1; ++x) for (int y = -1; y <= 1; ++y)
      sum += texture(uShadow, vec3(clamp(uv + vec2(x, y) * texel * 1.2, lo, hi), s.z - bias));
    sum /= 9.0;
  } else {
    sum = texture(uShadow, vec3(clamp(uv, lo, hi), s.z - bias));
  }
  // fade out the last cascade
  float fade = smoothstep(uCascadeSplits[count - 1] * 0.85, uCascadeSplits[count - 1], viewDepth);
  return mix(sum, 1.0, fade);
}

float D_GGX(float NoH, float a) { float a2 = a * a; float d = NoH * NoH * (a2 - 1.0) + 1.0; return a2 / (PI * d * d + 1e-6); }
float V_Smith(float NoV, float NoL, float a) {
  float k = a * 0.5; return 0.25 / ((NoV * (1.0 - k) + k) * (NoL * (1.0 - k) + k) + 1e-5);
}
vec3 F_Schlick(float VoH, vec3 f0) { return f0 + (1.0 - f0) * pow(1.0 - VoH, 5.0); }
vec3 EnvBRDFApprox(vec3 spec, float rough, float NoV) {
  const vec4 c0 = vec4(-1, -0.0275, -0.572, 0.022), c1 = vec4(1, 0.0425, 1.04, -0.04);
  vec4 r = rough * c0 + c1;
  float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
  vec2 AB = vec2(-1.04, 1.04) * a004 + r.zw;
  return spec * AB.x + AB.y;
}

vec3 Brdf(vec3 N, vec3 V, vec3 L, vec3 albedo, float metallic, float rough) {
  vec3 H = normalize(L + V);
  float NoL = max(dot(N, L), 0.0), NoV = max(dot(N, V), 1e-3), NoH = max(dot(N, H), 0.0), VoH = max(dot(V, H), 0.0);
  float a = max(rough * rough, 0.002);
  vec3 f0 = mix(vec3(0.04), albedo, metallic);
  vec3 F = F_Schlick(VoH, f0);
  vec3 spec = D_GGX(NoH, a) * V_Smith(NoV, NoL, a) * F;
  vec3 diff = (1.0 - F) * (1.0 - metallic) * albedo / PI;
  return (diff + spec) * NoL;
}

// Full lighting: sun (+shadows), point lights, sky ambient + reflections, translucency.
// Shadows of the volumetric clouds: where the sun ray crosses the cloud layer, read the weather map.
uniform sampler2D uCloudMap;
float CloudShadow(vec3 world) {
  if (uClouds.z < 0.5) return 1.0;
  vec3 L = normalize(-uSunDir.xyz);
  if (L.y < 0.03) return 1.0;
  vec3 p = world + L * ((uClouds.x + uClouds.y * 0.25 - world.y) / L.y);
  vec4 wm = texture(uCloudMap, (p.xz + uCloudDrift.xy) / 20000.0);
  float cover = clamp(uSkyParams.x, 0.0, 1.0);
  float C = clamp(wm.r + (cover - 0.45) * 1.3, 0.0, 1.0);
  return 1.0 - smoothstep(0.45, 0.75, C) * clamp(uClouds.w, 0.0, 1.5) * 0.6;
}

// Lamps with a cone cast shadows when the sun doesn't: up to 16 tiles in the sun's shadow atlas (4.2).
// The edge of a shadow is sharp where the thing touches the floor and soft far from it, as the size of the lamp says.
uniform sampler2D uShadowRaw;   // the same atlas, read as plain depth
float LampNoise(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
float LampShadow(int tile, vec3 world, vec3 N) {
  vec4 info = uLampInfo[tile], rect = uLampRect[tile];
  vec4 lp = uLampMat[tile] * vec4(world, 1.0);
  if (lp.w <= 0.0) return 1.0;
  float zr = lp.w, wide = 2.0 * info.z * zr;                       // metres across the tile at this distance
  float texel = rect.w, step_ = wide * texel / rect.z;             // metres in one texel
  lp = uLampMat[tile] * vec4(world + N * clamp(step_ * 1.6, 0.006, 0.05), 1.0);
  vec3 s = lp.xyz / lp.w * 0.5 + 0.5;
  if (s.z > 1.0 || s.x < 0.0 || s.y < 0.0 || s.x > 1.0 || s.y > 1.0) return 1.0;
  vec2 lo = rect.xy + vec2(texel * 1.5), hi = rect.xy + vec2(rect.z - texel * 1.5), uv = rect.xy + s.xy * rect.z;
  float n = info.x, f = info.y, bias = (0.004 + step_ * 0.35) * n / (zr * zr);      // the same few millimetres at every distance
  if (gSoft < 0.5 || uShadowParams.y < 0.5) return texture(uShadow, vec3(clamp(uv, lo, hi), s.z - bias));
  if (uShadowParams.y < 1.5) {
    float sum = 0.0;
    for (int x = -1; x <= 1; ++x) for (int y = -1; y <= 1; ++y) sum += texture(uShadow, vec3(clamp(uv + vec2(x, y) * texel * 1.5, lo, hi), s.z - bias));
    return sum / 9.0;
  }
  float turn = LampNoise(gl_FragCoord.xy + (uShadowParams.y > 2.5 ? 5.588238 * mod(floor(uCamPos.w * 60.0), 64.0) : 0.0)) * 6.2831853;
  float look = clamp(info.w / wide, 0.0, 0.08) * rect.z, near_ = 0.0, found = 0.0;
  for (int i = 0; i < 6; ++i) {                                     // what is in the way, and how far from the lamp
    float a = turn + float(i) * 2.3999632, r = sqrt((float(i) + 0.5) / 6.0) * max(look, texel * 2.0);
    float d = texture(uShadowRaw, clamp(uv + vec2(cos(a), sin(a)) * r, lo, hi)).r;
    if (d < s.z - bias * 1.5) { near_ += n * f / (f - d * (f - n)); found += 1.0; }
  }
  if (found < 0.5) return 1.0;
  float zb = near_ / found;
  float wideEdge = clamp((zr - zb) / max(zb, 0.05) * info.w / wide * rect.z, texel * 1.1, 0.05 * rect.z), sum = 0.0;
  for (int i = 0; i < 12; ++i) {
    float a = turn + float(i) * 2.3999632, r = sqrt((float(i) + 0.5) / 12.0) * wideEdge;
    sum += texture(uShadow, vec3(clamp(uv + vec2(cos(a), sin(a)) * r, lo, hi), s.z - bias));
  }
  return sum / 12.0;
}
// how much of lamp i gets here (without its shadow): d goes to the lamp
float LampReach(int i, vec3 d, float dist) {
  float x = dist / abs(uPointPos[i].w);
  if (x >= 1.0) return 0.0;
  float att = (1.0 - x) * (1.0 - x);
  if (uPointPos[i].w < 0.0) { float w = 1.0 - x * x * x * x; att = w * w / (dist * dist + 0.06); }
  if (uPointDir[i].w > -1.5) {
    float c = dot(-d / max(dist, 1e-4), uPointDir[i].xyz);
    att *= smoothstep(uPointDir[i].w, mix(uPointDir[i].w, 1.0, 0.45), c);
  }
  return att;
}

vec3 Shade(vec3 world, vec3 N, vec3 albedo, float metallic, float rough, float ao, float transl, float viewDepth) {
  vec3 V = normalize(uCamPos.xyz - world);
  vec3 L = normalize(-uSunDir.xyz);
  float sh = ShadowFactor(world, N, viewDepth) * CloudShadow(world);
  vec3 color = Brdf(N, V, L, albedo, metallic, rough) * uSunColor.rgb * sh * PI;
  if (transl > 0.0) {
    // light through thin leaves / blades: wrapped back-lighting + a forward lobe when looking toward the sun
    float wrap = max(dot(-N, L) * 0.6 + 0.4, 0.0);
    float forward = pow(clamp(dot(V, -L), 0.0, 1.0), 8.0) * 2.5;
    vec3 tc = albedo * (1.0 + albedo * 2.0);   // light leaving a leaf is more saturated
    color += tc * uSunColor.rgb * (wrap * 0.35 + forward) * transl * mix(0.25, 1.0, sh);
  }
  int pc = int(uShadowParams.z);
  for (int i = 0; i < 32; ++i) {
    if (i >= pc) break;
    vec3 d = uPointPos[i].xyz - world;
    float dist = length(d);
    float att = LampReach(i, d, dist);
    if (att <= 0.0) continue;
    int tile = int(uPointColor[i].w + 0.5) - 1;
    if (tile >= 0 && dot(N, d) > 0.0) att *= LampShadow(tile, world, N);
    color += Brdf(N, V, d / max(dist, 1e-4), albedo, metallic, rough) * uPointColor[i].rgb * att * PI;
  }
  // Ambient: hemisphere irradiance + sky reflection
  float NoV = max(dot(N, V), 1e-3);
  vec3 irr = uAmbient.rgb * mix(0.55, 1.25, N.y * 0.5 + 0.5) + uSkyTop.rgb * 0.08 * max(N.y, 0.0);
  vec3 f0 = mix(vec3(0.04), albedo, metallic);
  vec3 R = reflect(-V, N);
  vec3 env = mix(SkyColor(R), uAmbient.rgb, rough * rough) * mix(0.35, 1.0, sh);
  float occl = ao * uSkyTop.w;
  color += (albedo * (1.0 - metallic) * irr + env * EnvBRDFApprox(f0, rough, NoV)) * occl;
  return color;
}

vec3 ApplyFog(vec3 color, vec3 world) {
  float density = uSkyHorizon.w;
  if (density <= 0.0) return color;
  vec3 d = world - uCamPos.xyz;
  float dist = length(d);
  float fall = uAmbient.w;
  float amount;
  if (fall > 0.0) {
    float h = max(uCamPos.y, -50.0);
    float dy = d.y;
    float integ = abs(dy) > 0.01 ? (exp(-fall * h) - exp(-fall * (h + dy))) / (fall * dy) : exp(-fall * h);
    amount = 1.0 - exp(-density * dist * min(integ, 1.0));
  } else {
    amount = 1.0 - exp(-pow(dist * density, 2.0));
  }
  vec3 V = d / max(dist, 1e-4);
  vec3 fogCol = dot(uFogColor.rgb, vec3(1)) > 0.0 ? uFogColor.rgb : uSkyHorizon.rgb;
  fogCol += uSunColor.rgb * pow(max(dot(V, -uSunDir.xyz), 0.0), 8.0) * 0.35;
  return mix(color, fogCol, clamp(amount, 0.0, 1.0));
}

// Normal mapping without tangents (Schuler's cotangent frame).
vec3 PerturbNormal(vec3 N, vec3 p, vec2 uv, vec3 mapN) {
  vec3 dp1 = dFdx(p), dp2 = dFdy(p);
  vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
  vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
  vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
  vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
  float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-12);
  return SafeNorm(mat3(T * invmax, B * invmax, N) * mapN, N);
}
)";

// ------------------------------------------------------------------ mesh ----
static const char* kMeshVS = R"(
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNormal;
layout(location=2) in vec2 aUV;
#ifdef SKINNED
layout(location=3) in uvec4 aJoints;
layout(location=4) in vec4 aWeights;
#ifdef EMBER_ES
layout(std140) uniform Bones { mat4 uBones[96]; };
#else
uniform mat4 uBones[96];
#endif
#endif
layout(location=5) in mat4 iModel;
layout(location=9) in vec4 iTint;
uniform vec2 uTiling, uUVOffset;
uniform float uWind;
#ifdef OUTLINE
uniform float uOutline;   // pixels at 1080p
#endif
out vec3 vWorld; out vec3 vNormal; out vec2 vUV; out vec4 vTint; out float vViewDepth;
#ifdef WEAR
uniform int uDentCount; uniform vec4 uDent[20]; uniform vec4 uPush[20]; uniform float uCrush; uniform vec3 uWearLo, uWearHi;
float WearHash(vec3 p) { p = fract(p * vec3(.1031, .1030, .0973)); p += dot(p, p.yxz + 33.33); return fract((p.x + p.y) * p.z); }
float WearNoise(vec3 p) {
  vec3 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(mix(WearHash(i), WearHash(i + vec3(1,0,0)), f.x), mix(WearHash(i + vec3(0,1,0)), WearHash(i + vec3(1,1,0)), f.x), f.y),
             mix(mix(WearHash(i + vec3(0,0,1)), WearHash(i + vec3(1,0,1)), f.x), mix(WearHash(i + vec3(0,1,1)), WearHash(i + vec3(1,1,1)), f.x), f.y), f.z);
}
// dents push the cardboard in; crushing lowers the top, wrinkles the sides and makes them bulge
vec3 Worn(vec3 r, out float bent) {
  vec3 o = r; bent = 0.0;
  for (int i = 0; i < uDentCount; ++i) {
    float d = distance(r, uDent[i].xyz) / max(uDent[i].w, 1e-4);
    if (d < 1.0) { float k = 1.0 - d * d; k = k * k * (0.8 + 0.4 * WearNoise(r * 60.0)); o += uPush[i].xyz * k; bent = max(bent, k); }
  }
  if (uCrush > 0.0) {
    vec3 size = max(uWearHi - uWearLo, vec3(1e-3)), mid = (uWearLo + uWearHi) * 0.5;
    float h = clamp((o.y - uWearLo.y) / size.y, 0.0, 1.0);
    float lean = (WearNoise(vec3(r.x * 5.0, 1.0, r.z * 5.0)) - 0.5) * 0.35 * uCrush;
    float fold = sin(h * 20.0 + WearNoise(r * 9.0) * 5.0) * 0.022 * uCrush;
    vec2 away = (o.xz - mid.xz) / (size.xz * 0.5);
    o.y = uWearLo.y + size.y * h * (1.0 - uCrush * (0.66 + lean * h));
    o.xz += away * size.xz * 0.5 * (sin(h * 3.14159) * 0.2 * uCrush) + normalize(away + 1e-4) * fold * step(0.02, h);
    bent = max(bent, uCrush * smoothstep(0.0, 0.1, h));
  }
  return o;
}
#endif
#ifdef WEAR
out vec3 vRest; out float vBent;
#endif
void main() {
#ifdef WEAR
  vRest = aPos;
  vec4 p = vec4(Worn(aPos, vBent), 1.0);
#else
  vec4 p = vec4(aPos, 1.0);
#endif
  vec3 n = aNormal;
#ifdef SKINNED
  mat4 sk = uBones[aJoints.x] * aWeights.x + uBones[aJoints.y] * aWeights.y + uBones[aJoints.z] * aWeights.z + uBones[aJoints.w] * aWeights.w;
  p = sk * p; n = mat3(sk) * n;
#endif
  vec4 w = iModel * p;
#ifdef WIND
  float h = max(aPos.y, 0.0);
  float t = uCamPos.w;
  float phase = dot(w.xz, vec2(0.07, 0.11));
  float gust = sin(t * 0.6 + phase * 0.5) * 0.5 + 0.5;
  vec3 sway = vec3(sin(t * 1.3 + phase), 0.0, cos(t * 1.1 + phase * 1.3)) * sqrt(h) * 0.05 * (0.5 + gust);
  sway += vec3(sin(t * 6.0 + w.x * 2.1 + w.y), sin(t * 5.3 + w.z * 1.7), cos(t * 6.4 + w.z * 2.3)) * 0.025 * min(h, 1.0);
  sway += vec3(uWindDir.x, 0.0, uWindDir.y) * sqrt(h) * 0.04 * (0.4 + gust);
  w.xyz += sway * uWind * uWindDir.z;
#endif
  vWorld = w.xyz;
  vNormal = normalize(transpose(inverse(mat3(iModel))) * n);
  vUV = aUV * uTiling + uUVOffset;
  vTint = iTint;
  vViewDepth = -(uView * w).z;
  gl_Position = uViewProj * w;
#ifdef OUTLINE
  // inverted hull: the back faces pushed out along the normal on screen, a few pixels wide at any distance
  vec4 cn = uViewProj * vec4(vNormal, 0.0);
  vec2 dir = length(cn.xy) > 1e-5 ? normalize(cn.xy) : vec2(0.0);
  gl_Position.xy += dir * uOutline * (uScreen.y / 1080.0) * 2.0 / uScreen.xy * gl_Position.w;
#endif
}
)";

static const char* kMeshFS = R"(
in vec3 vWorld; in vec3 vNormal; in vec2 vUV; in vec4 vTint; in float vViewDepth;
layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 GNormal;    // world normal * 0.5 + 0.5, a = roughness (0 = no surface)
layout(location = 2) out vec4 GAlbedo;    // sqrt(albedo), a = metallic
layout(location = 3) out vec4 GEmissive;  // emitted light, a = translucency (path tracer only)
uniform sampler2D uAlbedo, uNormalMap, uORM, uMoss, uMossNormal, uEmissiveMap;
uniform vec4 uColor; uniform vec3 uEmissive;
uniform float uBlend;   // 1 = glass: alpha is kept, edges and highlights get denser
uniform float uMetallic, uRoughness, uNormalStrength, uAlphaCutoff, uMossAmount, uTranslucency, uTriScale;
uniform int uHasNormal, uHasORM, uUnlit, uDoubleSided, uNightGlow;
uniform float uCutAbove;
uniform float uToon, uRim;      // 3.7: cel bands (0 = off), rim light
uniform vec3 uRimColor, uOutlineColor;
#ifdef WEAR
in vec3 vRest; in float vBent;
uniform int uMarkCount, uLabelCount; uniform vec4 uMark[28]; uniform vec4 uMarkInfo[28]; uniform vec4 uLabel[3]; uniform vec4 uLabelSize[3]; uniform sampler2D uLabelTex;
uniform float uBurnt, uSoaked; uniform int uTapeCount; uniform vec4 uTapeA[24]; uniform vec4 uTapeB[24]; uniform vec4 uTapeN[24];
float WHash(vec3 p) { p = fract(p * vec3(.1031, .1030, .0973)); p += dot(p, p.yxz + 33.33); return fract((p.x + p.y) * p.z); }
float WNoise(vec3 p) {
  vec3 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(mix(WHash(i), WHash(i + vec3(1,0,0)), f.x), mix(WHash(i + vec3(0,1,0)), WHash(i + vec3(1,1,0)), f.x), f.y),
             mix(mix(WHash(i + vec3(0,0,1)), WHash(i + vec3(1,0,1)), f.x), mix(WHash(i + vec3(0,1,1)), WHash(i + vec3(1,1,1)), f.x), f.y), f.z);
}
float WFbm(vec3 p) { return WNoise(p) * 0.55 + WNoise(p * 2.3 + 7.0) * 0.3 + WNoise(p * 5.1 + 19.0) * 0.15; }
// stains, burns and stuck labels, painted on the surface
float gPaper = 0.0;   // how much of a stuck label covers this point
void Wear(inout vec3 albedo, inout float rough, inout float metal, inout vec3 glow, vec3 restN) {
  for (int i = 0; i < uLabelCount; ++i) {
    vec3 q = vRest - uLabel[i].xyz; float side = uLabel[i].w; vec2 uv; float facing, off;
    if (side < 0.5) { uv = q.xy; facing = restN.z; off = q.z; } else if (side < 1.5) { uv = vec2(q.x, -q.z); facing = restN.y; off = q.y; } else { uv = vec2(-q.x, q.y); facing = -restN.z; off = -q.z; }
    uv = uv / uLabelSize[i].xy * 0.5 + 0.5;
    if (facing < 0.4 || abs(off) > 0.05 || any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) continue;
    vec4 t = texture(uLabelTex, vec2(uv.x, mix(uLabelSize[i].z, uLabelSize[i].w, uv.y)));
    albedo = mix(albedo, ToLinear(t.rgb), t.a); rough = mix(rough, 0.62, t.a); metal *= 1.0 - t.a; gPaper = max(gPaper, t.a);
  }
  for (int i = 0; i < uTapeCount; ++i) {   // packing tape: a shiny brown strip with torn ends, a few bubbles and its own edge
    vec3 a = uTapeA[i].xyz, n = uTapeN[i].xyz, w = uTapeB[i].xyz - a; float L = length(w), hw = uTapeA[i].w;
    if (L < 0.002 || dot(restN, n) < 0.45) continue;
    w /= L; vec3 q = vRest - a; if (abs(dot(q, n)) > max(uTapeN[i].w, 0.02)) continue;
    float x = dot(q, w), y = dot(q, cross(n, w)) / hw, tear = abs(fract(y * 4.0 + uTapeB[i].w) - 0.5) * 0.007;
    if (abs(y) > 1.0 || x < tear - 0.004 || x > L + 0.004 - tear) continue;
    float streak = WNoise(vec3(x * 9.0, y * 34.0, uTapeB[i].w)), bubble = smoothstep(0.62, 0.8, WNoise(vec3(x * 70.0, y * 2.2, uTapeB[i].w + 9.0)));
    float edge = smoothstep(0.9, 1.0, abs(y));
    vec3 film = vec3(0.215, 0.115, 0.038) * (0.86 + 0.2 * streak) * (1.0 + 0.22 * bubble) * (1.0 - 0.35 * edge);
    albedo = mix(albedo * vec3(0.55, 0.36, 0.17), film, 0.7); rough = mix(0.2, 0.42, streak * 0.6 + bubble * 0.4); metal = 0.0; gPaper = max(gPaper, 0.7);
  }
  float wet = 0.0, line = 0.0, oil = 0.0, mud = 0.0, ink = 0.0, blood = 0.0, toast = 0.0, charred = 0.0, ember = 0.0;
  for (int i = 0; i < uMarkCount; ++i) {
    vec3 q = vRest - uMark[i].xyz; float kind = uMarkInfo[i].x, s = uMarkInfo[i].y, seed = uMarkInfo[i].z;
    if (kind != 1.0 && q.y < 0.0) q.y *= 0.5;                       // liquids run down
    float d = length(q) / max(uMark[i].w, 1e-4);
    if (d > 1.9) continue;
    d += (WFbm(vRest * 26.0 + seed) - 0.5) * 0.75;
    if (kind < 0.5) { float k = smoothstep(1.0, 0.82, d) * s; wet = max(wet, k); line = max(line, smoothstep(0.12, 0.0, abs(d - 0.97)) * s); }
    else if (kind < 1.5) {
      toast = max(toast, smoothstep(1.45, 0.75, d) * s); charred = max(charred, smoothstep(0.95, 0.5, d) * s);
      ember = max(ember, smoothstep(0.16, 0.0, abs(d - 0.72)) * uMarkInfo[i].w);
      if (s > 0.92 && d < 0.3) discard;                             // burnt through
    }
    else if (kind < 2.5) oil = max(oil, smoothstep(1.0, 0.7, d) * s);
    else if (kind < 3.5) mud = max(mud, smoothstep(1.0, 0.85, d) * s);
    else if (kind < 4.5) ink = max(ink, smoothstep(1.0, 0.9, d) * s);
    else blood = max(blood, smoothstep(1.0, 0.8, d) * s);
  }
  float g = WFbm(vRest * 90.0);
  if (uSoaked > 0.0) wet = max(wet, smoothstep(-0.05, 0.1, uSoaked * 1.15 - WFbm(vRest * 16.0 + 3.0)));
  if (uBurnt != 0.0) {   // the whole thing catches fire: the black grows from a few places with a glowing edge (below 0: it burnt long ago)
    float burnt = abs(uBurnt), f = burnt * 1.25 - WFbm(vRest * 20.0 + 11.0);
    toast = max(toast, smoothstep(-0.28, 0.0, f)); charred = max(charred, smoothstep(-0.04, 0.08, f));
    if (uBurnt > 0.0) ember = max(ember, smoothstep(0.07, 0.0, abs(f)) * smoothstep(1.0, 0.8, burnt));
  }
  albedo *= mix(1.0, 0.34 + 0.1 * g, wet); albedo = mix(albedo, albedo * vec3(0.5, 0.42, 0.33), line * (1.0 - wet) * 0.8);
  rough = mix(rough, 0.24 + 0.25 * g, wet);
  albedo = mix(albedo, albedo * vec3(0.38, 0.3, 0.16), oil); rough = mix(rough, 0.18, oil);
  albedo = mix(albedo, vec3(0.055, 0.035, 0.02) * (0.6 + g), mud); rough = mix(rough, 0.85, mud);
  albedo = mix(albedo, vec3(0.006, 0.007, 0.012), ink); rough = mix(rough, 0.35, ink);
  albedo = mix(albedo, vec3(0.11, 0.004, 0.003) * (0.5 + g), blood); rough = mix(rough, 0.3 + 0.3 * g, blood);
  albedo = mix(albedo, albedo * vec3(0.3, 0.16, 0.07), toast); albedo = mix(albedo, vec3(0.008) + 0.02 * g * g, charred);
  rough = mix(rough, 0.95, max(toast, charred)); metal *= 1.0 - charred;
  glow += vec3(3.2, 0.75, 0.08) * ember * (0.55 + 0.45 * sin(uCamPos.w * 9.0 + g * 30.0)) * (0.35 + g);
}
#endif
vec3 Emission() { vec3 e = uEmissive * ToLinear(texture(uEmissiveMap, vUV).rgb); return uNightGlow == 1 ? e * smoothstep(0.15, 0.7, uWeather.w) : e; }
#ifdef TERRAIN
uniform sampler2D uLayerA[4];
uniform sampler2D uLayerN[4];
uniform float uSeaLevel;
uniform float uSnowHeight;
uniform vec4 uTerrainCut;
#endif

// normal maps may keep only x and y (BC5): the third side of a unit vector comes from them
vec3 UnpackN(vec4 t) { vec2 xy = t.xy * 2.0 - 1.0; return vec3(xy, sqrt(max(1.0 - dot(xy, xy), 0.0))); }
vec4 Tri(sampler2D tex, vec3 p, vec3 w) {
  return texture(tex, p.zy) * w.x + texture(tex, p.xz) * w.y + texture(tex, p.xy) * w.z;
}
vec3 TriNormal(sampler2D tex, vec3 p, vec3 w, vec3 N) {
  // whiteout blend
  vec3 tx = UnpackN(texture(tex, p.zy)), ty = UnpackN(texture(tex, p.xz)), tz = UnpackN(texture(tex, p.xy));
  tx = vec3(tx.xy + N.zy, abs(tx.z) * N.x);
  ty = vec3(ty.xy + N.xz, abs(ty.z) * N.y);
  tz = vec3(tz.xy + N.xy, abs(tz.z) * N.z);
  return SafeNorm(tx.zyx * w.x + ty.xzy * w.y + tz.xyz * w.z, N);
}

void main() {
  if (vWorld.y > uCutAbove) discard;
#ifdef OUTLINE
  FragColor = vec4(ToLinear(uOutlineColor), 1.0); GNormal = vec4(0.0); GAlbedo = vec4(0.0); GEmissive = vec4(0.0);
  return;
#endif
  vec3 N = SafeNorm(vNormal, vec3(0, 1, 0));
  if (uDoubleSided == 1 && !gl_FrontFacing) N = -N;
  vec4 base;
  float rough = uRoughness, metal = uMetallic, ao = 1.0;
  vec3 tw = pow(abs(N), vec3(4.0)); tw /= max(tw.x + tw.y + tw.z, 1e-5);
#ifdef TERRAIN
  // seamless hand-over between the detailed chunks and the horizon mesh
  if (uTerrainCut.y > 0.5) {
    float dc = distance(vWorld.xz, uTerrainCut.xz);
    if (uTerrainCut.y > 1.5 ? dc > uTerrainCut.w : dc < uTerrainCut.w) discard;
  }
  // Splat by slope / height / noise: 0 grass, 1 dirt, 2 rock, 3 moss
  float slope = 1.0 - N.y;
  float n1 = FbmN(vWorld.xz * 0.045), n2 = FbmN(vWorld.xz * 0.12 + 17.0);
  vec4 wts = vec4(1.0, smoothstep(0.6, 0.78, n1) * 0.8, smoothstep(0.22, 0.42, slope), smoothstep(0.45, 0.7, n2) * (1.0 - slope));
  wts.x = max(1.0 - wts.y - wts.z - wts.w, 0.0);
  vec2 uvG = vWorld.xz * 0.22, uvD = vWorld.xz * 0.25, uvM = vWorld.xz * 0.3;
  vec4 aG = texture(uLayerA[0], uvG), aD = texture(uLayerA[1], uvD), aM = texture(uLayerA[3], uvM);
  vec4 aR = Tri(uLayerA[2], vWorld * 0.14, tw);
  // height-based blend sharpening (albedo luminance as height)
  vec4 hh = vec4(dot(aG.rgb, vec3(0.33)), dot(aD.rgb, vec3(0.33)) + 0.1, dot(aR.rgb, vec3(0.33)) + 0.2, dot(aM.rgb, vec3(0.33)));
  vec4 bw = wts * (hh + 0.3);
  bw = pow(bw, vec4(3.0)); bw /= dot(bw, vec4(1.0)) + 1e-5;
  base = aG * bw.x + aD * bw.y + aR * bw.z + aM * bw.w;
  base.rgb *= mix(0.8, 1.15, FbmN(vWorld.xz * 0.012));   // macro variation breaks tiling
  vec3 nG = texture(uLayerN[0], uvG).xyz * 2.0 - 1.0, nD = texture(uLayerN[1], uvD).xyz * 2.0 - 1.0;
  vec3 nM = texture(uLayerN[3], uvM).xyz * 2.0 - 1.0;
  vec3 nTS = normalize(nG * bw.x + nD * bw.y + nM * bw.w + vec3(0, 0, 1) * bw.z);
  vec3 Np = PerturbNormal(N, vWorld, vWorld.xz, nTS);
  vec3 Nr = TriNormal(uLayerN[2], vWorld * 0.14, tw, N);
  N = normalize(mix(Np, Nr, bw.z));
  rough = mix(0.95, 0.8, bw.z);
  base.rgb = ToLinear(base.rgb) * ToLinear(uColor.rgb);
  {
    // beaches: dry sand above the waterline, darker wet sand at it, muddy under water
    float hs = vWorld.y - uSeaLevel + (FbmN(vWorld.xz * 0.08) - 0.5) * 0.9;
    float sand = (1.0 - smoothstep(1.2, 2.6, hs)) * smoothstep(0.35, 0.05, slope + 0.05);
    vec3 sandCol = ToLinear(vec3(0.78, 0.70, 0.52)) * mix(0.85, 1.05, FbmN(vWorld.xz * 0.6));
    sandCol *= mix(0.55, 1.0, smoothstep(-0.1, 0.5, hs));
    sandCol = mix(sandCol, ToLinear(vec3(0.33, 0.33, 0.24)), smoothstep(-0.4, -2.5, hs));
    base.rgb = mix(base.rgb, sandCol, sand);
    rough = mix(rough, mix(0.35, 0.9, smoothstep(-0.1, 0.6, hs)), sand);
    // snow-capped peaks
    if (uSnowHeight > 0.0) {
      float sh = vWorld.y - uSnowHeight + (FbmN(vWorld.xz * 0.02) - 0.5) * 14.0;
      float snowT = smoothstep(0.0, 6.0, sh) * smoothstep(0.75, 0.45, slope);
      base.rgb = mix(base.rgb, vec3(0.86, 0.9, 0.95), snowT);
      rough = mix(rough, 0.6, snowT);
    }
  }
  if (uNormalStrength <= 0.0) {
    // far field: forests seen from kilometres away are dark, bumpy canopy
    float canopy = clamp(vUV.x * 1.25, 0.0, 1.0) * smoothstep(0.5, 0.9, N.y);
    vec3 forestCol = vec3(0.018, 0.036, 0.014) * mix(0.7, 1.3, FbmN(vWorld.xz * 0.02));
    base.rgb = mix(base.rgb, forestCol, canopy);
    ao = mix(ao, 0.5, canopy);
    N = normalize(N + vec3(FbmN(vWorld.xz * 0.08) - 0.5, 0.0, FbmN(vWorld.zx * 0.08) - 0.5) * canopy * 0.8);
  }
#else
  #ifdef TRIPLANAR
  vec3 tp = vWorld * uTriScale;
  base = Tri(uAlbedo, tp, tw);
  #else
  base = texture(uAlbedo, vUV);
  #endif
  base.rgb = ToLinear(base.rgb);
  base *= vec4(ToLinear(uColor.rgb), uColor.a) * vec4(ToLinear(vTint.rgb), vTint.a);
  #ifdef ALPHA_TEST
  if (base.a < uAlphaCutoff) discard;
  #endif
  if (uUnlit == 1) {
    vec3 plain = base.rgb + Emission();
    if (uRim > 0.0) plain += ToLinear(uRimColor) * uRim * pow(1.0 - max(dot(N, normalize(uCamPos.xyz - vWorld)), 0.0), 3.0);
    FragColor = vec4(SafeColor(plain), 1.0); GNormal = vec4(0.0); GAlbedo = vec4(0.0); GEmissive = vec4(0.0); return;
  }
  if (uHasORM == 1) {
    #ifdef TRIPLANAR
    vec3 orm = Tri(uORM, tp, tw).rgb;
    #else
    vec3 orm = texture(uORM, vUV).rgb;
    #endif
    ao = orm.r; rough *= orm.g; metal *= orm.b;
  }
  vec3 smoothN = N;
  if (uHasNormal == 1) {
    #ifdef TRIPLANAR
    N = normalize(mix(N, TriNormal(uNormalMap, tp, tw, N), uNormalStrength));
    #else
    vec3 m = UnpackN(texture(uNormalMap, vUV));
    m.xy *= uNormalStrength;
    N = PerturbNormal(N, vWorld, vUV, normalize(m));
    #endif
  }
#ifdef WEAR
  vec3 wearGlow = vec3(0.0);
  {
    vec3 rn = normalize(cross(dFdx(vRest), dFdy(vRest))); if (!gl_FrontFacing) rn = -rn;
    if (vBent > 0.001) {   // folded cardboard: real creases
      vec3 flatN = normalize(cross(dFdx(vWorld), dFdy(vWorld))); if (dot(flatN, N) < 0.0) flatN = -flatN;
      N = normalize(mix(N, flatN, clamp(vBent * 1.6, 0.0, 0.85)));
      base.rgb *= 1.0 - 0.22 * clamp(vBent, 0.0, 1.0) * WFbm(vRest * 55.0);
    }
    Wear(base.rgb, rough, metal, wearGlow, rn);
    N = normalize(mix(N, smoothN, gPaper * 0.85 * (1.0 - clamp(vBent, 0.0, 1.0))));   // paper is flat: the ribs of the cardboard do not show through
  }
#endif
  if (uMossAmount > 0.0) {
    float mossMask = smoothstep(0.25, 0.75, N.y + (FbmN(vWorld.xz * 0.8 + vWorld.y) - 0.5) * 0.9) * uMossAmount;
    mossMask = clamp(mossMask + (1.0 - ao) * 0.3 * uMossAmount, 0.0, 1.0);
    vec3 mc = ToLinear(Tri(uMoss, vWorld * 0.5, tw).rgb);
    base.rgb = mix(base.rgb, mc, mossMask);
    rough = mix(rough, 0.95, mossMask);
  }
#endif
  // weather: wet surfaces get darker and glossy, snow settles on top
  if (uWeather.x > 0.0) {
    float wet = uWeather.x * smoothstep(-0.2, 0.6, N.y) * (1.0 - metal);
    base.rgb *= mix(1.0, 0.55, wet);
    rough = mix(rough, 0.12, wet * 0.85);
    // puddles gather on flat ground; raindrops ring on them
    float flatness = smoothstep(0.92, 0.985, N.y);
    if (flatness > 0.0) {
      float puddle = smoothstep(0.52, 0.62, FbmN(vWorld.xz * 0.22) + (1.0 - ao) * 0.15) * flatness * clamp(uWeather.x * 1.4 - 0.25, 0.0, 1.0);
      if (puddle > 0.0) {
        base.rgb *= mix(1.0, 0.6, puddle);
        rough = mix(rough, 0.02, puddle);
        if (uSkyParams.z > 0.0 && vViewDepth < 30.0) {
          vec3 rr = RainRings(vWorld.xz, uCamPos.w, clamp(uSkyParams.z, 0.0, 1.0));
          N = normalize(mix(N, normalize(vec3(0.0, 1.0, 0.0) + vec3(-rr.x, 0.0, -rr.y) * 0.8), puddle * (1.0 - smoothstep(18.0, 30.0, vViewDepth))));
        } else {
          N = normalize(mix(N, vec3(0.0, 1.0, 0.0), puddle));
        }
      }
    }
  }
  if (uWeather.y > 0.0) {
    float snowMask = smoothstep(0.35, 0.8, N.y + (FbmN(vWorld.xz * 1.3) - 0.5) * 0.4) * uWeather.y;
    base.rgb = mix(base.rgb, vec3(0.92, 0.95, 1.0), snowMask);
    rough = mix(rough, 0.7, snowMask);
  }
  vec3 color = Shade(vWorld, N, base.rgb, metal, rough, ao, uTranslucency, vViewDepth);
  if (uToon > 0.0) {   // cel shading: the light on this surface in a few flat steps, the colour kept
    vec3 lw = vec3(0.2126, 0.7152, 0.0722);
    float la = max(dot(base.rgb, lw), 1e-3);
    float ref = max(dot(uSunColor.rgb + uAmbient.rgb * uSkyTop.w, lw), 1e-3);   // a fully lit surface
    float lit = dot(color, lw) / (la * ref);                                     // 0 dark .. 1 full light
    float steps = lit * uToon;
    float q = floor(steps) + smoothstep(0.4, 0.6, fract(steps));              // soft edge between bands, no jaggies
    float shade = clamp(q / uToon, 0.15, 1.0);
    float spec = smoothstep(1.12, 1.2, lit) * 0.3;                             // one crisp highlight
    color = base.rgb * ref * (shade + spec);
  }
  if (uRim > 0.0) color += ToLinear(uRimColor) * uRim * pow(1.0 - max(dot(N, normalize(uCamPos.xyz - vWorld)), 0.0), 3.0);
  color += Emission();
#ifdef WEAR
  color += wearGlow;
#endif
  color = ApplyFog(color, vWorld);
  float outA = 1.0;
  if (uBlend > 0.5) {
    float edge = pow(1.0 - abs(dot(N, normalize(uCamPos.xyz - vWorld))), 3.0);
    float shine = smoothstep(0.9, 3.5, dot(color, vec3(0.2126, 0.7152, 0.0722)));
    outA = clamp(max(mix(base.a, 0.75, edge * 0.7), shine), 0.0, 1.0);
  }
  FragColor = vec4(SafeColor(color), outA);
  GNormal = vec4(N * 0.5 + 0.5, clamp(rough, 0.02, 1.0));
  GAlbedo = vec4(sqrt(clamp(base.rgb, 0.0, 1.0)), metal);
  GEmissive = vec4(SafeColor(Emission()), uTranslucency);
}
)";

// ----------------------------------------------------------------- depth ----
static const char* kDepthVS = R"(
layout(location=0) in vec3 aPos;
layout(location=2) in vec2 aUV;
#ifdef SKINNED
layout(location=3) in uvec4 aJoints;
layout(location=4) in vec4 aWeights;
#ifdef EMBER_ES
layout(std140) uniform Bones { mat4 uBones[96]; };
#else
uniform mat4 uBones[96];
#endif
#endif
layout(location=5) in mat4 iModel;
uniform mat4 uLightVP;
uniform vec2 uTiling, uUVOffset;
uniform float uWind;
out vec2 vUV;
#ifdef WEAR
uniform int uDentCount; uniform vec4 uDent[20]; uniform vec4 uPush[20]; uniform float uCrush; uniform vec3 uWearLo, uWearHi;
float WearHash(vec3 p) { p = fract(p * vec3(.1031, .1030, .0973)); p += dot(p, p.yxz + 33.33); return fract((p.x + p.y) * p.z); }
float WearNoise(vec3 p) {
  vec3 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(mix(WearHash(i), WearHash(i + vec3(1,0,0)), f.x), mix(WearHash(i + vec3(0,1,0)), WearHash(i + vec3(1,1,0)), f.x), f.y),
             mix(mix(WearHash(i + vec3(0,0,1)), WearHash(i + vec3(1,0,1)), f.x), mix(WearHash(i + vec3(0,1,1)), WearHash(i + vec3(1,1,1)), f.x), f.y), f.z);
}
// dents push the cardboard in; crushing lowers the top, wrinkles the sides and makes them bulge
vec3 Worn(vec3 r, out float bent) {
  vec3 o = r; bent = 0.0;
  for (int i = 0; i < uDentCount; ++i) {
    float d = distance(r, uDent[i].xyz) / max(uDent[i].w, 1e-4);
    if (d < 1.0) { float k = 1.0 - d * d; k = k * k * (0.8 + 0.4 * WearNoise(r * 60.0)); o += uPush[i].xyz * k; bent = max(bent, k); }
  }
  if (uCrush > 0.0) {
    vec3 size = max(uWearHi - uWearLo, vec3(1e-3)), mid = (uWearLo + uWearHi) * 0.5;
    float h = clamp((o.y - uWearLo.y) / size.y, 0.0, 1.0);
    float lean = (WearNoise(vec3(r.x * 5.0, 1.0, r.z * 5.0)) - 0.5) * 0.35 * uCrush;
    float fold = sin(h * 20.0 + WearNoise(r * 9.0) * 5.0) * 0.022 * uCrush;
    vec2 away = (o.xz - mid.xz) / (size.xz * 0.5);
    o.y = uWearLo.y + size.y * h * (1.0 - uCrush * (0.66 + lean * h));
    o.xz += away * size.xz * 0.5 * (sin(h * 3.14159) * 0.2 * uCrush) + normalize(away + 1e-4) * fold * step(0.02, h);
    bent = max(bent, uCrush * smoothstep(0.0, 0.1, h));
  }
  return o;
}
#endif
void main() {
#ifdef WEAR
  float bent; vec4 p = vec4(Worn(aPos, bent), 1.0);
#else
  vec4 p = vec4(aPos, 1.0);
#endif
#ifdef SKINNED
  mat4 sk = uBones[aJoints.x] * aWeights.x + uBones[aJoints.y] * aWeights.y + uBones[aJoints.z] * aWeights.z + uBones[aJoints.w] * aWeights.w;
  p = sk * p;
#endif
  vec4 w = iModel * p;
#ifdef WIND
  float h = max(aPos.y, 0.0); float t = uCamPos.w; float phase = dot(w.xz, vec2(0.07, 0.11));
  w.xyz += vec3(sin(t * 1.3 + phase), 0.0, cos(t * 1.1 + phase * 1.3)) * sqrt(h) * 0.05 * uWind * uFogColor.w;
#endif
  vUV = aUV * uTiling + uUVOffset;
  gl_Position = uLightVP * w;
}
)";
static const char* kDepthFS = R"(
in vec2 vUV;
uniform sampler2D uAlbedo; uniform float uAlphaCutoff;
void main() {
#ifdef ALPHA_TEST
  if (texture(uAlbedo, vUV).a < uAlphaCutoff) discard;
#endif
}
)";

// ------------------------------------------------------------------- sky ----
static const char* kSkyVS = R"(
out vec2 vNdc;
void main() { vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0; vNdc = p; gl_Position = vec4(p, 0.99999, 1.0); }
)";
static const char* kSkyFS = R"(
in vec2 vNdc; out vec4 FragColor;
uniform sampler2D uCloudTex;   // volumetric clouds (rgb light, a transmittance), quarter resolution
void main() {
  vec4 w = uInvViewProj * vec4(vNdc, 1.0, 1.0);
  vec3 dir = normalize(w.xyz / w.w - uCamPos.xyz);
  vec3 c = SkyColor(dir);
  vec3 L = normalize(-uSunDir.xyz);
  float sun = max(dot(dir, L), 0.0);
  float night = uWeather.w;
  float cover = uShadowParams.w;
  // stars + moon at night (the "sun" light is the moon then)
  if (night > 0.01 && dir.y > 0.0) {
    vec3 sd = dir * 300.0;
    vec3 cell = floor(sd);
    float h = Hash12(cell.xy + cell.z * 17.13);
    float star = step(0.9965, h) * smoothstep(0.5, 0.0, length(fract(sd) - 0.5));
    float tw = 0.7 + 0.3 * sin(uCamPos.w * 3.0 + h * 50.0);
    c += vec3(0.9, 0.95, 1.0) * star * tw * night * (1.0 - cover) * smoothstep(0.0, 0.2, dir.y) * 2.0;
    c += vec3(0.85, 0.9, 1.0) * smoothstep(0.9993, 0.9996, sun) * 3.0 * night;   // moon disc
    c += vec3(0.3, 0.35, 0.5) * pow(sun, 60.0) * 0.4 * night;
  }
  c += uSunColor.rgb * (pow(sun, 1200.0) * 40.0 + pow(sun, 16.0) * 0.25 + pow(sun, 3.0) * 0.05) * (1.0 - night) * (1.0 - cover * 0.8);
  if (uClouds.z > 0.5) {
    vec4 cl = texture(uCloudTex, gl_FragCoord.xy * uScreen.zw);
    c = c * cl.a + cl.rgb;
  } else if (cover > 0.0 && dir.y > 0.0) {
    vec2 uv = dir.xz / (dir.y + 0.12) * 0.6 + uWindDir.xy * uCamPos.w * 0.004 * (1.0 + uWindDir.z);
    float thr = mix(0.78, 0.08, cover);
    float cl = smoothstep(thr, thr + 0.35, FbmN(uv * 1.5) * 0.7 + FbmN(uv * 5.0) * 0.3);
    vec3 cloudCol = mix(uSkyHorizon.rgb * 1.1, uSunColor.rgb * 0.9 + uSkyTop.rgb * 0.3, 0.5 + 0.5 * pow(sun, 4.0));
    cloudCol = mix(cloudCol, cloudCol * 0.45 + uSkyHorizon.rgb * 0.15, smoothstep(0.6, 1.0, cover));   // rain clouds are dark
    c = mix(c, cloudCol, cl * smoothstep(0.0, 0.25, dir.y) * 0.9);
  }
  c += vec3(0.6, 0.65, 0.9) * uWeather.z * 0.8;   // lightning
  FragColor = vec4(SafeColor(c), 1.0);
}
)";

// --------------------------------------------------------- volumetric clouds ----
// Ray-marched through a slab of sky (uClouds.x .. +uClouds.y metres) at quarter resolution. Shapes come from
// a tileable 3D Perlin-Worley texture, where clouds grow from a weather map that the wind moves.
static const char* kCloudsFS = R"(
in vec2 vNdc; out vec4 FragColor;
uniform sampler3D uCloudNoise;
uniform sampler2D uCloudMap;
uniform int uSteps;
uniform float uJitter;
float Remap(float v, float a, float b, float c, float d) { return c + (v - a) / max(b - a, 1e-4) * (d - c); }
float HG(float c, float g) { float g2 = g * g; return (1.0 - g2) / (12.566 * pow(max(1.0 + g2 - 2.0 * g * c, 1e-4), 1.5)); }
float Density(vec3 p, bool detail) {
  float h = (p.y - uClouds.x) / uClouds.y;
  if (h <= 0.0 || h >= 1.0) return 0.0;
  vec2 wp = p.xz + uCloudDrift.xy;
  vec4 wm = texture(uCloudMap, wp / 20000.0);
  float cover = clamp(uSkyParams.x, 0.0, 1.0);
  float topH = mix(0.35, 1.0, wm.g) * mix(0.75, 1.0, cover);
  float grad = smoothstep(0.0, 0.1, h) * (1.0 - smoothstep(topH * 0.5, topH, h));   // flat bottoms, round tops
  vec3 sp = vec3(wp.x, p.y + uCloudDrift.z, wp.y);
  float shape = textureLod(uCloudNoise, sp / 3000.0, 0.0).r;
  float C = clamp(wm.r + (cover - 0.45) * 1.3, 0.0, 1.0);   // local coverage: weather map + the sky's cloudiness
  float d = (shape * grad - (1.0 - C)) / max(C, 0.15);
  if (d <= 0.0) return 0.0;
  if (detail) {
    vec3 det = textureLod(uCloudNoise, sp / 640.0 + vec3(0.0, uCamPos.w * 0.002, 0.0), 0.0).gba;
    float dn = dot(det, vec3(0.625, 0.25, 0.125));
    d = Remap(d, dn * mix(0.45, 0.2, h), 1.0, 0.0, 1.0);   // wispy, eroded edges
  }
  return clamp(d, 0.0, 1.0) * uClouds.w * (0.6 + wm.b * 0.8);
}
void main() {
  vec4 w = uInvViewProj * vec4(vNdc, 1.0, 1.0);
  vec3 dir = normalize(w.xyz / w.w - uCamPos.xyz);
  vec3 ro = uCamPos.xyz;
  float bottom = uClouds.x, top = uClouds.x + uClouds.y;
  float t0, t1;
  if (abs(dir.y) < 1e-4) {
    if (ro.y < bottom || ro.y > top) { FragColor = vec4(0.0, 0.0, 0.0, 1.0); return; }
    t0 = 0.0; t1 = 30000.0;
  } else {
    float ta = (bottom - ro.y) / dir.y, tb = (top - ro.y) / dir.y;
    t0 = max(min(ta, tb), 0.0); t1 = max(ta, tb);
  }
  t1 = min(t1, t0 + 14000.0);
  if (t1 <= t0 || t0 > 45000.0) { FragColor = vec4(0.0, 0.0, 0.0, 1.0); return; }
  int steps = uSteps;
  float ds = (t1 - t0) / float(steps);
  float t = t0 + ds * fract(Hash12(gl_FragCoord.xy) + uJitter);
  vec3 L = normalize(-uSunDir.xyz);
  float cosT = dot(dir, L);
  float phase = mix(HG(cosT, 0.65), HG(cosT, -0.2), 0.35);
  float night = uWeather.w;
  vec3 sunC = uSunColor.rgb;
  float storm = smoothstep(0.65, 1.0, uSkyParams.x);
  vec3 ambTop = uSkyTop.rgb * mix(1.3, 0.7, storm), ambBottom = uSkyHorizon.rgb * mix(0.55, 0.35, storm);
  const float sigma = 0.045;
  float T = 1.0;
  vec3 S = vec3(0.0);
  for (int i = 0; i < 128; ++i) {
    if (i >= steps || T < 0.015) break;
    vec3 p = ro + dir * t;
    float d = Density(p, true);
    if (d > 0.001) {
      float od = 0.0;   // optical depth toward the sun
      float ls = uClouds.y * 0.06;
      for (int k = 1; k <= 5; ++k) {
        float fk = float(k);
        od += Density(p + L * ls * fk * fk * 0.6, false) * ls * (2.0 * fk - 1.0) * 0.6;
      }
      float beer = exp(-od * sigma);
      float powder = 1.0 - exp(-od * sigma * 2.0 - d * 0.6);
      float h = (p.y - bottom) / uClouds.y;
      vec3 light = sunC * (beer * phase * 12.0 * mix(0.6, 1.0, powder) + beer * 0.08) + mix(ambBottom, ambTop, h) * (0.55 + 0.6 * h);
      float ext = d * sigma;
      float Tr = exp(-ext * ds);
      S += T * light * (1.0 - Tr);
      T *= Tr;
    }
    t += ds;
  }
  // far clouds melt into the horizon haze; lightning lights them from inside
  float haze = exp(-t0 / 26000.0);
  S += vec3(0.6, 0.65, 0.9) * uWeather.z * 1.5 * (1.0 - T);
  FragColor = vec4(SafeColor(S * haze), mix(1.0, T, haze));
}
)";

// ----------------------------------------------------------------- grass ----
static const char* kGrassVS = R"(
uniform sampler2D uHeight;
uniform vec2 uHeightOrigin; uniform float uHeightSize;
uniform float uSpacing, uInner, uOuter, uBladeH;
uniform int uGridN;
uniform vec4 uBenders[16];
out vec3 vWorld; out vec3 vNormal; out float vT; out vec3 vVar; out float vViewDepth;
vec4 Hash42(vec2 p) {
  vec4 p4 = fract(vec4(p.xyxy) * vec4(.1031, .1030, .0973, .1099));
  p4 += dot(p4, p4.wzxy + 33.33);
  return fract((p4.xxyz + p4.yzzw) * p4.zywx);
}
void main() {
  int ix = gl_InstanceID % uGridN, iz = gl_InstanceID / uGridN;
  vec2 snap = floor(uCamPos.xz / uSpacing);
  vec2 ci = snap + vec2(ix, iz) - float(uGridN / 2);
  vec4 h = Hash42(ci);
  vec2 pos = (ci + h.xy) * uSpacing;
  float dist = length(pos - uCamPos.xz);
  vec2 huv = (pos - uHeightOrigin) / uHeightSize;
  vec2 hd = texture(uHeight, huv).rg;
  float thin = smoothstep(uOuter * 0.65, uOuter, dist);
  vec4 rootClip = uViewProj * vec4(pos.x, hd.r + uBladeH * 0.5, pos.y, 1.0);
  bool outside = rootClip.w < -1.0 || abs(rootClip.x) > rootClip.w + 2.0 || abs(rootClip.y) > rootClip.w + 2.5;
  if (outside || dist > uOuter || dist < uInner || huv.x < 0.0 || huv.y < 0.0 || huv.x > 1.0 || huv.y > 1.0 || h.z > hd.g || h.w < thin) {
    gl_Position = vec4(0.0, 0.0, -2.0, 1.0); vWorld = vec3(0); vNormal = vec3(0, 1, 0); vT = 0.0; vVar = vec3(0); vViewDepth = 0.0;
    return;
  }
  int seg = gl_VertexID / 2;
  float side = float(gl_VertexID % 2) * 2.0 - 1.0;
  float t = min(float(seg) / 3.0, 1.0);
  float H = uBladeH * (0.55 + h.z * 0.9) * (1.0 + dist / uOuter * 0.6) * mix(0.6, 1.0, hd.g);
  float width = 0.028 * (1.0 + dist / uOuter * 2.0) * (1.0 - t * 0.9);
  if (gl_VertexID == 6) width = 0.0;
  float yaw = h.w * 6.2831;
  vec2 dir = vec2(cos(yaw), sin(yaw));
  vec2 right = vec2(-dir.y, dir.x);
  float tm = uCamPos.w;
  float wave = sin(tm * 1.7 + dot(pos, vec2(0.13, 0.09))) * 0.5 + 0.5;
  float gust = VNoise(pos * 0.05 + tm * 0.15);
  vec2 wind = uWindDir.xy * (wave * 0.6 + gust * 0.9) * uWindDir.z;
  vec2 bend = (dir * (0.25 + h.x * 0.3) + wind * 0.55) * t * t * H;
  // pushed aside by characters / objects
  float flatten = 0.0;
  for (int i = 0; i < 16; ++i) {
    vec2 d = pos - uBenders[i].xz;
    float dist2 = length(d);
    float r = uBenders[i].w;
    if (r <= 0.0 || abs(uBenders[i].y - hd.r) > 2.5) continue;
    float k = 1.0 - smoothstep(r * 0.4, r, dist2);
    bend += normalize(d + vec2(1e-4)) * k * t * H * 1.1;
    flatten = max(flatten, k);
  }
  H *= 1.0 - flatten * 0.45;
  vec3 world = vec3(pos.x + right.x * width * side + bend.x, hd.r + t * H * (1.0 - 0.15 * length(wind) * t), pos.y + right.y * width * side + bend.y);
  vNormal = normalize(vec3(dir.x, 0.0, dir.y) * 0.7 + vec3(right.x, 0.0, right.y) * side * 0.35 + vec3(0.0, 0.9, 0.0));
  vWorld = world;
  vT = t;
  vVar = h.xyz;
  vViewDepth = -(uView * vec4(world, 1.0)).z;
  gl_Position = uViewProj * vec4(world, 1.0);
}
)";
static const char* kGrassFS = R"(
in vec3 vWorld; in vec3 vNormal; in float vT; in vec3 vVar; in float vViewDepth;
layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 GNormal;
layout(location = 2) out vec4 GAlbedo;
layout(location = 3) out vec4 GEmissive;
uniform vec3 uColorBase, uColorTip; uniform float uGrassTransl, uRingSoft;
void main() {
  gSoft = uRingSoft;
  vec3 N = SafeNorm(vNormal, vec3(0, 1, 0));
  if (!gl_FrontFacing) N = vec3(-N.x, N.y, -N.z);
  vec3 col = mix(uColorBase, uColorTip, vT) * mix(0.75, 1.2, vVar.y);
  col = mix(col, col * vec3(1.15, 1.05, 0.6), smoothstep(0.6, 1.0, vVar.x) * 0.5);   // dry tips
  float ao = mix(0.3, 1.0, vT);
  col = mix(col, vec3(0.9, 0.93, 0.97), uWeather.y * smoothstep(0.3, 1.0, vT));
  col *= mix(1.0, 0.7, uWeather.x);
  vec3 c = Shade(vWorld, N, col, 0.0, mix(0.7, 0.3, uWeather.x), ao, uGrassTransl, vViewDepth);
  FragColor = vec4(SafeColor(ApplyFog(c, vWorld)), 1.0);
  GNormal = vec4(N * 0.5 + 0.5, 0.7);
  GAlbedo = vec4(sqrt(clamp(col * ao, 0.0, 1.0)), 0.0);
  GEmissive = vec4(0.0, 0.0, 0.0, uGrassTransl);
}
)";

// ----------------------------------------------------------------- water ----
// Ocean waves: identical to OceanHeight() on the CPU (World.cpp) so swimming and buoyancy match.
static const char* kOceanCommon = R"(
float OceanH(vec2 p, float t, float H, float L, vec2 wind, out vec2 grad) {
  const float ang[4] = float[](0.0, 0.55, -0.6, 1.15);
  const float lf[4] = float[](1.0, 0.62, 0.41, 0.27);
  const float af[4] = float[](0.5, 0.27, 0.15, 0.08);
  float h = 0.0; grad = vec2(0.0);
  for (int i = 0; i < 4; ++i) {
    float c = cos(ang[i]), s = sin(ang[i]);
    vec2 d = vec2(wind.x * c - wind.y * s, wind.x * s + wind.y * c);
    float k = 6.2831853 / (L * lf[i]);
    float w = sqrt(9.81 * k);
    float ph = k * dot(d, p) - w * t + float(i) * 1.7;
    float A = H * af[i];
    h += A * sin(ph);
    grad += A * cos(ph) * k * d;
  }
  return h;
}
)";
static const char* kWaterVS = R"(
layout(location=0) in vec3 aPos;
uniform mat4 uModel;
uniform int uOcean; uniform vec4 uOceanP;   // x height, y length, z level, w radius
out vec3 vWorld; out float vWaveH;
void main() {
  vec4 w = uModel * vec4(aPos, 1.0);
  vWaveH = 0.0;
  if (uOcean == 1) {
    vec2 l = aPos.xz * 2.0;                                  // -1..1, denser toward the camera
    vec2 g = sign(l) * pow(abs(l), vec2(2.4)) * uOceanP.w;
    vec2 p = floor(uCamPos.xz / 2.0) * 2.0 + g;
    vec2 grad;
    vWaveH = OceanH(p, uCamPos.w, uOceanP.x, uOceanP.y, uWindDir.xy, grad);
    w = vec4(p.x, uOceanP.z + vWaveH, p.y, 1.0);
  }
  vWorld = w.xyz;
  gl_Position = uViewProj * w;
}
)";
// Interactive water: wave equation on a height field around the camera (r = now, g = before).
static const char* kRippleFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uPrev;
uniform vec2 uShift;
uniform vec4 uDrops[32];   // xy uv, z radius (uv), w strength
uniform int uDropCount;
vec2 At(vec2 uv) { return (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) ? vec2(0.0) : texture(uPrev, uv).rg; }
void main() {
  vec2 ts = 1.0 / vec2(textureSize(uPrev, 0));
  vec2 uv = vUV + uShift;
  vec2 c = At(uv);
  float n = At(uv + vec2(ts.x, 0.0)).r + At(uv - vec2(ts.x, 0.0)).r + At(uv + vec2(0.0, ts.y)).r + At(uv - vec2(0.0, ts.y)).r;
  float h = (n * 0.5 - c.g) * 0.982;   // spread + calm down
  for (int i = 0; i < 32; ++i) {
    if (i >= uDropCount) break;
    vec2 d = (vUV - uDrops[i].xy) / uDrops[i].z;
    h += uDrops[i].w * exp(-dot(d, d) * 2.0) * 0.25;
  }
  vec2 e = min(vUV, 1.0 - vUV);
  h *= smoothstep(0.0, 0.04, min(e.x, e.y));   // the area's edges absorb the waves
  FragColor = vec4(clamp(h, -2.0, 2.0), c.r, 0.0, 1.0);
}
)";
static const char* kWaterFS = R"(
in vec3 vWorld; in float vWaveH; out vec4 FragColor;
uniform sampler2D uSceneColor, uSceneDepth, uRipples;
uniform vec4 uRippleArea;   // xy corner (world xz), z size, w on
uniform vec3 uShallow, uDeep; uniform float uClarity, uWaves; uniform int uSSR;
uniform int uOcean; uniform vec4 uOceanP;
float LinearDepth(float d) { return uProj[3][2] / ((d * 2.0 - 1.0) + uProj[2][2]); }
vec3 WaveNormal(vec2 p, float t) {
  vec2 g = vec2(0.0);
  vec2 dirs[4] = vec2[](vec2(1.0, 0.3), vec2(-0.6, 1.0), vec2(0.2, -1.0), vec2(-1.0, -0.4));
  float fr[4] = float[](0.9, 1.7, 3.1, 5.3);
  for (int i = 0; i < 4; ++i) {
    vec2 d = normalize(dirs[i]);
    float ph = dot(p, d) * fr[i] + t * (1.2 + fr[i] * 0.4);
    g += d * cos(ph) * 0.06 / fr[i] * fr[i] * 0.5;
  }
  g += (vec2(VNoise(p * 3.0 + t * 0.6), VNoise(p * 3.0 - t * 0.5 + 9.0)) - 0.5) * 0.15;
  return normalize(vec3(-g.x * uWaves, 1.0, -g.y * uWaves));
}
void main() {
  float t = uCamPos.w;
  vec3 N = WaveNormal(vWorld.xz, t);
  float foam = 0.0, splash = 0.0;
  if (uSkyParams.z > 0.0) {
    float camDist = length(uCamPos.xyz - vWorld);
    float near = 1.0 - smoothstep(15.0, 45.0, camDist);
    if (near > 0.0) {
      vec3 rr = RainRings(vWorld.xz, t, clamp(uSkyParams.z, 0.0, 1.0));
      N = normalize(N + vec3(-rr.x, 0.0, -rr.y) * near * min(uSkyParams.z, 1.0));
      splash = rr.z * near;
    }
  }
  if (uRippleArea.w > 0.5) {   // rings from characters, objects and rain
    vec2 ruv = (vWorld.xz - uRippleArea.xy) / uRippleArea.z;
    if (ruv.x > 0.0 && ruv.y > 0.0 && ruv.x < 1.0 && ruv.y < 1.0) {
      vec2 ts = 1.0 / vec2(textureSize(uRipples, 0));
      float hx = texture(uRipples, ruv + vec2(ts.x, 0.0)).r - texture(uRipples, ruv - vec2(ts.x, 0.0)).r;
      float hz = texture(uRipples, ruv + vec2(0.0, ts.y)).r - texture(uRipples, ruv - vec2(0.0, ts.y)).r;
      vec2 e = min(ruv, 1.0 - ruv);
      float fade = smoothstep(0.0, 0.08, min(e.x, e.y));
      N = normalize(N + vec3(-hx, 0.0, -hz) * 2.5 * fade);
      foam += clamp(abs(texture(uRipples, ruv).r) * 0.6 - 0.15, 0.0, 0.35) * fade;
    }
  }
  if (uOcean == 1) {
    vec2 grad;
    OceanH(vWorld.xz, t, uOceanP.x, uOceanP.y, uWindDir.xy, grad);
    vec3 big = normalize(vec3(-grad.x, 1.0, -grad.y));
    N = normalize(big + vec3(N.x, 0.0, N.z) * 0.6);
    foam = max(foam, smoothstep(uOceanP.x * 0.35, uOceanP.x * 0.75, vWaveH) * smoothstep(0.35, 0.75, FbmN(vWorld.xz * 0.35 + t * 0.2)));
  }
  vec3 V = normalize(uCamPos.xyz - vWorld);
  if (!gl_FrontFacing) N = -N;
  vec2 uv = gl_FragCoord.xy * uScreen.zw;
  float fragLin = LinearDepth(gl_FragCoord.z);
  float sceneLin = LinearDepth(texture(uSceneDepth, uv).r);
  float depth = max(sceneLin - fragLin, 0.0);
  vec2 ruv = uv + N.xz * 0.04 * clamp(depth, 0.0, 1.0);
  if (LinearDepth(texture(uSceneDepth, ruv).r) < fragLin) ruv = uv;
  vec3 refr = texture(uSceneColor, ruv).rgb;
  float d2 = max(LinearDepth(texture(uSceneDepth, ruv).r) - fragLin, 0.0);
  float absorb = 1.0 - exp(-d2 / uClarity);
  vec3 water = mix(refr * uShallow * 2.2, uDeep, absorb);
  // Reflection: screen-space ray march, sky fallback
  vec3 R = reflect(-V, N);
  vec3 refl = SkyColor(R);
  if (uSSR == 1) {
    vec3 p = vWorld;
    float stepLen = 0.25;
    for (int i = 0; i < 40; ++i) {
      p += R * stepLen;
      stepLen *= 1.12;
      vec4 c = uViewProj * vec4(p, 1.0);
      vec3 s = c.xyz / c.w * 0.5 + 0.5;
      if (s.x < 0.0 || s.y < 0.0 || s.x > 1.0 || s.y > 1.0 || c.w < 0.0) break;
      float sd = LinearDepth(texture(uSceneDepth, s.xy).r);
      float pd = c.w;
      if (pd > sd && pd - sd < stepLen * 2.5) {
        vec2 edge = smoothstep(0.0, 0.08, s.xy) * smoothstep(1.0, 0.92, s.xy);
        refl = mix(refl, texture(uSceneColor, s.xy).rgb, edge.x * edge.y);
        break;
      }
    }
  }
  refl *= mix(0.4, 1.0, ShadowFactor(vWorld, vec3(0, 1, 0), -(uView * vec4(vWorld, 1.0)).z));
  float fres = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
  vec3 L = normalize(-uSunDir.xyz);
  vec3 H = normalize(L + V);
  float spec = D_GGX(max(dot(N, H), 0.0), 0.02) * 0.25 * ShadowFactor(vWorld, vec3(0,1,0), -(uView * vec4(vWorld,1)).z);
  vec3 col = mix(water, refl, fres) + uSunColor.rgb * spec;
  col = mix(col, vec3(0.75), (1.0 - smoothstep(0.0, 0.12, depth)) * 0.25);   // soft shoreline
  col = mix(col, (uSunColor.rgb * 0.5 + uAmbient.rgb) * 0.9, foam * 0.7);             // wave crests
  col += (uSunColor.rgb * 0.3 + uAmbient.rgb) * splash * 0.35;   // tiny crown where a drop just landed
  FragColor = vec4(SafeColor(ApplyFog(col, vWorld)), 1.0);
}
)";

// ----------------------------------------------------------------- decal ----
static const char* kDecalVS = R"(
layout(location=0) in vec3 aPos;
uniform mat4 uModel;
void main() { gl_Position = uViewProj * uModel * vec4(aPos, 1.0); }
)";
static const char* kDecalFS = R"(
out vec4 FragColor;
uniform sampler2D uSceneDepth, uDecal, uDecalNormal;
uniform mat4 uInvModel; uniform vec4 uColor; uniform float uRough, uWet; uniform int uHasNormal;
void main() {
  vec2 uv = gl_FragCoord.xy * uScreen.zw;
  float d = texture(uSceneDepth, uv).r;
  if (d >= 1.0) discard;
  vec4 wp = uInvViewProj * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);
  wp /= wp.w;
  vec3 lp = (uInvModel * wp).xyz;
  if (any(greaterThan(abs(lp), vec3(0.5)))) discard;
  vec2 duv = vec2(lp.x + 0.5, 0.5 - lp.z);
  vec4 c = texture(uDecal, duv);
  c.rgb = ToLinear(c.rgb) * ToLinear(uColor.rgb);
  c.a *= uColor.a * smoothstep(0.5, 0.35, abs(lp.y));
  if (c.a < 0.01) discard;
  vec3 N = SafeNorm(cross(dFdx(wp.xyz), dFdy(wp.xyz)), vec3(0, 1, 0));
  if (dot(N, uCamPos.xyz - wp.xyz) < 0.0) N = -N;
  float viewDepth = -(uView * wp).z;
  vec3 col;
  if (uWet > 0.0) {
    vec3 V = normalize(uCamPos.xyz - wp.xyz);
    vec3 R = reflect(-V, vec3(0, 1, 0));
    float fres = 0.04 + 0.96 * pow(1.0 - max(dot(vec3(0,1,0), V), 0.0), 5.0);
    col = SkyColor(R) * fres * 1.2 * mix(0.3, 1.0, ShadowFactor(wp.xyz, N, viewDepth)) + c.rgb * 0.05;
    c.a *= uWet;
  } else {
    col = Shade(wp.xyz, N, c.rgb, 0.0, uRough, 1.0, 0.0, viewDepth);
  }
  FragColor = vec4(SafeColor(ApplyFog(col, wp.xyz)), clamp(c.a, 0.0, 1.0));
}
)";

// ---------------------------------------------------------- sprites/lines ----
static const char* kSpriteVS = R"(
layout(location=0) in vec3 aPos; layout(location=1) in vec4 aColor;
layout(location=2) in vec2 aUV; layout(location=3) in float aTex;
out vec4 vColor; out vec2 vUV; flat out int vTex;
void main() { vColor = aColor; vUV = aUV; vTex = int(aTex); gl_Position = uViewProj * vec4(aPos, 1.0); }
)";
static const char* kSpriteFS = R"(
in vec4 vColor; in vec2 vUV; flat in int vTex; out vec4 FragColor;
uniform sampler2D uTex[8];
void main() {
  vec4 t;
  switch (vTex) {
    case 0: t = texture(uTex[0], vUV); break; case 1: t = texture(uTex[1], vUV); break;
    case 2: t = texture(uTex[2], vUV); break; case 3: t = texture(uTex[3], vUV); break;
    case 4: t = texture(uTex[4], vUV); break; case 5: t = texture(uTex[5], vUV); break;
    case 6: t = texture(uTex[6], vUV); break; default: t = texture(uTex[7], vUV); break;
  }
  vec4 c = t * vColor;
  if (c.a < 0.01) discard;
  FragColor = vec4(pow(c.rgb, vec3(2.2)), c.a);
}
)";
static const char* kLineVS = R"(
layout(location=0) in vec3 aPos; layout(location=1) in vec4 aColor;
out vec4 vColor;
void main() { vColor = aColor; gl_Position = uViewProj * vec4(aPos, 1.0); }
)";
static const char* kLineFS = R"(
in vec4 vColor; out vec4 FragColor; void main() { FragColor = vec4(pow(vColor.rgb, vec3(2.2)), vColor.a); }
)";
static const char* kGridVS = R"(
layout(location=0) in vec3 aPos;
uniform int uPlane2D;
out vec3 vWorld;
void main() {
  vec3 c = floor(uCamPos.xyz / 10.0) * 10.0;
  vec3 p = aPos * 400.0;
  vec3 w = uPlane2D == 1 ? vec3(p.x + c.x, p.z + c.y, 0.0) : vec3(p.x + c.x, 0.0, p.z + c.z);
  vWorld = w; gl_Position = uViewProj * vec4(w, 1.0);
}
)";
static const char* kGridFS = R"(
in vec3 vWorld; out vec4 FragColor; uniform int uPlane2D;
float line(vec2 c, float scale) { vec2 g = abs(fract(c / scale - 0.5) - 0.5) / fwidth(c / scale); return 1.0 - min(min(g.x, g.y), 1.0); }
void main() {
  vec2 c = uPlane2D == 1 ? vWorld.xy : vWorld.xz;
  float minor = line(c, 1.0), major = line(c, 10.0);
  float dist = uPlane2D == 1 ? 0.0 : length(uCamPos.xz - c);
  float fade = uPlane2D == 1 ? 1.0 : 1.0 - smoothstep(25.0, 90.0, dist);
  vec4 col = vec4(0.3, 0.3, 0.33, max(minor * 0.25, major * 0.55) * fade);
  vec2 axis = abs(c) / fwidth(c);
  if (axis.y < 1.0) col = vec4(0.8, 0.06, 0.06, 0.9 * fade);
  if (axis.x < 1.0) col = uPlane2D == 1 ? vec4(0.08, 0.7, 0.08, 0.9) : vec4(0.06, 0.2, 0.9, 0.9 * fade);
  if (col.a < 0.01) discard;
  FragColor = col;
}
)";

// ------------------------------------------------------------------- post ---
static const char* kFullscreenVS = R"(
out vec2 vUV;
void main() { vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); vUV = p; gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }
)";

// ------------------------------------------------------------ path tracer ----
// Photo mode. The first surface comes from the rasterised G-buffer (exact textures, normal maps, grass);
// from there every sample traces real rays through a two-level BVH: sun / lamp shadow rays and up to
// uBounces bounces of indirect light. Samples add up in a float target (see Renderer::PathTracing).
static const char* kPathTraceFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uDepth, uGNormal, uGAlbedo, uGEmissive, uRaster;
uniform samplerBuffer uNodes, uTris, uInst, uMats, uLights;
uniform int uTlasRoot, uLightCount, uSample, uBounces, uHasOcean;
uniform vec3 uTerrainGrass, uTerrainDirt, uTerrainRock;
uniform float uTerrainSea, uTerrainSnow, uOceanY, uSunAngle, uSkyScale;

uint gSeed;
float Rnd() {
  gSeed = gSeed * 747796405u + 2891336453u;
  uint w = ((gSeed >> ((gSeed >> 28u) + 4u)) ^ gSeed) * 277803737u;
  w = (w >> 22u) ^ w;
  return float(w) * (1.0 / 4294967296.0);
}
void Onb(vec3 n, out vec3 t, out vec3 b) {
  float s = n.z >= 0.0 ? 1.0 : -1.0;
  float a = -1.0 / (s + n.z);
  float c = n.x * n.y * a;
  t = vec3(1.0 + s * n.x * n.x * a, s * c, -s * n.x);
  b = vec3(c, s + n.y * n.y * a, -n.y);
}
vec3 CosineDir(vec3 n) {
  float u1 = Rnd(), u2 = Rnd();
  float r = sqrt(u1), phi = 6.2831853 * u2;
  vec3 t, b; Onb(n, t, b);
  return normalize(t * (r * cos(phi)) + b * (r * sin(phi)) + n * sqrt(max(0.0, 1.0 - u1)));
}
vec3 SafeInv(vec3 d) {
  vec3 s = vec3(d.x >= 0.0 ? 1.0 : -1.0, d.y >= 0.0 ? 1.0 : -1.0, d.z >= 0.0 ? 1.0 : -1.0);
  return 1.0 / (s * max(abs(d), vec3(1e-12)));
}
bool Slab(vec3 ro, vec3 inv, vec3 bmin, vec3 bmax, float tmax, out float tn) {
  vec3 t0 = (bmin - ro) * inv, t1 = (bmax - ro) * inv;
  vec3 lo = min(t0, t1), hi = max(t0, t1);
  tn = max(max(lo.x, lo.y), max(lo.z, 0.0));
  return tn <= min(min(hi.x, hi.y), min(hi.z, tmax));
}
bool NodeHit(int i, vec3 ro, vec3 inv, float tmax, out float tn) {
  return Slab(ro, inv, texelFetch(uNodes, i * 2).xyz, texelFetch(uNodes, i * 2 + 1).xyz, tmax, tn);
}

// Closest hit (anyHit = shadow rays). inst = -2 means the sea.
bool Trace(vec3 ro, vec3 rd, float tmax, bool anyHit, out float hitT, out int hitInst, out int hitTri) {
  hitT = tmax; hitInst = -1; hitTri = -1;
  if (!anyHit && uHasOcean == 1 && rd.y < -1e-5 && ro.y > uOceanY) {
    float tw = (uOceanY - ro.y) / rd.y;
    if (tw < hitT) { hitT = tw; hitInst = -2; }
  }
  if (uTlasRoot < 0) return hitInst != -1;
  vec3 inv = SafeInv(rd);
  int st[40]; float sd[40];
  float tn;
  int sp = 0;
  if (NodeHit(uTlasRoot, ro, inv, hitT, tn)) { st[0] = uTlasRoot; sd[0] = tn; sp = 1; }
  int guard = 0;
  while (sp > 0 && guard < 6000) {
    ++guard;
    --sp;
    if (sd[sp] > hitT) continue;
    int ni = st[sp];
    int a = floatBitsToInt(texelFetch(uNodes, ni * 2).w), cnt = floatBitsToInt(texelFetch(uNodes, ni * 2 + 1).w);
    if (cnt == 0) {
      float t0, t1;
      bool h0 = NodeHit(a, ro, inv, hitT, t0), h1 = NodeHit(a + 1, ro, inv, hitT, t1);
      if (sp > 37) continue;
      if (h0 && h1) {
        bool nearFirst = t0 <= t1;
        st[sp] = nearFirst ? a + 1 : a; sd[sp] = nearFirst ? t1 : t0; ++sp;
        st[sp] = nearFirst ? a : a + 1; sd[sp] = nearFirst ? t0 : t1; ++sp;
      } else if (h0) { st[sp] = a; sd[sp] = t0; ++sp; }
      else if (h1) { st[sp] = a + 1; sd[sp] = t1; ++sp; }
      continue;
    }
    for (int k = 0; k < cnt; ++k) {
      int ii = a + k;
      ivec4 info = floatBitsToInt(texelFetch(uInst, ii * 5 + 3));
      vec4 m0 = texelFetch(uMats, info.y * 2);
      if (anyHit) {   // glowing glass (lamps, lit windows) lets light through
        vec3 glow = texelFetch(uMats, info.y * 2 + 1).rgb;
        if (dot(glow, vec3(1.0)) > 0.0) continue;
      }
      vec4 r0 = texelFetch(uInst, ii * 5), r1 = texelFetch(uInst, ii * 5 + 1), r2 = texelFetch(uInst, ii * 5 + 2);
      vec3 oro = vec3(dot(r0, vec4(ro, 1.0)), dot(r1, vec4(ro, 1.0)), dot(r2, vec4(ro, 1.0)));
      vec3 ord = vec3(dot(r0.xyz, rd), dot(r1.xyz, rd), dot(r2.xyz, rd));
      vec3 oinv = SafeInv(ord);
      float coverage = m0.w;
      int bs[32]; float bd[32];
      int bsp = 0;
      if (NodeHit(info.x, oro, oinv, hitT, tn)) { bs[0] = info.x; bd[0] = tn; bsp = 1; }
      int g2 = 0;
      while (bsp > 0 && g2 < 4000) {
        ++g2;
        --bsp;
        if (bd[bsp] > hitT) continue;
        int bn = bs[bsp];
        int ba = floatBitsToInt(texelFetch(uNodes, bn * 2).w), bc = floatBitsToInt(texelFetch(uNodes, bn * 2 + 1).w);
        if (bc == 0) {
          float t0, t1;
          bool h0 = NodeHit(ba, oro, oinv, hitT, t0), h1 = NodeHit(ba + 1, oro, oinv, hitT, t1);
          if (bsp > 29) continue;
          if (h0 && h1) {
            bool nearFirst = t0 <= t1;
            bs[bsp] = nearFirst ? ba + 1 : ba; bd[bsp] = nearFirst ? t1 : t0; ++bsp;
            bs[bsp] = nearFirst ? ba : ba + 1; bd[bsp] = nearFirst ? t0 : t1; ++bsp;
          } else if (h0) { bs[bsp] = ba; bd[bsp] = t0; ++bsp; }
          else if (h1) { bs[bsp] = ba + 1; bd[bsp] = t1; ++bsp; }
          continue;
        }
        for (int j = 0; j < bc; ++j) {
          int ti = ba + j;
          vec3 v0 = texelFetch(uTris, ti * 3).xyz, e1 = texelFetch(uTris, ti * 3 + 1).xyz, e2 = texelFetch(uTris, ti * 3 + 2).xyz;
          vec3 p = cross(ord, e2);
          float det = dot(e1, p);
          if (abs(det) < 1e-14) continue;
          float id = 1.0 / det;
          vec3 s = oro - v0;
          float u = dot(s, p) * id;
          if (u < 0.0 || u > 1.0) continue;
          vec3 q = cross(s, e1);
          float v = dot(ord, q) * id;
          if (v < 0.0 || u + v > 1.0) continue;
          float t = dot(e2, q) * id;
          if (t <= 2e-4 || t >= hitT) continue;
          if (coverage < 0.999 && Rnd() > coverage) continue;   // cut-out leaves: partly see-through
          hitT = t; hitInst = ii; hitTri = ti;
          if (anyHit) return true;
        }
      }
    }
  }
  return hitInst != -1;
}

vec3 SkyRadiance(vec3 d) { return SkyColor(d) * uSkyScale; }

vec3 TerrainAlbedo(vec3 p, vec3 n, int flags) {
  float slope = 1.0 - n.y;
  vec3 c = mix(uTerrainGrass, uTerrainDirt, smoothstep(0.35, 0.65, FbmN(p.xz * 0.05)) * 0.6);
  c = mix(c, uTerrainRock, smoothstep(0.22, 0.45, slope));
  if (uTerrainSea > -9000.0) c = mix(c, vec3(0.42, 0.36, 0.25), smoothstep(uTerrainSea + 2.0, uTerrainSea + 0.3, p.y));
  if (uTerrainSnow > 0.0) c = mix(c, vec3(0.7, 0.75, 0.8), smoothstep(0.0, 6.0, p.y - uTerrainSnow) * smoothstep(0.75, 0.45, slope));
  if ((flags & 4) != 0) c = mix(c, vec3(0.018, 0.036, 0.014), smoothstep(0.5, 0.9, n.y) * 0.8);
  return c;
}

void Surface(int inst, int tri, vec3 rd, vec3 p, out vec3 n, out vec3 albedo, out vec3 glow) {
  vec3 e1 = texelFetch(uTris, tri * 3 + 1).xyz, e2 = texelFetch(uTris, tri * 3 + 2).xyz;
  vec3 on = cross(e1, e2);
  vec3 r0 = texelFetch(uInst, inst * 5).xyz, r1 = texelFetch(uInst, inst * 5 + 1).xyz, r2 = texelFetch(uInst, inst * 5 + 2).xyz;
  n = SafeNorm(r0 * on.x + r1 * on.y + r2 * on.z, vec3(0.0, 1.0, 0.0));
  if (dot(n, rd) > 0.0) n = -n;
  ivec4 info = floatBitsToInt(texelFetch(uInst, inst * 5 + 3));
  vec4 tint = texelFetch(uInst, inst * 5 + 4);
  vec4 m0 = texelFetch(uMats, info.y * 2), m1 = texelFetch(uMats, info.y * 2 + 1);
  int flags = floatBitsToInt(m1.w);
  albedo = (flags & 1) != 0 ? TerrainAlbedo(p, n, flags) : m0.rgb * tint.rgb;
  glow = m1.rgb;
}

// Sun (soft, sampled over its disc) + one randomly picked lamp, each with a real shadow ray.
vec3 Direct(vec3 p, vec3 N, vec3 V, vec3 albedo, float metal, float rough, float transl) {
  vec3 c = vec3(0.0);
  if (dot(uSunColor.rgb, vec3(1.0)) > 1e-5) {
    vec3 Ls = normalize(-uSunDir.xyz), t, b;
    Onb(Ls, t, b);
    float r = uSunAngle * sqrt(Rnd()), ph = 6.2831853 * Rnd();
    vec3 L = normalize(Ls + (t * cos(ph) + b * sin(ph)) * r);
    float NoL = dot(N, L);
    if (NoL > 0.0 || transl > 0.0) {
      float ht; int hi, htri;
      if (!Trace(p, L, 1e6, true, ht, hi, htri)) {
        if (NoL > 0.0) c += Brdf(N, V, L, albedo, metal, rough) * uSunColor.rgb * PI;
        if (transl > 0.0) {
          float wrap = max(dot(-N, L) * 0.6 + 0.4, 0.0);
          float forward = pow(clamp(dot(V, -L), 0.0, 1.0), 8.0) * 2.5;
          c += albedo * (1.0 + albedo * 2.0) * uSunColor.rgb * (wrap * 0.35 + forward) * transl;
        }
      }
    }
  }
  if (uLightCount > 0) {
    // one lamp, picked in proportion to how much light it can bring here (single-sample reservoir)
    float total = 0.0, chosenW = 0.0;
    int chosen = -1;
    for (int i = 0; i < 64; ++i) {
      if (i >= uLightCount) break;
      vec4 lp = texelFetch(uLights, i * 2);
      float att = clamp(1.0 - distance(lp.xyz, p) / lp.w, 0.0, 1.0);
      float w = att * att * dot(texelFetch(uLights, i * 2 + 1).rgb, vec3(0.3333));
      if (w <= 0.0) continue;
      total += w;
      if (Rnd() * total < w) { chosen = i; chosenW = w; }
    }
    if (chosen >= 0) {
      vec4 lp = texelFetch(uLights, chosen * 2), lc = texelFetch(uLights, chosen * 2 + 1);
      vec3 d = lp.xyz - p;
      float dist = length(d);
      float att = clamp(1.0 - dist / lp.w, 0.0, 1.0);
      att *= att;
      vec3 L = d / max(dist, 1e-4);
      if (dot(N, L) > 0.0 && dist > 1e-3) {
        float ht; int hi, htri;
        if (!Trace(p, L, max(dist - 0.6, dist * 0.5), true, ht, hi, htri))
          c += Brdf(N, V, L, albedo, metal, rough) * lc.rgb * att * PI * (total / chosenW);
      }
    }
  }
  return c;
}

float G1(float x, float a2) { return 2.0 * x / (x + sqrt(a2 + (1.0 - a2) * x * x)); }

// Picks the next direction from the surface's BRDF (diffuse or GGX glossy); w = throughput weight.
bool SampleBrdf(vec3 N, vec3 V, vec3 albedo, float metal, float rough, out vec3 L, out vec3 w) {
  vec3 f0 = mix(vec3(0.04), albedo, metal);
  float NoV = max(dot(N, V), 1e-3);
  vec3 Fv = f0 + (1.0 - f0) * pow(1.0 - NoV, 5.0);
  float pSpec = clamp(mix(dot(Fv, vec3(0.3333)), 1.0, metal), 0.05, 0.95);
  if (Rnd() < pSpec) {
    float a = max(rough * rough, 0.002), a2 = a * a;
    float u1 = Rnd(), u2 = Rnd();
    float cosT = sqrt((1.0 - u1) / (1.0 + (a2 - 1.0) * u1)), sinT = sqrt(max(0.0, 1.0 - cosT * cosT));
    float phi = 6.2831853 * u2;
    vec3 t, b; Onb(N, t, b);
    vec3 H = normalize(t * (sinT * cos(phi)) + b * (sinT * sin(phi)) + N * cosT);
    L = reflect(-V, H);
    float NoL = dot(N, L);
    if (NoL <= 0.0) return false;
    float NoH = max(dot(N, H), 1e-4), VoH = max(dot(V, H), 1e-4);
    vec3 F = f0 + (1.0 - f0) * pow(1.0 - VoH, 5.0);
    w = F * G1(NoV, a2) * G1(NoL, a2) * VoH / (NoV * NoH) / pSpec;
  } else {
    L = CosineDir(N);
    if (dot(N, L) <= 0.0) return false;
    w = albedo * (1.0 - metal) / (1.0 - pSpec);
  }
  return true;
}

void main() {
  ivec2 px = ivec2(gl_FragCoord.xy);
  gSeed = uint(px.x) * 1973u + uint(px.y) * 9277u + uint(uSample) * 26699u + 1u;
  gSeed ^= gSeed >> 15u; Rnd(); Rnd();
  vec3 raster = texture(uRaster, vUV).rgb;
  float depth = texture(uDepth, vUV).r;
  vec4 gn = texture(uGNormal, vUV);
  if (gn.a <= 0.0 || depth >= 1.0) { FragColor = vec4(SafeColor(raster), 1.0); return; }   // sky / unlit: as drawn
  vec4 ga = texture(uGAlbedo, vUV), ge = texture(uGEmissive, vUV);
  vec4 wp = uInvViewProj * vec4(vUV * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
  vec3 P = wp.xyz / wp.w;
  vec3 N = normalize(gn.xyz * 2.0 - 1.0);
  vec3 V = normalize(uCamPos.xyz - P);
  if (dot(N, V) < 0.0) N = -N;
  vec3 albedo = ga.rgb * ga.rgb;
  float metal = ga.a, rough = gn.a;
  float dist = length(uCamPos.xyz - P);
  vec3 pos = P + N * (0.004 + dist * 0.0015);
  vec3 color = Direct(pos, N, V, albedo, metal, rough, ge.a);
  vec3 indirect = vec3(0.0);
  vec3 thr = vec3(1.0);
  vec3 n = N, v = V, alb = albedo;
  float m = metal, r = rough;
  for (int b = 0; b < 8; ++b) {
    if (b >= uBounces) break;
    vec3 L, w;
    if (b == 0) { if (!SampleBrdf(n, v, alb, m, r, L, w)) break; }
    else { L = CosineDir(n); w = alb; }
    thr *= w;
    if (max(thr.r, max(thr.g, thr.b)) < 0.003) break;
    float ht; int hi, htri;
    if (!Trace(pos, L, 1e6, false, ht, hi, htri)) { indirect += thr * SkyRadiance(L); break; }
    vec3 hp = pos + L * ht;
    if (hi == -2) {   // the sea: sky reflection over a dark deep colour
      float f = 0.02 + 0.98 * pow(1.0 - max(-L.y, 0.0), 5.0);
      indirect += thr * mix(vec3(0.004, 0.012, 0.014) * uSkyScale * 4.0, SkyRadiance(reflect(L, vec3(0.0, 1.0, 0.0))), f);
      break;
    }
    vec3 hn, glow;
    Surface(hi, htri, L, hp, hn, alb, glow);
    indirect += thr * glow * 0.5;   // lamps already light the scene through their point lights
    n = hn; v = -L; m = 0.0; r = 0.9;
    pos = hp + hn * (0.004 + ht * 0.0005);
    indirect += thr * Direct(pos, n, v, alb, 0.0, 0.9, 0.0);
  }
  // rare very bright paths (fireflies) are clamped so the picture settles quickly
  float li = dot(indirect, vec3(0.2126, 0.7152, 0.0722));
  if (li > 2.0) indirect *= 2.0 / li;
  color += indirect;
  float lum = dot(color, vec3(0.2126, 0.7152, 0.0722));
  if (lum > 24.0) color *= 24.0 / lum;
  color = ApplyFog(ge.rgb + color, P);
  FragColor = vec4(SafeColor(color), 1.0);
}
)";

static const char* kPathResolveFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uAccum; uniform float uInvCount;
void main() { FragColor = vec4(SafeColor(texture(uAccum, vUV).rgb * uInvCount), 1.0); }
)";

static const char* kBloomDownFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uSrc; uniform vec2 uTexel; uniform int uPrefilter; uniform float uThreshold;
void main() {
  vec3 a = texture(uSrc, vUV + uTexel * vec2(-2, 2)).rgb, b = texture(uSrc, vUV + uTexel * vec2(0, 2)).rgb, c = texture(uSrc, vUV + uTexel * vec2(2, 2)).rgb;
  vec3 d = texture(uSrc, vUV + uTexel * vec2(-2, 0)).rgb, e = texture(uSrc, vUV).rgb, f = texture(uSrc, vUV + uTexel * vec2(2, 0)).rgb;
  vec3 g = texture(uSrc, vUV + uTexel * vec2(-2, -2)).rgb, h = texture(uSrc, vUV + uTexel * vec2(0, -2)).rgb, i = texture(uSrc, vUV + uTexel * vec2(2, -2)).rgb;
  vec3 j = texture(uSrc, vUV + uTexel * vec2(-1, 1)).rgb, k = texture(uSrc, vUV + uTexel * vec2(1, 1)).rgb;
  vec3 l = texture(uSrc, vUV + uTexel * vec2(-1, -1)).rgb, m = texture(uSrc, vUV + uTexel * vec2(1, -1)).rgb;
  vec3 col;
  if (uPrefilter == 1) {
    a = SafeColor(a); b = SafeColor(b); c = SafeColor(c); d = SafeColor(d); e = SafeColor(e); f = SafeColor(f);
    g = SafeColor(g); h = SafeColor(h); i = SafeColor(i); j = SafeColor(j); k = SafeColor(k); l = SafeColor(l); m = SafeColor(m);
    // Karis average: each group weighted by 1/(1+luma) so single bright pixels cannot flash
    vec3 g0 = (j + k + l + m) * 0.25, g1 = (a + b + d + e) * 0.25, g2 = (b + c + e + f) * 0.25, g3 = (d + e + g + h) * 0.25, g4 = (e + f + h + i) * 0.25;
    float w0 = 0.5 / (1.0 + dot(g0, vec3(0.2126, 0.7152, 0.0722))), w1 = 0.125 / (1.0 + dot(g1, vec3(0.2126, 0.7152, 0.0722)));
    float w2 = 0.125 / (1.0 + dot(g2, vec3(0.2126, 0.7152, 0.0722))), w3 = 0.125 / (1.0 + dot(g3, vec3(0.2126, 0.7152, 0.0722)));
    float w4 = 0.125 / (1.0 + dot(g4, vec3(0.2126, 0.7152, 0.0722)));
    col = (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / (w0 + w1 + w2 + w3 + w4);
  } else {
    col = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
  }
  if (uPrefilter == 1) {
    float br = max(col.r, max(col.g, col.b));
    float soft = clamp(br - uThreshold + 0.5, 0.0, 1.0); soft = soft * soft * 0.5;
    col *= max(soft, br - uThreshold) / max(br, 1e-4);
    col = min(col, vec3(64.0));
  }
  FragColor = vec4(col, 1.0);
}
)";
static const char* kBloomUpFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uSrc; uniform vec2 uTexel;
void main() {
  vec3 s = texture(uSrc, vUV + uTexel * vec2(-1, 1)).rgb + texture(uSrc, vUV + uTexel * vec2(0, 1)).rgb * 2.0 + texture(uSrc, vUV + uTexel * vec2(1, 1)).rgb
         + texture(uSrc, vUV + uTexel * vec2(-1, 0)).rgb * 2.0 + texture(uSrc, vUV).rgb * 4.0 + texture(uSrc, vUV + uTexel * vec2(1, 0)).rgb * 2.0
         + texture(uSrc, vUV + uTexel * vec2(-1, -1)).rgb + texture(uSrc, vUV + uTexel * vec2(0, -1)).rgb * 2.0 + texture(uSrc, vUV + uTexel * vec2(1, -1)).rgb;
  FragColor = vec4(s / 16.0, 1.0);
}
)";
static const char* kGodRaysFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uDepth, uColor;
uniform vec2 uSunUV; uniform float uStrength;
void main() {
  vec2 delta = (vUV - uSunUV) / 48.0;
  vec2 uv = vUV;
  float decay = 1.0, illum = 0.0;
  float jitter = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
  uv -= delta * jitter;
  for (int i = 0; i < 48; ++i) {
    uv -= delta;
    float sky = texture(uDepth, uv).r >= 0.99999 ? 1.0 : 0.0;
    vec3 c = SafeColor(texture(uColor, uv).rgb);
    illum += sky * clamp(dot(c, vec3(0.3333)) - 0.6, 0.0, 3.0) * decay;
    decay *= 0.965;
  }
  FragColor = vec4(uSunColor.rgb * illum / 48.0 * uStrength * 0.12, 1.0);
}
)";
static const char* kCompositeFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uHdr, uBloom, uRays;
uniform float uBloomStr, uExposure, uContrast, uSaturation, uTemperature, uVignette, uGrain, uChroma, uTime;
uniform vec3 uWater;
uniform int uTonemap, uHasBloom, uHasRays;
uniform vec4 uLens;   // what is on the camera lens: x water drops, y frost, z heat shimmer, w dust
// art styles (Environment::style): 1 pixel art, 2 retro 8-bit, 3 handheld green, 4 16-bit, 5 cel shading, 6 comic,
// 7 pencil sketch, 8 watercolour, 9 oil painting, 10 CRT arcade, 11 VHS tape, 12 noir, 13 old photo, 14 night vision,
// 15 thermal camera, 16 blueprint, 17 128-bit era (soft 480p with fine dithering), 18 impasto (thick oil paint on canvas)
uniform int uStyle;
uniform float uStyleAmount, uStylePixel, uStyleOutline;
uniform sampler2D uStyleDepth, uStyleNormal;
uniform vec3 uDepthParams;   // near, far, orthographic
float StyleDepth(vec2 uv) {
  float d = texture(uStyleDepth, uv).r;
  if (uDepthParams.z > 0.5) return uDepthParams.x + d * (uDepthParams.y - uDepthParams.x);
  float z = d * 2.0 - 1.0;
  return 2.0 * uDepthParams.x * uDepthParams.y / max(uDepthParams.y + uDepthParams.x - z * (uDepthParams.y - uDepthParams.x), 1e-4);
}
// ink lines where the depth jumps or surfaces turn (0 none .. 1 line)
float StyleEdges(vec2 uv, float width) {
  vec2 t = width / vec2(textureSize(uStyleDepth, 0));
  float d0 = StyleDepth(uv);
  vec4 g0 = texture(uStyleNormal, uv);
  vec3 n0 = g0.xyz * 2.0 - 1.0;
  float nd = 0.0;
  vec2 offs[4] = vec2[](vec2(t.x, 0.0), vec2(-t.x, 0.0), vec2(0.0, t.y), vec2(0.0, -t.y));
  float ds[4];
  for (int i = 0; i < 4; ++i) {
    ds[i] = StyleDepth(uv + offs[i]);
    vec4 g = texture(uStyleNormal, uv + offs[i]);
    if (g.a > 0.0 && g0.a > 0.0) nd += 1.0 - clamp(dot(n0, g.xyz * 2.0 - 1.0), 0.0, 1.0);
  }
  // second difference of 1/depth: zero on any flat surface (1/depth changes evenly across the screen on a plane, even
  // a floor going away to the horizon), large where an object's outline stands in front of something farther
  float dd;
  if (uDepthParams.z > 0.5) dd = abs(ds[0] + ds[1] - 2.0 * d0) + abs(ds[2] + ds[3] - 2.0 * d0);
  else dd = (abs(1.0 / ds[0] + 1.0 / ds[1] - 2.0 / d0) + abs(1.0 / ds[2] + 1.0 / ds[3] - 2.0 / d0)) * d0 * d0;
  float depthEdge = smoothstep(0.03, 0.12, dd / max(min(d0, 400.0), 0.2));
  float normalEdge = smoothstep(0.35, 0.9, nd);
  return clamp(max(depthEdge, normalEdge) * (1.0 - smoothstep(150.0, 400.0, d0)), 0.0, 1.0);
}
float Bayer4(vec2 p) {
  ivec2 q = ivec2(mod(p, 4.0));
  int m[16] = int[](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
  return (float(m[q.y * 4 + q.x]) + 0.5) / 16.0 - 0.5;
}
vec3 NearestColor(vec3 c, int pal) {
  // 0: a 16 colour home-computer style palette, 1: four greens of an old handheld
  vec3 best = c; float bd = 1e9;
  if (pal == 1) {
    vec3 g[4] = vec3[](vec3(0.06, 0.22, 0.06), vec3(0.19, 0.38, 0.19), vec3(0.55, 0.67, 0.06), vec3(0.61, 0.74, 0.06));
    float l = dot(c, vec3(0.3, 0.59, 0.11));
    return g[int(clamp(l * 4.0, 0.0, 3.0))];
  }
  vec3 p[16] = vec3[](vec3(0.0), vec3(0.11, 0.15, 0.33), vec3(0.47, 0.16, 0.33), vec3(0.0, 0.5, 0.33), vec3(0.65, 0.33, 0.21),
                      vec3(0.37, 0.34, 0.31), vec3(0.76, 0.76, 0.78), vec3(1.0, 0.96, 0.91), vec3(1.0, 0.0, 0.3), vec3(1.0, 0.64, 0.0),
                      vec3(1.0, 0.93, 0.15), vec3(0.0, 0.89, 0.21), vec3(0.16, 0.68, 1.0), vec3(0.51, 0.46, 0.61), vec3(1.0, 0.47, 0.66),
                      vec3(1.0, 0.8, 0.67));
  for (int i = 0; i < 16; ++i) { vec3 d = (c - p[i]) * vec3(0.3, 0.59, 0.11); float e = dot(d, d) + dot(c - p[i], c - p[i]) * 0.2; if (e < bd) { bd = e; best = p[i]; } }
  return best;
}
// oil paint: Kuwahara filter (the smoothest of four corners wins) on the HDR picture
vec3 Kuwahara(vec2 uv, int r) {
  vec2 ts = 1.0 / vec2(textureSize(uHdr, 0)) * 1.5;
  vec3 mean[4]; float var[4];
  for (int k = 0; k < 4; ++k) {
    vec2 dir = vec2(k == 0 || k == 3 ? -1.0 : 1.0, k < 2 ? -1.0 : 1.0);
    vec3 s = vec3(0.0), s2 = vec3(0.0);
    for (int j = 0; j <= r; ++j)
      for (int i = 0; i <= r; ++i) {
        vec3 c = min(SafeColor(texture(uHdr, uv + vec2(i, j) * dir * ts).rgb), vec3(8.0));
        s += c; s2 += c * c;
      }
    float n = float((r + 1) * (r + 1));
    mean[k] = s / n;
    vec3 v = s2 / n - mean[k] * mean[k];
    var[k] = v.r + v.g + v.b;
  }
  vec3 best = mean[0]; float bv = var[0];
  for (int k = 1; k < 4; ++k) if (var[k] < bv) { bv = var[k]; best = mean[k]; }
  return best;
}
// 4.0 impasto: an anisotropic Kuwahara filter (eight sectors of an ellipse that follows the edges of the picture),
// then brush strokes laid along the same direction and lit like thick paint. a.xy = stroke direction, a.z = paint height.
float LumH(vec3 c) { return dot(min(c, vec3(6.0)), vec3(0.2126, 0.7152, 0.0722)); }
float StrokeH(vec2 fc, vec2 t, float brush) {
  vec2 q = vec2(dot(fc, t), dot(fc, vec2(-t.y, t.x))) / max(brush, 1.0);
  return VNoise(vec2(q.x * 0.085, q.y * 0.34)) * 0.72 + VNoise(vec2(q.x * 0.16, q.y * 1.05) + 13.7) * 0.28;
}
vec3 Impasto(vec2 uv, float brush, out vec3 stroke) {
  vec2 ts = 1.0 / vec2(textureSize(uHdr, 0));
  // which way the picture runs here: structure tensor of the brightness, from four gradients around the pixel
  vec3 T = vec3(0.0);
  for (int k = 0; k < 4; ++k) {
    vec2 o = vec2(k == 0 ? -1.0 : k == 1 ? 1.0 : 0.0, k == 2 ? -1.0 : k == 3 ? 1.0 : 0.0) * ts * brush * 1.6;
    vec2 p = uv + o, d = ts * max(1.0, brush * 0.5);
    float gx = LumH(texture(uHdr, p + vec2(d.x, 0.0)).rgb) - LumH(texture(uHdr, p - vec2(d.x, 0.0)).rgb);
    float gy = LumH(texture(uHdr, p + vec2(0.0, d.y)).rgb) - LumH(texture(uHdr, p - vec2(0.0, d.y)).rgb);
    T += vec3(gx * gx, gy * gy, gx * gy);
  }
  float E = T.x, G = T.y, F = T.z;
  float root = sqrt(max((E - G) * (E - G) + 4.0 * F * F, 0.0));
  float l1 = 0.5 * (E + G + root), l2 = 0.5 * (E + G - root);
  vec2 t = vec2(l1 - E, -F);
  t = dot(t, t) > 1e-9 ? normalize(t) : vec2(1.0, 0.0);
  float A = l1 + l2 > 1e-6 ? (l1 - l2) / (l1 + l2) : 0.0;
  float edge = smoothstep(0.0004, 0.006, l1);        // flat areas (sky, water, a wall) get broad level strokes
  t = normalize(mix(vec2(1.0, 0.12), t * sign(t.x + 1e-4), edge * A));
  // the ellipse: long along the edge, thin across it
  float R = brush * 1.6;
  float a = R * (1.0 + A), b = R / (1.0 + A);
  mat2 rot = mat2(t.x, t.y, -t.y, t.x);
  vec3 m[8], s2[8];
  float n[8];
  for (int k = 0; k < 8; ++k) { m[k] = vec3(0.0); s2[k] = vec3(0.0); n[k] = 0.0; }
  vec3 c0 = min(SafeColor(texture(uHdr, uv).rgb), vec3(6.0));
  for (int r = 1; r <= 4; ++r) {
    float rr = float(r) / 4.0;
    for (int i = 0; i < 16; ++i) {
      float ang = (float(i) + 0.5 * float(r & 1)) * 0.39269908;
      vec2 pu = vec2(cos(ang), sin(ang)) * rr;
      vec2 off = rot * vec2(pu.x * a, pu.y * b) * ts;
      vec3 c = min(SafeColor(texture(uHdr, uv + off).rgb), vec3(6.0));
      int k = int(mod(ang / 0.78539816, 8.0));
      m[k] += c; s2[k] += c * c; n[k] += 1.0;
    }
  }
  vec3 sum = vec3(0.0);
  float wsum = 0.0;
  for (int k = 0; k < 8; ++k) {
    vec3 mean = (m[k] + c0) / (n[k] + 1.0);
    vec3 v = (s2[k] + c0 * c0) / (n[k] + 1.0) - mean * mean;
    float sd = sqrt(max(v.r + v.g + v.b, 0.0));
    float w = 1.0 / (1.0 + pow(sd * 9.0, 4.0));
    sum += mean * w; wsum += w;
  }
  vec3 col = sum / max(wsum, 1e-5);
  // strokes: noise stretched along the direction, with fine bristle lines inside; lit from the upper left by
  // comparing the paint height here and a pixel and a half towards the light (same direction, so no seams)
  vec2 fc = uv / ts;
  float h = StrokeH(fc, t, brush);
  float hl = StrokeH(fc + vec2(-1.3, 1.3), t, brush);
  stroke = vec3(t, h);
  stroke.y = h - hl;
  return col;
}
vec3 ACES(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
vec3 SoftTone(vec3 x) { x = max(x, 0.0); vec3 y = x / (1.0 + x * 0.9); return pow(y, vec3(0.95)); }
vec2 Hash22(vec2 p) { return vec2(Hash12(p), Hash12(p + 17.31)); }
// Drops resting on the lens: each cell may hold one that appears, sits and dries. xy bend, z coverage
vec3 LensDrops(vec2 q, float t, float amount) {
  vec2 id = floor(q), f = fract(q) - 0.5;
  vec2 h = Hash22(id);
  if (h.x > amount) return vec3(0.0);
  float life = fract(t * (0.04 + 0.05 * h.y) + h.y * 5.0);
  float r = (0.12 + 0.22 * Hash12(id + 9.1)) * smoothstep(0.0, 0.03, life) * (1.0 - smoothstep(0.5, 1.0, life));
  vec2 d = f - (Hash22(id + 3.7) - 0.5) * 0.45;
  d.y *= 1.12;
  float m = smoothstep(r, r * 0.8, length(d));
  return vec3(-d / max(r, 1e-3) * m, m);
}
// Heavier drops that run down the lens in jerks, leaving a trail of droplets and a clear path. w: clear path
vec4 LensRunners(vec2 q, float t, float amount) {
  float col = floor(q.x);
  float h = Hash12(vec2(col, 3.3));
  if (h > amount * 0.75) return vec4(0.0);
  float x = fract(q.x) - 0.5 - (h - 0.5) * 0.5 + sin(q.y * 1.7 + h * 20.0) * 0.08;
  float tt = t * (0.35 + 0.4 * h) + h * 31.0;
  float slide = floor(tt) + smoothstep(0.35, 1.0, fract(tt));   // sticks, then slides
  float span = 9.0;
  float headY = span + 1.0 - fract(slide * 0.11 + h * 7.0) * (span + 3.0);
  float dy = q.y - headY;
  float r = 0.11 + 0.05 * h;
  float head = smoothstep(r, r * 0.75, length(vec2(x, dy * 0.8)));
  float trail = smoothstep(0.0, 0.1, dy) * (1.0 - smoothstep(0.5, 2.5, dy));
  float cell = floor(dy * 5.0);
  vec2 dd = vec2(x, (fract(dy * 5.0) - 0.5) / 5.0);
  float tr = smoothstep(0.045, 0.025, length(dd)) * trail * step(0.35, Hash12(vec2(col, cell)));
  vec2 bend = -vec2(x, dy * 0.8) / r * head - dd / 0.045 * tr * 0.6;
  return vec4(bend, max(head, tr), smoothstep(r * 1.2, r * 0.5, abs(x)) * trail);
}
vec3 Blur5(vec2 uv, float px) {
  vec2 ts = px / vec2(textureSize(uHdr, 0));
  return (SafeColor(texture(uHdr, uv).rgb) + SafeColor(texture(uHdr, uv + vec2(ts.x, ts.y)).rgb) + SafeColor(texture(uHdr, uv - vec2(ts.x, ts.y)).rgb) +
          SafeColor(texture(uHdr, uv + vec2(ts.x, -ts.y)).rgb) + SafeColor(texture(uHdr, uv + vec2(-ts.x, ts.y)).rgb)) * 0.2;
}
void main() {
  vec2 uv = vUV;
  float asp = uScreen.x / max(uScreen.y, 1.0);
  float dropMask = 0.0, fogged = 0.0, frost = 0.0;
  vec2 res = vec2(textureSize(uHdr, 0));
  bool pixelStyle = uStyle >= 1 && uStyle <= 4;
  float px = uStylePixel * (uStyle == 2 || uStyle == 3 ? 1.5 : uStyle == 4 ? 0.75 : 1.0);
  if (pixelStyle) uv = (floor(uv * res / px) + 0.5) * px / res;   // big square pixels
  bool outside = false;
  if (uStyle == 10) {   // CRT: curved glass
    vec2 cc = uv * 2.0 - 1.0;
    cc *= 1.0 + vec2(cc.y * cc.y, cc.x * cc.x) * 0.06 * uStyleAmount;
    uv = cc * 0.5 + 0.5;
    outside = any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)));
  }
  if (uStyle == 11) {   // VHS: lines wobble, a tracking band rolls by
    float line = floor(vUV.y * 240.0);
    float band = smoothstep(0.0, 0.04, abs(fract(vUV.y - uTime * 0.07) - 0.5));
    uv.x += (Hash12(vec2(line, floor(uTime * 24.0))) - 0.5) * 0.004 * uStyleAmount + (1.0 - band) * 0.01 * uStyleAmount;
  }
  vec2 bendSum = vec2(0.0);
  if (uLens.z > 0.01) {   // heat shimmer: the air wobbles, strongest low in the picture
    float k = uLens.z * (1.0 - smoothstep(0.15, 0.8, vUV.y) * 0.65);
    uv += (vec2(VNoise(vec2(vUV.x * 28.0, vUV.y * 46.0 - uTime * 3.2)), VNoise(vec2(vUV.x * 28.0 + 7.0, vUV.y * 46.0 - uTime * 2.7))) - 0.5) * 0.007 * k;
  }
  if (uLens.x > 0.01) {   // water on the lens
    vec2 q = vec2(vUV.x * asp, vUV.y);
    vec3 a = LensDrops(q * 7.0, uTime, uLens.x * 0.8);
    vec3 b = LensDrops(q * 14.0 + 3.7, uTime * 1.3, uLens.x * 0.9);
    vec4 r = LensRunners(q * vec2(9.0, 9.0), uTime, uLens.x);
    bendSum = a.xy * a.z + b.xy * b.z * 0.7 + r.xy;
    dropMask = max(max(a.z, b.z), r.z);
    uv += bendSum * 0.03;
    fogged = uLens.x * 0.55 * (1.0 - dropMask) * (1.0 - r.w);
  }
  if (uLens.y > 0.01) {   // frost creeping in from the edges
    vec2 dc = (vUV - 0.5) * vec2(asp, 1.0);
    float edge = length(dc) / length(vec2(asp, 1.0) * 0.5);
    float n = FbmN(vUV * vec2(asp, 1.0) * 7.0);
    frost = smoothstep(1.02 - uLens.y * 0.85, 1.14 - uLens.y * 0.85, edge + (n - 0.5) * 0.45);
    uv += (vec2(VNoise(vUV * 140.0), VNoise(vUV * 140.0 + 5.0)) - 0.5) * 0.02 * frost;
  }
  vec3 c = SafeColor(texture(uHdr, uv).rgb);
  float px17 = max(1.0, res.y / 480.0);
  if (uStyle == 17) {   // a 480-line picture blown up: soft, with the slight vertical blur of a "deflicker" filter
    vec2 o = vec2(px17) * 0.5 / res;
    vec3 soft = (SafeColor(texture(uHdr, uv + o).rgb) + SafeColor(texture(uHdr, uv - o).rgb) + SafeColor(texture(uHdr, uv + vec2(o.x, -o.y)).rgb) +
                 SafeColor(texture(uHdr, uv + vec2(-o.x, o.y)).rgb)) * 0.25;
    vec3 flick = (SafeColor(texture(uHdr, uv + vec2(0.0, o.y * 2.0)).rgb) + SafeColor(texture(uHdr, uv - vec2(0.0, o.y * 2.0)).rgb)) * 0.5;
    c = mix(c, soft * 0.7 + flick * 0.3, uStyleAmount);
  }
  if (uStyle == 9) c = mix(c, Kuwahara(uv, 3), uStyleAmount);
  vec3 stroke = vec3(0.0, 1.0, 0.5);
  if (uStyle == 18) {
    vec3 paint = Impasto(uv, max(uStylePixel, 1.5), stroke);
    // the paint stands up: lit from the upper left, dents in shadow
    float relief = clamp(1.0 + stroke.y * 1.4, 0.88, 1.12);
    float dab = 0.95 + 0.1 * stroke.z;
    c = mix(c, paint * relief * dab, uStyleAmount);
  }
  if (uStyle == 8) c = mix(c, Blur5(uv, 2.5), 0.6 * uStyleAmount);
  if (uStyle == 11) {   // VHS colour bleeding
    c.r = SafeColor(texture(uHdr, uv + vec2(0.004, 0.0) * uStyleAmount).rgb).r;
    c.b = SafeColor(texture(uHdr, uv - vec2(0.003, 0.0) * uStyleAmount).rgb).b;
  }
  if (fogged + frost > 0.01) c = mix(c, Blur5(uv, 3.0 + 4.0 * frost), clamp(fogged + frost, 0.0, 1.0));
  if (dropMask > 0.0) {   // a drop shows the world bent and a little darker, with a bright glint at its top
    float rim = smoothstep(0.45, 0.95, length(bendSum));
    float glint = pow(max(dot(normalize(bendSum + 1e-4), vec2(-0.5, -0.85)), 0.0), 18.0) * rim * dropMask;
    c = c * (1.0 - dropMask * 0.06 - rim * dropMask * 0.12) + glint * 0.3 * (0.5 + dot(c, vec3(0.33)));
  }
  if (frost > 0.0) {
    float l = dot(c, vec3(0.33));
    float crystal = 1.0 - smoothstep(0.0, 0.12, abs(VNoise(vUV * vec2(asp, 1.0) * 55.0) - 0.5) * 2.0);
    c = mix(c, vec3(0.78, 0.86, 0.95) * (l * 0.6 + 0.35), frost * 0.5) + crystal * frost * 0.08 * (l + 0.3);
  }
  if (uChroma > 0.0) {   // lens chromatic aberration, stronger toward the corners
    vec2 d = (vUV - 0.5) * uChroma * 0.012;
    c.r = SafeColor(texture(uHdr, uv - d).rgb).r;
    c.b = SafeColor(texture(uHdr, uv + d).rgb).b;
  }
  if (uHasBloom == 1) c += SafeColor(texture(uBloom, pixelStyle ? uv : vUV).rgb) * uBloomStr;
  if (uHasRays == 1) c += SafeColor(texture(uRays, vUV).rgb);
#ifndef STACK_PASS
  if (uSkyParams.y > 0.5) {   // under water: absorb red, tint, darken
    float lum = dot(c, vec3(0.3, 0.5, 0.2));
    c = mix(c * vec3(0.35, 0.7, 0.85), uWater * (0.3 + lum), 0.55) + uWater * 0.08;
  }
  c *= uExposure;
  if (uTonemap == 1) c = ACES(c);
  else if (uTonemap == 2) c = SoftTone(c);
  c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
#else
  c = clamp(c, 0.0, 1.0);   // a style layer over the finished picture (already in display colours)
#endif
  // grading (in display space)
  c *= vec3(1.0 + uTemperature * 0.1, 1.0, 1.0 - uTemperature * 0.1);
  float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
  c = mix(vec3(l), c, uSaturation);
  c = (c - 0.5) * uContrast + 0.5;
  vec2 d = vUV - 0.5;
  c *= 1.0 - uVignette * dot(d, d) * 2.2;
  if (uLens.w > 0.01) {   // dust storm: everything goes sandy, grit sticks to the lens
    float l = dot(c, vec3(0.3, 0.5, 0.2));
    c = mix(c, vec3(0.78, 0.63, 0.45) * (l * 0.7 + 0.3), uLens.w * 0.35);
    vec2 q = vUV * vec2(asp, 1.0) * 60.0;
    vec2 g = fract(q) - 0.5 - (Hash22(floor(q)) - 0.5) * 0.6;
    float grit = smoothstep(0.2, 0.02, length(g)) * step(1.0 - uLens.w * 0.06, Hash12(floor(q) + 4.2));
    c = mix(c, vec3(0.45, 0.36, 0.26) * (l + 0.15), grit * 0.4);
  }
  if (uGrain > 0.0) {   // film grain, strongest in the mid-tones
    float n = Hash12(gl_FragCoord.xy + fract(uTime * 7.31) * 913.0) - 0.5;
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c += n * uGrain * 0.16 * (1.0 - abs(lum * 2.0 - 1.0) * 0.6);
  }
  if (uStyle > 0) {
    vec3 base = clamp(c, 0.0, 1.0), s = base;
    float lum = dot(base, vec3(0.2126, 0.7152, 0.0722));
    vec2 fc = gl_FragCoord.xy;
    vec2 cell = floor(vUV * res / px);
    switch (uStyle) {
    case 1: s = floor(base * 10.0 + 0.5) / 10.0; break;                                  // pixel art: few colour steps
    case 2: s = NearestColor(base + Bayer4(cell) * 0.18, 0); break;                     // 8-bit: 16 colours, dithered
    case 3: s = NearestColor(base + Bayer4(cell) * 0.2, 1); break;                      // handheld: 4 greens
    case 4: s = floor((base + Bayer4(cell) / 32.0) * 31.0 + 0.5) / 31.0; break;          // 16-bit: 32 levels
    case 5: {                                                                            // cel shading
      float bands = 4.0;
      float q = floor(lum * bands + 0.5) / bands;
      s = base / max(lum, 1e-3) * mix(lum, max(q, 0.08), 0.85);
      s = mix(vec3(dot(s, vec3(0.33))), s, 1.25);
      s *= 1.0 - StyleEdges(vUV, uStyleOutline) * 0.9;
      break;
    }
    case 6: {                                                                            // comic book
      float q = floor(lum * 3.0 + 0.6) / 3.0;
      s = base / max(lum, 1e-3) * max(q, 0.12);
      s = mix(vec3(dot(s, vec3(0.33))), s, 1.45);
      vec2 g = mat2(0.707, -0.707, 0.707, 0.707) * fc / max(5.0 * uStyleOutline, 3.0);
      float dotR = sqrt(clamp(1.0 - lum * 1.4, 0.0, 1.0)) * 0.55;
      float halftone = 1.0 - smoothstep(dotR - 0.08, dotR, length(fract(g) - 0.5));
      s *= 1.0 - halftone * 0.55;
      s *= 1.0 - StyleEdges(vUV, uStyleOutline * 1.6);
      break;
    }
    case 7: {                                                                            // pencil sketch on paper
      vec3 paper = vec3(0.96, 0.94, 0.89) * (0.96 + 0.04 * VNoise(fc * 0.35));
      float shade = 1.0;
      float h1 = abs(fract((fc.x + fc.y) / 7.0) - 0.5), h2 = abs(fract((fc.x - fc.y) / 7.0) - 0.5);
      if (lum < 0.62) shade -= (1.0 - smoothstep(0.08, 0.2, h1)) * 0.35;
      if (lum < 0.36) shade -= (1.0 - smoothstep(0.08, 0.2, h2)) * 0.35;
      if (lum < 0.16) shade -= 0.25;
      float e = StyleEdges(vUV, uStyleOutline);
      s = paper * shade * (1.0 - e * 0.85) + base * 0.06;
      break;
    }
    case 8: {                                                                            // watercolour
      float blot = VNoise(fc * 0.02) - 0.5;   // pigment pools unevenly instead of in rings
      vec3 soft = floor(base * 6.0 + 0.5 + blot * 0.9) / 6.0;
      float grain = VNoise(fc * 0.25) * 0.6 + VNoise(fc * 0.06) * 0.4;
      s = mix(soft, vec3(1.0), 0.18) * (0.92 + 0.12 * grain);
      s *= 1.0 - StyleEdges(vUV, uStyleOutline) * 0.35;
      s = mix(s, vec3(0.97, 0.95, 0.9), smoothstep(0.85, 1.0, lum) * 0.5);
      break;
    }
    case 9: s = mix(vec3(dot(base, vec3(0.33))), base, 1.15) * (0.95 + 0.08 * VNoise(fc * 0.5)); break;   // oil paint (brush texture)
    case 18: {                                                                           // impasto: a little richer, on canvas
      s = mix(vec3(lum), base, 1.12);
      float weave = sin(fc.x * 1.9) * sin(fc.y * 1.9) * 0.5 + 0.5;
      float fibre = VNoise(fc * vec2(0.9, 0.12)) * 0.5 + VNoise(fc * vec2(0.12, 0.9)) * 0.5;
      s *= 0.965 + 0.05 * mix(weave, fibre, 0.4);
      s = mix(s, s * vec3(1.03, 1.0, 0.95), 0.6);   // warm varnish
      break;
    }
    case 10: {                                                                           // CRT arcade monitor
      float scan = 0.75 + 0.25 * sin(fc.y * 3.14159);
      vec3 mask = vec3(1.0);
      int tri = int(mod(fc.x, 3.0));
      mask = tri == 0 ? vec3(1.0, 0.7, 0.7) : tri == 1 ? vec3(0.7, 1.0, 0.7) : vec3(0.7, 0.7, 1.0);
      s = base * scan * mask * 1.25;
      vec2 d2 = vUV - 0.5;
      s *= 1.0 - dot(d2, d2) * 1.2;
      if (outside) s = vec3(0.0);
      break;
    }
    case 11: {                                                                           // VHS tape
      s = mix(vec3(lum), base, 0.75) * vec3(1.02, 0.98, 1.05);
      float noise = Hash12(vec2(floor(fc.y * 0.5), floor(uTime * 30.0)));
      s += (noise - 0.5) * 0.06;
      float band = 1.0 - smoothstep(0.0, 0.04, abs(fract(vUV.y - uTime * 0.07) - 0.5));
      s += band * (Hash12(fc + uTime) - 0.3) * 0.25;
      break;
    }
    case 12: {                                                                           // noir
      float l = smoothstep(0.05, 0.85, lum);
      s = vec3(l * l * (3.0 - 2.0 * l));
      s += (Hash12(fc + fract(uTime) * 100.0) - 0.5) * 0.08;
      vec2 d2 = vUV - 0.5;
      s *= 1.0 - dot(d2, d2) * 1.6;
      break;
    }
    case 13: {                                                                           // old photo (sepia)
      s = vec3(lum * 1.07, lum * 0.87, lum * 0.62) + vec3(0.05, 0.03, 0.0);
      s *= 0.92 + 0.08 * VNoise(fc * 0.02 + uTime * 0.2);
      float scratch = step(0.997, Hash12(vec2(floor(fc.x * 0.5), floor(uTime * 12.0))));
      s += scratch * 0.15;
      vec2 d2 = vUV - 0.5;
      s *= 1.0 - dot(d2, d2) * 1.3;
      break;
    }
    case 14: {                                                                           // night vision
      float l = clamp(lum * 2.6 + 0.04, 0.0, 1.0);
      s = vec3(0.12, 1.0, 0.25) * l;
      s += (Hash12(fc + fract(uTime * 13.0) * 300.0) - 0.5) * 0.18;
      s *= 0.9 + 0.1 * sin(fc.y * 1.5);
      vec2 d2 = (vUV - 0.5) * vec2(asp, 1.0);
      s *= 1.0 - smoothstep(0.38, 0.5, length(d2));
      break;
    }
    case 15: {                                                                           // thermal camera
      float t = texture(uStyleNormal, vUV).a > 0.0 ? clamp(lum * 1.3, 0.0, 1.0) : 0.04;   // the sky is cold
      vec3 a = vec3(0.0, 0.0, 0.12), b = vec3(0.35, 0.0, 0.6), c2 = vec3(0.9, 0.1, 0.2), d = vec3(1.0, 0.75, 0.0), e2 = vec3(1.0, 1.0, 0.9);
      s = t < 0.25 ? mix(a, b, t * 4.0) : t < 0.5 ? mix(b, c2, (t - 0.25) * 4.0) : t < 0.75 ? mix(c2, d, (t - 0.5) * 4.0) : mix(d, e2, (t - 0.75) * 4.0);
      break;
    }
    case 16: {                                                                           // blueprint
      vec3 paper = vec3(0.1, 0.27, 0.56);
      vec2 g = fract(fc / 24.0);
      float grid = max(1.0 - smoothstep(0.0, 0.04, min(g.x, g.y)), 0.0) * 0.25;
      float e = StyleEdges(vUV, uStyleOutline);
      s = paper * (0.85 + lum * 0.3) + vec3(0.85, 0.92, 1.0) * max(e, grid);
      break;
    }
    case 17: {                                                                           // 128-bit era: 6 bits per colour, dithered
      vec3 q = floor((base + Bayer4(floor(fc / px17)) / 64.0) * 63.0 + 0.5) / 63.0;
      s = mix(vec3(dot(q, vec3(0.33))), q, 1.08);
      s = (s - 0.5) * 1.04 + 0.5;
      break;
    }
    }
    c = mix(base, s, clamp(uStyleAmount, 0.0, 1.0));
    if (uStyle == 10 && outside) c = vec3(0.0);
  }
  if (uStyle < 1 || uStyle > 4) c += (fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) / 255.0;   // dither
  FragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";
// Colour grading with a look-up table (3.7): a strip of N tiles of N x N (red across a tile, green down, blue tile by tile).
static const char* kGradeFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uSrc, uLut;
uniform float uLutSize, uAmount;
vec3 Lut(vec3 c) {
  float n = uLutSize;
  float b = c.b * (n - 1.0);
  float b0 = floor(b), b1 = min(b0 + 1.0, n - 1.0);
  float x = c.r * (n - 1.0) + 0.5, y = (c.g * (n - 1.0) + 0.5) / n;
  vec3 a = textureLod(uLut, vec2((b0 * n + x) / (n * n), y), 0.0).rgb;
  vec3 d = textureLod(uLut, vec2((b1 * n + x) / (n * n), y), 0.0).rgb;
  return mix(a, d, b - b0);
}
void main() {
  vec3 c = clamp(texture(uSrc, vUV).rgb, 0.0, 1.0);
  FragColor = vec4(mix(c, Lut(c), uAmount), 1.0);
}
)";

// Your own effect (3.7): the file holds  vec3 Effect(vec2 uv) { ... }  and can use these.
static const char* kCustomHead = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uSrc, uDepthTex;
uniform float uTime;
uniform vec2 uResolution;
uniform vec4 uParams;            // the four sliders in the editor, 0..1
uniform vec3 uDepthParams;       // near, far, orthographic
vec3 Screen(vec2 uv) { return texture(uSrc, uv).rgb; }   // the picture so far
float Depth(vec2 uv) {                                     // metres from the camera
  float d = texture(uDepthTex, uv).r;
  if (uDepthParams.z > 0.5) return uDepthParams.x + d * (uDepthParams.y - uDepthParams.x);
  float z = d * 2.0 - 1.0;
  return 2.0 * uDepthParams.x * uDepthParams.y / max(uDepthParams.y + uDepthParams.x - z * (uDepthParams.y - uDepthParams.x), 1e-4);
}
#line 1
)";
static const char* kCustomMain = R"(
void main() { FragColor = vec4(clamp(Effect(vUV), 0.0, 1.0), 1.0); }
)";

// Final: FXAA at internal resolution + upscale (bilinear / sharpened CAS-style / nearest)
static const char* kFinalFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uSrc; uniform vec2 uSrcTexel; uniform int uFxaa, uMode; uniform float uSharp;
float Luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
vec3 Fxaa(vec2 uv) {
  vec3 rgbM = texture(uSrc, uv).rgb;
  float lM = Luma(rgbM);
  float lNW = Luma(texture(uSrc, uv + vec2(-1, -1) * uSrcTexel).rgb), lNE = Luma(texture(uSrc, uv + vec2(1, -1) * uSrcTexel).rgb);
  float lSW = Luma(texture(uSrc, uv + vec2(-1, 1) * uSrcTexel).rgb), lSE = Luma(texture(uSrc, uv + vec2(1, 1) * uSrcTexel).rgb);
  float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE))), lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
  if (lMax - lMin < max(0.0312, lMax * 0.125)) return rgbM;
  vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), ((lNW + lSW) - (lNE + lSE)));
  float reduce = max((lNW + lNE + lSW + lSE) * 0.03125, 1.0 / 128.0);
  float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
  dir = clamp(dir * rcp, vec2(-8.0), vec2(8.0)) * uSrcTexel;
  vec3 a = 0.5 * (texture(uSrc, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(uSrc, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
  vec3 b = a * 0.5 + 0.25 * (texture(uSrc, uv + dir * -0.5).rgb + texture(uSrc, uv + dir * 0.5).rgb);
  float lB = Luma(b);
  return (lB < lMin || lB > lMax) ? a : b;
}
void main() {
  vec2 uv = vUV;
  if (uMode == 2) uv = (floor(uv / uSrcTexel) + 0.5) * uSrcTexel;
  vec3 c = uFxaa == 1 ? Fxaa(uv) : texture(uSrc, uv).rgb;
  if (uMode == 1 && uSharp > 0.0) {
    // contrast-adaptive sharpening (AMD CAS style)
    vec3 n = texture(uSrc, uv + vec2(0, -1) * uSrcTexel).rgb, s = texture(uSrc, uv + vec2(0, 1) * uSrcTexel).rgb;
    vec3 e = texture(uSrc, uv + vec2(1, 0) * uSrcTexel).rgb, w = texture(uSrc, uv + vec2(-1, 0) * uSrcTexel).rgb;
    vec3 mn = min(c, min(min(n, s), min(e, w))), mx = max(c, max(max(n, s), max(e, w)));
    vec3 amp = sqrt(clamp(min(mn, 1.0 - mx) / max(mx, 1e-4), 0.0, 1.0));
    vec3 wgt = -amp / mix(8.0, 5.0, uSharp);
    c = clamp((c + (n + s + e + w) * wgt) / (1.0 + 4.0 * wgt), 0.0, 1.0);
  }
  FragColor = vec4(c, 1.0);
}
)";

} // namespace ember::shaders

namespace ember::shaders {

// ------------------------------------------------------------------ SSAO ----
static const char* kSsaoFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uDepth, uGNormal; uniform mat4 uInvProj; uniform float uRadius, uIntensity, uFrameRot; uniform vec2 uTexel; uniform int uSamples;
vec3 ViewPos(vec2 uv) { float d = texture(uDepth, uv).r; vec4 p = uInvProj * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0); return p.xyz / p.w; }
void main() {
  float d = texture(uDepth, vUV).r;
  vec4 gn = texture(uGNormal, vUV);
  if (d >= 1.0 || gn.a <= 0.0) { FragColor = vec4(1.0); return; }   // sky and unlit things get no AO
  vec3 P = ViewPos(vUV);
  // smooth, normal-mapped normal from the G-buffer (depth derivatives are noisy on grass and leaves)
  vec3 N = SafeNorm(mat3(uView) * (gn.xyz * 2.0 - 1.0), vec3(0, 0, 1));
  float rnd = (Hash12(gl_FragCoord.xy) + uFrameRot) * 6.2831;
  vec3 T = SafeNorm(vec3(cos(rnd), sin(rnd), 0.0) - N * dot(vec3(cos(rnd), sin(rnd), 0.0), N), vec3(1, 0, 0));
  vec3 B = cross(N, T);
  float radius = uRadius * clamp(-P.z * 0.08, 0.35, 1.0);   // smaller near the camera: no big dark halos
  float occ = 0.0;
  int S = uSamples;
  for (int i = 0; i < 32; ++i) {
    if (i >= S) break;
    float fi = float(i) + 0.5;
    float r = sqrt(fi / float(S));
    float a = fi * 2.39996;
    vec3 h = vec3(cos(a) * r, sin(a) * r, sqrt(max(0.0, 1.0 - r * r)));
    float scale = mix(0.1, 1.0, (fi / float(S)) * (fi / float(S)));
    vec3 s = P + (T * h.x + B * h.y + N * h.z) * radius * scale + N * 0.02;
    vec4 c = uProj * vec4(s, 1.0);
    vec2 suv = c.xy / c.w * 0.5 + 0.5;
    if (suv.x < 0.0 || suv.y < 0.0 || suv.x > 1.0 || suv.y > 1.0) continue;
    float sz = ViewPos(suv).z;
    float diff = sz - s.z;
    float bias = 0.04 - P.z * 0.003;
    // only nearby occluders count; things far in front (a pole in front of a wall) fade out smoothly
    float range = 1.0 - smoothstep(radius * 0.5, radius * 1.5, abs(P.z - sz));
    occ += smoothstep(bias, bias * 3.0, diff) * range;
  }
  float ao = 1.0 - occ / float(S) * uIntensity;
  ao = clamp(ao, 0.0, 1.0);
  ao = mix(ao, 1.0, smoothstep(50.0, 110.0, -P.z));   // far away the depth buffer is too coarse for AO
  if (!(ao >= 0.0 && ao <= 1.0)) ao = 1.0;
  FragColor = vec4(ao, ao, ao, 1.0);
}
)";
// Depth- and normal-aware blur, then darkens only the AMBIENT light (not the sunlit parts): outputs the
// ambient light that is blocked, subtracted from the image with reverse-subtract blending.
static const char* kSsaoApplyFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uAO, uDepth, uGNormal, uGAlbedo; uniform vec2 uTexel;
float Lin(float d) { return uProj[3][2] / ((d * 2.0 - 1.0) + uProj[2][2]); }
void main() {
  vec4 gn = texture(uGNormal, vUV);
  float dc = texture(uDepth, vUV).r;
  if (gn.a <= 0.0 || dc >= 1.0) { FragColor = vec4(0.0); return; }
  vec3 N = normalize(gn.xyz * 2.0 - 1.0);
  float z = Lin(dc);
  float sum = 0.0, wsum = 0.0;
  for (int x = -2; x <= 2; ++x) for (int y = -2; y <= 2; ++y) {
    vec2 o = vec2(x, y) * uTexel;
    vec2 uv = vUV + o * 0.5;
    float zs = Lin(texture(uDepth, uv).r);
    vec3 ns = texture(uGNormal, uv).xyz * 2.0 - 1.0;
    float w = exp(-abs(zs - z) / max(z * 0.03, 0.03)) * pow(max(dot(N, ns), 0.0), 8.0) + 1e-4;
    sum += texture(uAO, vUV + o).r * w;
    wsum += w;
  }
  float ao = clamp(sum / max(wsum, 1e-4), 0.0, 1.0);
  if (!(ao >= 0.0)) ao = 1.0;
  vec4 ga = texture(uGAlbedo, vUV);
  vec3 albedo = ga.rgb * ga.rgb;
  vec3 irr = uAmbient.rgb * mix(0.55, 1.25, N.y * 0.5 + 0.5) + uSkyTop.rgb * 0.08 * max(N.y, 0.0);
  vec3 ambient = albedo * (1.0 - ga.a) * irr * uSkyTop.w;
  FragColor = vec4(SafeColor(ambient * (1.0 - ao) * 0.9), 1.0);
}
)";

// ------------------------------------------------------------------- TAA ----
static const char* kTaaFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uCurrent, uHistory, uDepth;
uniform mat4 uPrevViewProj; uniform vec2 uJitterUV, uInTexel; uniform int uReset; uniform float uFeedback;
vec3 RGB2YCoCg(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25))); }
vec3 YCoCg2RGB(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
vec3 Tm(vec3 c) { c = SafeColor(c); return c / (1.0 + max(c.r, max(c.g, c.b))); }
vec3 ITm(vec3 c) { c = clamp(c, vec3(0.0), vec3(0.995)); return c / (1.0 - max(c.r, max(c.g, c.b))); }
// Catmull-Rom history sample (sharper than bilinear)
vec3 SampleHistory(vec2 uv) {
  vec2 size = vec2(textureSize(uHistory, 0));
  vec2 pos = uv * size - 0.5, f = fract(pos), t1 = floor(pos) + 0.5;
  vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
  vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
  vec2 w12 = w1 + w2, o12 = w2 / w12;
  vec2 t0 = (t1 - 1.0) / size, t3 = (t1 + 2.0) / size, t12 = (t1 + o12) / size;
  vec3 r = texture(uHistory, vec2(t12.x, t0.y)).rgb * w12.x * w0.y
         + texture(uHistory, vec2(t0.x, t12.y)).rgb * w0.x * w12.y + texture(uHistory, t12).rgb * w12.x * w12.y
         + texture(uHistory, vec2(t3.x, t12.y)).rgb * w3.x * w12.y + texture(uHistory, vec2(t12.x, t3.y)).rgb * w12.x * w3.y;
  float ws = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
  return SafeColor(r / max(ws, 1e-4));
}
void main() {
  vec2 cuv = vUV + uJitterUV;
  vec3 cur = Tm(texture(uCurrent, cuv).rgb);
  vec3 m1 = vec3(0), m2 = vec3(0);
  float closest = 1.0; vec2 cOff = vec2(0);
  for (int x = -1; x <= 1; ++x) for (int y = -1; y <= 1; ++y) {
    vec2 o = vec2(x, y) * uInTexel;
    vec3 c = RGB2YCoCg(Tm(texture(uCurrent, cuv + o).rgb));
    m1 += c; m2 += c * c;
    float d = texture(uDepth, cuv + o).r;
    if (d < closest) { closest = d; cOff = o; }
  }
  vec3 mean = m1 / 9.0, sd = sqrt(max(m2 / 9.0 - mean * mean, 0.0));
  vec3 lo = mean - sd * 1.0, hi = mean + sd * 1.0;
  vec4 wp = uInvViewProj * vec4((cuv + cOff) * 2.0 - 1.0, closest * 2.0 - 1.0, 1.0);
  wp /= wp.w;
  vec4 pc = uPrevViewProj * wp;
  vec2 puv = pc.xy / pc.w * 0.5 + 0.5 - cOff;
  if (uReset == 1 || any(lessThan(puv, vec2(0.0))) || any(greaterThan(puv, vec2(1.0)))) { FragColor = vec4(ITm(cur), 1.0); return; }
  vec3 hist = RGB2YCoCg(Tm(SampleHistory(puv)));
  hist = clamp(hist, lo, hi);
  vec2 motion = (vUV - puv) / uInTexel;
  float fb = mix(uFeedback, 0.75, clamp(length(motion) / 24.0, 0.0, 1.0));
  vec3 res = mix(RGB2YCoCg(cur), hist, fb);
  FragColor = vec4(ITm(YCoCg2RGB(res)), 1.0);
}
)";

// ------------------------------------------------------------ depth of field --
// Gather-based bokeh in the style of Unity's post-processing stack: CoC + prefilter at half
// resolution, a ring-shaped disc kernel that separates near and far fields (no halos around
// sharp subjects), a tent post-filter, then a CoC-driven blend at full resolution.
static const char* kDofFocusFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uDepth, uPrevFocus; uniform float uBlend, uManual;
float Lin(float d) { return uProj[3][2] / ((d * 2.0 - 1.0) + uProj[2][2]); }
void main() {
  if (uManual > 0.0) { FragColor = vec4(uManual); return; }
  // weighted centre area: ignores single grass blades in front of the subject
  float sum = 0.0, wsum = 0.0;
  for (int x = -2; x <= 2; ++x) for (int y = -2; y <= 2; ++y) {
    vec2 o = vec2(x, y) * vec2(0.035, 0.05);
    float z = Lin(texture(uDepth, vec2(0.5) + o).r);
    float w = exp(-dot(vec2(x, y), vec2(x, y)) * 0.25);
    sum += log(max(z, 0.05)) * w; wsum += w;
  }
  float focus = exp(sum / wsum);
  float prev = texture(uPrevFocus, vec2(0.5)).r;
  if (!(prev > 0.0) || uBlend >= 1.0) prev = focus;
  FragColor = vec4(mix(prev, focus, uBlend));
}
)";
static const char* kDofPrefilterFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uColor, uDepth, uFocusTex; uniform vec2 uSrcTexel; uniform float uAperture, uMaxCoC;
float Lin(float d) { return uProj[3][2] / ((d * 2.0 - 1.0) + uProj[2][2]); }
float CoC(float z, float f) { return clamp((z - f) / max(z, 1e-3) * uAperture, -1.0, 1.0) * uMaxCoC; }
void main() {
  float focus = texture(uFocusTex, vec2(0.5)).r;
  vec2 o[4] = vec2[](vec2(-0.5, -0.5), vec2(0.5, -0.5), vec2(-0.5, 0.5), vec2(0.5, 0.5));
  vec3 c[4]; float k[4];
  for (int i = 0; i < 4; ++i) {
    vec2 uv = vUV + o[i] * uSrcTexel;
    c[i] = SafeColor(texture(uColor, uv).rgb);
    k[i] = CoC(Lin(texture(uDepth, uv).r), focus);
  }
  float cmin = min(min(k[0], k[1]), min(k[2], k[3])), cmax = max(max(k[0], k[1]), max(k[2], k[3]));
  float coc = (-cmin > cmax) ? cmin : cmax;   // keep the strongest blur, near wins ties
  vec3 sum = vec3(0); float ws = 0.0;
  for (int i = 0; i < 4; ++i) { float w = 1.0 / (1.0 + max(c[i].r, max(c[i].g, c[i].b))); sum += c[i] * w; ws += w; }
  FragColor = vec4(sum / ws, coc);
}
)";
static const char* kDofBokehFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uSrc; uniform vec2 uTexel; uniform vec2 uKernel[71]; uniform int uCount; uniform float uMaxCoC; uniform mat2 uRot;
void main() {
  vec4 s0 = texture(uSrc, vUV);
  vec4 bg = vec4(0), fg = vec4(0);
  const float margin = 2.0;
  for (int i = 0; i < 71; ++i) {
    if (i >= uCount) break;
    vec2 disp = uRot * uKernel[i] * uMaxCoC;      // in half-res pixels
    float dist = length(disp);
    vec4 s = texture(uSrc, vUV + disp * uTexel);
    float bgCoC = max(min(s0.a, s.a), 0.0);
    float bw = clamp((bgCoC - dist + margin) / margin, 0.0, 1.0);
    float fw = clamp((-s.a - dist + margin) / margin, 0.0, 1.0) * step(1.0, -s.a);
    bg += vec4(s.rgb, 1.0) * bw;
    fg += vec4(s.rgb, 1.0) * fw;
  }
  bg.rgb /= bg.a + (bg.a == 0.0 ? 1.0 : 0.0);
  fg.rgb /= fg.a + (fg.a == 0.0 ? 1.0 : 0.0);
  bg.a = smoothstep(1.0, 2.0, s0.a);
  fg.a *= 3.14159 / float(uCount);
  float alpha = clamp(fg.a, 0.0, 1.0);
  FragColor = vec4(mix(bg.rgb, fg.rgb, alpha), alpha);
}
)";
static const char* kDofPostFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uSrc; uniform vec2 uTexel;
void main() {
  vec4 o = uTexel.xyxy * vec2(-0.5, 0.5).xxyy;
  FragColor = (texture(uSrc, vUV + o.xy) + texture(uSrc, vUV + o.zy) + texture(uSrc, vUV + o.xw) + texture(uSrc, vUV + o.zw)) * 0.25;
}
)";
static const char* kDofCombineFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uSharp, uBlur, uDepth, uFocusTex; uniform float uAperture, uMaxCoC;
float Lin(float d) { return uProj[3][2] / ((d * 2.0 - 1.0) + uProj[2][2]); }
void main() {
  float focus = texture(uFocusTex, vec2(0.5)).r;
  float z = Lin(texture(uDepth, vUV).r);
  float coc = clamp((z - focus) / max(z, 1e-3) * uAperture, -1.0, 1.0) * uMaxCoC;
  vec4 dof = texture(uBlur, vUV);
  vec3 s = SafeColor(texture(uSharp, vUV).rgb);
  float ffa = smoothstep(1.0, 2.0, coc);
  FragColor = vec4(mix(s, dof.rgb, clamp(ffa + dof.a - ffa * dof.a, 0.0, 1.0)), 1.0);
}
)";
// Camera motion blur from depth reprojection (near objects such as the player are left sharp).
static const char* kMotionBlurFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uColor, uDepth; uniform mat4 uCurInvVP, uPrevVP; uniform float uStrength;
float Lin(float d) { return uProj[3][2] / ((d * 2.0 - 1.0) + uProj[2][2]); }
void main() {
  float d = texture(uDepth, vUV).r;
  vec4 wp = uCurInvVP * vec4(vUV * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);
  wp /= wp.w;
  vec4 pc = uPrevVP * wp;
  vec2 prev = pc.xy / max(pc.w, 1e-4) * 0.5 + 0.5;
  vec2 vel = (vUV - prev) * uStrength * smoothstep(2.0, 6.0, Lin(d));
  float len = length(vel);
  if (len > 0.04) vel *= 0.04 / len;
  vec3 c = SafeColor(texture(uColor, vUV).rgb);
  if (len < 0.0008) { FragColor = vec4(c, 1.0); return; }
  float jitter = Hash12(gl_FragCoord.xy) - 0.5;
  vec3 sum = c; float n = 1.0;
  for (int i = 1; i <= 8; ++i) {
    float t = (float(i) + jitter) / 8.0 - 0.5;
    sum += SafeColor(texture(uColor, vUV + vel * t).rgb); n += 1.0;
  }
  FragColor = vec4(sum / n, 1.0);
}
)";
// ------------------------------------------------- screen-space ray tracing --
// Shared helpers: world position from depth, projection to screen, interleaved gradient noise.
static const char* kSsCommon = R"(
float LinZ(float d) { return uProj[3][2] / ((d * 2.0 - 1.0) + uProj[2][2]); }
vec3 WorldPos(vec2 uv, float d) { vec4 w = uInvViewProj * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0); return w.xyz / w.w; }
float IGN(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
)";
// One-bounce diffuse GI: a few cosine-distributed rays per pixel marched against the depth buffer,
// gathering the lit colour of whatever they hit. Half resolution, then blurred and TAA-filtered.
static const char* kSsgiFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uColor, uDepth, uNormal; uniform float uFrame; uniform int uRays;
void main() {
  float d = texture(uDepth, vUV).r;
  vec4 gn = texture(uNormal, vUV);
  if (d >= 1.0 || gn.a <= 0.0) { FragColor = vec4(0.0); return; }
  vec3 P = WorldPos(vUV, d);
  vec3 N = normalize(gn.xyz * 2.0 - 1.0);
  vec3 T = normalize(abs(N.y) < 0.99 ? cross(N, vec3(0, 1, 0)) : cross(N, vec3(1, 0, 0)));
  vec3 B = cross(N, T);
  vec3 gi = vec3(0.0);
  for (int r = 0; r < 8; ++r) {
    if (r >= uRays) break;
    float u1 = IGN(gl_FragCoord.xy + vec2(float(r) * 5.588, uFrame * 7.13));
    float u2 = Hash12(gl_FragCoord.xy * 1.37 + vec2(float(r) * 3.1, uFrame * 1.7));
    float rr = sqrt(u1), ph = 6.2831853 * u2;
    vec3 dir = normalize(T * rr * cos(ph) + B * rr * sin(ph) + N * sqrt(max(0.0, 1.0 - u1)));
    float t = 0.06 + IGN(gl_FragCoord.yx + float(r)) * 0.12;
    for (int s = 0; s < 14; ++s) {
      vec3 q = P + N * 0.03 + dir * t;
      vec4 c = uViewProj * vec4(q, 1.0);
      if (c.w <= 0.0) break;
      vec2 suv = c.xy / c.w * 0.5 + 0.5;
      if (suv.x < 0.0 || suv.y < 0.0 || suv.x > 1.0 || suv.y > 1.0) break;
      float sz = LinZ(texture(uDepth, suv).r);
      float diff = c.w - sz;
      if (diff > 0.03 && diff < max(0.5, t * 0.6)) {
        vec3 hit = SafeColor(texture(uColor, suv).rgb);
        float edge = smoothstep(0.0, 0.06, min(min(suv.x, suv.y), min(1.0 - suv.x, 1.0 - suv.y)));
        gi += min(hit, vec3(8.0)) * edge;
        break;
      }
      t *= 1.42;
    }
  }
  FragColor = vec4(gi / float(uRays), 1.0);
}
)";
// Depth / normal aware separable blur (half resolution).
static const char* kSsBlurFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uSrc, uDepth, uNormal; uniform vec2 uDir;
void main() {
  float z0 = LinZ(texture(uDepth, vUV).r);
  vec3 n0 = texture(uNormal, vUV).xyz * 2.0 - 1.0;
  vec4 sum = vec4(0.0); float ws = 0.0;
  for (int i = -4; i <= 4; ++i) {
    vec2 uv = vUV + uDir * float(i) * 1.5;
    float z = LinZ(texture(uDepth, uv).r);
    vec3 n = texture(uNormal, uv).xyz * 2.0 - 1.0;
    float w = exp(-float(i * i) / 12.0) * exp(-abs(z - z0) / max(z0 * 0.03, 0.05)) * pow(max(dot(n, n0), 0.0), 8.0);
    sum += texture(uSrc, uv) * w; ws += w;
  }
  FragColor = sum / max(ws, 1e-4);
}
)";
// Combines GI, glossy reflections and contact shadows into the HDR image (reads a copy of it).
static const char* kSsLightFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uColor, uDepth, uNormal, uAlbedo, uGI;
uniform int uUseGI, uUseSSR, uUseContact; uniform float uFrame, uGIStrength;
void main() {
  vec3 col = SafeColor(texture(uColor, vUV).rgb);
  float d = texture(uDepth, vUV).r;
  vec4 gn = texture(uNormal, vUV);
  if (d >= 1.0 || gn.a <= 0.0) { FragColor = vec4(col, 1.0); return; }
  vec4 ga = texture(uAlbedo, vUV);
  vec3 albedo = ga.rgb * ga.rgb, P = WorldPos(vUV, d), N = normalize(gn.xyz * 2.0 - 1.0);
  float rough = gn.a, metal = ga.a;
  vec3 V = normalize(uCamPos.xyz - P);
  float fog = 1.0 - clamp(length(P - uCamPos.xyz) / 160.0, 0.0, 1.0);   // effects fade with distance like the fog
  if (uUseContact == 1) {
    vec3 L = normalize(-uSunDir.xyz);
    float NoL = dot(N, L);
    if (NoL > 0.05) {
      float occ = 0.0, len = 0.55, j = IGN(gl_FragCoord.xy + uFrame * 5.3);
      for (int i = 0; i < 12; ++i) {
        float t = (float(i) + j) / 12.0 * len;
        vec3 q = P + N * 0.015 + L * t;
        vec4 c = uViewProj * vec4(q, 1.0);
        vec2 suv = c.xy / c.w * 0.5 + 0.5;
        if (suv.x < 0.0 || suv.y < 0.0 || suv.x > 1.0 || suv.y > 1.0) break;
        float diff = c.w - LinZ(texture(uDepth, suv).r);
        if (diff > 0.012 && diff < 0.25) { occ = 1.0 - t / len; break; }
      }
      col *= 1.0 - occ * 0.42 * clamp(NoL * 2.0, 0.0, 1.0) * fog;
    }
  }
  if (uUseGI == 1) col += albedo * (1.0 - metal) * SafeColor(texture(uGI, vUV).rgb) * uGIStrength * fog;
  if (uUseSSR == 1 && rough < 0.5) {
    vec3 R = reflect(-V, N);
    vec3 p = P + N * 0.02;
    float stepLen = 0.12 + IGN(gl_FragCoord.xy + uFrame) * 0.1;
    vec3 refl = vec3(0.0); float hitW = 0.0;
    for (int i = 0; i < 40; ++i) {
      p += R * stepLen;
      stepLen *= 1.1;
      vec4 c = uViewProj * vec4(p, 1.0);
      if (c.w <= 0.0) break;
      vec2 suv = c.xy / c.w * 0.5 + 0.5;
      if (suv.x < 0.0 || suv.y < 0.0 || suv.x > 1.0 || suv.y > 1.0) break;
      float diff = c.w - LinZ(texture(uDepth, suv).r);
      if (diff > 0.0 && diff < stepLen * 2.0) {
        vec2 e = smoothstep(0.0, 0.1, suv) * smoothstep(1.0, 0.9, suv);
        refl = SafeColor(texture(uColor, suv).rgb);
        hitW = e.x * e.y;
        break;
      }
    }
    vec3 f0 = mix(vec3(0.04), albedo, metal);
    float NoV = max(dot(N, V), 1e-3);
    vec3 F = f0 + (1.0 - f0) * pow(1.0 - NoV, 5.0);
    float gloss = 1.0 - rough / 0.5;
    col = mix(col, refl, F * gloss * gloss * hitW * fog);
  }
  FragColor = vec4(col, 1.0);
}
)";
// Ray-marched light scattering through the shadow map: real sun shafts through trees and fog.
static const char* kVolumetricFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uDepth; uniform float uStrength, uFrame; uniform int uSteps;
void main() {
  gSoft = 0.0;
  float d = texture(uDepth, vUV).r;
  vec3 P = WorldPos(vUV, min(d, 0.99999));
  vec3 ro = uCamPos.xyz, rd = P - ro;
  float dist = length(rd);
  rd /= max(dist, 1e-4);
  if (d >= 1.0) dist = 150.0;
  dist = min(dist, 150.0);
  vec3 L = normalize(-uSunDir.xyz);
  const float g = 0.55;
  float cosT = dot(rd, L);
  float phase = (1.0 - g * g) / (12.566 * pow(1.0 + g * g - 2.0 * g * cosT, 1.5));
  float jitter = IGN(gl_FragCoord.xy + uFrame * 5.3);
  float stepLen = dist / float(uSteps);
  vec3 fwd = -vec3(uView[0][2], uView[1][2], uView[2][2]);
  float scatter = 0.0, trans = 1.0;
  for (int i = 0; i < 48; ++i) {
    if (i >= uSteps) break;
    float t = (float(i) + jitter) * stepLen;
    vec3 q = ro + rd * t;
    float hf = uAmbient.w > 0.0 ? exp(-uAmbient.w * max(q.y, 0.0)) : 1.0;
    float dens = (uSkyHorizon.w * 0.6 + 0.004) * hf * (0.6 + 0.4 * VNoise(q.xz * 0.08 + uCamPos.w * 0.03));
    float vis = ShadowFactor(q, vec3(0.0), t * dot(rd, fwd));
    scatter += trans * dens * vis * stepLen;
    trans *= exp(-dens * stepLen * 0.3);
  }
  vec3 inscatter = uSunColor.rgb * phase * scatter * uStrength * 4.0 + uAmbient.rgb * scatter * uStrength * 0.12;
  FragColor = vec4(SafeColor(inscatter), 1.0);
}
)";
// Indoors: the air around each lamp. Marches from the eye to what is seen; in every step, what each lamp sends there (4.2)
static const char* kLampAirFS = R"(
in vec2 vUV; out vec4 FragColor;
uniform sampler2D uDepth; uniform float uStrength, uFrame; uniform int uSteps, uAirCount; uniform int uAir[16]; uniform float uAirK[16];
void main() {
  gSoft = 0.0;
  vec3 P = WorldPos(vUV, min(texture(uDepth, vUV).r, 0.99999)), ro = uCamPos.xyz, rd = P - ro;
  float dist = length(rd); rd /= max(dist, 1e-4); dist = min(dist, 20.0);
  float jitter = IGN(gl_FragCoord.xy + uFrame * 5.3), stepLen = dist / float(uSteps);
  vec3 sum = vec3(0.0);
  for (int k = 0; k < 16; ++k) {
    if (k >= uAirCount) break;
    int i = uAir[k];
    // only the part of the ray inside the reach of this lamp
    vec3 o = ro - uPointPos[i].xyz; float R = min(abs(uPointPos[i].w), 7.0), b = dot(o, rd), c = dot(o, o) - R * R, h = b * b - c;
    if (h <= 0.0) continue;
    h = sqrt(h); float t0 = max(-b - h, 0.0), t1 = min(-b + h, dist);
    if (t1 <= t0) continue;
    float st = (t1 - t0) / float(uSteps); int tile = int(uPointColor[i].w + 0.5) - 1; float got = 0.0;
    for (int j = 0; j < 24; ++j) {
      if (j >= uSteps) break;
      vec3 q = ro + rd * (t0 + (float(j) + jitter) * st), d = uPointPos[i].xyz - q;
      float l = length(d), att = LampReach(i, d, l);
      if (att <= 0.0) continue;
      if (tile >= 0) att *= LampShadow(tile, q, vec3(0.0));
      float mu = dot(rd, d / max(l, 1e-3));
      got += min(att, 6.0) * (0.7 + 0.6 * mu * mu) * (0.75 + 0.5 * VNoise(q.xz * 1.7 + vec2(q.y * 1.3 - uCamPos.w * 0.12, uCamPos.w * 0.05)));
    }
    sum += uPointColor[i].rgb * got * st * uAirK[k];
  }
  FragColor = vec4(SafeColor(sum * uStrength), 1.0);
}
)";
static const char* kLampAirAddFS = R"(
in vec2 vUV; out vec4 FragColor; uniform sampler2D uSrc;
void main() {
  vec2 t = 1.0 / vec2(textureSize(uSrc, 0)); vec3 s = vec3(0.0);
  for (int x = -1; x <= 1; ++x) for (int y = -1; y <= 1; ++y) s += texture(uSrc, vUV + vec2(x, y) * t * 1.3).rgb * (x == 0 ? 2.0 : 1.0) * (y == 0 ? 2.0 : 1.0);
  FragColor = vec4(s / 16.0, 1.0);
}
)";
static const char* kCopyFS = R"(
in vec2 vUV; out vec4 FragColor; uniform sampler2D uSrc;
void main() { FragColor = texture(uSrc, vUV); }
)";

} // namespace ember::shaders

namespace ember::shaders {
static const char* kParticleVS = R"(
layout(location=0) in vec2 aCorner;
layout(location=1) in vec4 iPosSize;
layout(location=2) in vec4 iColor;
layout(location=3) in float iRot;
layout(location=4) in vec4 iVel;
out vec2 vUV; out vec4 vColor; out vec3 vWorld;
uniform int uAdditive;
void main() {
  vec3 right = vec3(uView[0][0], uView[1][0], uView[2][0]);
  vec3 up = vec3(uView[0][1], uView[1][1], uView[2][1]);
  vec3 w;
  float size = iPosSize.w;
  vec4 col = iColor;
  if (uAdditive == 1) {
    // glowing sparks, embers and fireflies never shrink below ~2 pixels: far away they stay visible points
    float dist = max(-(uView * vec4(iPosSize.xyz, 1.0)).z, 0.05);
    float px = size * uProj[1][1] / dist * uScreen.y * 0.5;
    if (px > 0.0 && px < 1.8) { float k = 1.8 / px; size *= k; col.a /= sqrt(k); }
  }
  if (iVel.w > 0.0 && dot(iVel.xyz, iVel.xyz) > 0.01) {
    // streak: long axis along the motion as seen from the camera (rain, sparks)
    vec3 v = iVel.xyz;
    vec3 toCam = normalize(uCamPos.xyz - iPosSize.xyz);
    vec3 along = normalize(v - toCam * dot(v, toCam) + vec3(1e-5));
    vec3 side = normalize(cross(along, toCam));
    float len = size * (1.0 + iVel.w * length(v) * 1.5);
    w = iPosSize.xyz + side * aCorner.x * size + along * aCorner.y * len;
  } else {
    float c = cos(iRot), s = sin(iRot);
    vec2 k = vec2(aCorner.x * c - aCorner.y * s, aCorner.x * s + aCorner.y * c);
    w = iPosSize.xyz + (right * k.x + up * k.y) * size;
  }
  vUV = aCorner + 0.5; vColor = col; vWorld = w;
  gl_Position = uViewProj * vec4(w, 1.0);
}
)";
static const char* kParticleFS = R"(
in vec2 vUV; in vec4 vColor; in vec3 vWorld; out vec4 FragColor;
uniform sampler2D uTex, uSceneDepth; uniform int uAdditive, uLit;
float Lin(float d) { return uProj[3][2] / ((d * 2.0 - 1.0) + uProj[2][2]); }
void main() {
  vec4 t = texture(uTex, vUV);
  vec4 c = vec4(ToLinear(t.rgb * vColor.rgb), t.a * vColor.a);
  vec2 suv = gl_FragCoord.xy * uScreen.zw;
  float soft = clamp((Lin(texture(uSceneDepth, suv).r) - Lin(gl_FragCoord.z)) / 0.6, 0.0, 1.0);
  c.a *= soft;
  if (c.a < 0.003) discard;
  if (uLit == 1) {
    float sh = ShadowFactor(vWorld, vec3(0, 1, 0), -(uView * vec4(vWorld, 1.0)).z);
    c.rgb *= uAmbient.rgb * 1.2 + uSunColor.rgb * 0.45 * (0.3 + 0.7 * sh);
    c.rgb = ApplyFog(c.rgb, vWorld);
  }
  c.rgb = SafeColor(c.rgb);
  c.a = clamp(c.a, 0.0, 1.0);
  if (uAdditive == 1) FragColor = vec4(min(c.rgb * c.a * 4.0, vec3(40.0)), 0.0);
  else FragColor = c;
}
)";
} // namespace ember::shaders
