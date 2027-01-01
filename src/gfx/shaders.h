// All GLSL. kCommon is pasted in front of every scene shader.
#pragma once
namespace neo::shaders {

inline const char* kCommon = R"(#version 330 core
layout(std140) uniform Frame {
  mat4 uViewProj;
  mat4 uShadowVP;
  vec4 uSun;       // direction to the sun, time
  vec4 uRight;     // camera right, water level
  vec4 uUp;
  vec4 uBack;
  vec4 uLightPos[12];
  vec4 uLightCol[12];
  vec4 uMisc;      // light count, shadow texel, reveal count, 0
  vec4 uReveal[8]; // someone to keep in sight: position, radius
};
float hash(vec2 p) { p = fract(p * vec2(.1031, .1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x); }
float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3. - 2. * f);
  return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y); }
float bayer(vec2 p) { ivec2 i = ivec2(p) & 3; int m[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5); return (float(m[i.y * 4 + i.x]) + .5) / 16.; }
)";

inline const char* kLighting = R"(
uniform sampler2DShadow uShadow;       // the city, redrawn only when the view or the city changes
uniform sampler2DShadow uShadowMoving; // whatever moves, every frame
const vec3 kSunColor = vec3(1.02, .92, .76), kSky = vec3(.37, .43, .54), kBounce = vec3(.25, .23, .21);
float sunShadow(vec3 p, vec3 n) {
  vec4 s = uShadowVP * vec4(p + n * uMisc.y * 2.2 + uSun.xyz * .05, 1);
  vec3 c = s.xyz * .5 + .5;
  if (any(lessThan(c, vec3(0))) || any(greaterThan(c, vec3(1)))) return 1.;
  return min(texture(uShadow, c), texture(uShadowMoving, c));
}
vec3 lit(vec3 albedo, vec3 n, vec3 p, float ao) {
  float d = max(dot(n, uSun.xyz), 0.);
  vec3 l = kSunColor * d * (d > 0. ? sunShadow(p, n) : 0.) + mix(kBounce, kSky, n.y * .5 + .5) * (.35 + .65 * ao);
  for (int i = 0; i < int(uMisc.x); i++) {
    vec3 v = uLightPos[i].xyz - p;
    float q = max(1. - length(v) / uLightPos[i].w, 0.);
    l += uLightCol[i].rgb * q * q * (.35 + .65 * max(dot(n, normalize(v)), 0.));
  }
  return albedo * l;
}
)";

// ---- voxels: world chunks (one constant instance) and models (instanced) ----
inline const char* kVoxelVS = R"(
layout(location = 0) in uvec4 aPos;   // xyz, normal | ao
layout(location = 1) in uvec4 aMat;
layout(location = 2) in vec4 iRow0;   // instance matrix rows
layout(location = 3) in vec4 iRow1;
layout(location = 4) in vec4 iRow2;
layout(location = 5) in vec4 iTintA;
layout(location = 6) in vec4 iTintB;
layout(location = 7) in vec4 iParam;  // flash, emissive, 1 = world chunk, silhouette
uniform sampler2D uMaterials;         // row 0: colour, row 1: pattern
#ifndef SHADOW
out vec3 vPos; out vec3 vVox; flat out vec3 vN; flat out vec3 vLN; out float vAo; flat out vec3 vCol; flat out vec4 vPar; flat out int vPat;
#endif
const vec3 kN[6] = vec3[6](vec3(1,0,0), vec3(-1,0,0), vec3(0,1,0), vec3(0,-1,0), vec3(0,0,1), vec3(0,0,-1));
void main() {
  vec4 l = vec4(vec3(aPos.xyz), 1);
  vec3 p = vec3(dot(iRow0, l), dot(iRow1, l), dot(iRow2, l));
#ifdef SHADOW
  gl_Position = uShadowVP * vec4(p, 1);
#else
  vec3 n = kN[aPos.w & 7u];
  vLN = n;
  vN = normalize(vec3(dot(iRow0.xyz, n), dot(iRow1.xyz, n), dot(iRow2.xyz, n)));
  vAo = float((aPos.w >> 3) & 3u) / 3.;
  vec4 c = texelFetch(uMaterials, ivec2(int(aMat.x), 0), 0);
  vec4 q = texelFetch(uMaterials, ivec2(int(aMat.x), 1), 0);
  vPat = int(q.r * 255. + .5);
  int tint = int(q.g * 255. + .5);
  vCol = tint == 1 ? iTintA.rgb : tint == 2 ? iTintB.rgb : c.rgb;
  vPos = p;
  vVox = iParam.z > .5 ? p * 4. : l.xyz;
  vPar = iParam;
  gl_Position = uViewProj * vec4(p, 1);
#endif
}
)";

