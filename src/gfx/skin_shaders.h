// GLSL for creatures. Pasted after kCommon (and kLighting) from shaders.h.
#pragma once
namespace neo::shaders {

inline const char* kSkinVS = R"(
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aNrm;    // xyz normal
layout(location = 2) in uvec4 aBone;  // bone0, bone1, weight0, shade
layout(location = 3) in uvec4 aTag;   // part, along, back, seed
uniform samplerBuffer uSkins;
uniform int uFirst;                   // texel of the first instance
uniform int uStride;                  // texels per instance: paint, then the bones
uniform float uInvHeight;
const int kPaint = 10;
#ifndef SHADOW
out vec3 vPos; out vec3 vN; out vec3 vRest; out vec3 vRestN; out vec3 vTag; flat out int vPart; flat out int vSeed; flat out int vUnit;
#endif
void main() {
  int u = uFirst + gl_InstanceID * uStride, k = u + kPaint;
  float w = float(aBone.z) / 255.;
  int a = k + int(aBone.x) * 3, b = k + int(aBone.y) * 3;
  vec4 r0 = texelFetch(uSkins, a), r1 = texelFetch(uSkins, a + 1), r2 = texelFetch(uSkins, a + 2);
  if (w < 1.) { r0 = mix(texelFetch(uSkins, b), r0, w); r1 = mix(texelFetch(uSkins, b + 1), r1, w); r2 = mix(texelFetch(uSkins, b + 2), r2, w); }
  vec4 l = vec4(aPos, 1);
  vec3 p = vec3(dot(r0, l), dot(r1, l), dot(r2, l));
#ifdef SHADOW
  gl_Position = uShadowVP * vec4(p, 1);
#else
  vPos = p;
  vN = vec3(dot(r0.xyz, aNrm.xyz), dot(r1.xyz, aNrm.xyz), dot(r2.xyz, aNrm.xyz));
  vRest = aPos * uInvHeight;
  vRestN = aNrm.xyz;
  vTag = vec3(float(aTag.y), float(aTag.z), float(aBone.w)) / 255.;   // along, back, shade
  vPart = int(aTag.x);
  vSeed = int(aTag.w);
  vUnit = u;
  gl_Position = uViewProj * vec4(p, 1);
#endif
}
)";

