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
  vec4 uSunCol;    // the light of the place, see Daylight in renderer.h
  vec4 uSkyCol;
  vec4 uBounceCol;
  vec4 uWaterCol;
};
float hash(vec2 p) { p = fract(p * vec2(.1031, .1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x); }
float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3. - 2. * f);
  return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y); }
float bayer(vec2 p) { ivec2 i = ivec2(p) & 3; int m[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5); return (float(m[i.y * 4 + i.x]) + .5) / 16.; }
)";

inline const char* kLighting = R"(
uniform sampler2DShadow uShadow;       // the city, redrawn only when the view or the city changes
uniform sampler2DShadow uShadowMoving; // whatever moves, every frame
float sunShadow(vec3 p, vec3 n) {
  vec4 s = uShadowVP * vec4(p + n * uMisc.y * 2.2 + uSun.xyz * .05, 1);
  vec3 c = s.xyz * .5 + .5;
  if (any(lessThan(c, vec3(0))) || any(greaterThan(c, vec3(1)))) return 1.;
  return min(texture(uShadow, c), texture(uShadowMoving, c));
}
vec3 lit(vec3 albedo, vec3 n, vec3 p, float ao) {
  float d = max(dot(n, uSun.xyz), 0.);
  vec3 l = uSunCol.rgb * d * (d > 0. ? sunShadow(p, n) : 0.) + mix(uBounceCol.rgb, uSkyCol.rgb, n.y * .5 + .5) * (.35 + .65 * ao);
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
out vec3 vPos; out vec3 vVox; out vec3 vN; flat out vec3 vLN; out float vAo; flat out vec3 vCol; flat out vec4 vPar; flat out int vPat;
#endif
const vec3 kN[6] = vec3[6](vec3(1,0,0), vec3(-1,0,0), vec3(0,1,0), vec3(0,-1,0), vec3(0,0,1), vec3(0,0,-1));
void main() {
  bool rounded = (aPos.w & 128u) != 0u;
  vec4 l = vec4(vec3(aPos.xyz), 1);
  if (rounded) l.xyz += vec3(aMat.yzw & 7u) * .125;
  vec3 p = vec3(dot(iRow0, l), dot(iRow1, l), dot(iRow2, l));
#ifdef SHADOW
  gl_Position = uShadowVP * vec4(p, 1);
#else
  vec3 n = kN[aPos.w & 7u];
  vLN = n;
  if (rounded) {
    vec3 smoothN = vec3(aMat.yzw >> 3u) - 15.;
    if (dot(smoothN, smoothN) > 0.) n = smoothN;
  }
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
in vec3 vPos; in vec3 vVox; in vec3 vN; flat in vec3 vLN; in float vAo; flat in vec3 vCol; flat in vec4 vPar; flat in int vPat;
out vec4 oCol;
void main() {
  // Cut a dithered hole in any building that stands between the camera and someone who matters.
#ifdef REVEAL
  for (int i = 0; i < int(uMisc.z); i++) {
    vec3 d = vPos - uReveal[i].xyz;
    if (d.y < .25 || dot(d, uBack.xyz) < .6) continue;
    float r = length(vec2(dot(d, uRight.xyz), dot(d, uUp.xyz) * .9)) / uReveal[i].w;
    if (r < .75 + .5 * bayer(gl_FragCoord.xy)) discard;
  }
#endif
  vec3 an = abs(vLN);
  vec3 v = vVox - vLN * .5;   // inside the voxel that owns this face
  vec2 uv = an.x > .5 ? v.zy : an.y > .5 ? v.xz : v.xy;
  vec2 cell = floor(uv);
  vec3 c = vCol, n = normalize(vN);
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
  else if (vPat == 10) {
    // A continuous sky reflection across stepped vehicle windows. Use local
    // position instead of per-face UVs so adjacent risers share the highlight.
    float band = fract(dot(vVox, vec3(.031, .021, .014)) + .16 * uRight.x);
    c += vec3(.17, .23, .27) * smoothstep(.35, .95, band);
    c += vec3(.22, .26, .28) * (1. - smoothstep(.025, .055, abs(band - .72)));
    n = vec3(0., 1., 0.);
  } else if (vPat == 11) {               // chitin and resin: overlapping plates with a wet edge
    vec2 b = vec2(uv.x * .22, uv.y * .3); b.x += mod(floor(b.y), 2.) * .5;
    vec2 f = fract(b) - vec2(.5, 1.);
    float e = length(f * vec2(1., .8));
    c *= (.78 + .34 * hash(floor(b) + 5.)) * (1.16 - .42 * e);
    if (e > .66 && e < .76) c *= .58;
    c += vec3(.10, .07, .13) * step(.965, hash(cell + 2.)) + .05 * smoothstep(.5, .9, big);
  } else if (vPat == 12) {               // armour plate: panels, seams and rivets
    vec2 b = vec2(uv.x / 9., uv.y / 7.); b.x += .5 * mod(floor(b.y), 2.);
    vec2 f = fract(b);
    c *= .86 + .24 * hash(floor(b) + 11.);
    if (f.x < .1 || f.y < .13) c *= .56;
    else if (f.x < .24 && f.y < .32) c *= 1.35;
    if (an.y < .5 && vPar.z > .5) c *= 1. - .2 * smoothstep(.55, .9, noise(vec2(uv.x * .45, uv.y * .06)));
  } else if (vPat == 13) {               // coral: pores and pale tips
    float pore = noise(uv * .9 + 3.);
    c *= .74 + .5 * pore;
    if (hash(cell) > .9) c = mix(c, vec3(1., .93, .84), .4);
  }
  glow = max(glow, vPar.y);
  vec3 r = lit(c, n, vPos, vPat == 10 ? 1. : vAo * vAo);
  r = mix(r, c * 1.25, glow);
  r = mix(r, vec3(1), vPar.x);
  oCol = vec4(r, glow);
}
)";
inline const char* kVoxelMarkFS = R"(
flat in vec4 vPar; out vec4 oCol;
void main() { oCol = vec4(vPar.w); }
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
  float glow = 0.;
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
  } else if (g == 18) {                                 // jungle floor: moss, fallen leaves, wet earth
    c = mix(vec3(.17, .29, .09), vec3(.27, .22, .11), smoothstep(.5, .72, mid)) * (.70 + .42 * big + .22 * fine);
    float leaf = hash(floor(q * vec2(5., 4.)));
    if (leaf > .93) c = mix(c, vec3(.44, .52, .14), .7); else if (leaf < .05) c = mix(c, vec3(.52, .25, .10), .6);
  } else if (g == 19) {                                 // trodden earth with roots across it
    float root = abs(noise(q * vec2(.9, .5) + noise(q * .7) * 2.) - .5);
    c = vec3(.45, .32, .19) * (.80 + .24 * mid + .12 * fine);
    if (root < .035) c = vec3(.30, .21, .12) * (.9 + .3 * fine); else if (root < .06) c *= .78;
  } else if (g == 20) {                                 // creep: a living skin, veined
    float vein = abs(noise(q * .7 + noise(q * 1.1) * 1.6) - .5), cell = noise(q * 2.6);
    c = mix(vec3(.22, .13, .25), vec3(.36, .20, .34), cell) * (.76 + .36 * big + .10 * fine);
    if (vein < .022) { c = vec3(.50, .60, .16); glow = .30; } else if (vein < .06) c *= .62;
    if (hash(floor(q * 3.) + 9.) > .985) c = vec3(.62, .34, .46);
  } else if (g == 21) {                                 // a way worn smooth, with resin poured over it
    vec2 k = q * .9; k.x += .5 * mod(floor(k.y), 2.);
    float e = length(fract(k) - .5);
    c = vec3(.58, .36, .19) * (.84 + .22 * big + .07 * fine) * (e > .47 ? .62 : 1.1 - .3 * e);
  } else if (g == 22) {                                 // deck plates
    vec2 k = q / 2.; vec2 f = fract(k);
    c = vec3(.34, .365, .39) * (.80 + .22 * hash(floor(k) + 3.) + .12 * big + .05 * fine);
    if (min(f.x, f.y) < .055) c *= .5; else if (f.x < .15 && f.y < .15) c *= 1.35;
    if (noise(q * .42 + 11.) > .74) c = mix(c, vec3(.42, .25, .15), .5);
  } else if (g == 23) {                                 // deck with live wiring let into it
    vec2 k = q * .5, id = floor(k), f = fract(k) - .5;
    float h = hash(id + 21.), line = h < .5 ? abs(f.x) : abs(f.y);
    c = vec3(.17, .19, .22) * (.85 + .25 * big + .08 * fine);
    if (max(abs(f.x), abs(f.y)) > .47) c *= .6;
    if (line < .05 || (h > .8 && abs(length(f) - .24) < .04)) { c = vec3(.18, .74, .88); glow = .45 + .2 * sin(uSun.w * 2. + h * 40.); }
  } else if (g == 24) {                                 // sea bed in the open air: rippled sand, weed, shells
    float ripple = sin(q.y * 7. + noise(q * .6) * 9.);
    c = vec3(.70, .66, .50) * (.84 + .14 * big + .06 * ripple + .07 * fine);
    if (noise(q * .8 + 60.) > .62) c = mix(c, vec3(.22, .42, .30), .62);
    float shell = hash(floor(q * 4.) + 31.);
    if (shell > .985) c = shell > .993 ? vec3(.93, .87, .84) : vec3(.86, .46, .40);
  } else if (g == 25) {                                 // mosaic of mother of pearl
    vec2 k = q * 1.25 + .5 * vec2(noise(q * .9), noise(q * .9 + 9.)), id = floor(k), f = fract(k);
    float h = hash(id + 13.);
    c = mix(vec3(.56, .71, .70), vec3(.76, .74, .71), h) * (.90 + .14 * big + .05 * fine);
    if (h > .90) c = vec3(.34, .58, .64);
    if (min(f.x, f.y) < .10) c *= .76;
  } else if (g == 26) {                                 // dead grass and ash
    c = mix(vec3(.28, .29, .27), vec3(.38, .36, .31), mid) * (.74 + .34 * big + .12 * fine);
    float blade = hash(floor(q * vec2(8., 3.)));
    if (blade > .92) c *= 1.3; else if (blade < .1) c *= .7;
  } else if (g == 27) {                                 // old cobbles
    vec2 k = q * 2.6; k.x += .5 * mod(floor(k.y), 2.);
    vec2 f = fract(k) - .5;
    c = vec3(.40, .41, .44) * (.72 + .42 * hash(floor(k) + 19.)) * (.9 + .16 * big);
    if (max(abs(f.x), abs(f.y)) > .40) c = vec3(.19, .21, .18) * (.9 + .3 * fine);
  } else c = vec3(.44, .43, .40) * (.72 + .34 * hash(floor(q * 3.)) + .2 * fine);                                          // scree
  float below = uRight.w - vPos.y;
  if (below > -.25) c *= .72;
  oCol = vec4(mix(lit(c, n, vPos, 1.), c, glow), glow * .6);
}
)";

