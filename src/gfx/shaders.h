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
  else if (g == 4) c = vec3(.46, .43, .39) * (.7 + .4 * mid + .15 * fine);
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
  else c = vec3(.145, .13, .12) * (.7 + .7 * mid + .25 * fine);
  float below = uRight.w - vPos.y;
  if (below > -.25) c *= .72;
  oCol = vec4(lit(c, n, vPos, 1.), 0.);
}
)";

inline const char* kWaterVS = R"(
uniform vec4 uGrid;
out vec3 vPos;
void main() {
  vec2 c = vec2(gl_VertexID == 1 || gl_VertexID == 2 || gl_VertexID == 4, gl_VertexID == 2 || gl_VertexID == 4 || gl_VertexID == 5);
  float s = (uGrid.x - 1.) * uGrid.y;
  vPos = vec3(c.x * s, uRight.w, c.y * s);
  gl_Position = uViewProj * vec4(vPos, 1);
}
)";
inline const char* kWaterFS = R"(
in vec3 vPos;
out vec4 oCol;
uniform sampler2D uHeight;
uniform vec4 uGrid;
void main() {
  float d = uRight.w - texture(uHeight, (vPos.xz / uGrid.y + .5) / uGrid.x).r;
  if (d <= 0.) discard;
  vec2 q = floor(vPos.xz * 8.) / 8.;
  float t = uSun.w;
  float a = noise(q * .9 + vec2(t * .5, t * .12)), b = noise(q * 1.7 - vec2(t * .33, -t * .2));
  vec2 slope = vec2(a - .5, b - .5);
  vec3 n = normalize(vec3(slope.x, 2.2, slope.y));
  vec3 c = mix(vec3(.20, .56, .58), vec3(.05, .25, .36), smoothstep(0., 2., d));
  c = lit(c, n, vPos, 1.);
  float w = a * b;
  if (w > .46) c += .22;
  float foam = smoothstep(.5, .0, d + (a - .5) * .5);
  c = mix(c, vec3(.86, .92, .90), foam * .8);
  oCol = vec4(c, clamp(.62 + d * .3, 0., .94));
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

inline const char* kParticleVS = R"(
layout(location = 0) in vec4 iPos;    // xyz, size
layout(location = 1) in vec4 iCol;
layout(location = 2) in vec2 iKind;   // spin, soft
out vec3 vPos; out vec2 vUv; flat out vec3 vN; flat out vec4 vCol; flat out vec2 vKind;
const vec3 kN[6] = vec3[6](vec3(1,0,0), vec3(-1,0,0), vec3(0,1,0), vec3(0,-1,0), vec3(0,0,1), vec3(0,0,-1));
void main() {
  int corner = int[6](0, 1, 2, 0, 2, 3)[gl_VertexID % 6];
  vec2 c = vec2(corner == 1 || corner == 2, corner >= 2) * 2. - 1.;
  vec3 p;
  if (iKind.y > .5) {
    p = iPos.xyz + (uRight.xyz * c.x + uUp.xyz * c.y) * iPos.w;
    if (gl_VertexID >= 6) p = vec3(0, -1e5, 0);
    vN = vec3(0, 1, 0);
  } else {
    vec3 n = kN[gl_VertexID / 6];
    vec3 a = abs(n.y) > .5 ? vec3(1, 0, 0) : vec3(0, 1, 0), b = cross(n, a);
    vec3 q = (n + b * c.x + a * c.y) * .5 * iPos.w;
    float s = sin(iKind.x), k = cos(iKind.x);
    mat3 m = mat3(k, 0, -s, 0, 1, 0, s, 0, k) * mat3(1, 0, 0, 0, k, s, 0, -s, k);
    p = iPos.xyz + m * q;
    vN = m * n;
  }
  vPos = p; vUv = c; vCol = iCol; vKind = iKind;
  gl_Position = uViewProj * vec4(p, 1);
}
)";
inline const char* kParticleFS = R"(
in vec3 vPos; in vec2 vUv; flat in vec3 vN; flat in vec4 vCol; flat in vec2 vKind;
out vec4 oCol;
void main() {
  if (vKind.y > .5) {
    float r = length(vUv);
    float n = noise(vUv * 2.2 + vKind.x * 13.) * .6 + noise(vUv * 5. - vKind.x * 7.) * .4;
    float a = smoothstep(1., .35, r + (n - .5) * .9) * vCol.a;
    if (a < .02) discard;
    if (vKind.y > 1.5) { oCol = vec4(vCol.rgb * a, a); return; }
    vec3 c = vCol.rgb * (.72 + .5 * (vUv.y * .35 + .5) + (n - .5) * .35);
    for (int i = 0; i < int(uMisc.x); i++) { float q = max(1. - length(uLightPos[i].xyz - vPos) / (uLightPos[i].w * 1.3), 0.); c += uLightCol[i].rgb * q * q * .5; }
    oCol = vec4(c, a);
  } else oCol = vec4(lit(vCol.rgb, vN, vPos, 1.), 1.);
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
  c += texture(uBloom, vUv).rgb * .95;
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