inline const char* kVoxelFS = R"(
in vec3 vPos; in vec3 vVox; flat in vec3 vN; flat in vec3 vLN; in float vAo; flat in vec3 vCol; flat in vec4 vPar; flat in int vPat;
out vec4 oCol;
void main() {
  // Cut a dithered hole in any building that stands between the camera and someone who matters.
  if (vPar.z > .5) for (int i = 0; i < int(uMisc.z); i++) {
    vec3 d = vPos - uReveal[i].xyz;
    if (d.y < .25 || dot(d, uBack.xyz) < .6) continue;
    float r = length(vec2(dot(d, uRight.xyz), dot(d, uUp.xyz) * .9)) / uReveal[i].w;
    if (r < .75 + .5 * bayer(gl_FragCoord.xy)) discard;
  }
  vec3 an = abs(vLN);
  vec3 v = vVox - vLN * .5;   // inside the voxel that owns this face
  vec2 uv = an.x > .5 ? v.zy : an.y > .5 ? v.xz : v.xy;
  vec2 cell = floor(uv);
  vec3 c = vCol, n = vN;
  float glow = 0.;
  float big = noise(uv * .09 + an.xy * 7.);
  if (vPat == 1) {                       // brick: two voxels long, offset rows, mortar
    float row = floor(uv.y * 2.), o = mod(row, 2.) * .5;
    vec2 b = vec2(uv.x * .5 + o, uv.y * 2.);
    c *= .84 + .3 * hash(floor(b) + 3.);
    vec2 f = fract(b);
    if (f.x < .1 || f.y < .18) c = mix(c, vec3(.62, .58, .52), .35);
  } else if (vPat == 2) {                // planks
    float row = an.y > .5 ? cell.x : cell.y;
    c *= .9 + .16 * hash(vec2(row, floor(uv.x / 9. + hash(vec2(row, 1.)) * 4.)));
    if (an.y < .5 && fract(uv.y) < .2) c *= .8;
  } else if (vPat == 3) {                // clay tiles
    n = normalize(vN + vec3(0, 1.1, 0));
    float col = an.x > .5 ? v.z : v.z;
    c *= .78 + .34 * abs(fract(col * .5) - .5) * 2.;
    c *= .9 + .2 * hash(vec2(floor(col * .5), floor(v.y)));
    if (an.y < .5) c *= .86;
  } else if (vPat == 4) {                // shingles
    n = normalize(vN + vec3(0, 1.1, 0));
    c *= .82 + .36 * hash(vec2(floor(v.z * .5 + floor(v.y) * .5), floor(v.y)));
    if (an.y < .5) c *= .74;
  } else if (vPat == 5) {                // concrete and stucco
    c *= .9 + .2 * big;
    c *= .97 + .06 * hash(cell);
    if (an.y < .5 && vPar.z > .5) c *= 1. - .16 * smoothstep(.55, .9, noise(vec2(uv.x * .5, uv.y * .07)));   // streaks
  } else if (vPat == 6) {                // glass
    vec2 w = floor(uv / 6.);
    float g = .55 + .45 * hash(w + 9.);
    vec3 sky = mix(vec3(.16, .22, .28), vec3(.58, .70, .78), fract(uv.y / 12. + hash(w) * .5));
    c = mix(c, sky, .55) * g;
    float streak = fract((uv.x + uv.y) / 11. + uRight.x * .7 + hash(w));
    if (streak > .86) c += .16;
    if (vCol.r > vCol.b) { c = vCol * (.8 + .2 * g); glow = .25; }
  } else if (vPat == 7) { c *= .92 + .1 * hash(vec2(cell.y, 2.)); c += .05 * step(.93, hash(cell)); }
  else if (vPat == 8) { c *= .68 + .5 * hash(cell + floor(v.z) * 3.1); n = normalize(vN + vec3(0, .8, 0)); }
  else if (vPat == 9) glow = 1.;
  glow = max(glow, vPar.y);
  vec3 r = lit(c, n, vPos, vAo * vAo);
  r = mix(r, c * 1.25, glow);
  r = mix(r, vec3(1), vPar.x);
  oCol = vec4(r, glow);
}
)";

// ---- ground ----
inline const char* kTerrainVS = R"(
layout(location = 0) in float aH;
uniform vec4 uGrid;   // vertices per side, metres per step
#ifndef SHADOW
out vec3 vPos;
#endif
void main() {
  int n = int(uGrid.x);
  vec3 p = vec3(float(gl_VertexID % n) * uGrid.y, aH, float(gl_VertexID / n) * uGrid.y);
#ifdef SHADOW
  gl_Position = uShadowVP * vec4(p, 1);
#else
  vPos = p;
  gl_Position = uViewProj * vec4(p, 1);
#endif
}
)";

