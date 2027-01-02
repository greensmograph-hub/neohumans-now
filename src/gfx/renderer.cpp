#include "gfx/renderer.h"
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <utility>
#include "core/jobs.h"
#include "gfx/font.h"
#include "gfx/gl.h"
#include "gfx/shaders.h"
#include "gfx/skin_shaders.h"
#include "gfx/water_pass.h"

namespace neo {
namespace {

using gl::uint;
constexpr int kMargin = 2;            // spare small pixels round the edge for sub-pixel scrolling
constexpr int kMaxLights = 12, kMaxReveals = 8;
constexpr int kUnitTexels = 68;       // kStride in the body shader
constexpr float kNear = 1, kFar = 260, kEyeDist = 130;

struct Buffer {
  uint id = 0;
  size_t cap = 0;
  void upload(uint target, const void* data, size_t bytes) {
    if (!id) gl::GenBuffers(1, &id);
    gl::BindBuffer(target, id);
    // Orphan, then fill: the driver hands back fresh memory instead of waiting for the GPU.
    if (bytes > cap) cap = bytes + bytes / 2;
    gl::BufferData(target, gl::sizei(cap), nullptr, gl::STREAM_DRAW);
    if (bytes && data) gl::BufferSubData(target, 0, gl::sizei(bytes), data);   // no data: only make room
  }
};

struct FrameBlock {  // matches uniform block Frame
  Mat4 viewProj, shadowVP;
  Vec4 sun, right, up, back;
  Vec4 lightPos[kMaxLights], lightCol[kMaxLights];
  Vec4 misc;
  Vec4 reveal[kMaxReveals];
  Vec4 sunCol, skyCol, bounceCol, waterCol;
};

struct VoxelMesh { uint vao = 0, vbo = 0; int quads = 0; std::array<int, 7> starts{}; };
struct Model { VoxelMesh mesh[2];  // full and half detail
  float radius = 1; Vec3 centre; float voxel = .25f; Vec3 origin; bool used = true; };
struct Body { uint vao = 0, buf[2] = {}; int indices = 0; };
struct GpuInstance { float rows[12]; Color a, b; float param[4]; };
struct UiVertex { float x, y, u, v; Color c; };

const void* offset(size_t n) { return reinterpret_cast<const void*>(n); }

class GlRenderer final : public Renderer {
 public:
  bool init(std::string& err) {
    if (const char* missing = gl::load(glProc)) { err = std::string("OpenGL function missing: ") + missing; return false; }
    using namespace shaders;
    const std::string c = kCommon, l = kLighting, sh = "#define SHADOW\n";
    const char* nothing = "void main() {}\n";
    ok_ = true;
    pVoxel_ = program(c + kVoxelVS, c + l + kVoxelFS);
    pVoxelCut_ = program(c + kVoxelVS, c + "#define REVEAL\n" + l + kVoxelFS);
    pVoxelMark_ = program(c + kVoxelVS, c + kVoxelMarkFS);
    pVoxelS_ = program(c + sh + kVoxelVS, c + nothing);
    pTerrain_ = program(c + kTerrainVS, c + l + kTerrainFS);
    pTerrainS_ = program(c + sh + kTerrainVS, c + nothing);
    pWater_ = program(WaterPass::vertex(c), WaterPass::fragment(c, l));
    water_.init(pWater_);
    pBody_ = program(c + kBodyVS, c + l + kBodyFS);
    pBodyS_ = program(c + sh + kBodyVS, c + nothing);
    const uint skin = program(c + kSkinVS, c + l + kSkinFS), skinShadow = program(c + sh + kSkinVS, c + nothing);
    pFlat_ = program(c + kFlatVS, c + l + kFlatFS);
    pFlatS_ = program(c + sh + kFlatVS, c + "in vec3 vPos; in vec4 vCol;\n" + nothing);
    pParticle_ = program(c + kParticleVS, c + l + kParticleFS);
    pBloom_ = program(kScreenVS, kBloomFS);
    pResolve_ = program(kScreenVS, kResolveFS);
    pUi_ = program(kUiVS, kUiFS);
    if (!ok_) { err = error_; return false; }
    for (auto& [p, names] : std::vector<std::pair<uint, std::vector<std::pair<const char*, int>>>>{
             {pVoxel_, {{"uShadow", 0}, {"uShadowMoving", 8}, {"uMaterials", 1}}}, {pVoxelCut_, {{"uShadow", 0}, {"uShadowMoving", 8}, {"uMaterials", 1}}}, {pVoxelMark_, {{"uMaterials", 1}}}, {pVoxelS_, {{"uMaterials", 1}}}, {pTerrain_, {{"uShadow", 0}, {"uShadowMoving", 8}, {"uGround", 2}, {"uHeight", 3}}},
             {pWater_, {{"uShadow", 0}, {"uShadowMoving", 8}, {"uHeight", 3}, {"uWater", 9}}}, {pBody_, {{"uShadow", 0}, {"uShadowMoving", 8}, {"uUnits", 4}}}, {pBodyS_, {{"uUnits", 4}}}, {skin, {{"uShadow", 0}, {"uShadowMoving", 8}}}, {pFlat_, {{"uShadow", 0}, {"uShadowMoving", 8}}},
             {pParticle_, {{"uShadow", 0}, {"uShadowMoving", 8}}}, {pBloom_, {{"uTex", 5}}}, {pResolve_, {{"uTex", 5}, {"uDepth", 6}, {"uBloom", 7}, {"uMark", 10}}}, {pUi_, {{"uTex", 5}}}}) {
      gl::UseProgram(p);
      for (auto& [n, unit] : names) gl::Uniform1i(gl::GetUniformLocation(p, n), unit);
    }
    skins_.init(skin, skinShadow);

    gl::GenVertexArrays(1, &emptyVao_);
    gl::GenBuffers(1, &frameUbo_);
    gl::PixelStorei(gl::UNPACK_ALIGNMENT, 1);
    gl::PixelStorei(gl::PACK_ALIGNMENT, 1);

    // Index pattern shared by every voxel mesh.
    std::vector<uint32_t> idx;
    for (uint32_t q = 0; q < 65536; q++) for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) idx.push_back(q * 4 + k);
    gl::GenBuffers(1, &quadIbo_);
    gl::BindVertexArray(0);
    gl::BindBuffer(gl::ELEMENT_ARRAY_BUFFER, quadIbo_);
    gl::BufferData(gl::ELEMENT_ARRAY_BUFFER, gl::sizei(idx.size() * 4), idx.data(), gl::STATIC_DRAW);

    std::vector<Color> mats(512);
    for (int i = 0; i < mat::Count; i++) {
      mats[size_t(i)] = material(uint8_t(i)).color;
      mats[size_t(256 + i)] = {uint8_t(material(uint8_t(i)).pattern), uint8_t(i == mat::TintA ? 1 : i == mat::TintB ? 2 : 0), 0, 255};
    }
    matTex_ = texture(gl::RGBA8, 256, 2, gl::RGBA, gl::UNSIGNED_BYTE, mats.data(), gl::NEAREST);

    gl::GenFramebuffers(2, shadowFbo_);
    makeShadowMaps();
    gl::GenQueries(kQueries, queries_);
    if (const uint8_t* name = gl::GetString(gl::RENDERER)) chip_ = reinterpret_cast<const char*>(name);

    gl::GenTextures(1, &unitTex_);
    buildFont();
    streamVao(flatVao_, flatVbo_, sizeof(Vertex3), {{0, 3, gl::FLOAT, false, 0}, {1, 4, gl::UNSIGNED_BYTE, true, 12}}, 0);
    streamVao(partVao_, partVbo_, sizeof(Particle), {{0, 4, gl::FLOAT, false, 0}, {1, 4, gl::UNSIGNED_BYTE, true, 16}, {2, 2, gl::FLOAT, false, 20}}, 1);
    streamVao(uiVao_, uiVbo_, sizeof(UiVertex), {{0, 2, gl::FLOAT, false, 0}, {1, 2, gl::FLOAT, false, 8}, {2, 4, gl::UNSIGNED_BYTE, true, 16}}, 0);
    instVbo_.upload(gl::ARRAY_BUFFER, nullptr, 1024);
    gl::BindFramebuffer(gl::FRAMEBUFFER, 0);
    if (uint e = gl::GetError()) { err = "OpenGL error " + std::to_string(e) + " during start-up"; return false; }
    return true;
  }