// ---- people ----
inline const char* kBodyVS = R"(
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aNrm;    // xyz normal
layout(location = 2) in uvec4 aBone;  // bone0, bone1, weight0, along
layout(location = 3) in uint aPart;
layout(location = 4) in vec2 aPaint;  // x and z on a middling body, as a share of its height
uniform samplerBuffer uUnits;
uniform int uFirst;
const int kStride = 68;
#ifndef SHADOW
out vec3 vPos; out vec3 vN; out vec2 vPaint; out vec4 vOwn; out vec4 vOwnAlong; out float vAny; flat out int vPart; flat out int vUnit;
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
  vPaint = aPaint;
  // Where a triangle joins two parts, each corner measures "along" its own one. Keeping them apart
  // lets the painter use only the corners that belong to the part it is painting.
  vAny = float(aBone.w) / 255.;
  vPart = int(aPart);
  vOwn = vec4(vPart == 0, vPart == 1, vPart == 2, vPart == 3);
  vOwnAlong = vOwn * vAny;
  vUnit = u + 48;
  gl_Position = uViewProj * vec4(p, 1);
#endif
}
)";
// The costume painter. Everything is worked out from where a point lies on a middling body, so it
// fits every shape. The choices are listed by name in assets/data/creator.txt, in this order, and
// packed by gfx/costume.h.
inline const char* kBodyFS = R"(
in vec3 vPos; in vec3 vN; in vec2 vPaint; in vec4 vOwn; in vec4 vOwnAlong; in float vAny; flat in int vPart; flat in int vUnit;
out vec4 oCol;
uniform samplerBuffer uUnits;
uniform int uSilhouette;
vec3 col(int i) { return texelFetch(uUnits, vUnit + i).rgb; }
int bits(float f, int at, int n) { return (int(f + .5) >> at) & ((1 << n) - 1); }