inline const char* kTerrainFS = R"(
in vec3 vPos;
out vec4 oCol;
uniform sampler2D uGround;   // ground type per 0.125 m
uniform sampler2D uHeight;
uniform vec4 uGrid;
float hAt(vec2 p) { return textureLod(uHeight, (p / uGrid.y + .5) / uGrid.x, 0.).r; }
void main() {
  vec2 t = floor(vPos.xz * 8.);
  int g = int(texelFetch(uGround, ivec2(t), 0).r * 255. + .5);
  vec2 q = vPos.xz;
  vec3 n = normalize(vec3(hAt(q - vec2(.5, 0)) - hAt(q + vec2(.5, 0)), 1., hAt(q - vec2(0, .5)) - hAt(q + vec2(0, .5))));
  float fine = hash(t), mid = noise(q * 1.3), big = noise(q * .16);
  vec3 c;
  if (g <= 1) {
    c = g == 0 ? vec3(.31, .37, .19) : vec3(.44, .42, .27);
    c *= .78 + .30 * big + .14 * mid;
    float blade = hash(floor(q * vec2(8., 3.)));       // tufts
    if (blade > .90) c *= 1.28; else if (blade < .10) c *= .80;
    if (hash(floor(q * 4.) + 5.) > .995) c = vec3(.82, .76, .46);
  } else if (g == 2) c = vec3(.49, .38, .25) * (.84 + .2 * mid + .12 * fine);
  else if (g == 3) c = vec3(.77, .68, .47) * (.9 + .1 * mid + .07 * fine);
  else if (g == 4) {                                    // bedrock: beds, blocks and cracks
    float bed = hash(vec2(floor(vPos.y * 1.1 + noise(q * .25) * 2.), 7.)), crack = abs(noise(q * .8 + noise(q * 1.9)) - .5);
    c = mix(vec3(.43, .42, .41), vec3(.54, .51, .46), bed) * (.72 + .3 * mid + .14 * fine);
    if (crack < .03) c *= .66;
  }
  else if (g == 5) {
    c = vec3(.285, .288, .30) * (.88 + .2 * big + .1 * fine);
    float crack = abs(noise(q * .55 + noise(q * 1.7) * 1.2) - .5);
    if (crack < .012) c *= .72;
    if (noise(q * .31 + 40.) > .8) c *= .86;            // patched tarmac
  } else if (g == 6) {
    c = vec3(.66, .64, .59) * (.9 + .12 * big + .05 * fine);
    vec2 f = fract(q / 1.5);
    if (min(f.x, f.y) < .07) c *= .82;
  } else if (g == 7) c = vec3(.80, .79, .74) * (.82 + .2 * mid);
  else if (g == 8) c = vec3(.80, .58, .16) * (.82 + .2 * mid);
  else if (g == 9) {
    vec2 k = floor(q);
    c = mix(vec3(.63, .59, .52), vec3(.55, .50, .44), mod(k.x + k.y, 2.)) * (.92 + .1 * hash(k) + .04 * fine);
  } else if (g == 10) c = vec3(.55, .54, .51) * (.84 + .22 * big + .07 * fine);
  else if (g == 11) c = vec3(.145, .13, .12) * (.7 + .7 * mid + .25 * fine);
  else if (g == 12) {                                   // deep grass
    c = vec3(.25, .37, .13) * (.74 + .36 * big + .16 * mid);
    float blade = hash(floor(q * vec2(8., 3.)));
    if (blade > .88) c *= 1.32; else if (blade < .12) c *= .76;
    float flower = hash(floor(q * 4.) + 5.);
    if (flower > .994 && big > .5) c = flower > .997 ? vec3(.86, .80, .86) : vec3(.88, .66, .20);
  } else if (g == 13) c = mix(vec3(.30, .23, .13), vec3(.24, .27, .12), smoothstep(.4, .7, mid)) * (.78 + .5 * fine);   // needles and moss
  else if (g == 14) c = vec3(.72, .77, .85) * (.90 + .10 * big + .03 * fine);
  else if (g == 15) {                                   // dunes, combed by the wind
    float comb = sin((q.x * .8 + q.y * .6) * 5.5 + noise(q * .35) * 7.);
    c = vec3(.86, .62, .36) * (.90 + .13 * big + .05 * comb * smoothstep(.86, .97, n.y) + .05 * fine);
  } else if (g == 16) {                                 // red rock in beds
    float bed = hash(vec2(floor(vPos.y * 1.6 + noise(q * .2) * 1.5), 3.));
    c = mix(vec3(.58, .27, .17), vec3(.80, .52, .31), bed) * (.78 + .26 * mid + .1 * fine);
  } else c = vec3(.44, .43, .40) * (.72 + .34 * hash(floor(q * 3.)) + .2 * fine);                                          // scree
  float below = uRight.w - vPos.y;
  if (below > -.25) c *= .72;
  oCol = vec4(lit(c, n, vPos, 1.), 0.);
}
)";