  void setQuality(const Quality& q) override { wanted_ = q; changed_ = true; }
  std::string chip() const override { return chip_; }
  void daylight(const Daylight& d) override { daylight_ = d; }

  // ---- assets ----
  ModelId addModel(const Volume& v, float size, Vec3 origin, bool rounded) override {
    std::vector<VoxelVertex> verts;
    auto mesh = rounded ? meshRounded : meshVolume;
    mesh(v, verts);
    Model m;
    buildMesh(m.mesh[0], verts);
    verts.clear();
    mesh(halved(v, false), verts);
    // A half-size rounded quad covers four times the area. If less than
    // half the surface survives, use the full model even from a distance.
    if (!rounded || verts.size() * 2 >= size_t(m.mesh[0].quads)) buildMesh(m.mesh[1], verts);
    m.voxel = size;
    m.origin = origin;
    m.centre = Vec3{float(v.nx) * .5f, float(v.ny) * .5f, float(v.nz) * .5f} - origin;
    m.centre *= size;
    m.radius = length(Vec3{float(v.nx), float(v.ny), float(v.nz)}) * .5f * size;
    for (size_t i = 0; i < models_.size(); i++) if (!models_[i].used) { models_[i] = m; return ModelId(i); }
    models_.push_back(m);
    return ModelId(models_.size() - 1);
  }
  void removeModel(ModelId id) override {
    Model& m = models_[size_t(id)];
    if (!m.used) return;
    for (auto& mesh : m.mesh) dropMesh(mesh);
    m.used = false;
  }
  BodyId addBody(const BodyMesh& m) override {
    Body b;
    gl::GenVertexArrays(1, &b.vao);
    gl::GenBuffers(2, b.buf);
    bodies_.push_back(b);
    bodyDraws_.emplace_back();
    updateBody(BodyId(bodies_.size() - 1), m);
    return BodyId(bodies_.size() - 1);
  }
  void updateBody(BodyId id, const BodyMesh& m) override {
    Body& b = bodies_[size_t(id)];
    gl::BindVertexArray(b.vao);
    gl::BindBuffer(gl::ARRAY_BUFFER, b.buf[0]);
    gl::BufferData(gl::ARRAY_BUFFER, gl::sizei(m.vertices.size() * sizeof(BodyVertex)), m.vertices.data(), gl::STATIC_DRAW);
    attrib(0, 3, gl::FLOAT, false, sizeof(BodyVertex), 0);
    attrib(1, 4, gl::BYTE, true, sizeof(BodyVertex), 12);
    gl::EnableVertexAttribArray(2);
    gl::VertexAttribIPointer(2, 4, gl::UNSIGNED_BYTE, sizeof(BodyVertex), offset(16));
    gl::EnableVertexAttribArray(3);
    gl::VertexAttribIPointer(3, 1, gl::UNSIGNED_BYTE, sizeof(BodyVertex), offset(15));
    attrib(4, 2, gl::SHORT, true, sizeof(BodyVertex), 20);
    gl::BindBuffer(gl::ELEMENT_ARRAY_BUFFER, b.buf[1]);
    gl::BufferData(gl::ELEMENT_ARRAY_BUFFER, gl::sizei(m.indices.size() * 2), m.indices.data(), gl::STATIC_DRAW);
    gl::BindVertexArray(0);
    b.indices = int(m.indices.size());
  }
  SkinId addSkin(const SkinMesh lod[2], int bones, float height) override { return skins_.add(lod, bones, height); }
  void updateSkin(SkinId id, const SkinMesh lod[2], int bones, float height) override { skins_.update(id, lod, bones, height); }
  void removeSkin(SkinId id) override { skins_.remove(id); }

  // ---- map ----
  void setTerrain(const std::vector<float>& h, int n, float step, const std::vector<uint8_t>& ground, int groundN, float water) override {
    terrainN_ = n; terrainStep_ = step; waterLevel_ = water;
    water_.resize(int(float(n - 1) * step / WaterPass::kCell));
    if (!terrainVao_) { gl::GenVertexArrays(1, &terrainVao_); gl::GenBuffers(1, &terrainVbo_); gl::GenBuffers(1, &terrainIbo_); }
    gl::BindVertexArray(terrainVao_);
    gl::BindBuffer(gl::ARRAY_BUFFER, terrainVbo_);
    gl::BufferData(gl::ARRAY_BUFFER, gl::sizei(h.size() * 4), h.data(), gl::DYNAMIC_DRAW);
    attrib(0, 1, gl::FLOAT, false, 4, 0);
    std::vector<uint32_t> idx;  // one patch at full detail, then one at half
    for (int step = 1; step <= 2; step++) for (int z = 0; z < kPatch; z += step) for (int x = 0; x < kPatch; x += step) {
      const uint32_t k = uint32_t(step), a = uint32_t(x + z * n), b = a + k, c = a + k * uint32_t(n), d = c + k;
      for (uint32_t i : {a, c, b, b, c, d}) idx.push_back(i);
    }
    gl::BindBuffer(gl::ELEMENT_ARRAY_BUFFER, terrainIbo_);
    gl::BufferData(gl::ELEMENT_ARRAY_BUFFER, gl::sizei(idx.size() * 4), idx.data(), gl::STATIC_DRAW);
    gl::BindVertexArray(0);
    if (heightTex_) gl::DeleteTextures(1, &heightTex_);
    if (groundTex_) gl::DeleteTextures(1, &groundTex_);
    heightTex_ = texture(gl::R32F, n, n, gl::RED, gl::FLOAT, h.data(), gl::LINEAR);
    groundTex_ = texture(gl::R8, groundN, groundN, gl::RED, gl::UNSIGNED_BYTE, ground.data(), gl::NEAREST);
    groundN_ = groundN;
    for (auto& lod : chunks_) { for (auto& m : lod) dropMesh(m); lod.clear(); }
    shadowStale_ = true; shadowCachedHalf_ = 0;
    patchSpan_.assign(size_t((n - 1) / kPatch) * size_t((n - 1) / kPatch), {});
    measurePatches(h, 0, n - 1);
  }
  void updateHeights(const std::vector<float>& h, int z0, int z1) override {
    shadowStale_ = true;
    measurePatches(h, z0, z1);
    const size_t first = size_t(z0) * size_t(terrainN_), count = size_t(z1 - z0 + 1) * size_t(terrainN_);
    gl::BindBuffer(gl::ARRAY_BUFFER, terrainVbo_);
    gl::BufferSubData(gl::ARRAY_BUFFER, gl::sizei(first * 4), gl::sizei(count * 4), &h[first]);
    gl::ActiveTexture(gl::TEXTURE0 + 3);
    gl::BindTexture(gl::TEXTURE_2D, heightTex_);
    gl::TexSubImage2D(gl::TEXTURE_2D, 0, 0, z0, terrainN_, z1 - z0 + 1, gl::RED, gl::FLOAT, &h[first]);
  }
  void updateGround(const std::vector<uint8_t>& g, int x0, int z0, int x1, int z1) override {
    gl::ActiveTexture(gl::TEXTURE0 + 2);
    gl::BindTexture(gl::TEXTURE_2D, groundTex_);
    gl::PixelStorei(gl::UNPACK_ROW_LENGTH, groundN_);
    gl::TexSubImage2D(gl::TEXTURE_2D, 0, x0, z0, x1 - x0 + 1, z1 - z0 + 1, gl::RED, gl::UNSIGNED_BYTE, &g[size_t(x0) + size_t(groundN_) * size_t(z0)]);
    gl::PixelStorei(gl::UNPACK_ROW_LENGTH, 0);
  }
  void syncVoxels(VoxelWorld& w, int maxChunks) override {
    const size_t total = size_t(w.chunkCount());
    if (chunks_[0].size() != total) {
      for (auto& lod : chunks_) lod.assign(total, {});
      chunkPos_.resize(total);
      queued_.assign(total, 0);
      pending_.clear();
      for (int i = 0; i < w.chunkCount(); i++) { IVec3 c = w.chunkCoord(i); chunkPos_[size_t(i)] = Vec3{float(c.x), float(c.y), float(c.z)} * kChunkMetres; }
    }
    for (int i : w.takeDirty()) if (!queued_[size_t(i)]) { queued_[size_t(i)] = 1; pending_.push_back(i); }
    if (pending_.empty()) return;
    const int n = std::min(maxChunks, int(pending_.size()));
    std::vector<std::vector<VoxelVertex>> out(static_cast<size_t>(n) * 2);
    parallelFor(n, [&](int k) {
      thread_local Volume pad;
      if (!w.paddedChunk(pending_[size_t(k)], pad)) return;
      meshPadded(pad, out[size_t(k) * 2]);
      meshPadded(halved(pad, true), out[size_t(k) * 2 + 1]);
    });
    for (int k = 0; k < n; k++) {
      const size_t at = size_t(pending_[size_t(k)]);
      queued_[at] = 0;
      for (size_t lod = 0; lod < 2; lod++) buildMesh(chunks_[lod][at], out[size_t(k) * 2 + lod]);
    }
    pending_.erase(pending_.begin(), pending_.begin() + n);
    shadowStale_ = true;
  }