// A pattern over q (head heights across and up, about 13 cm). Returns second colour, trim, and light or dark.
vec3 pattern(int p, vec2 q, float along, bool limb) {
  float x = abs(q.x);
  if (p == 1) return vec3(limb ? 1. : step(.44, x), 0, 1);                                // side panels
  if (p == 2) return vec3(0, step(x, .13), 1);                                            // centre stripe
  if (p == 3) return vec3(step(0., q.x + (along - .5) * .5), 0, 1);                       // split
  if (p == 4) { float s = fract(q.y * 2.2); return vec3(0, limb ? 0. : step(.62, along), s < .13 ? .55 : .9 + .2 * s); }  // plates
  if (p == 5) { float s = fract(q.y * 1.3 - x * .9); return vec3(step(s, .45), 0, 1); }   // chevrons
  if (p == 6) return vec3(step(.68, along - x * .22 + .1), 0, 1);                         // yoke
  if (p == 7) { float d = abs(x - abs(along - .62) * 2.1); return vec3(0, step(d, .085), d < .12 && d > .085 ? .7 : 1.); }  // harness
  if (p == 8) {                                                                           // circuit
    vec2 g = q * 3.2, c = floor(g), f = fract(g) - .5;
    float h = hash(c + 17.), r = hash(c + 5.);
    float line = r < .5 ? min(abs(f.x), h < .5 ? abs(f.y) + step(0., f.x) : 9.) : abs(f.y);
    return vec3(0, max(step(line, .11), h > .8 ? step(length(f), .28) : 0.), 1);
  }
  if (p == 9) { vec2 g = q * vec2(4.2, 5.); g.x += mod(floor(g.y), 2.) * .5; vec2 f = fract(g) - vec2(.5, 1.); float d = length(f); return vec3(step(.75, d), 0, d > .62 && d < .76 ? .62 : 1.1 - .25 * d); }  // scales
  if (p == 10) { float s = sin(q.y * 11. + noise(q * 3.) * 5. + x * 3.); return vec3(step(.35, s), 0, 1); }  // tiger
  if (p == 11) { float n = noise(q * 3.1 + 7.), m = noise(q * 2.7 + 31.); return vec3(step(.55, n), step(.66, m), n < .3 ? .75 : 1.); }  // camouflage
  if (p == 12) return vec3(step(bayer(gl_FragCoord.xy), clamp(limb ? along * 1.3 : 1. - along, 0., 1.)), 0, 1);  // fade
  if (p == 13) { vec2 g = q * 3.4, s = vec2(1, 1.732), a = mod(g, s) - s * .5, b = mod(g - s * .5, s) - s * .5, h = dot(a, a) < dot(b, b) ? a : b; h = abs(h); float d = max(dot(h, normalize(s)), h.x); return vec3(0, 0, d > .42 ? .55 : 1.08); }  // hex weave
  if (p == 14) { float f = (limb ? 1. - along : along) - .18 - noise(vec2(q.x * 4.5, 3.)) * .42 - .05 * noise(q * 9.); return vec3(step(f, 0.), step(abs(f - .03), .03), 1); }  // flames
  if (p == 15) { float s = min(abs(fract(q.y * 1.6) - .5), x * 1.1); return vec3(0, 0, limb ? .92 + .12 * sin(q.y * 7.) : s < .07 && along < .66 ? .7 : 1.05); }  // sculpted
  if (p == 16) return vec3(step(fract(q.x * 3.6 + .5), .28), 0, 1);                       // pinstripe
  if (p == 17) return vec3(step(fract(q.y * 1.5), .5), 0, 1);                             // hoops
  if (p == 18) { vec2 c = floor(q * 1.8 + .5 * vec2(limb ? 0. : 1., 0)); return vec3(mod(c.x + c.y, 2.), 0, 1); }  // chequers
  if (p == 19) { vec2 g = q * 2.6; g.x += mod(floor(g.y), 2.) * .5; return vec3(step(length(fract(g) - .5), .24), 0, 1); }  // spots
  if (p == 20) { vec2 g = q * 2.; vec2 c = floor(g); float h = hash(c); return vec3(0, step(length(fract(g) - .2 - .6 * vec2(h, fract(h * 7.))), .05 + .09 * fract(h * 13.)), .8 + .3 * noise(q * 1.3)); }  // starfield
  if (p == 21) { float d = abs(noise(q * 2.2 + 3.) - .5); return vec3(0, step(d, .035), d < .08 ? .75 : 1.); }  // cracks
)" R"(  // Crossroads fabric channels: secondary dye, trim and brightness.
  if (p == 22) { float f=fract(2.7*q.y+.29*sin(7.*q.x)); return vec3(step(.53,f),step(.9,f),1.); } // tide lines
  if (p == 23) { float n=noise(q*4.)+.2*noise(q*12.); return vec3(step(.55,n),step(.78,n),.7+.5*n); } // slag
  if (p == 24) { float t=cos(13.*q.x)*cos(11.*q.y); return vec3(step(0.,t),step(.7,t),1.); } // brocade
  if (p == 25) { float f=fract(2.3*q.y+.6*x+.09*sin(9.*q.x)); return vec3(step(.67,f),step(.94,f),.75+.3*f); } // dune folds
  if (p == 26) { vec2 g=q*4.; g.x+=.5*mod(floor(g.y),2.); float r=length((fract(g)-.5)*vec2(1.,.8)); return vec3(step(.39,r),step(r,.14),r>.29?1.1:.7); } // chain links
  if (p == 27) { vec2 g=fract(q*2.8); return vec3(step(g.x,g.y),step(.93,g.x+g.y)*step(g.x+g.y,1.05),.73+.5*g.y); } // frost facets
  if (p == 28) { vec2 g=abs(fract(q*2.1)-.5); return vec3(step(.41,max(g.x,g.y)),step(.53,length(g)),1.); } // relay grid
  if (p == 29) { vec2 g=floor(vec2(q.x+q.y,q.x-q.y)*1.65); return vec3(mod(g.x+g.y,2.),step(.88,hash(g)),1.); } // harlequin
  if (p == 30) { float f=fract((x+.25*q.y)*3.); return vec3(step(.63,f),step(.89,f),1.); } // motion trails
  if (p == 31) { float f=fract(q.y*3.+noise(q*2.)*.7); return vec3(step(.42,f),step(.85,f),.72+.3*noise(q*9.)); } // strata
  return vec3(0, 0, 1);
}

