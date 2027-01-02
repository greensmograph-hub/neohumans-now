#include "gfx/water_pass.h"

namespace neo {

// The swell is the same formula as waterSwell() in world/water.h, so that boats sit on what is drawn.
static const char* kSurface = R"(
uniform sampler2D uWater;   // surface height, foam; -1000 where there is none
uniform vec4 uGrid;         // ground samples, their spacing, cells of water, size of a cell
float swell(vec2 p, float t) { return .05 * sin(p.x * .35 + t * 1.7) + .04 * sin(p.y * .27 - p.x * .11 + t * 1.3); }
vec2 cell(ivec2 c) { return texelFetch(uWater, clamp(c, ivec2(0), ivec2(int(uGrid.z) - 1)), 0).rg; }
)";

std::string WaterPass::vertex(const std::string& common) {
  return common + kSurface + R"(
layout(location = 0) in vec2 aTile;
uniform int uSteps;         // squares along a tile
out vec3 vPos;
void main() {
  int k = gl_VertexID % 6, q = gl_VertexID / 6;
  ivec2 c = ivec2(q % uSteps + int(k == 1 || k == 2 || k == 4), q / uSteps + int(k == 2 || k == 4 || k == 5));
  ivec2 at = ivec2(aTile) * 16 + c * (16 / uSteps);
  float sum = 0., n = 0.;
  for (int i = 0; i < 4; i++) { float h = cell(at - ivec2(i & 1, i >> 1)).r; if (h > -500.) { sum += h; n++; } }
  vPos = vec3(vec2(at) * uGrid.w, 0).xzy;
  vPos.y = n > 0. ? sum / n : uRight.w;
  gl_Position = uViewProj * vec4(vPos, 1);
}
)";
}

std::string WaterPass::fragment(const std::string& common, const std::string& lighting) {
  return common + lighting + kSurface + R"(
in vec3 vPos;
out vec4 oCol;
uniform sampler2D uHeight;
void main() {
  // Everything is worked out on a grid of 12 cm squares, so the water is pixelated like the ground.
  vec2 w = (floor(vPos.xz * 8.) + .5) / 8., g = w / uGrid.w - .5, f = fract(g);
  ivec2 i = ivec2(floor(g));
  vec2 a = cell(i), b = cell(i + ivec2(1, 0)), c = cell(i + ivec2(0, 1)), e = cell(i + ivec2(1, 1));
  vec4 k = vec4((1. - f.x) * (1. - f.y), f.x * (1. - f.y), (1. - f.x) * f.y, f.x * f.y) * vec4(greaterThan(vec4(a.r, b.r, c.r, e.r), vec4(-500)));
  float total = k.x + k.y + k.z + k.w;
  if (total < .01) discard;
  vec2 s = (a * k.x + b * k.y + c * k.z + e * k.w) / total;
  float t = uSun.w, bed = texture(uHeight, (w / uGrid.y + .5) / uGrid.x).r, d = s.x - bed;
  if (d <= .01) discard;
  // Slope of the simulated surface, plus two layers of ripples too small to simulate.
  vec2 slope = total > .999 ? vec2(mix(b.r - a.r, e.r - c.r, f.y), mix(c.r - a.r, e.r - b.r, f.x)) / uGrid.w : vec2(0);
  float deep = clamp(d * .3, 0., 1.);
  float n0 = noise(w * .55 + vec2(t * .42, t * .16)), n1 = noise(w * 1.35 - vec2(t * .31, -t * .24)), n2 = noise(w * 3.1 + vec2(-t * .5, t * .37));
  slope += (vec2(n0 - .5, n1 - .5) * .42 + vec2(n1 - n2, n2 - n0) * .16) * (.35 + .65 * deep);
  vec3 n = normalize(vec3(-slope.x, 1, -slope.y));

  vec3 shallow = vec3(.17, .55, .53), mid = vec3(.05, .33, .43), dark = vec3(.025, .15, .27);
  vec3 col = mix(mix(shallow, mid, smoothstep(.1, 2.2, d)), dark, smoothstep(1.8, 9., d));
  col *= uWaterCol.rgb;
  float lift = s.x - uRight.w;
  col = mix(col, vec3(.13, .56, .58), clamp(lift * .55 - .06, 0., .6) * smoothstep(.0, .5, length(slope)));   // light shines through a raised crest
  float sun = sunShadow(vPos + vec3(0, .1, 0), vec3(0, 1, 0));
  col = lit(col, n, vPos, 1.) * 1.12;
  // Sky in the faces that tilt away, and hard little glints of sun.
  float face = 1. - max(dot(n, uBack.xyz), 0.);
  col = mix(col, vec3(.52, .68, .78), smoothstep(.28, .62, face) * .42);
  float glint = dot(reflect(-uSun.xyz, n), uBack.xyz);
  col += vec3(1., .93, .78) * (step(.972, glint) * .55 + step(.93, glint) * .10) * sun * deep;

  // Foam: what the simulation churned up, and a line that washes along the shore.
  float lace = noise(w * 2.1 + vec2(t * .25, -t * .2)) * .6 + noise(w * 5.3 - vec2(t * .3, 0)) * .4;
  float wash = smoothstep(.34, .0, d - .10 * sin(t * 1.3 + n0 * 9.) - .08) * step(uRight.w - 2., bed) * step(bed, uRight.w + .25);
  float foam = max(s.y * .9, wash * .85);
  float white = step(lace, foam - .12) * .85 + step(lace, foam + .06) * .25 * step(.05, foam);
  float shade = .45 + .6 * sun * max(n.y * uSun.y + .25, 0.);
  col = mix(col, vec3(.90, .96, .95) * shade, clamp(white, 0., .92));
  oCol = vec4(col, clamp(max(1. - exp(-.55 * smoothstep(0., .12, d) - .08 - d * .28), white), 0., .88));
}
)";
}