  // ---- frame ----
  void begin(Camera& c, int fbW, int fbH, float time) override {
    if (std::exchange(changed_, false)) {
      quality_ = wanted_;
      if (shadowSize_[0] != quality_.shadowScenery || shadowSize_[1] != quality_.shadowMoving) makeShadowMaps();
    }
    fbW_ = std::max(fbW, 16); fbH_ = std::max(fbH, 16); time_ = time;
    scale_ = std::max(1, int(std::round(float(fbH_) / float(quality_.lines))));
    const int w = (fbW_ + scale_ - 1) / scale_ + 2 * kMargin, h = (fbH_ + scale_ - 1) / scale_ + 2 * kMargin;
    if (w != lowW_ || h != lowH_) resize(w, h);

    const float cp = std::cos(c.pitch), sp = std::sin(c.pitch);
    c.back = {std::sin(c.yaw) * cp, sp, std::cos(c.yaw) * cp};
    c.right = {std::cos(c.yaw), 0, -std::sin(c.yaw)};
    c.up = cross(c.back, c.right);
    c.halfW = float(w) * .5f / c.pixelsPerMetre;
    c.halfH = float(h) * .5f / c.pixelsPerMetre;
    // Snap to whole small pixels, and keep the remainder for the blow-up.
    const float ppm = c.pixelsPerMetre;
    const float a = dot(c.focus, c.right) * ppm, b = dot(c.focus, c.up) * ppm;
    const float sa = std::round(a), sb = std::round(b);
    sub_ = {a - sa, b - sb};
    cam_ = c;
    cam_.focus = c.focus + c.right * ((sa - a) / ppm) + c.up * ((sb - b) / ppm);

    FrameBlock& f = frame_;
    const Vec3 eye = cam_.focus + c.back * kEyeDist;
    f.viewProj = ortho(c.halfW, c.halfH, kNear, kFar) * viewMatrix(eye, c.right, c.up, c.back);
    sun_ = normalize(Vec3{-.42f, .70f, .50f});  // over the left shoulder at the starting view, so shadows show
    // The shadow maps cover a patch wider than the view and stay put until the camera leaves it, so
    // the scenery's shadows are only redrawn when they have to be, and their edges never crawl.
    shadowR_ = normalize(cross({0, 1, 0}, sun_)); shadowU_ = cross(sun_, shadowR_);
    const float need = std::max(c.halfW, c.halfH / std::max(sp, .3f)) * 1.06f + 3;
    const Vec3 off = cam_.focus - shadowCentre_;
    const float drift = std::max(std::fabs(dot(off, shadowR_)), std::fabs(dot(off, shadowU_)));
    shadowAge_++;
    shadowMoved_ = need + drift > shadowHalf_ || shadowHalf_ > need * 1.9f || !shadowCachedHalf_;
    if (shadowMoved_) { shadowHalf_ = shadowCachedHalf_ = need * 1.3f; shadowCentre_ = cam_.focus; }
    redrawScenery_ = shadowMoved_ || (shadowStale_ && shadowAge_ >= 4);
    const float texel = 2 * shadowHalf_ / float(shadowSize_[1]);
    f.shadowVP = ortho(shadowHalf_, shadowHalf_, 1, 300) * viewMatrix(shadowCentre_ + sun_ * 150, shadowR_, shadowU_, sun_);
    lod_ = c.pixelsPerMetre * kVoxel < quality_.halfDetail ? 1 : 0;
    f.sun = {sun_.x, sun_.y, sun_.z, time};
    f.right = {c.right.x, c.right.y, c.right.z, waterLevel_};
    f.up = {c.up.x, c.up.y, c.up.z, 0};
    f.back = {c.back.x, c.back.y, c.back.z, 0};
    f.misc = {0, texel, 0, 0};
    f.sunCol = {daylight_.sun.x, daylight_.sun.y, daylight_.sun.z, 0};
    f.skyCol = {daylight_.sky.x, daylight_.sky.y, daylight_.sky.z, 0};
    f.bounceCol = {daylight_.bounce.x, daylight_.bounce.y, daylight_.bounce.z, 0};
    f.waterCol = {daylight_.water.x, daylight_.water.y, daylight_.water.z, 0};
    daylight_ = {};
    reveals_ = 0;
    lights_.clear(); overlay_.clear(); glow_.clear(); solid_.clear(); markedCloth_.clear(); markedBodies_.clear();
    marked_ = false;
    cubes_.clear(); puffs_.clear(); hot_.clear();
    for (auto& set : draws_) { set.resize(models_.size() * 2); for (auto& d : set) d.clear(); }
    for (auto& d : bodyDraws_) d.clear();
    skins_.begin(c.pixelsPerMetre, time);
    flash_ = {0, 0, 0, 0};
    stats_ = {};
  }
  bool inView(Vec3 p, float r) const {
    Vec3 d = p - cam_.focus;
    return std::fabs(dot(d, cam_.right)) < cam_.halfW + r && std::fabs(dot(d, cam_.up)) < cam_.halfH + r;
  }
  bool inShadow(Vec3 p, float r) const {
    Vec3 d = p - shadowCentre_;
    return std::fabs(dot(d, shadowR_)) < shadowHalf_ + r && std::fabs(dot(d, shadowU_)) < shadowHalf_ + r;
  }
  // True for anything worth submitting: on screen, or near enough to cast a shadow onto it.
  bool visible(Vec3 p, float r) const override { return inView(p, r + 7); }
  bool sceneryVisible(Vec3 p, float r) const override { return inView(p, r) || (redrawScenery_ && inShadow(p, r)); }
  void waterTile(int tx, int tz, bool wet, bool moving, const float* texels) override { water_.setTile(tx, tz, wet, moving, texels); }
  void sceneryChanged() override { shadowStale_ = true; }