void main() {
  vec4 style = texelFetch(uUnits, vUnit + 8);   // mask, outline, pattern, trunks
  vec4 cut = texelFetch(uUnits, vUnit + 9);     // sleeves, glove start, boot start, flash
  vec4 glow = texelFetch(uUnits, vUnit + 10);
  vec4 sil = texelFetch(uUnits, vUnit + 11);
  float fade = texelFetch(uUnits, vUnit + 0).a;
  if (uSilhouette == 1) {
    if (sil.a < .01 || mod(gl_FragCoord.x + gl_FragCoord.y, 2.) < 1.) discard;
    oCol = vec4(sil.rgb, 0.); return;
  }
  if (fade > bayer(gl_FragCoord.xy)) discard;
  vec4 e0 = texelFetch(uUnits, vUnit + 12), e1 = texelFetch(uUnits, vUnit + 13), e2 = texelFetch(uUnits, vUnit + 14), e3 = texelFetch(uUnits, vUnit + 15), e4 = texelFetch(uUnits, vUnit + 16);
  vec3 skin = col(0), hair = col(1), torso = col(2), legs = col(3), gloves = col(4), boots = col(5), accent = col(6), mask = col(7), second = e0.rgb;
  // Arms and legs start at 0 where they meet the torso, and the torso at 0 where it meets the legs.
  float share = vPart == 0 ? vOwn.x + vOwn.w : vPart == 1 ? vOwn.y : vPart == 2 ? vOwn.z + vOwn.x : vOwn.w + vOwn.x;
  float vAlong = vPart < 4 ? vOwnAlong[vPart] / max(share, .001) : vAny;
  int m = int(style.x), marks = bits(e0.w, 20, 4);
  vec3 c; float light = 1., lamp = 0.;
  int finish = 0;                            // 0 cloth, 1 satin, 2 gloss, 3 metal, 4 glowing
  float x = abs(vPaint.x);
  bool bare = false, front = vPaint.y > .0;
  if (vPart == 1) {                          // head: along runs chin to crown
    front = vPaint.y > .046;
    c = skin; bare = true;
    vec2 f = vec2(x, vAlong);
    float eye = length((f - vec2(.0174, .51)) * vec2(1., .13));       // head units to body units
    if (bits(e2.w, 21, 1) == 0 && vAlong > (front ? .86 : .62 - x * 3.)) c = mix(skin, hair, .85);
    // Features. Drawn slightly larger than life so that they read at this resolution.
    if (front) {
      float lip = (vAlong - .195) * .13;
      c = mix(c, skin * vec3(.80, .60, .58), smoothstep(.0035, .002, abs(lip)) * step(x, .0145));
      if (bits(e1.w, 23, 1) == 1 && abs(lip) < .0046 && x < .0135) c = e3.rgb;
      if (abs(lip) < .0009 && x < .0135) c *= .45;
      if (eye < .0115) c *= .78;
      int brow = bits(e0.w, 12, 3);
      float by = vAlong - (brow == 2 ? .60 + x * .9 : brow == 3 ? .655 - x * 1.6 : .625 - abs(x - .018) * 1.5);
      if (brow > 0 && abs(by) < (brow == 4 ? .034 : .02) && x > .006 && x < .030) c = mix(hair, vec3(.05), .25);
    }
    int beard = bits(e0.w, 15, 3);
    if (beard > 0 && vPaint.y > .03) {
      float chinward = .26 + x * 2.6, lipGap = step(abs(vAlong - .195), .032) * step(x, .0125);
      bool on = beard == 1 ? vAlong < chinward + .05 : beard == 2 ? abs(vAlong - .245 + x * 1.4) < .028 && x < .017 : beard == 3 ? vAlong < .30 - x * .5 && x < .0155 && lipGap < .5 : beard == 4 ? vAlong < chinward && lipGap < .5 : vAlong < .55 && vAlong > .2 && x > .036;
      if (on) c = mix(c, hair, beard == 1 ? .38 : .95);
    }
    if (marks > 0) {                         // face paint and markings
      bool on = marks == 1 ? abs(vAlong - .40) < .035 && x > .012 : marks == 2 ? vPaint.x > 0. : marks == 3 ? x > .009 && x < .028 && vAlong < .78 && fract(vAlong * 7.) < .6 :
                marks == 4 ? x < .006 && vAlong > .55 : marks == 5 ? eye < .0125 || (abs(x - .0174) < .004 && vAlong > .25 && vAlong < .5) : marks == 6 ? abs(vPaint.x - .016 - (vAlong - .5) * .06) < .0022 && vAlong > .25 && vAlong < .78 :
                marks == 7 ? fract(vAlong * 5.5 - x * 9.) < .35 && x > .02 :
                marks == 9 ? abs(x - .0174 - (vAlong - .51) * .02) < .0016 && (vAlong < .44 || vAlong > .60) || abs(vAlong - .30) < .012 && x > .018 || abs(vAlong - .72) < .010 : marks == 10 ? vPaint.x > .004 + abs(vAlong - .5) * .02 && vAlong > .28 && vAlong < .92 : noise(vec2(vPaint.x * 120., vAlong * 15.)) > .62;
      if (on && front && marks == 10) finish = 3;
      if (on && front) c = marks == 9 ? c * .35 : marks == 6 ? mix(c, vec3(.75, .38, .34), .7) : e3.rgb;
    }
    // Masks. The eyes of the lower-detail body are painted here; close up they are real geometry.
    bool on = false, closed = false;
    if (m == 1) on = front ? eye < .0155 || (abs(vAlong - .53) < .09 && x < .038) : abs(vAlong - .53) < .05;      // domino
    if (m == 2) on = !(front && vAlong < .36 + x * 1.5 && x < .034);                 // cowl
    if (m == 3) { on = true; closed = true; finish = bits(e2.w, 12, 3); if (front && abs(vAlong - .52 - x * .8) < .085) { c = accent; on = false; lamp = .35; finish = 2; } else if (front && vAlong < .32 && x < .012 && fract(vAlong * 16.) < .4) light = .5; }  // helmet
    if (m == 4) { closed = front && abs(vAlong - .52) < .10; on = closed || (!front && abs(vAlong - .52) < .045); if (closed) { finish = 2; lamp = .25; } }      // visor
    if (m == 5) on = vAlong < .40 + (front ? -x * 1.2 + .03 : .0);                    // bandana
    if (m == 6) { on = true; closed = true; if (front) light = .88 + .25 * vAlong; }  // featureless
    if (m == 7) { on = true; if (front && (eye < .0125 || (abs(vPaint.x) < .004 && abs(vAlong - .36) < .04) || (abs(vAlong - .19) < .05 && x < .020))) { c = abs(vAlong - .19) < .05 && fract(vPaint.x * 150.) < .6 ? mask : vec3(.05); on = false; } }  // skull
    if (m == 8) { on = vPaint.x > -.003 && vAlong > .33; }                            // half mask
    if (m == 9) { on = front && abs(eye - .0125) < .0030; if (front && eye < .011) { c = accent; closed = true; finish = 2; } if (!front && abs(vAlong - .54) < .035) on = true; }  // goggles
    if (m == 10) on = !(front && vAlong < .74 - x * 4.5 && x < .037);                 // open hood
    if (m == 11) on = !(front && eye < .0135);                                       // full mask, eyes showing
    if (on) { c = mask; bare = false; if (finish == 0) finish = bits(e2.w, 12, 3); }
)" R"(    bool lens = m == 1 || m == 2 || m == 7 || m == 8 || m == 11;
    if (front && !closed && bits(e2.w, 23, 1) == 0) {                                 // painted eyes, for the distance
      if (eye < .0100 && abs((vAlong - .51) * .13) < .0060) c = lens ? vec3(.95) : x > .012 && x < .0225 ? vec3(.07) : vec3(.85);
      if (eye < .0100 && bits(e2.w, 18, 1) == 1) { c = e1.rgb; lamp = 1.; }
    }
    if (closed && bits(e2.w, 18, 1) == 1 && front && abs(vAlong - .52) < .10) lamp = 1.;
  } else if (vPart == 4) {                   // eyes, only on the close-up body
    vec2 d = vec2(x - .0174, (vAlong - .51) * .13);
    float r = length(d);
    c = vec3(.90, .89, .87);
    if (r < .0046) c = e1.rgb * (r > .0038 ? .45 : 1.1);
    if (r < .0020) c = vec3(.03);
    if (length(d - vec2(-.0016, .0018)) < .0011) c = vec3(1);
    finish = 1;
    bool lens = m == 1 || m == 2 || m == 7 || m == 8;
    if (lens && !(m == 8 && vPaint.x < -.003)) { c = vec3(.96); }
    if (bits(e2.w, 18, 1) == 1) { c = mix(e1.rgb, vec3(1), .25); lamp = 1.; }
    if (m == 3 || m == 4 || m == 9) { c = accent; lamp = m == 9 ? 0. : .35; if (m == 4) c = mask; }
    if (m == 6) { c = mask; finish = bits(e2.w, 12, 3); }
  } else if (vPart == 6) {                   // neck
    bool covered = m == 2 || m == 3 || m == 10 || m == 6 || m == 11 || bits(e0.w, 0, 4) == 6;
    bare = !covered;
    c = !covered ? skin : bits(e0.w, 0, 4) == 6 ? torso : mask;
    if (covered) finish = bits(e2.w, bits(e0.w, 0, 4) == 6 ? 0 : 12, 3);
  } else if (vPart == 2) {                   // arm: shoulder to fingertip
    int p = bits(e1.w, 5, 5), g = bits(e1.w, 10, 4);
    vec2 q = vec2((vPaint.y - .012) * 7.7, vAlong * 3.3);
    c = skin; bare = true;
    if (vAlong < cut.x) { vec3 k = pattern(p, q, vAlong, true); c = mix(mix(torso, second, k.x), accent, k.y); light = k.z; lamp = k.y * float(bits(e2.w, 20, 1)); bare = false; finish = bits(e2.w, 0, 3); }
    float start = cut.y - (g == 3 ? abs(q.x) * .10 : g == 6 ? .05 * abs(fract(q.x * 2.) - .5) : 0.);
    if (g == 4 && vAlong > start && fract(vAlong * 17. + q.x * .3) < .22) { light = .72; }
    if (vAlong > start && !(g == 2 && vAlong > .90)) { c = gloves; bare = false; finish = bits(e2.w, 6, 3); }
    if (g != 1 && g != 4 && vAlong > start && vAlong < start + .045) { c = accent; lamp = float(bits(e2.w, 20, 1)); }
    if (g == 5 && vAlong > start + .045 && vAlong < .78) { c = fract(vAlong * 12.) < .2 ? gloves * .5 : mix(gloves, accent, step(abs(q.x), .12)); }
  } else if (vPart == 3) {                   // leg: hip to toe
    int p = bits(e1.w, 0, 5), b = bits(e1.w, 14, 4);
    vec2 q = vec2((x - .055) * 7.7, -vAlong * 3.7);
    vec3 k = pattern(p, p == 1 ? vec2(0) : q, vAlong, true);
    if (p == 1) k.x = step(.066, x);
    c = mix(mix(legs, second, k.x), accent, k.y); light = k.z; finish = bits(e2.w, 3, 3); lamp = k.y * float(bits(e2.w, 20, 1));
    if (e3.w < 1. && vAlong > e3.w) { c = skin; bare = true; finish = 0; light = 1.; lamp = 0.; }
    if (style.w > .5 && vAlong < .13) { c = accent; light = 1.; }
    float start = cut.z - (b == 3 ? (front ? .05 - abs(q.x) * .12 : -.02) : 0.);
    if (b == 2 && vAlong > start && fract(vAlong * 19. + q.x * .3) < .22) light = .72;
    if (vAlong > start) { c = boots; bare = false; lamp = 0.; finish = bits(e2.w, 9, 3); if (b != 2) light = 1.; }
    if (b != 1 && b != 2 && vAlong > start && vAlong < start + .032) { c = accent; lamp = float(bits(e2.w, 20, 1)); }
    if (b == 4 && vAlong > start + .03 && vAlong < .86) c = fract(vAlong * 11.) < .15 ? boots * .5 : mix(boots, accent, step(abs(q.x), .10));
    if (b == 5 && front && abs(vAlong - .47) < .05) { c = accent; light = 1.1; finish = 3; }   // knee guards
    if (vAlong > .965 && vAlong > start) c *= .55;                                             // soles
  } else if (vPart == 5) {                   // skirt, kilt or coat tails
    int s = bits(e1.w, 18, 4);
    float hem = e4.w - (s == 3 ? .10 * noise(vec2(atan(vPaint.x, vPaint.y) * 5., 2.)) + .05 * hash(vec2(floor(vPaint.x * 130.), 1.)) : 0.);
    if (vAlong > hem) discard;
    if (s == 2 && front && x < .012 + vAlong * .05) discard;                                   // open coat
    if (s == 4 && !(x < .036)) discard;                                                       // tabard
    c = e4.rgb; finish = bits(e2.w, 15, 3);
    if (s == 1 && fract(atan(vPaint.x, vPaint.y) * 4.) < .3) light = .8;                       // pleats
    if (s == 5) { vec2 g = fract(vec2(atan(vPaint.x, vPaint.y) * 3., vAlong * 5.)); if (g.x < .25) c = mix(c, second, .6); if (g.y < .25) c = mix(c, accent, .5); }  // tartan
    if (vAlong > hem - .05) { c = accent; lamp = float(bits(e2.w, 20, 1)); }
  } else {                                   // torso: along runs hips to neck
    vec2 q = vec2(vPaint.x * 7.7, (vAlong - .5) * 2.75);
    int p = int(style.z), k = bits(e0.w, 0, 4), belt = bits(e0.w, 4, 4);
    vec3 t = pattern(p, q, vAlong, false);
    c = mix(mix(torso, second, t.x), accent, t.y); light = t.z; finish = bits(e2.w, 0, 3); lamp = t.y * float(bits(e2.w, 20, 1));
    // Cuts that show skin.
    bool open = k == 1 ? front && x < (vAlong - .52) * .16 : k == 2 ? vAlong > .20 && vAlong < .50 : k == 3 ? vAlong > .84 : k == 4 ? vPaint.x < (vAlong - .62) * .5 - .02 && vAlong > .6 :
                k == 5 ? vAlong > .20 : k == 7 ? front && abs(vAlong - .74) * .36 + x * .9 < .026 : k == 8 ? !front && vAlong > .35 && x < .055 : k == 9 ? vAlong > .20 && !(abs(x - .052) < .010) : false;
    if (k == 0) open = front && vAlong > .97 - (.04 - x) * .6 && x < .04;
    if (open) { c = skin; bare = true; finish = 0; lamp = 0.; light = 1.; }
    if (vAlong < .16) { c = style.w > .5 ? accent : legs; bare = false; light = 1.; finish = bits(e2.w, 3, 3); lamp = 0.; if (e3.w <= .0) c = torso; }
    if (belt > 0) {
      float mid = belt == 4 ? .17 - max(0., .05 - x) * (front ? 1.6 : 0.) : .175, wide = belt == 5 ? .055 : .034;
      if (abs(vAlong - mid) < wide) {
        c = accent * .92; bare = false; light = 1.; finish = 1; lamp = 0.;
        if (belt == 2 && front && x < .014) { c = e2.rgb; finish = 3; }
        if (belt == 3 && fract(vPaint.x * 26. + .5) < .68) { c = accent * .7; light = abs(vAlong - mid) < .006 ? .6 : 1.05; }
        if (belt == 5) { c = second; light = .85 + .3 * fract(vAlong * 22.); }
      }
      if (belt == 5 && front && vAlong < .175 && abs(vPaint.x - .035) < .010) { c = second; light = .9; bare = false; }
    }
    // The emblem: a 16 by 16 picture, with an optional backing shape.
    vec2 d = vec2(vPaint.x, (vAlong - .74) * .356) / max(texelFetch(uUnits, vUnit + 19).w, .001);
    if (front && abs(d.x) < 1.3 && abs(d.y) < 1.3) {
      int back = bits(e0.w, 8, 4);
      float r = length(d), h = max(abs(d.x), abs(d.y));
      bool on = back == 1 ? r < 1.22 : back == 2 ? abs(d.x) + abs(d.y) < 1.3 : back == 3 ? h < 1.02 : back == 4 ? abs(d.x) < (d.y > -.1 ? 1.08 : 1.08 - (-.1 - d.y) * .95) && d.y < 1.05 : back == 5 ? d.y > -1.05 && abs(d.x) * 1.15 < 1.2 - (d.y + 1.05) * .58 : back == 6 ? r < 1.25 && r > 1.02 : false;
      if (on) { c = second; bare = false; light = 1.; if (back == 1 && r > 1.06) c = accent; }
      if (h < 1.) {
        ivec2 g = ivec2(clamp((vec2(d.x, -d.y) * .5 + .5) * 16., 0., 15.));
        int i = g.y * 16 + g.x, w = i / 24;
        float word = texelFetch(uUnits, vUnit + 17 + w / 4)[w % 4];
        if (((int(word + .5) >> (i % 24)) & 1) == 1) { c = e2.rgb; bare = false; light = 1.; lamp = float(bits(e2.w, 19, 1)); finish = 1; }
      }
    }
  }
  if (uSilhouette == 2) { oCol = vec4(style.y / 255.); return; }   // after everything that cuts holes
  c *= light;
  vec3 n = normalize(vN);
  vec3 r = lit(c * 1.08, n, vPos, 1.);
  float facing = max(dot(n, uBack.xyz), 0.), rim = pow(1. - facing, 3.);   // the rim lifts figures off the street
  r += (c * .35 + .06) * rim;
  if (bare) r += skin * vec3(.10, .03, .02) * (1. - facing);
  if (finish > 0) {
    float s = max(dot(reflect(-uSun.xyz, n), uBack.xyz), 0.);
    if (finish == 1) r += .12 * pow(s, 6.);
    if (finish == 2) r += .40 * pow(s, 22.) + .07 * smoothstep(.45, .5, n.y);
    if (finish == 3) { vec3 f = reflect(-uBack.xyz, n); r = r * .62 + c * (smoothstep(-.15, .7, f.y) * .55 + .25 * smoothstep(.25, .3, f.y) - .1) + .5 * pow(s, 14.); }
    if (finish == 4) lamp = max(lamp, .8);
  }
  r = mix(r, c * 1.25, lamp);
  r = mix(r, glow.rgb * 1.3, glow.a * (.25 + .75 * rim));
  r = mix(r, vec3(1), cut.w);
  oCol = vec4(r, max(glow.a * .8, lamp * .7));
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
  } else if (uLit == 3) oCol = vec4(vCol.r);      // who an outline is for
  else if (uLit == 2) oCol = vec4(vCol.rgb * vCol.a, vCol.a);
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
uniform sampler2D uTex, uDepth, uBloom, uMark; uniform vec4 uFlash; uniform int uMarked;
float who(ivec2 p) { return texelFetch(uMark, p, 0).r; } uniform float uDepthRange;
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
  c = mix(c, uFlash.rgb, uFlash.a);
  if (uMarked == 1 && who(p) < .002) {
    float k = max(max(who(p + ivec2(1, 0)), who(p - ivec2(1, 0))), max(who(p + ivec2(0, 1)), who(p - ivec2(0, 1))));
    if (k > .002) { int i = int(k * 255. + .5); c = i == 1 ? vec3(.50, .93, 1.) : i == 2 ? vec3(1., .88, .36) : vec3(1., .34, .24); }
  }
  oCol = vec4(c, 1);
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