void WaterPass::resize(int cells) {
  n_ = cells; t_ = cells / kTile;
  texels_.assign(size_t(n_) * size_t(n_) * 2, 0);
  for (size_t i = 0; i < texels_.size(); i += 2) texels_[i] = -1000;
  state_.assign(size_t(t_) * size_t(t_), 0);
  dirty_.assign(state_.size(), 0);
  fresh_ = true;
}

void WaterPass::setTile(int tx, int tz, bool wet, bool moving, const float* texels) {
  if (tx < 0 || tz < 0 || tx >= t_ || tz >= t_) return;
  const size_t i = size_t(tx + tz * t_);
  state_[i] = wet ? moving ? 2 : 1 : 0;
  if (!texels) return;
  dirty_[i] = 1;
  for (int z = 0; z < kTile; z++) std::copy(texels + z * kTile * 2, texels + (z + 1) * kTile * 2, &texels_[(size_t(tx) * kTile + size_t(tz * kTile + z) * size_t(n_)) * 2]);
}

void WaterPass::upload() {
  gl::ActiveTexture(gl::TEXTURE0 + 9);
  if (!texture_) {
    gl::GenTextures(1, &texture_);
    gl::GenVertexArrays(1, &vao_);
    gl::GenBuffers(1, &vbo_);
  }
  gl::BindTexture(gl::TEXTURE_2D, texture_);
  if (fresh_) {
    gl::TexImage2D(gl::TEXTURE_2D, 0, int(gl::RG32F), n_, n_, 0, gl::RG, gl::FLOAT, texels_.data());
    for (auto p : {gl::TEXTURE_MIN_FILTER, gl::TEXTURE_MAG_FILTER}) gl::TexParameteri(gl::TEXTURE_2D, p, int(gl::NEAREST));
    fresh_ = false;
  } else {
    // One upload for each run of changed tiles along a row.
    gl::PixelStorei(gl::UNPACK_ROW_LENGTH, n_);
    for (int z = 0; z < t_; z++)
      for (int x = 0; x < t_; x++) {
        if (!dirty_[size_t(x + z * t_)]) continue;
        int end = x;
        while (end < t_ && dirty_[size_t(end + z * t_)]) end++;
        gl::TexSubImage2D(gl::TEXTURE_2D, 0, x * kTile, z * kTile, (end - x) * kTile, kTile, gl::RG, gl::FLOAT, &texels_[(size_t(x) * kTile + size_t(z) * kTile * size_t(n_)) * 2]);
        x = end;
      }
    gl::PixelStorei(gl::UNPACK_ROW_LENGTH, 0);
  }
  std::fill(dirty_.begin(), dirty_.end(), uint8_t(0));
}

int WaterPass::draw(float rest, float groundN, float groundStep, bool coarse, const std::function<bool(Vec3, float)>& inView) {
  if (!n_) return 0;
  upload();
  for (auto& l : list_) l.clear();
  constexpr float size = kTile * kCell;
  for (int z = 0; z < t_; z++)
    for (int x = 0; x < t_; x++) {
      const uint8_t s = state_[size_t(x + z * t_)];
      if (!s || !inView({(float(x) + .5f) * size, rest, (float(z) + .5f) * size}, size)) continue;
      // A flood lies at its own height and follows the ground, so it is never just two triangles.
      const bool flat = s == 1 && std::fabs(texels_[(size_t(x) * kTile + 8 + (size_t(z) * kTile + 8) * size_t(n_)) * 2] - rest) < .05f;
      auto& l = list_[flat ? 0 : 1];
      l.push_back(float(x)); l.push_back(float(z));
    }
  gl::UseProgram(program_);
  auto loc = [&](const char* n) { return gl::GetUniformLocation(program_, n); };
  gl::Uniform4f(loc("uGrid"), groundN, groundStep, float(n_), kCell);
  gl::BindVertexArray(vao_);
  gl::BindBuffer(gl::ARRAY_BUFFER, vbo_);
  gl::EnableVertexAttribArray(0);
  gl::VertexAttribPointer(0, 2, gl::FLOAT, 0, 8, nullptr);
  gl::VertexAttribDivisor(0, 1);
  int triangles = 0;
  for (int i = 0; i < 2; i++) {
    const int tiles = int(list_[i].size() / 2), steps = i == 0 ? 1 : coarse ? 4 : 8;
    if (!tiles) continue;
    gl::BufferData(gl::ARRAY_BUFFER, gl::sizei(list_[i].size() * 4), list_[i].data(), gl::STREAM_DRAW);
    gl::Uniform1i(loc("uSteps"), steps);
    gl::DrawArraysInstanced(gl::TRIANGLES, 0, steps * steps * 6, tiles);
    triangles += steps * steps * 2 * tiles;
  }
  gl::BindVertexArray(0);
  return triangles;
}

}  // namespace neo