// ---- people ----
inline const char* kBodyVS = R"(
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aNrm;    // xyz normal
layout(location = 2) in uvec4 aBone;  // bone0, bone1, weight0, along
layout(location = 3) in uint aPart;
uniform samplerBuffer uUnits;
uniform int uFirst;
uniform float uHeightScale;
const int kStride = 60;
#ifndef SHADOW
out vec3 vPos; out vec3 vN; out vec3 vRest; out float vAlong; flat out int vPart; flat out int vUnit;
#endif
void main() {
  int u = (uFirst + gl_InstanceID) * kStride;
  float w = float(aBone.z) / 255.;
  int a = u + int(aBone.x) * 3, b = u + int(aBone.y) * 3;
  vec4 r0 = texelFetch(uUnits, a) * w + texelFetch(uUnits, b) * (1. - w);
  vec4 r1 = texelFetch(uUnits, a + 1) * w + texelFetch(uUnits, b + 1) * (1. - w);
  vec4 r2 = texelFetch(uUnits, a + 2) * w + texelFetch(uUnits, b + 2) * (1. - w);
  vec4 l = vec4(aPos, 1);
  vec3 p = vec3(dot(r0, l), dot(r1, l), dot(r2, l));
#ifdef SHADOW
  gl_Position = uShadowVP * vec4(p, 1);
#else
  vPos = p;
  vN = vec3(dot(r0.xyz, aNrm.xyz), dot(r1.xyz, aNrm.xyz), dot(r2.xyz, aNrm.xyz));
  vRest = aPos * uHeightScale;       // 0..1 up the body
  vAlong = float(aBone.w) / 255.;
  vPart = int(aPart);
  vUnit = u + 48;
  gl_Position = uViewProj * vec4(p, 1);
#endif
}
)";
inline const char* kBodyFS = R"(
in vec3 vPos; in vec3 vN; in vec3 vRest; in float vAlong; flat in int vPart; flat in int vUnit;
out vec4 oCol;
uniform samplerBuffer uUnits;
uniform int uSilhouette;
vec3 col(int i) { return texelFetch(uUnits, vUnit + i).rgb; }
void main() {
  vec4 style = texelFetch(uUnits, vUnit + 8);   // mask, emblem, pattern, trunks
  vec4 cut = texelFetch(uUnits, vUnit + 9);     // sleeves, glove start, boot start, flash
  vec4 glow = texelFetch(uUnits, vUnit + 10);
  vec4 sil = texelFetch(uUnits, vUnit + 11);
  float fade = texelFetch(uUnits, vUnit + 0).a;
  if (uSilhouette == 1) {
    if (sil.a < .01 || mod(gl_FragCoord.x + gl_FragCoord.y, 2.) < 1.) discard;
    oCol = vec4(sil.rgb, 0.); return;
  }
  if (fade > bayer(gl_FragCoord.xy)) discard;
  vec3 skin = col(0), hair = col(1), torso = col(2), legs = col(3), gloves = col(4), boots = col(5), accent = col(6), mask = col(7);
  vec3 c; float shine = 0.;
  float x = abs(vRest.x);
  bool front = vRest.z > .0;
  if (vPart == 1) {                         // head: along runs chin to crown
    c = skin;
    bool hairline = vAlong > (front ? .80 : .30);
    if (hairline) c = hair;
    if (front && abs(vAlong - .52) < .07 && x > .006 && x < .026) c = vec3(.08);
    int m = int(style.x);
    if (m == 1 && abs(vAlong - .53) < .13) c = (front && x > .006 && x < .026 && abs(vAlong - .52) < .055) ? vec3(.95) : mask;
    if (m == 2 && !(front && vAlong < .42)) c = (front && x > .006 && x < .028 && abs(vAlong - .52) < .06) ? vec3(.95) : mask;
    if (m == 3) { c = mask; shine = .25; if (front && abs(vAlong - .54) < .10) c = accent; }
  } else if (vPart == 2) {                  // arm: shoulder to fingertip
    c = vAlong < cut.x ? torso : skin;
    if (int(style.z) == 1) c = mix(c, legs, step(.0, vAlong) * step(vAlong, cut.x) * .999);
    if (vAlong > cut.y) c = gloves;
    if (vAlong > cut.y && vAlong < cut.y + .05) c = accent;
  } else if (vPart == 3) {                  // leg: hip to toe
    c = legs;
    if (style.w > .5 && vAlong < .16) c = accent;
    if (vAlong > cut.z) c = boots;
    if (vAlong > cut.z && vAlong < cut.z + .035) c = accent;
  } else {                                  // torso: along runs hips to neck
    c = torso;
    int p = int(style.z);
    if (p == 1 && x > .058) c = legs;
    if (p == 2 && x < .022) c = accent;
    if (p == 3 && vRest.x + (vAlong - .5) * .25 > 0.) c = legs;
    if (p == 4) { if (vAlong > .55) c = accent; shine = .2; if (abs(fract(vAlong * 5.) - .5) < .07) c *= .6; }
    if (style.w > .5 && vAlong < .16) c = accent;
    if (vAlong < .16) { if (style.w < .5) c = legs; }
    if (abs(vAlong - .19) < .035) c = accent * .9;  // belt
    int e = int(style.y);
    vec2 q = vec2(vRest.x, (vAlong - .70) * .30) / .042;
    if (front && e > 0) {
      bool on = e == 1 ? length(q) < 1. : e == 2 ? abs(q.y + .7 - abs(q.x) * 1.2) < .42 && abs(q.x) < 1.3 :
                e == 3 ? abs(q.x + (q.y > 0. ? -.35 : .35) + q.y * .55) < .38 && abs(q.y) < 1.2 :
                         length(q) < .55 + .5 * abs(cos(atan(q.y, q.x) * 2.5 + .785));
      if (on) c = accent;
    }
  }
  vec3 n = normalize(vN);
  vec3 r = lit(c * 1.08, n, vPos, 1.);
  float rim = pow(1. - max(dot(n, uBack.xyz), 0.), 3.);    // lifts figures off the street
  r += (c * .35 + .06) * rim;
  r += shine * pow(max(dot(reflect(-uSun.xyz, n), uBack.xyz), 0.), 8.);
  r = mix(r, glow.rgb * 1.3, glow.a * (.25 + .75 * rim));
  r = mix(r, vec3(1), cut.w);
  oCol = vec4(r, glow.a * .8);
}
)";