  void model(const ModelInstance& m) override {
    const Model& md = models_[size_t(m.model)];
    GpuInstance g;
    // Fold the voxel size and origin into the matrix, so the shader works in voxels.
    const float* k = m.xform.m;
    const float size = length(Vec3{k[0], k[1], k[2]});
    const bool half = md.voxel * size * cam_.pixelsPerMetre < quality_.halfDetail && md.mesh[1].quads;
    const float s = md.voxel, sv = half ? s * 2 : s;
    for (int r = 0; r < 3; r++) {
      g.rows[r * 4] = k[r] * sv; g.rows[r * 4 + 1] = k[4 + r] * sv; g.rows[r * 4 + 2] = k[8 + r] * sv;
      g.rows[r * 4 + 3] = k[12 + r] - s * (k[r] * md.origin.x + k[4 + r] * md.origin.y + k[8 + r] * md.origin.z);
    }
    g.a = m.tintA; g.b = m.tintB;
    g.param[0] = m.flash; g.param[1] = m.emissive; g.param[2] = 0; g.param[3] = float(m.outline) / 255;
    const size_t slot = size_t(m.model) * 2 + (half ? 1 : 0);
    if (slot >= draws_[0].size()) for (auto& set : draws_) set.resize(models_.size() * 2);  // models can be added mid-frame
    if (!m.fixed) { draws_[Moving][slot].push_back(g); if (m.outline != Outline::None) { draws_[Marked][slot].push_back(g); marked_ = true; } return; }
    const Vec3 at = transform(m.xform, md.centre);
    if (inView(at, md.radius * size)) draws_[Scenery][slot].push_back(g);
    if (redrawScenery_) draws_[SceneryShadow][slot].push_back(g);
  }
  void body(const BodyInstance& b) override {
    auto& d = bodyDraws_[size_t(b.body)];
    const size_t at = d.size();
    if (b.outline != Outline::None) { markedBodies_.push_back({size_t(b.body), int(at / kUnitTexels)}); marked_ = true; }
    d.resize(at + kUnitTexels);
    Vec4* t = &d[at];
    for (int i = 0; i < kBones; i++) for (int r = 0; r < 3; r++) { const float* m = b.bones[i].m; *t++ = {m[r], m[4 + r], m[8 + r], m[12 + r]}; }
    const Costume& c = *b.costume;
    auto col = [](Color k, float w = 0) { Vec3 v = toVec3(k); return Vec4{v.x, v.y, v.z, w}; };
    *t++ = col(c.skin, b.fade); *t++ = col(c.hair); *t++ = col(c.torso); *t++ = col(c.legs); *t++ = col(c.gloves); *t++ = col(c.boots); *t++ = col(c.accent); *t++ = col(c.mask);
    *t++ = {float(c.maskStyle), float(b.outline), float(c.pattern), c.trunks ? 1.f : 0.f};
    *t++ = {c.sleeves, c.gloveStart, c.bootStart, b.flash};
    *t++ = col(b.glow, float(b.glow.a) / 255.f);
    *t++ = col(b.silhouette, float(b.silhouette.a) / 255.f);
    for (const Vec4& e : c.extra) *t++ = e;
  }
  void skin(const SkinInstance& s) override { skins_.submit(s); marked_ |= s.outline != 0; }
  void solid(const Vertex3* v, int n, Outline o) override {
    solid_.insert(solid_.end(), v, v + n);
    if (o == Outline::None) return;
    for (int i = 0; i < n; i++) markedCloth_.push_back({v[i].pos, {uint8_t(o), 0, 0, 255}});
    marked_ = true;
  }
  void overlay(const Vertex3* v, int n) override { overlay_.insert(overlay_.end(), v, v + n); }
  void glow(const Vertex3* v, int n) override { glow_.insert(glow_.end(), v, v + n); }
  void particles(const std::vector<Particle>& ps) override {
    for (auto& p : ps) if (inView(p.pos, p.size)) (p.soft < .5f ? cubes_ : p.soft < 1.5f ? puffs_ : hot_).push_back(p);
  }
  void light(const Light& l) override { if (inView(l.pos, l.radius)) lights_.push_back(l); }
  void reveal(Vec3 p, float r) override { if (reveals_ < kMaxReveals && inView(p, r)) frame_.reveal[reveals_++] = {p.x, p.y, p.z, r}; }
  void setFlash(Color c) override { flash_ = {c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f}; }

  void end() override {
    startTimer();
    // Strongest lights win the few slots.
    std::sort(lights_.begin(), lights_.end(), [](const Light& a, const Light& b) { return a.radius * (a.color.x + a.color.y + a.color.z) > b.radius * (b.color.x + b.color.y + b.color.z); });
    const int nl = std::min(int(lights_.size()), quality_.lights);
    for (int i = 0; i < nl; i++) { auto& l = lights_[size_t(i)]; frame_.lightPos[i] = {l.pos.x, l.pos.y, l.pos.z, l.radius}; frame_.lightCol[i] = {l.color.x, l.color.y, l.color.z, 0}; }
    frame_.misc.x = float(nl);
    frame_.misc.z = float(reveals_);
    gl::BindBuffer(gl::UNIFORM_BUFFER, frameUbo_);
    gl::BufferData(gl::UNIFORM_BUFFER, sizeof frame_, &frame_, gl::DYNAMIC_DRAW);
    gl::BindBufferBase(gl::UNIFORM_BUFFER, 0, frameUbo_);
    uploadInstances();
    skins_.upload();
    bindTextures();

    gl::Enable(gl::DEPTH_TEST);
    gl::Enable(gl::CULL_FACE);
    gl::DepthFunc(gl::LEQUAL);
    gl::DepthMask(1);
    gl::Disable(gl::BLEND);

    gl::Enable(gl::POLYGON_OFFSET_FILL);
    gl::PolygonOffset(1.5f, 3);
    frameNo_++;
    for (int i = redrawScenery_ ? 0 : 1; i < 2; i++) {
      if (i == 1 && !shadowMoved_ && frameNo_ % quality_.shadowEvery) continue;   // a frame old, and nobody can tell
      gl::BindFramebuffer(gl::FRAMEBUFFER, shadowFbo_[i]);
      gl::Viewport(0, 0, shadowSize_[i], shadowSize_[i]);
      gl::Clear(gl::DEPTH_BUFFER_BIT);
      if (i == 0) { ground(true); chunks(true); models(SceneryShadow, true); }
      else { models(Moving, true); drawBodies(pBodyS_, false); skins_.draw(SkinPass::Shadow, stats_.draws, stats_.triangles); cloth(true); }
    }
    if (redrawScenery_) { shadowStale_ = false; shadowAge_ = 0; }
    gl::Disable(gl::POLYGON_OFFSET_FILL);

    gl::BindFramebuffer(gl::FRAMEBUFFER, sceneFbo_);
    gl::Viewport(0, 0, lowW_, lowH_);
    gl::ClearColor(.20f, .24f, .28f, 0);
    gl::Clear(gl::COLOR_BUFFER_BIT | gl::DEPTH_BUFFER_BIT);
    bind(0, gl::TEXTURE_2D, shadowTex_[0]);
    bind(8, gl::TEXTURE_2D, shadowTex_[1]);
    chunks(false);
    models(Scenery, false);
    models(Moving, false);
    ground(false);
    // People hidden behind buildings show through as a flat pattern. Done before they are drawn
    // themselves, so that only the city can hide them and not their own arms and legs.
    gl::DepthFunc(gl::GREATER);
    gl::DepthMask(0);
    drawBodies(pBody_, true);
    skins_.draw(SkinPass::Hidden, stats_.draws, stats_.triangles);
    gl::DepthFunc(gl::LEQUAL);
    gl::DepthMask(1);
    drawBodies(pBody_, false);
    skins_.draw(SkinPass::Solid, stats_.draws, stats_.triangles);
    cloth(false);
    drawParticles(cubes_);

    if (marked_) markPass();

    gl::Enable(gl::BLEND);
    gl::BlendFuncSeparate(gl::SRC_ALPHA, gl::ONE_MINUS_SRC_ALPHA, gl::ZERO, gl::ONE_MINUS_SRC_ALPHA);
    gl::DepthMask(1);
    gl::Disable(gl::CULL_FACE);
    count(water_.draw(waterLevel_, float(terrainN_), terrainStep_, lod_ != 0, [this](Vec3 p, float r) { return inView(p, r); }));
    gl::DepthMask(0);
    gl::Enable(gl::POLYGON_OFFSET_FILL);
    gl::PolygonOffset(-2, -6);
    drawFlat(pFlat_, overlay_, 0);
    gl::Disable(gl::POLYGON_OFFSET_FILL);
    drawParticles(puffs_);
    gl::BlendFuncSeparate(gl::ONE, gl::ONE, gl::ONE, gl::ONE);
    drawParticles(hot_);
    drawFlat(pFlat_, glow_, 2);
    gl::Disable(gl::BLEND);
    gl::Disable(gl::DEPTH_TEST);

    // Bloom at quarter size.
    gl::BindVertexArray(emptyVao_);
    gl::UseProgram(pBloom_);
    const int bw = std::max(lowW_ / 4, 1), bh = std::max(lowH_ / 4, 1);
    gl::Viewport(0, 0, bw, bh);
    for (int i = 0; i < 2; i++) {
      gl::BindFramebuffer(gl::FRAMEBUFFER, bloomFbo_[i]);
      if (!quality_.bloom) { if (bloomDark_) continue; gl::ClearColor(0, 0, 0, 0); gl::Clear(gl::COLOR_BUFFER_BIT); continue; }
      bind(5, gl::TEXTURE_2D, i ? bloomTex_[0] : sceneTex_);
      gl::Uniform1i(loc(pBloom_, "uFirst"), i == 0);
      gl::Uniform2f(loc(pBloom_, "uStep"), i ? 0.f : 1.f / float(bw), i ? 1.f / float(bh) : 0.f);
      gl::DrawArrays(gl::TRIANGLES, 0, 3);
    }
    bloomDark_ = !quality_.bloom;
    gl::BindFramebuffer(gl::FRAMEBUFFER, finalFbo_);
    gl::Viewport(0, 0, lowW_, lowH_);
    gl::UseProgram(pResolve_);
    bind(5, gl::TEXTURE_2D, sceneTex_);
    bind(6, gl::TEXTURE_2D, depthTex_);
    bind(7, gl::TEXTURE_2D, bloomTex_[1]);
    bind(10, gl::TEXTURE_2D, markTex_);
    gl::Uniform1i(loc(pResolve_, "uMarked"), marked_);
    gl::Uniform4f(loc(pResolve_, "uFlash"), flash_.x, flash_.y, flash_.z, flash_.w);
    gl::Uniform1f(loc(pResolve_, "uDepthRange"), kFar - kNear);
    gl::DrawArrays(gl::TRIANGLES, 0, 3);

    // Blow up. The spare margin slides by the sub-pixel remainder.
    gl::BindFramebuffer(gl::READ_FRAMEBUFFER, finalFbo_);
    gl::BindFramebuffer(gl::DRAW_FRAMEBUFFER, 0);
    gl::Viewport(0, 0, fbW_, fbH_);
    blitOrigin(blitX_, blitY_);
    gl::BlitFramebuffer(0, 0, lowW_, lowH_, blitX_, blitY_, blitX_ + lowW_ * scale_, blitY_ + lowH_ * scale_, gl::COLOR_BUFFER_BIT, gl::NEAREST);
    gl::BindFramebuffer(gl::FRAMEBUFFER, 0);
    stopTimer();
    stats_.gpuMs = gpuMs_;
    stats_.lowW = lowW_; stats_.lowH = lowH_; stats_.pixelScale = scale_;
  }

