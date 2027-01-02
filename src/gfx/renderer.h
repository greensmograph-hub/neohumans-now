// The renderer. Each frame: begin(), submit things, end(). Nothing here knows about game rules.
//
// How the look works: the 3D scene is drawn into a small buffer (about 360 lines), then blown up
// with hard pixel edges. The camera snaps to whole small pixels and the leftover fraction is
// applied while blowing up, so scrolling is smooth and nothing shimmers. The interface is drawn
// on top at full resolution. Low internal resolution is also why it runs on weak laptops.
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "gfx/body.h"
#include "gfx/quality.h"
#include "gfx/skin_pass.h"
#include "platform/platform.h"
#include "voxel/voxel_world.h"

namespace neo {

using ModelId = int;
using BodyId = int;

struct Camera {
  Vec3 focus;            // ground point at the centre of the screen
  float yaw = kPi * .25f;
  float pitch = 0.76f;   // radians above the horizon
  float pixelsPerMetre = 9;  // zoom, in small pixels
  // Derived by Renderer::begin():
  Vec3 right, up, back;
  float halfW = 1, halfH = 1;  // metres
};

// Colours and cut of a costume. The body shader paints these straight onto the MakeHuman mesh.
struct Costume {
  Color skin = rgb(0xc89070), hair = rgb(0x2a1d14);
  Color torso = rgb(0x3050a0), legs = rgb(0x3050a0), gloves = rgb(0xc03030), boots = rgb(0xc03030);
  Color accent = rgb(0xe8c040), mask = rgb(0x203060);
  int maskStyle = 0;     // 0 none, 1 domino, 2 cowl, 3 full helmet
  int emblem = 0;        // 0 none, 1 disc, 2 chevron, 3 bolt, 4 star
  int pattern = 0;       // 0 plain, 1 side panels, 2 centre stripe, 3 diagonal split, 4 armour plates
  float sleeves = 1;     // share of the arm covered; the rest is skin
  float gloveStart = .6f, bootStart = .62f;
  bool trunks = false;
  Vec4 extra[8];         // the finer detail, packed by CostumeDetail::pack in costume.h
};

// A line one small pixel wide round whoever must stay easy to find, drawn over smoke and explosions.
enum class Outline : uint8_t { None, Friend, Chosen, Target, Count };

struct BodyInstance {
  BodyId body = 0;
  const Mat4* bones = nullptr;   // kBones of them
  const Costume* costume = nullptr;
  Color glow = rgb(0, 0);        // alpha is strength
  float flash = 0;               // white hit flash
  float fade = 0;                // 0 solid, 1 invisible (dithered)
  Color silhouette = rgb(0, 0);  // drawn where the body is hidden behind something; alpha 0 for none
  Outline outline = Outline::None;
};

struct ModelInstance {
  ModelId model = 0;
  Mat4 xform;
  Color tintA, tintB;
  float flash = 0, emissive = 0;
  bool fixed = false;            // part of the scenery: its shadow is kept between frames
  Outline outline = Outline::None;
};

struct Particle {  // both solid cubes and soft puffs
  Vec3 pos;
  float size = .1f;
  Color color;
  float spin = 0;   // rotation for cubes, noise seed for puffs
  float soft = 0;   // 0 cube, 1 smoke puff, 2 glowing puff
};

struct Light { Vec3 pos; float radius = 5; Vec3 color; };

struct Vertex3 { Vec3 pos; Color color; };

// The light of a place. The usual one is a city on a clear late afternoon.
struct Daylight { Vec3 sun{1.02f, .92f, .76f}, sky{.37f, .43f, .54f}, bounce{.25f, .23f, .21f}, water{1, 1, 1}; };   // water: what its own colour is multiplied by

struct RenderStats { int draws = 0, triangles = 0, chunksDrawn = 0, lowW = 0, lowH = 0, pixelScale = 1; float gpuMs = 0; };   // gpuMs: a few frames old; 0 if the driver does not say

class Renderer {
 public:
  static std::unique_ptr<Renderer> create(std::string& error);
  virtual ~Renderer() = default;