// ---- plain coloured triangles: capes, ground overlays, beams ----
inline const char* kFlatVS = R"(
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aCol;
out vec3 vPos; out vec4 vCol;
void main() {
  vPos = aPos; vCol = aCol;
#ifdef SHADOW
  gl_Position = uShadowVP * vec4(aPos, 1);
#else
  gl_Position = uViewProj * vec4(aPos, 1);
#endif
}
)";
inline const char* kFlatFS = R"(
in vec3 vPos; in vec4 vCol;
out vec4 oCol;
uniform int uLit;
void main() {
  if (uLit == 1) {
    vec3 n = normalize(cross(dFdx(vPos), dFdy(vPos)));
    if (dot(n, uBack.xyz) < 0.) n = -n;
    oCol = vec4(lit(vCol.rgb, n, vPos, 1.), 0.);
  } else if (uLit == 2) oCol = vec4(vCol.rgb * vCol.a, vCol.a);
  else oCol = vCol;
}
)";

// Particles. Particle::soft picks the family and, in steps of .02, the sprite within it. The list
// with names is kStyles in client/effects.cpp.
//   0 + n/50  solid cubes:  0 cube, 1 shard, 2 flake, 3 spike, 4 slab
//   1 + n/50  see-through:  0 smoke, 1 fireball, 2 flame, 3 bubble, 4 icon, 5 drop, 6 wisp;
//                           flat on the ground: 12 scorch, 13 ice, 14 water, 15 oil, 16 goo, 17 cracks, 18 vines, 19 void
//   2 + n/50  additive:     0 glow, 1 streak, 2 star, 3 dome, 4 ring, 5 orb, 6 icon, 7 aurora;
//                           flat on the ground: 12 light, 13 arcs, 14 rune circle, 15 swirl, 16 hexagons, 17 ripples, 18 lava
// Ground sprites draw their pattern from the world position, so neighbouring ones join without seams.
inline const char* kParticleVS = R"(
layout(location = 0) in vec4 iPos;    // xyz, size
layout(location = 1) in vec4 iCol;
layout(location = 2) in vec2 iKind;   // spin, soft
out vec3 vPos; out vec2 vUv; flat out vec3 vN; flat out vec4 vCol; flat out vec2 vKind; flat out int vStyle;
const vec3 kN[6] = vec3[6](vec3(1,0,0), vec3(-1,0,0), vec3(0,1,0), vec3(0,-1,0), vec3(0,0,1), vec3(0,0,-1));
void main() {
  int corner = int[6](0, 1, 2, 0, 2, 3)[gl_VertexID % 6];
  vec2 c = vec2(corner == 1 || corner == 2, corner >= 2) * 2. - 1.;
  vec3 p;
  vStyle = int(fract(iKind.y) * 50. + .5);
  if (iKind.y > .5) {
    vec2 q = c * iPos.w;
    bool glow = iKind.y > 1.5;
    if (vStyle >= 12) {
      // Flat on the ground. The view is parallel, so nudging towards the camera changes depth and nothing else.
      p = iPos.xyz + vec3(q.x, 0, q.y) + uBack.xyz * (.1 + .12 * min(iPos.w, 1.5));
    } else {
      if (glow ? vStyle == 1 : vStyle == 5) {          // long and thin, along the spin angle
        q.y *= glow ? .13 : .24;
        float s = sin(iKind.x), k = cos(iKind.x);
        q = vec2(q.x * k - q.y * s, q.x * s + q.y * k);
      } else if (!glow && vStyle == 2) q = vec2(q.x * .62, q.y + iPos.w * .6);  // flames stand on their position
      // Forward by about its own size, or the street would slice off the lower half.
      p = iPos.xyz + uRight.xyz * q.x + uUp.xyz * q.y + uBack.xyz * min(iPos.w, glow && vStyle != 3 ? 12. : 6.);
    }
    if (gl_VertexID >= 6) p = vec3(0, -1e5, 0);
    vN = vec3(0, 1, 0);
  } else {
    vec3 n = kN[gl_VertexID / 6];
    vec3 a = abs(n.y) > .5 ? vec3(1, 0, 0) : vec3(0, 1, 0), b = cross(n, a);
    vec3 q = (n + b * c.x + a * c.y) * .5;
    float s = sin(iKind.x), k = cos(iKind.x);
    if (vStyle >= 3) {                                  // rooted in the ground, leaning a little
      bool spike = vStyle == 3;
      float h = q.y + .5;
      q.xz *= spike ? .34 * (1. - .88 * h) : .8;
      q.y = h * (spike ? 1.5 : .55);
      q.x += h * (spike ? .5 : .15);
      if (!spike) q.y += q.x * .5;
      p = iPos.xyz + vec3(q.x * k + q.z * s, q.y, q.z * k - q.x * s) * iPos.w;
      n = spike && abs(n.y) < .5 ? normalize(n + vec3(0, .35, 0)) : n;
      vN = vec3(n.x * k + n.z * s, n.y, n.z * k - n.x * s);
    } else {
      if (vStyle == 1) q *= vec3(.4, 1.9, .4);
      if (vStyle == 2) q *= vec3(1.25, .18, .9);
      mat3 m = mat3(k, 0, -s, 0, 1, 0, s, 0, k) * mat3(1, 0, 0, 0, k, s, 0, -s, k);
      p = iPos.xyz + m * q * iPos.w;
      vN = m * n;
    }
  }
  vPos = p; vUv = c; vCol = iCol; vKind = iKind;
  gl_Position = uViewProj * vec4(p, 1);
}
)";
inline const char* kParticleFS = R"(
in vec3 vPos; in vec2 vUv; flat in vec3 vN; flat in vec4 vCol; flat in vec2 vKind; flat in int vStyle;
out vec4 oCol;
// 8 by 8 icons, top row first: skull, note, heart, plus, question, snooze, eye, bolt, clover, gear, exclamation, spiral, chain, shield, arrow up, arrow down
const uint kIcon[32] = uint[32](
  0x3C7EDBDBu, 0x7E3C283Cu, 0x1F111111u, 0x77F76600u, 0x66FFFFFFu, 0x7E3C1800u, 0x3C3CFFFFu, 0xFFFF3C3Cu,
  0x3C66060Cu, 0x18001818u, 0xF8102047u, 0xF9020700u, 0x003C7EDBu, 0xDB7E3C00u, 0x0E1C387Eu, 0x1C383060u,
  0x66FFFF7Eu, 0xFFFF6A08u, 0x187E7EE7u, 0xE77E7E18u, 0x18181818u, 0x18001818u, 0x3C4299A5u, 0xAD91423Cu,
  0x70888E71u, 0x11110E00u, 0xFFFFFFFFu, 0x7E7E3C18u, 0x183C7EFFu, 0x3C3C3C3Cu, 0x3C3C3C3Cu, 0xFF7E3C18u);