inline const char* kSkinFS = R"(
in vec3 vPos; in vec3 vN; in vec3 vRest; in vec3 vRestN; in vec3 vTag; flat in int vPart; flat in int vSeed; flat in int vUnit;
out vec4 oCol;
uniform samplerBuffer uSkins;
uniform int uSilhouette;
vec4 get(int i) { return texelFetch(uSkins, vUnit + i); }
// Noise over the skin, looked up on whichever side of the body faces us most.
vec2 chart(vec3 p, vec3 n) { vec3 a = abs(n); return a.x > a.y && a.x > a.z ? p.zy : a.y > a.z ? p.xz + 7.3 : p.xy + 3.1; }
void main() {
  vec4 sil = get(9);
  if (uSilhouette == 1) {
    if (sil.a < .01 || mod(gl_FragCoord.x + gl_FragCoord.y, 2.) < 1.) discard;
    oCol = vec4(sil.rgb, 0.); return;
  }
  vec4 c0 = get(0), c1 = get(1), c2 = get(2), c3 = get(3), c4 = get(4), c5 = get(5), style = get(6), more = get(7), glow = get(8);
  // c0 base + fade, c1 belly + flash, c2 mark + gloss, c3 horn + shine, c4 eye + blink, c5 glow
  // style: pattern, surface, pattern size, strength. more: small pixels per body height, time.
  if (uSilhouette == 2) { if (more.z < .5) discard; oCol = vec4(more.z / 255.); return; }
  if (c0.a > bayer(gl_FragCoord.xy)) discard;
  int pattern = int(style.x + .5), surface = int(style.y + .5);
  float along = vTag.x, back = vTag.y, shade = vTag.z, px = more.x;
  vec3 n = normalize(vN), rn = normalize(vRestN);
  vec2 q = chart(vRest, rn);
  float seed = float(vSeed), gloss = c2.a, shine = 0.;
  // Fine detail fades out before it would be smaller than a pixel and start to crawl.
  float fine = smoothstep(50., 130., px), mid = smoothstep(18., 50., px);
  vec3 c;
  if (vPart == 0 || vPart == 6 || vPart == 5) {
    // Lighter below, darker above, as on nearly every real animal.
    float under = smoothstep(.15, -.65, rn.y);
    c = mix(c0.rgb, c1.rgb, vPart == 0 ? under : 0.);
    c *= mix(1.06, .80, smoothstep(.45, 1., rn.y) * .8);
    vec2 s = vec2(vRest.z, vRest.y) / style.z;
    float m = 0., wob = noise(q * 5. / style.z);
    if (pattern == 1) m = smoothstep(.12, .42, sin((s.x * 2.6 + wob * .55 + abs(vRest.x) * .6) * 12.) * .5 + .5 - .42 + wob * .25);
    else if (pattern == 2) { vec2 g = q * 9. / style.z, i = floor(g); vec2 o = vec2(hash(i), hash(i + 7.)) * .5 + .25; m = smoothstep(.42, .28, length(fract(g) - o) + .12 * hash(i + 3.)); }
    else if (pattern == 3) m = smoothstep(.50, .58, noise(q * 3.2 / style.z + 11.));
    else if (pattern == 4) m = step(.5, fract(s.x * 3.5 + .1 * wob));
    else if (pattern == 5) m = smoothstep(.15, .6, rn.y + (wob - .5) * .6);
    else if (pattern == 6) m = smoothstep(.62, .75, hash(floor(q * 34. / style.z)) * .6 + noise(q * 11. / style.z) * .5);
    m *= style.w * (1. - under * .8);
    c = mix(c, c2.rgb, m);
    // Shining veins that run through the markings.
    if (c3.a > 0.) { float vein = abs(noise(q * 5.5 + 2.) - .5) + .5 * abs(noise(q * 13.) - .5); shine = min(c3.a * 1.6, 1.) * smoothstep(.13, .05, vein) * (pattern == 0 ? .8 : .25 + .75 * m) * (1. - under * .7); }

    if (vPart == 6) { c = mix(c2.rgb, c0.rgb, .35 + .4 * noise(q * 6. + seed)) * (.82 + .3 * (1. - back)); gloss = max(gloss, .35); if (surface == 1 || surface == 0) c = mix(c, c3.rgb, .35); }
    if (vPart == 5) { c = mix(c2.rgb, c, .30) * (.78 + .34 * fract(seed * .37) + .15 * along); if (surface == 3) { c = mix(c, c1.rgb, .35 * step(.5, fract(along * 4. + seed * .13))); c *= .88 + .2 * step(.35, fract(q.x * 24.)) * fine; } }

    float big = noise(q * 2.1 + 3.), grit = hash(floor(q * 90.));
    c *= .88 + .24 * big;
    vec3 bump = vec3(0);
    if (surface == 1) {            // fur lies back along the body: streaks that catch the light
      vec2 f = vec2(q.x * 9., q.y * 34.);
      float h = noise(f) * .6 + noise(f * 2.3) * .4;
      c *= mix(1., .70 + .6 * h, mid); bump = vec3(h - .5, h - .5, hash(floor(f)) - .5) * .9 * mid;
    } else if (surface == 2) {     // scales in offset rows
      vec2 g = q * vec2(30., 34.); g.x += mod(floor(g.y), 2.) * .5; vec2 f = fract(g) - vec2(.5, .15);
      float e = smoothstep(.62, .40, length(f * vec2(1., .8)));
      c *= mix(1., .66 + .40 * e + .14 * hash(floor(g)), fine); bump = vec3(f.x, .35 - f.y, 0) * .9 * fine;
      float plates = noise(q * 14.); c *= mix(1., .86 + .28 * plates, mid);
    } else if (surface == 3) {     // feathers
      vec2 g = q * vec2(16., 20.); g.x += mod(floor(g.y), 2.) * .5; vec2 f = fract(g);
      c *= mix(1., .74 + .42 * f.y, mid); bump = vec3(f.x - .5, f.y - .5, 0) * .6 * mid;
    } else if (surface == 4) {     // chitin: smooth plates with dark joints
      c *= .86 + .22 * smoothstep(.0, .12, abs(fract(along * 6.) - .5)); gloss = max(gloss, .45);
    } else if (surface == 5) {     // slime
      gloss = max(gloss, .8); c *= .85 + .3 * noise(q * 7. + more.y * .2); bump = vec3(noise(q * 9. + more.y * .3) - .5, 0, noise(q.yx * 9.) - .5) * .5;
    } else if (surface == 6) {     // stone
      float cr = abs(noise(q * 5.) - .5); c *= (.78 + .4 * noise(q * 17.)) * (cr < .035 ? .55 : 1.); bump = vec3(noise(q * 12.) - .5, noise(q * 12. + 5.) - .5, 0) * 1.4 * mid;
      if (c3.a > 0. && cr < .05) shine = max(shine, c3.a);
    } else if (surface == 7) { c *= .8 + .3 * step(.06, min(fract(q.x * 7.), fract(q.y * 7.))); gloss = max(gloss, .9); }
    else if (surface == 8) { float h = noise(vec2(q.x * 22., q.y * 5.)); c *= .62 + .7 * h; bump = vec3(h - .5) * mid; }
    else { float w = noise(q * 12.) * .6 + noise(q * 27.) * .4; c *= mix(1., .80 + .4 * w, mid); bump = vec3(w - .5, 0, w - .5) * .9 * mid; c *= 1. - .18 * step(.93, grit) * fine; }   // wrinkled hide
    n = normalize(n + bump * .55);
  } else if (vPart == 1) { c = c3.rgb * mix(.50, 1.12, along) * (.9 + .1 * hash(vec2(seed, 1.))); gloss = .4; c *= mix(1., .86 + .2 * step(.4, fract(along * 9.)), fine); }
  else if (vPart == 2) {           // along runs from the pole that looks out to the back of the ball
    // seed: 0 round pupil, 1 slit, 2 all light, 3 many facets
    float high = back * 2. - 1., wide = sqrt(max(pow(sin(along * 3.1416), 2.) - high * high, 0.));
    bool pupil = vSeed == 1 ? wide < .24 && along < .36 : along < .17;
    c = pupil ? vec3(.02) : along < .40 ? c4.rgb : mix(c4.rgb * .25, vec3(.05), .5);
    if (c4.a > .5) c = c0.rgb * .7; else { gloss = 1.; shine = max(c3.a * .8, along < .40 && !pupil ? .18 : 0.); if (shine > .2) c = mix(c, c4.rgb, .6); }
    if (vSeed == 2 && c4.a <= .5) { c = c4.rgb; shine = along < .62 ? 1. : .35; }
    if (vSeed == 3) { vec2 cell = fract(vec2(along * 9., atan(high, wide + .001) * 3.)) - .5; c = c4.rgb * mix(.32, 1., smoothstep(.5, .15, length(cell))) * (.55 + .45 * back); shine = .1; }
  } else if (vPart == 3) { c = vec3(.34, .07, .08) * (.7 + .5 * noise(q * 20.)); gloss = .5; }
  else if (vPart == 4) { c = mix(mix(c0.rgb, c1.rgb, .45), c2.rgb, .25 + .3 * along) * (.80 + .35 * noise(q * 9. + seed)); c *= 1. + .25 * max(dot(-n, uSun.xyz), 0.); if (c3.a > 0.) shine = c3.a * .5 * along; }
  else if (vPart == 7) { c = c5.rgb; shine = .75 + .25 * sin(more.y * 3. + along * 4.); }
  else c = c2.rgb * .45 + .03;
  c *= mix(.55, 1., shade);

  vec3 r = lit(c * 1.08, n, vPos, shade);
  float rim = pow(1. - max(dot(n, uBack.xyz), 0.), 3.);
  r += (c * .35 + .05) * rim;
  r += gloss * vec3(1., .95, .85) * pow(max(dot(reflect(-uSun.xyz, n), uBack.xyz), 0.), mix(6., 26., gloss)) * .8;
  if (vPart == 2) shine = min(shine, .9); 
  vec3 hot = vPart == 2 ? c4.rgb : c5.rgb;
  r = mix(r, hot * (1. + .3 * sin(more.y * 2.)), clamp(shine, 0., 1.));
  r = mix(r, glow.rgb * 1.3, glow.a * (.25 + .75 * rim));
  r = mix(r, vec3(1), c1.a);
  oCol = vec4(r, max(glow.a * .8, shine));
}
)";

}  // namespace neo::shaders