  virtual void setQuality(const Quality& q) = 0;   // takes hold at the next begin()
  virtual std::string chip() const = 0;            // the graphics chip, as the driver calls it

  // Assets, usually made once at start-up.
  virtual ModelId addModel(const Volume& v, float voxelSize, Vec3 origin, bool rounded = false) = 0;  // origin: voxel coordinates placed at the model's zero
  virtual void removeModel(ModelId id) = 0;
  virtual BodyId addBody(const BodyMesh& m) = 0;
  virtual SkinId addSkin(const SkinMesh lod[2], int bones, float height) = 0;   // creatures
  virtual void updateSkin(SkinId id, const SkinMesh lod[2], int bones, float height) = 0;
  virtual void removeSkin(SkinId id) = 0;
  virtual void updateBody(BodyId id, const BodyMesh& m) = 0;   // a new shape for a body already added

  // Map.
  virtual void setTerrain(const std::vector<float>& heights, int n, float step, const std::vector<uint8_t>& ground, int groundN, float waterLevel) = 0;
  virtual void updateHeights(const std::vector<float>& heights, int z0, int z1) = 0;
  virtual void updateGround(const std::vector<uint8_t>& ground, int x0, int z0, int x1, int z1) = 0;
  // Water surface, 16 x 16 half-metre cells at a time; see gfx/water_pass.h.
  virtual void waterTile(int tx, int tz, bool wet, bool moving, const float* texels) = 0;
  virtual void syncVoxels(VoxelWorld& world, int maxChunks) = 0;  // rebuilds meshes for changed chunks

  // Frame.
  virtual void begin(Camera& cam, int fbW, int fbH, float time) = 0;
  virtual bool visible(Vec3 p, float radius) const = 0;
  virtual bool sceneryVisible(Vec3 p, float radius) const = 0;  // the same for fixed models
  virtual void sceneryChanged() = 0;                            // a fixed model came, went or moved
  virtual void model(const ModelInstance& m) = 0;
  virtual void body(const BodyInstance& b) = 0;
  virtual void skin(const SkinInstance& s) = 0;
  virtual void solid(const Vertex3* v, int count, Outline o = Outline::None) = 0;       // lit, two-sided triangles (capes)
  virtual void overlay(const Vertex3* v, int count) = 0;     // see-through triangles on the ground
  virtual void glow(const Vertex3* v, int count) = 0;        // additive triangles (beams, arcs)
  virtual void particles(const std::vector<Particle>& p) = 0;
  virtual void light(const Light& l) = 0;
  virtual void reveal(Vec3 p, float radius) = 0;             // cut away whatever part of a building hides this spot
  virtual void daylight(const Daylight& d) = 0;              // for this frame only; call before begin()
  virtual void setFlash(Color c) = 0;                        // whole-screen tint for one frame
  virtual void end() = 0;                                    // draws the scene to the window

  // Interface, in framebuffer pixels from the top left. Call after end(), then flushUi().
  virtual void rect(float x, float y, float w, float h, Color c) = 0;
  virtual void line(Vec2 a, Vec2 b, float width, Color c) = 0;
  virtual void triangle(Vec2 a, Vec2 b, Vec2 c, Color col) = 0;
  virtual void text(float x, float y, float scale, const std::string& s, Color c, float slant = 0) = 0;
  static float textWidth(const std::string& s, float scale);
  virtual void setMinimap(const std::vector<Color>& px, int w, int h) = 0;
  virtual void minimapQuad(Vec2 p[4], Vec2 uv[4]) = 0;
  virtual void flushUi() = 0;

  virtual void readPixels(int w, int h, std::vector<uint8_t>& rgb) = 0;
  virtual const RenderStats& stats() const = 0;

  // World <-> screen, for the last begun frame.
  virtual Vec2 project(Vec3 p) const = 0;
  virtual void pickRay(Vec2 screen, Vec3& origin, Vec3& dir) const = 0;
};

}  // namespace neo