  // ---- interface ----
  void rect(float x, float y, float w, float h, Color c) override { quad(x, y, w, h, kWhiteU, kWhiteV, kWhiteU, kWhiteV, c, 0); }
  void triangle(Vec2 a, Vec2 b, Vec2 c, Color k) override { for (Vec2 p : {a, b, c}) ui_.push_back({p.x, p.y, kWhiteU, kWhiteV, k}); }
  void line(Vec2 a, Vec2 b, float w, Color c) override {
    Vec2 d = normalize(b - a), n{-d.y * w * .5f, d.x * w * .5f};
    triangle(a + n, b + n, b - n, c);
    triangle(a + n, b - n, a - n, c);
  }
  void text(float x, float y, float s, const std::string& str, Color c, float slant) override {
    const float x0 = x;
    for (unsigned char ch : str) {
      if (ch == '\n') { x = x0; y += 10 * s; continue; }
      if (ch > 32 && ch < 127) { const int i = ch - 32; const float u = float(i % 16 * 8) / 128, v = float(i / 16 * 8) / 64; quad(x, y, 6 * s, 8 * s, u, v, u + 6.f / 128, v + 8.f / 64, c, slant * s); }
      x += 6 * s;
    }
  }
  void setMinimap(const std::vector<Color>& px, int w, int h) override {
    if (!miniTex_) miniTex_ = texture(gl::RGBA8, w, h, gl::RGBA, gl::UNSIGNED_BYTE, px.data(), gl::NEAREST);
    else { bind(5, gl::TEXTURE_2D, miniTex_); gl::TexSubImage2D(gl::TEXTURE_2D, 0, 0, 0, w, h, gl::RGBA, gl::UNSIGNED_BYTE, px.data()); }
  }
  void minimapQuad(Vec2 p[4], Vec2 uv[4]) override {
    flushUi();
    for (int i : {0, 1, 2, 0, 2, 3}) ui_.push_back({p[i].x, p[i].y, uv[i].x, uv[i].y, Color{}});
    flushWith(miniTex_);
  }
  void flushUi() override { flushWith(fontTex_); }

  void readPixels(int w, int h, std::vector<uint8_t>& out) override {
    std::vector<uint8_t> raw(size_t(w) * size_t(h) * 3);
    gl::ReadBuffer(gl::BACK);
    gl::ReadPixels(0, 0, w, h, gl::RGB, gl::UNSIGNED_BYTE, raw.data());
    out.resize(raw.size());
    for (int y = 0; y < h; y++) std::memcpy(&out[size_t(y) * size_t(w) * 3], &raw[size_t(h - 1 - y) * size_t(w) * 3], size_t(w) * 3);
  }
  const RenderStats& stats() const override { return stats_; }

  Vec2 project(Vec3 p) const override {
    Vec3 d = p - cam_.focus;
    int bx, by;
    blitOrigin(bx, by);
    const float lx = (dot(d, cam_.right) / cam_.halfW * .5f + .5f) * float(lowW_), ly = (dot(d, cam_.up) / cam_.halfH * .5f + .5f) * float(lowH_);
    return {lx * float(scale_) + float(bx), float(fbH_) - (ly * float(scale_) + float(by))};
  }
  void pickRay(Vec2 s, Vec3& o, Vec3& dir) const override {
    int bx, by;
    blitOrigin(bx, by);
    const float nx = ((s.x - float(bx)) / float(scale_) / float(lowW_) * 2 - 1) * cam_.halfW, ny = ((float(fbH_) - s.y - float(by)) / float(scale_) / float(lowH_) * 2 - 1) * cam_.halfH;
    o = cam_.focus + cam_.right * nx + cam_.up * ny + cam_.back * kEyeDist;
    dir = cam_.back * -1.f;
  }

 private:
  static constexpr int kPatch = 32;  // terrain cells per draw
  static constexpr float kWhiteU = 124.5f / 128, kWhiteV = 60.5f / 64;
  struct Attr { uint i; int n; uint type; bool norm; size_t off; };