bool icon(int i, vec2 uv) {
  ivec2 p = ivec2(floor((uv * .5 + .5) * 8.));
  if (p.x < 0 || p.y < 0 || p.x > 7 || p.y > 7) return false;
  int row = 7 - p.y;
  uint w = kIcon[(i & 15) * 2 + (row >> 2)];
  return ((w >> uint((3 - (row & 3)) * 8 + 7 - p.x)) & 1u) == 1u;
}
// Distance to the nearest cell wall, for cracks, webs and ice.
float cells(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  float a = 9., b = 9.;
  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
    vec2 o = vec2(x, y), h = vec2(hash(i + o), hash(i + o + 37.));
    float d = length(o + h - f);
    if (d < a) { b = a; a = d; } else b = min(b, d);
  }
  return b - a;
}
float hexWall(vec2 p) {
  p = abs(mod(p + vec2(0, 0), vec2(1., 1.732)) - vec2(.5, .866));
  vec2 q = vec2(.5, .866) - p;
  float a = max(p.x, dot(p, vec2(.5, .866))), b = max(q.x, dot(q, vec2(.5, .866)));
  return .5 - min(a, b);
}
vec3 lamps(vec3 c, float k) {
  for (int i = 0; i < int(uMisc.x); i++) { float q = max(1. - length(uLightPos[i].xyz - vPos) / (uLightPos[i].w * 1.3), 0.); c += uLightCol[i].rgb * q * q * k; }
  return c;
}
void main() {
  if (vKind.y < .5) { oCol = vec4(lit(vCol.rgb, vN, vPos, 1.), 1.); return; }
  float r = length(vUv), t = uSun.w, al = vCol.a;
  vec3 c = vCol.rgb;
  bool add = vKind.y > 1.5;
  if (vStyle >= 12) {                       // ground
    vec2 g = floor(vPos.xz * 8.) / 8.;      // the same pixels the street is painted with
    float n = noise(g * 1.1 + 9.) * .6 + noise(g * 3.1) * .4;
    float edge = (1. - r) * 1.5 + (n - .5) * .9 - (1. - al) * 1.5;   // fading eats in from the rim
    if (add && vStyle >= 14 && vStyle != 16 && vStyle != 18) {       // one sprite is the whole figure
      if (r > 1.) discard;
      float ang = atan(vUv.y, vUv.x) + vKind.x, a = 0.;
      if (vStyle == 14) {
        a = step(abs(r - .95), .025) + step(abs(r - .74), .018) + step(abs(r - .40), .015);
        float s = ang * 8. / 3.14159;
        if (r > .78 && r < .90) a += step(.45, hash(vec2(floor(s * 2.), floor(r * 24.))));
        float k = mod(ang, 2.0944) - 1.0472;
        if (abs(r * cos(k) - .37) < .016 && r < .74) a += 1.;
        k = mod(ang + 1.0472, 2.0944) - 1.0472;
        if (abs(r * cos(k) - .37) < .016 && r < .74) a += 1.;
        a = min(a, 1.) + .10;
      } else if (vStyle == 15) {
        float s = sin(ang * 3. + 7. * log(r + .05) + t * 9.);
        a = smoothstep(.1, .9, s) * smoothstep(1., .55, r) * smoothstep(.02, .2, r);
      } else a = smoothstep(.55, 1., sin(r * 22. - t * 14.)) * (1. - r);
      oCol = vec4(c * a * al, a * al); return;
    }
    if (edge < 0.) discard;
    if (add) {
      float a = 0.;
      if (vStyle == 12) a = min(edge, 1.) * (.45 + .4 * noise(g * 1.3 + vec2(t * 1.7, -t * 1.1)));
      else if (vStyle == 13) { float w = cells(g * .9 + vec2(floor(t * 14.) * 3.7, 0)); a = step(w, .05) * step(.45, noise(g * .7 + floor(t * 10.))) + .07; }
      else if (vStyle == 16) a = step(hexWall(g * 1.1), .07) * (.5 + .5 * noise(g * .5 + t * 2.)) + .06;
      else { float w = cells(g * .8); a = smoothstep(.16, .03, w) * (.7 + .3 * sin(t * 3. + n * 9.)); }
      a *= al;
      oCol = vec4(c * a, a); return;
    }
    float a = .92;
    vec3 up = vec3(0, 1, 0);
    if (vStyle == 12) { a = clamp(edge * 1.6, 0., 1.) * (.45 + .45 * n); }
    else if (vStyle == 13) { float w = cells(g * .75); c *= .80 + .3 * n; c = mix(c, vec3(1), w < .05 ? .7 : step(.86, noise(g * 2.3 + uRight.xz)) * .5); a = edge < .12 ? .95 : .72; if (edge < .12) c = vec3(.92, .97, 1.); }
    else if (vStyle == 14) { float w = noise(g * 1.5 + t * .8) * noise(g * 2.3 - t * .7); c += step(.38, w) * .22; if (edge < .1) c += .2; a = .66; }
    else if (vStyle == 15) { float s = noise(g * .9 + t * .05) * 3.; vec3 film = .5 + .5 * cos(6.283 * (s + vec3(0, .33, .67))); c = mix(c, film, .22 * step(.5, fract(s * 1.5))); a = .9; }
    else if (vStyle == 16) { float w = noise(g * 1.7 + vec2(0, t * .25)); c *= w > .62 ? 1.45 : .8 + .3 * n; if (edge < .1) c *= .65; }
    else if (vStyle == 17) { float w = cells(g * .5 + n * .35); if (w > .09 * edge || noise(g * .45 + 5.) < .36) discard; a = .8; }
    else if (vStyle == 18) { float w = abs(noise(g * .8) - .5), v = abs(noise(g * .8 + 31.) - .5); float m = min(w, v); if (m > .055) discard; c *= m < .02 ? 1.35 : .75; if (hash(g * 8.) > .93) c *= 1.5; a = 1.; }
    else { c *= .6 + .4 * n; a = clamp(edge * 2., 0., 1.) * .88; }
    oCol = vec4(vStyle == 12 || vStyle == 19 ? c : min(lit(c * .6, up, vPos, 1.), c * 1.15 + .1), a); return;
  }
  if (add) {
    float a;
    if (vStyle == 1) { a = smoothstep(-1., .7, vUv.x) * (1. - smoothstep(.8, 1., vUv.x)) * smoothstep(1., .3, abs(vUv.y)); c = mix(c, vec3(1), step(.55, a) * .6); }
    else if (vStyle == 2) { float s = sin(vKind.x), k = cos(vKind.x); vec2 q = abs(vec2(vUv.x * k - vUv.y * s, vUv.x * s + vUv.y * k)); float w = sqrt(q.x) + sqrt(q.y); a = smoothstep(1., .82, w) + smoothstep(.45, 0., r) * .6; c = mix(c, vec3(1), smoothstep(.75, .4, w)); }
    else if (vStyle == 3) { if (r > 1.) discard; float z = sqrt(1. - r * r); vec2 h = vUv / (.45 + z) * 3.; a = pow(r, 5.) * .9 + step(hexWall(h + vKind.x), .05) * .28 * (.4 + .6 * noise(h * .6 + t * 3.)) + .05; }
    else if (vStyle == 4) { float w = abs(r - .86); a = smoothstep(.10, .02, w) * (.7 + .3 * noise(vUv * 3. + vKind.x)); }
    else if (vStyle == 5) { a = smoothstep(1., .9, r) * (.55 + .2 * vUv.y); if (r < .62) { c = mix(c, vec3(1), .75); a = 1.; } }
    else if (vStyle == 6) { if (!icon(int(vKind.x), vUv)) discard; a = 1.; }
    else if (vStyle == 7) { float n = noise(vec2(vUv.x * 2.4 + vKind.x * 7., vUv.y * .5 - t * 1.3)); a = smoothstep(1., .2, abs(vUv.x) + (n - .5)) * smoothstep(1., .1, abs(vUv.y)) * n * 1.3; }
    else { float n = noise(vUv * 2.2 + vKind.x * 13.) * .6 + noise(vUv * 5. - vKind.x * 7.) * .4; a = smoothstep(1., .35, r + (n - .5) * .9); }
    a *= al;
    if (a < .02) discard;
    oCol = vec4(c * a, a); return;
  }
  if (vStyle == 2) {                        // a tongue of flame, licking upwards
    float y = vUv.y * .5 + .5, n = noise(vec2(vUv.x * 1.6 + vKind.x * 11., y * 2.6 - t * 5.)), m = noise(vec2(vUv.x * 3.5, y * 5. - t * 8. + vKind.x * 5.));
    float w = (1. - y) * sqrt(clamp(y * 3.2, 0., 1.)) * 1.05, d = abs(vUv.x + (n - .5) * 1.3 * y) - w * (.55 + .75 * m) + (1. - al) * .55;
    if (d > 0.) discard;
    float hot = clamp(-d * 2.1 + (.4 - y) * .5, 0., 1.);
    vec3 k = mix(c * vec3(.85, .55, .5), c, smoothstep(.05, .2, hot));
    k = mix(k, c * 1.25 + vec3(.12, .16, .04), smoothstep(.3, .55, hot));
    oCol = vec4(mix(k, vec3(1, .95, .75), smoothstep(.72, 1., hot)), .94); return;
  }
  if (vStyle == 3) { if (r > 1.) discard; bool rim = r > .72 || length(vUv - vec2(-.32, .36)) < .2; oCol = vec4(rim ? mix(c, vec3(1), .5) : c, (rim ? .9 : .22) * al); return; }
  if (vStyle == 4) {
    bool on = icon(int(vKind.x), vUv * 1.25);
    if (!on) { vec2 e = vec2(.25, 0); if (!(icon(int(vKind.x), (vUv + e) * 1.25) || icon(int(vKind.x), (vUv - e) * 1.25) || icon(int(vKind.x), (vUv + e.yx) * 1.25) || icon(int(vKind.x), (vUv - e.yx) * 1.25))) discard; c *= .12; }
    oCol = vec4(c, al); return;
  }
  if (vStyle == 5) { if (r > 1.) discard; oCol = vec4(lamps(c * (.85 + .4 * step(.1, vUv.y)), .4), al); return; }
  float n = noise(vUv * 2.2 + vKind.x * 13.) * .6 + noise(vUv * 5. - vKind.x * 7.) * .4;
  if (vStyle == 1) {                        // burning gas: white-hot where it is thick, sooty at the rim
    float d = 1. - r + (n - .5) * 1.15;
    if (d < .12) discard;
    float h = clamp(d * 1.25, 0., 1.) * al;
    vec3 k = mix(c * .34, c, smoothstep(.12, .42, h));
    k = mix(k, mix(c, vec3(1, .97, .82), .8), smoothstep(.5, .82, h));
    oCol = vec4(k, smoothstep(0., .5, al) * smoothstep(.12, .34, d)); return;
  }
  if (vStyle == 6) n = noise(vec2(vUv.x * 3. + sin(vUv.y * 3. + t * 2. + vKind.x) * .8, vUv.y * 1.2 - t) + vKind.x * 5.) * 1.15 - .08;
  float a = smoothstep(1., .35, r + (n - .5) * .9) * al;
  if (a < .02) discard;
  oCol = vec4(vStyle == 6 ? c * (.7 + .6 * n) : lamps(c * (.72 + .5 * (vUv.y * .35 + .5) + (n - .5) * .35), .5), a);
}
)";

