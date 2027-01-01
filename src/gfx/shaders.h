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
layout(location = 4) in vec2 aPaint;  // x and z on a middling body, as a share of its height
uniform samplerBuffer uUnits;
uniform int uFirst;
const int kStride = 68;
#ifndef SHADOW
out vec3 vPos; out vec3 vN; out vec2 vPaint; out float vAlong; flat out int vPart; flat out int vUnit;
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
  vAlong = float(aBone.w) / 255.;
  vPart = int(aPart);
  vUnit = u + 48;
  gl_Position = uViewProj * vec4(p, 1);
#endif
}
)";
// The costume painter. Everything is worked out from where a point lies on a middling body, so it
// fits every shape. The choices are listed by name in assets/data/creator.txt, in this order, and
// packed by gfx/costume.h.
inline const char* kBodyFS = R"(
in vec3 vPos; in vec3 vN; in vec2 vPaint; in float vAlong; flat in int vPart; flat in int vUnit;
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
  vec4 style = texelFetch(uUnits, vUnit + 8);   // mask, -, pattern, trunks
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
                marks == 7 ? fract(vAlong * 5.5 - x * 9.) < .35 && x > .02 : noise(vec2(vPaint.x * 120., vAlong * 15.)) > .62;
      if (on && front) c = marks == 6 ? mix(c, vec3(.75, .38, .34), .7) : e3.rgb;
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