  uint shader(uint type, const std::string& src) {
    uint s = gl::CreateShader(type);
    const char* p = src.c_str();
    gl::ShaderSource(s, 1, &p, nullptr);
    gl::CompileShader(s);
    int ok = 0;
    gl::GetShaderiv(s, gl::COMPILE_STATUS, &ok);
    if (!ok) { char log[2048] = {}; gl::GetShaderInfoLog(s, sizeof log, nullptr, log); ok_ = false; error_ += std::string("shader: ") + log; }
    return s;
  }
  uint program(const std::string& vs, const std::string& fs) {
    uint p = gl::CreateProgram(), v = shader(gl::VERTEX_SHADER, vs), f = shader(gl::FRAGMENT_SHADER, fs);
    gl::AttachShader(p, v);
    gl::AttachShader(p, f);
    gl::LinkProgram(p);
    int ok = 0;
    gl::GetProgramiv(p, gl::LINK_STATUS, &ok);
    if (!ok) { char log[2048] = {}; gl::GetProgramInfoLog(p, sizeof log, nullptr, log); ok_ = false; error_ += std::string("link: ") + log; }
    gl::DeleteShader(v);
    gl::DeleteShader(f);
    uint b = gl::GetUniformBlockIndex(p, "Frame");
    if (b != ~0u) gl::UniformBlockBinding(p, b, 0);
    return p;
  }
  int loc(uint p, const char* n) {
    for (auto& l : locs_) if (l.p == p && !std::strcmp(l.n, n)) return l.at;
    locs_.push_back({p, n, gl::GetUniformLocation(p, n)});
    return locs_.back().at;
  }
  uint texture(uint internal, int w, int h, uint fmt, uint type, const void* px, uint filter) {
    uint t;
    gl::GenTextures(1, &t);
    bind(5, gl::TEXTURE_2D, t);
    gl::TexImage2D(gl::TEXTURE_2D, 0, int(internal), w, h, 0, fmt, type, px);
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MIN_FILTER, int(filter));
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MAG_FILTER, int(filter));
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_WRAP_S, int(gl::CLAMP_TO_EDGE));
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_WRAP_T, int(gl::CLAMP_TO_EDGE));
    return t;
  }
  void bind(int unit, uint target, uint tex) { gl::ActiveTexture(gl::TEXTURE0 + uint(unit)); gl::BindTexture(target, tex); }
  void attrib(uint i, int n, uint type, bool norm, size_t stride, size_t off) { gl::EnableVertexAttribArray(i); gl::VertexAttribPointer(i, n, type, norm, int(stride), offset(off)); }
  void streamVao(uint& vao, Buffer& b, size_t stride, std::initializer_list<Attr> attrs, uint divisor) {
    gl::GenVertexArrays(1, &vao);
    gl::BindVertexArray(vao);
    b.upload(gl::ARRAY_BUFFER, nullptr, stride * 64);
    for (auto& a : attrs) { attrib(a.i, a.n, a.type, a.norm, stride, a.off); gl::VertexAttribDivisor(a.i, divisor); }
    gl::BindVertexArray(0);
  }
  void makeShadowMaps() {
    shadowSize_[0] = quality_.shadowScenery; shadowSize_[1] = quality_.shadowMoving;
    for (int i = 0; i < 2; i++) {
      if (shadowTex_[i]) gl::DeleteTextures(1, &shadowTex_[i]);
      shadowTex_[i] = texture(gl::DEPTH_COMPONENT24, shadowSize_[i], shadowSize_[i], gl::DEPTH_COMPONENT, gl::UNSIGNED_INT, nullptr, gl::LINEAR);
      gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_COMPARE_MODE, int(gl::COMPARE_REF_TO_TEXTURE));
      gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_COMPARE_FUNC, int(gl::LEQUAL));
      gl::BindFramebuffer(gl::FRAMEBUFFER, shadowFbo_[i]);
      gl::FramebufferTexture2D(gl::FRAMEBUFFER, gl::DEPTH_ATTACHMENT, gl::TEXTURE_2D, shadowTex_[i], 0);
      gl::DrawBuffer(0);
      gl::ReadBuffer(0);
    }
    gl::BindFramebuffer(gl::FRAMEBUFFER, 0);
    shadowStale_ = true; shadowCachedHalf_ = 0;
  }
  void resize(int w, int h) {
    lowW_ = w; lowH_ = h;
    for (uint* t : {&sceneTex_, &depthTex_, &finalTex_, &markTex_, &bloomTex_[0], &bloomTex_[1]}) if (*t) gl::DeleteTextures(1, t);
    if (!sceneFbo_) { gl::GenFramebuffers(1, &sceneFbo_); gl::GenFramebuffers(1, &finalFbo_); gl::GenFramebuffers(1, &markFbo_); gl::GenFramebuffers(2, bloomFbo_); }
    sceneTex_ = texture(gl::RGBA8, w, h, gl::RGBA, gl::UNSIGNED_BYTE, nullptr, gl::LINEAR);
    depthTex_ = texture(gl::DEPTH_COMPONENT24, w, h, gl::DEPTH_COMPONENT, gl::UNSIGNED_INT, nullptr, gl::NEAREST);
    finalTex_ = texture(gl::RGBA8, w, h, gl::RGBA, gl::UNSIGNED_BYTE, nullptr, gl::NEAREST);
    markTex_ = texture(gl::R8, w, h, gl::RED, gl::UNSIGNED_BYTE, nullptr, gl::NEAREST);
    bloomDark_ = false;
    for (auto& t : bloomTex_) t = texture(gl::RGBA8, std::max(w / 4, 1), std::max(h / 4, 1), gl::RGBA, gl::UNSIGNED_BYTE, nullptr, gl::LINEAR);
    auto attach = [](uint fbo, uint col, uint dep) {
      gl::BindFramebuffer(gl::FRAMEBUFFER, fbo);
      gl::FramebufferTexture2D(gl::FRAMEBUFFER, gl::COLOR_ATTACHMENT0, gl::TEXTURE_2D, col, 0);
      if (dep) gl::FramebufferTexture2D(gl::FRAMEBUFFER, gl::DEPTH_ATTACHMENT, gl::TEXTURE_2D, dep, 0);
    };
    attach(sceneFbo_, sceneTex_, depthTex_);
    attach(markFbo_, markTex_, depthTex_);
    attach(finalFbo_, finalTex_, 0);
    attach(bloomFbo_[0], bloomTex_[0], 0);
    attach(bloomFbo_[1], bloomTex_[1], 0);
  }
  void blitOrigin(int& x, int& y) const {
    x = -kMargin * scale_ - int(std::round(sub_.x * float(scale_)));
    y = -kMargin * scale_ - int(std::round(sub_.y * float(scale_)));
    // Centre on windows that are not a whole number of small pixels.
    x += (fbW_ - (lowW_ - 2 * kMargin) * scale_) / 2;
    y += (fbH_ - (lowH_ - 2 * kMargin) * scale_) / 2;
  }

  void buildMesh(VoxelMesh& m, const std::vector<VoxelVertex>& v) {
    m.quads = std::min(int(v.size() / 4), 65536);
    m.starts = faceStarts(v);
    for (int& k : m.starts) k = std::min(k, m.quads);
    if (!m.quads) { dropMesh(m); return; }
    if (!m.vao) {
      gl::GenVertexArrays(1, &m.vao);
      gl::GenBuffers(1, &m.vbo);
      gl::BindVertexArray(m.vao);
      gl::BindBuffer(gl::ARRAY_BUFFER, m.vbo);
      for (uint i = 0; i < 2; i++) { gl::EnableVertexAttribArray(i); gl::VertexAttribIPointer(i, 4, gl::UNSIGNED_BYTE, sizeof(VoxelVertex), offset(i * 4)); }
      gl::BindBuffer(gl::ELEMENT_ARRAY_BUFFER, quadIbo_);
      gl::BindVertexArray(0);
    }
    gl::BindBuffer(gl::ARRAY_BUFFER, m.vbo);
    gl::BufferData(gl::ARRAY_BUFFER, gl::sizei(size_t(m.quads) * 4 * sizeof(VoxelVertex)), v.data(), gl::STATIC_DRAW);
  }
  void dropMesh(VoxelMesh& m) { if (m.vao) { gl::DeleteVertexArrays(1, &m.vao); gl::DeleteBuffers(1, &m.vbo); } m = {}; }

  void buildFont() {
    std::vector<Color> px(128 * 64, Color{255, 255, 255, 0});
    for (int i = 0; i < 95; i++) for (int c = 0; c < 5; c++) for (int r = 0; r < 8; r++)
      if (kFont[i][c] >> r & 1) px[size_t((i / 16 * 8 + r) * 128 + i % 16 * 8 + c)].a = 255;
    for (int y = 56; y < 64; y++) for (int x = 120; x < 128; x++) px[size_t(y * 128 + x)].a = 255;
    fontTex_ = texture(gl::RGBA8, 128, 64, gl::RGBA, gl::UNSIGNED_BYTE, px.data(), gl::NEAREST);
  }

  void uploadInstances() {
    instances_.clear();
    for (int k = 0; k < DrawSets; k++) {
      instFirst_[k].assign(draws_[k].size(), 0);
      for (size_t i = 0; i < draws_[k].size(); i++) { instFirst_[k][i] = instances_.size(); instances_.insert(instances_.end(), draws_[k][i].begin(), draws_[k][i].end()); }
    }
    instVbo_.upload(gl::ARRAY_BUFFER, instances_.data(), instances_.size() * sizeof(GpuInstance));
    units_.clear();
    bodyFirst_.assign(bodies_.size(), 0);
    for (size_t i = 0; i < bodies_.size(); i++) { bodyFirst_[i] = int(units_.size() / kUnitTexels); units_.insert(units_.end(), bodyDraws_[i].begin(), bodyDraws_[i].end()); }
    unitBuf_.upload(gl::TEXTURE_BUFFER, units_.data(), units_.size() * sizeof(Vec4));
  }
  void bindTextures() {
    bind(1, gl::TEXTURE_2D, matTex_);
    bind(2, gl::TEXTURE_2D, groundTex_);
    bind(3, gl::TEXTURE_2D, heightTex_);
    bind(0, gl::TEXTURE_2D, 0);
    bind(8, gl::TEXTURE_2D, 0);
    bind(4, gl::TEXTURE_BUFFER, unitTex_);
    gl::TexBuffer(gl::TEXTURE_BUFFER, gl::RGBA32F, unitBuf_.id);
  }
  // Lowest and highest point of each terrain patch, to tell what is in view.
  void measurePatches(const std::vector<float>& h, int z0, int z1) {
    const int across = (terrainN_ - 1) / kPatch;
    for (int pz = std::max(z0 - 1, 0) / kPatch; pz <= std::min(z1 / kPatch, across - 1); pz++) for (int px = 0; px < across; px++) {
      Vec2 s{1e9f, -1e9f};
      for (int z = pz * kPatch; z <= (pz + 1) * kPatch; z++) for (int x = px * kPatch; x <= (px + 1) * kPatch; x++) { const float v = h[size_t(x) + size_t(z) * size_t(terrainN_)]; s = {std::min(s.x, v), std::max(s.y, v)}; }
      patchSpan_[size_t(px + pz * across)] = s;
    }
  }
  void grid(uint p) { gl::Uniform4f(loc(p, "uGrid"), float(terrainN_), terrainStep_, 0, 0); }

  void ground(bool shadow) {
    if (!terrainVao_) return;
    const uint p = shadow ? pTerrainS_ : pTerrain_;
    gl::UseProgram(p);
    grid(p);
    gl::BindVertexArray(terrainVao_);
    const float size = kPatch * terrainStep_;
    const int full = kPatch * kPatch * 6, n = lod_ ? full / 4 : full;
    // Only the hills throw shadows; flat ground has nothing to throw them onto.
    for (int z = 0; z + kPatch < terrainN_; z += kPatch)
      for (int x = 0; x + kPatch < terrainN_; x += kPatch) {
        const Vec2 span = patchSpan_[size_t(x / kPatch) + size_t(z / kPatch) * size_t((terrainN_ - 1) / kPatch)];
        const float tall = (span.y - span.x) * .5f, r = std::sqrt(size * size * .5f + tall * tall);
        const Vec3 c{(float(x) + kPatch * .5f) * terrainStep_, span.x + tall, (float(z) + kPatch * .5f) * terrainStep_};
        if (shadow ? tall < .3f || !inShadow(c, r) : !inView(c, r)) continue;
        gl::DrawElementsBaseVertex(gl::TRIANGLES, n, gl::UNSIGNED_INT, offset(lod_ ? size_t(full) * 4 : 0), x + z * terrainN_);
        count(n / 3);
      }
  }
  void chunks(bool shadow) {
    gl::UseProgram(shadow ? pVoxelS_ : pVoxel_);
    // World chunks: instance attributes are constants.
    const float par[4] = {0, 0, 1, 0}, white[4] = {1, 1, 1, 1};
    gl::VertexAttrib4fv(5, white);
    gl::VertexAttrib4fv(6, white);
    gl::VertexAttrib4fv(7, par);
    // The view is parallel, so whole groups of faces point away from it and need not be sent.
    const Vec3 eye = shadow ? sun_ : cam_.back;
    const bool faces[6] = {eye.x > 0, eye.x < 0, eye.y > 0, eye.y < 0, eye.z > 0, eye.z < 0};
    const float half = kChunkMetres * .5f, v = lod_ ? kVoxel * 2 : kVoxel;
    // Nearest first, so that what they hide is never painted. The few that stand in front of someone who
    // must stay in sight use the program that cuts holes; for the chip, not having that option is faster.
    order_.clear();
    for (size_t i = 0; i < chunks_[0].size(); i++) {
      if (!chunks_[size_t(lod_)][i].quads) continue;
      const Vec3 c = chunkPos_[i] + Vec3{half, half, half};
      if (shadow ? !inShadow(c, half * 1.74f) : !inView(c, half * 1.74f)) continue;
      bool cut = false;
      for (int k = 0; k < reveals_ && !shadow && !cut; k++) {
        const Vec4& v = frame_.reveal[k];
        const Vec3 d = c - Vec3{v.x, v.y, v.z};
        const float reachR = v.w * 1.4f + half * 1.74f;
        cut = dot(d, cam_.back) > -half * 1.74f && std::fabs(dot(d, cam_.right)) < reachR && std::fabs(dot(d, cam_.up)) < reachR;
      }
      order_.push_back({(cut ? 1e6f : 0) - dot(c, eye), int(i)});
    }
    std::sort(order_.begin(), order_.end());
    bool cutting = false;
    for (auto& [far, index] : order_) {
      const size_t i = size_t(index);
      const VoxelMesh& m = chunks_[size_t(lod_)][i];
      const Vec3 o = chunkPos_[i];
      if (far > 5e5f && !cutting) { gl::UseProgram(pVoxelCut_); cutting = true; }
      const float r0[4] = {v, 0, 0, o.x}, r1[4] = {0, v, 0, o.y}, r2[4] = {0, 0, v, o.z};
      gl::VertexAttrib4fv(2, r0);
      gl::VertexAttrib4fv(3, r1);
      gl::VertexAttrib4fv(4, r2);
      gl::BindVertexArray(m.vao);
      for (size_t a = 0; a < 6;) {  // neighbouring groups go out together
        if (!faces[a]) { a++; continue; }
        size_t b = a;
        while (b < 6 && faces[b]) b++;
        const int q = m.starts[b] - m.starts[a];
        if (q) { gl::DrawElements(gl::TRIANGLES, q * 6, gl::UNSIGNED_INT, offset(size_t(m.starts[a]) * 24)); count(q * 2); }
        a = b;
      }
      if (!shadow) stats_.chunksDrawn++;
    }
  }
  void models(int set, bool shadow) {
    gl::UseProgram(shadow ? pVoxelS_ : set == Marked ? pVoxelMark_ : pVoxel_);
    for (size_t i = 0; i < draws_[set].size(); i++) {
      const int n = int(draws_[set][i].size());
      if (!n) continue;
      const VoxelMesh& m = models_[i / 2].mesh[i % 2];
      if (!m.quads) continue;
      gl::BindVertexArray(m.vao);
      gl::BindBuffer(gl::ARRAY_BUFFER, instVbo_.id);
      const size_t base = instFirst_[set][i] * sizeof(GpuInstance);
      for (uint a = 0; a < 3; a++) attrib(2 + a, 4, gl::FLOAT, false, sizeof(GpuInstance), base + a * 16);
      attrib(5, 4, gl::UNSIGNED_BYTE, true, sizeof(GpuInstance), base + 48);
      attrib(6, 4, gl::UNSIGNED_BYTE, true, sizeof(GpuInstance), base + 52);
      attrib(7, 4, gl::FLOAT, false, sizeof(GpuInstance), base + 56);
      for (uint a = 2; a < 8; a++) gl::VertexAttribDivisor(a, 1);
      gl::DrawElementsInstanced(gl::TRIANGLES, m.quads * 6, gl::UNSIGNED_INT, nullptr, n);
      count(m.quads * 2 * n);
    }
  }
  void cloth(bool shadow) {
    gl::Disable(gl::CULL_FACE);
    drawFlat(shadow ? pFlatS_ : pFlat_, solid_, 1);
    gl::Enable(gl::CULL_FACE);
  }
  // Who gets an outline, as a number per small pixel. The last pass draws the line round it.
  void markPass() {
    gl::BindFramebuffer(gl::FRAMEBUFFER, markFbo_);
    gl::ClearColor(0, 0, 0, 0);
    gl::Clear(gl::COLOR_BUFFER_BIT);
    gl::DepthMask(0);
    gl::Enable(gl::POLYGON_OFFSET_FILL);
    gl::PolygonOffset(-1, -2);
    gl::UseProgram(pBody_);
    gl::Uniform1i(loc(pBody_, "uSilhouette"), 2);
    for (auto& [i, n] : markedBodies_) {
      gl::Uniform1i(loc(pBody_, "uFirst"), bodyFirst_[i] + n);
      gl::BindVertexArray(bodies_[i].vao);
      gl::DrawElementsInstanced(gl::TRIANGLES, bodies_[i].indices, gl::UNSIGNED_SHORT, nullptr, 1);
      count(bodies_[i].indices / 3);
    }
    skins_.draw(SkinPass::Mark, stats_.draws, stats_.triangles);
    models(Marked, false);
    gl::Disable(gl::CULL_FACE);
    drawFlat(pFlat_, markedCloth_, 3);
    gl::Enable(gl::CULL_FACE);
    gl::Disable(gl::POLYGON_OFFSET_FILL);
    gl::DepthMask(1);
    gl::BindFramebuffer(gl::FRAMEBUFFER, sceneFbo_);
  }
  // How long the graphics chip took, read a few frames later so that nobody waits for it.
  void startTimer() {
    if (pendingQueries_ == kQueries) {
      int ready = 0;
      const uint q = queries_[(nextQuery_ + kQueries - pendingQueries_) % kQueries];
      gl::GetQueryObjectiv(q, gl::QUERY_RESULT_AVAILABLE, &ready);
      if (!ready) return;
      uint64_t ns = 0;
      gl::GetQueryObjectui64v(q, gl::QUERY_RESULT, &ns);
      gpuMs_ = ns < 1000000000ull ? float(double(ns) * 1e-6) : 0;
      pendingQueries_--;
    }
    gl::BeginQuery(gl::TIME_ELAPSED, queries_[nextQuery_]);
    timing_ = true;
  }
  void stopTimer() {
    if (!std::exchange(timing_, false)) return;
    gl::EndQuery(gl::TIME_ELAPSED);
    nextQuery_ = (nextQuery_ + 1) % kQueries;
    pendingQueries_++;
  }

  void drawBodies(uint p, bool silhouette) {
    gl::UseProgram(p);
    if (p == pBody_) gl::Uniform1i(loc(p, "uSilhouette"), silhouette);
    for (size_t i = 0; i < bodies_.size(); i++) {
      const int n = int(bodyDraws_[i].size()) / kUnitTexels;
      if (!n) continue;
      gl::Uniform1i(loc(p, "uFirst"), bodyFirst_[i]);
      gl::BindVertexArray(bodies_[i].vao);
      gl::DrawElementsInstanced(gl::TRIANGLES, bodies_[i].indices, gl::UNSIGNED_SHORT, nullptr, n);
      count(bodies_[i].indices / 3 * n);
    }
  }
  void drawFlat(uint p, const std::vector<Vertex3>& v, int lit) {
    if (v.empty()) return;
    gl::UseProgram(p);
    if (p == pFlat_) gl::Uniform1i(loc(p, "uLit"), lit);
    gl::BindVertexArray(flatVao_);
    flatVbo_.upload(gl::ARRAY_BUFFER, v.data(), v.size() * sizeof(Vertex3));
    gl::DrawArrays(gl::TRIANGLES, 0, int(v.size()));
    count(int(v.size()) / 3);
  }
  void drawParticles(const std::vector<Particle>& v) {
    if (v.empty()) return;
    gl::UseProgram(pParticle_);
    gl::BindVertexArray(partVao_);
    partVbo_.upload(gl::ARRAY_BUFFER, v.data(), v.size() * sizeof(Particle));
    const int verts = v[0].soft < .5f ? 36 : 6;
    gl::DrawArraysInstanced(gl::TRIANGLES, 0, verts, int(v.size()));
    count(verts / 3 * int(v.size()));
  }
  void quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, Color c, float slant) {
    const UiVertex a{x + slant, y, u0, v0, c}, b{x + w + slant, y, u1, v0, c}, d{x, y + h, u0, v1, c}, e{x + w, y + h, u1, v1, c};
    for (auto& k : {a, b, e, a, e, d}) ui_.push_back(k);
  }
  void flushWith(uint tex) {
    if (ui_.empty()) return;
    gl::Enable(gl::BLEND);
    gl::BlendFuncSeparate(gl::SRC_ALPHA, gl::ONE_MINUS_SRC_ALPHA, gl::ONE, gl::ONE);
    gl::Disable(gl::DEPTH_TEST);
    gl::Disable(gl::CULL_FACE);
    gl::UseProgram(pUi_);
    gl::Uniform2f(loc(pUi_, "uScreen"), float(fbW_), float(fbH_));
    bind(5, gl::TEXTURE_2D, tex);
    gl::BindVertexArray(uiVao_);
    uiVbo_.upload(gl::ARRAY_BUFFER, ui_.data(), ui_.size() * sizeof(UiVertex));
    gl::DrawArrays(gl::TRIANGLES, 0, int(ui_.size()));
    gl::Disable(gl::BLEND);
    ui_.clear();
  }
  void count(int tris) { stats_.draws++; stats_.triangles += tris; }

  struct Loc { uint p; const char* n; int at; };
  std::vector<Loc> locs_;
  bool ok_ = true;
  std::string error_;
  uint pVoxel_ = 0, pVoxelCut_ = 0, pVoxelMark_ = 0, pVoxelS_ = 0, pTerrain_ = 0, pTerrainS_ = 0, pWater_ = 0, pBody_ = 0, pBodyS_ = 0, pFlat_ = 0, pFlatS_ = 0, pParticle_ = 0, pBloom_ = 0, pResolve_ = 0, pUi_ = 0;
  uint emptyVao_ = 0, frameUbo_ = 0, quadIbo_ = 0, matTex_ = 0, fontTex_ = 0, miniTex_ = 0, shadowTex_[2] = {}, shadowFbo_[2] = {}, unitTex_ = 0;
  uint sceneTex_ = 0, depthTex_ = 0, finalTex_ = 0, bloomTex_[2] = {}, sceneFbo_ = 0, finalFbo_ = 0, bloomFbo_[2] = {};
  uint terrainVao_ = 0, terrainVbo_ = 0, terrainIbo_ = 0, heightTex_ = 0, groundTex_ = 0;
  uint flatVao_ = 0, partVao_ = 0, uiVao_ = 0;
  Buffer flatVbo_, partVbo_, uiVbo_, instVbo_, unitBuf_;
  WaterPass water_;
  int terrainN_ = 0, groundN_ = 0;
  std::vector<Vec2> patchSpan_;
  float terrainStep_ = .5f, waterLevel_ = 0;
  std::vector<VoxelMesh> chunks_[2];  // full and half detail
  std::vector<uint8_t> queued_;
  std::vector<Vec3> chunkPos_;
  std::vector<int> pending_;
  std::vector<Model> models_;
  enum { Scenery, Moving, SceneryShadow, Marked, DrawSets };
  std::vector<std::vector<GpuInstance>> draws_[DrawSets];  // by model * 2 + detail level
  std::vector<GpuInstance> instances_;
  std::vector<size_t> instFirst_[DrawSets];
  std::vector<Body> bodies_;
  SkinPass skins_;
  std::vector<std::vector<Vec4>> bodyDraws_;
  std::vector<Vec4> units_;
  std::vector<int> bodyFirst_;
  static constexpr int kQueries = 4;
  uint queries_[kQueries] = {}, markTex_ = 0, markFbo_ = 0;
  int nextQuery_ = 0, pendingQueries_ = 0, frameNo_ = 0;
  float gpuMs_ = 0;
  bool timing_ = false, marked_ = false, changed_ = false, bloomDark_ = false;
  Quality quality_ = kQuality[kQualities - 1], wanted_ = quality_;
  int shadowSize_[2] = {};
  std::string chip_;
  std::vector<std::pair<float, int>> order_;
  std::vector<std::pair<size_t, int>> markedBodies_;
  std::vector<Vertex3> markedCloth_;
  std::vector<Vertex3> solid_, overlay_, glow_;
  std::vector<Particle> cubes_, puffs_, hot_;
  std::vector<Light> lights_;
  std::vector<UiVertex> ui_;
  FrameBlock frame_;
  Camera cam_;
  Vec2 sub_;
  Daylight daylight_;
  Vec3 sun_, shadowR_, shadowU_, shadowCentre_;
  float shadowHalf_ = 0, shadowCachedHalf_ = 0;
  int shadowAge_ = 0, lod_ = 0;
  bool shadowStale_ = true, shadowMoved_ = true, redrawScenery_ = true;
  float time_ = 0;
  Vec4 flash_;
  int fbW_ = 16, fbH_ = 16, lowW_ = 0, lowH_ = 0, scale_ = 1, blitX_ = 0, blitY_ = 0;
  RenderStats stats_;
  int reveals_ = 0;
};

}  // namespace

float Renderer::textWidth(const std::string& s, float scale) {
  size_t best = 0, cur = 0;
  for (char c : s) { if (c == '\n') cur = 0; else best = std::max(best, ++cur); }
  return float(best) * 6 * scale;
}
std::unique_ptr<Renderer> Renderer::create(std::string& error) {
  auto r = std::make_unique<GlRenderer>();
  if (!r->init(error)) return nullptr;
  return r;
}

}  // namespace neo