// ---- full-screen passes ----
inline const char* kScreenVS = R"(#version 330 core
out vec2 vUv;
void main() { vUv = vec2(gl_VertexID == 1 ? 2. : 0., gl_VertexID == 2 ? 2. : 0.); gl_Position = vec4(vUv * 2. - 1., 0, 1); }
)";
inline const char* kBloomFS = R"(#version 330 core
in vec2 vUv; out vec4 oCol;
uniform sampler2D uTex; uniform vec2 uStep; uniform int uFirst;
vec3 s(vec2 o) { vec4 c = texture(uTex, vUv + o * uStep); return uFirst == 1 ? c.rgb * clamp(c.a, 0., 1.) + max(c.rgb - .97, 0.) : c.rgb; }
void main() { oCol = vec4(s(vec2(0)) * .28 + (s(vec2(1.3)) + s(vec2(-1.3))) * .24 + (s(vec2(3.1)) + s(vec2(-3.1))) * .12, 1); }
)";
inline const char* kResolveFS = R"(#version 330 core
in vec2 vUv; out vec4 oCol;
uniform sampler2D uTex, uDepth, uBloom; uniform vec4 uFlash; uniform float uDepthRange;
float z(ivec2 p) { return texelFetch(uDepth, p, 0).r * uDepthRange; }
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy);
  vec3 c = texelFetch(uTex, p, 0).rgb;
  // Darken pixels that sit just behind a nearer edge, so small figures and roofs read clearly.
  float d = z(p);
  float e = max(max(d - z(p + ivec2(1, 0)), d - z(p - ivec2(1, 0))), max(d - z(p + ivec2(0, 1)), d - z(p - ivec2(0, 1))));
  c *= 1. - .30 * smoothstep(.5, 1.6, e);
  c = min(c + texture(uBloom, vUv).rgb * .95, 1.);           // the contrast curve below turns back on itself above 1
  c = mix(c, c * c * (3. - 2. * c), .28);                     // contrast
  c = mix(vec3(dot(c, vec3(.3, .59, .11))), c, 1.02);         // a little more colour
  vec2 v = vUv - .5; c *= 1. - dot(v, v) * .38;
  oCol = vec4(mix(c, uFlash.rgb, uFlash.a), 1);
}
)";

inline const char* kUiVS = R"(#version 330 core
layout(location = 0) in vec2 aPos; layout(location = 1) in vec2 aUv; layout(location = 2) in vec4 aCol;
uniform vec2 uScreen; out vec2 vUv; out vec4 vCol;
void main() { vUv = aUv; vCol = aCol; gl_Position = vec4(aPos.x / uScreen.x * 2. - 1., 1. - aPos.y / uScreen.y * 2., 0, 1); }
)";
inline const char* kUiFS = R"(#version 330 core
in vec2 vUv; in vec4 vCol; out vec4 oCol; uniform sampler2D uTex;
void main() { oCol = texture(uTex, vUv) * vCol; }
)";

}  // namespace neo::shaders
