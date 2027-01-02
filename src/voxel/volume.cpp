#include "voxel/volume.h"
#include "core/random.h"

namespace neo {

void Volume::box(int x0, int y0, int z0, int x1, int y1, int z1, uint8_t m) {
  for (int y = std::max(y0, 0); y <= std::min(y1, ny - 1); y++)
    for (int z = std::max(z0, 0); z <= std::min(z1, nz - 1); z++)
      for (int x = std::max(x0, 0); x <= std::min(x1, nx - 1); x++) v[idx(x, y, z)] = m;
}

void Volume::ellipsoid(Vec3 c, Vec3 r, uint8_t m, uint32_t seed, float rough) {
  for (int y = 0; y < ny; y++)
    for (int z = 0; z < nz; z++)
      for (int x = 0; x < nx; x++) {
        Vec3 d{(float(x) + .5f - c.x) / r.x, (float(y) + .5f - c.y) / r.y, (float(z) + .5f - c.z) / r.z};
        float n = rough > 0 ? (hash2f(x + y * 57, z - y * 31, seed) - .5f) * rough : 0;
        if (dot(d, d) + n < 1) set(x, y, z, m);
      }
}

// Make a connected surface with one vertex per exposed grid corner. Keep
// material boundaries on the faces, so relaxing the mesh never opens a seam.
void meshRounded(const Volume& v, std::vector<VoxelVertex>& out) {
  struct Corner {
    Vec3 start, pos, sum, normal;
    int count = 0;
  };
  struct Face { int id[4]; uint8_t dir, material; };
  std::vector<Face> faces;
  std::vector<Corner> corners;
  std::vector<int> grid(size_t(v.nx+1) * (v.ny+1) * (v.nz+1), -1);
  auto corner = [&](const int p[3]) {
    int& id = grid[size_t(p[0] + (v.nx+1) * (p[2] + (v.nz+1)*p[1]))];
    if (id < 0) {
      id = int(corners.size());
      Vec3 a{float(p[0]), float(p[1]), float(p[2])};
      corners.push_back({a, a, {}, {}});
    }
    return id;
  };
  for (int d = 0; d < 6; ++d) {
    const int axis = d/2, u = (axis+1)%3, w = (axis+2)%3;
    for (int y = 0; y < v.ny; ++y) for (int z = 0; z < v.nz; ++z) for (int x = 0; x < v.nx; ++x) {
      const uint8_t m = v.get(x,y,z);
      if (!m) continue;
      int p[] = {x,y,z};
      p[axis] += d%2 ? -1 : 1;
      if (v.get(p[0],p[1],p[2])) continue;
      if (d%2) ++p[axis];
      Face f{{}, uint8_t(d), m};
      f.id[0] = corner(p);
      ++p[u]; f.id[1] = corner(p);
      ++p[w]; f.id[2] = corner(p);
      --p[u]; f.id[3] = corner(p);
      if (d%2) std::swap(f.id[1], f.id[3]);
      faces.push_back(f);
    }
  }

  // Pull toward adjacent corners, retaining some of the original position
  // so thin straps and edges survive. Smooth normals across paint changes.
  for (int pass = 0; pass < 5; ++pass) {
    for (auto& c : corners) { c.sum = {}; c.count = 0; }
    for (const auto& f : faces) for (int i = 0; i < 4; ++i) {
      auto& a = corners[f.id[i]];
      auto& b = corners[f.id[(i+1)%4]];
      a.sum += b.pos; b.sum += a.pos;
      ++a.count; ++b.count;
    }
    for (auto& c : corners)
      c.pos = c.pos*.25f + c.sum*(.68f/float(c.count)) + c.start*.07f;
  }
  for (const auto& f : faces) {
    const auto& i = f.id;
    Vec3 n = cross(corners[i[2]].pos - corners[i[0]].pos, corners[i[3]].pos - corners[i[1]].pos);
    for (int k : i) corners[k].normal += n;
  }
  for (auto& c : corners) { c.normal = normalize(c.normal); c.sum = {}; }
  for (const auto& f : faces) for (int i = 0; i < 4; ++i) {
    auto& a = corners[f.id[i]];
    auto& b = corners[f.id[(i+1)%4]];
    a.sum += b.normal; b.sum += a.normal;
  }
  for (auto& c : corners) c.normal = normalize(c.normal + c.sum*(1.5f/float(c.count)));

  // Use the three spare bytes in the existing vertex layout. The low
  // three bits extend each position, the high five hold a signed normal.
  out.clear();
  out.reserve(faces.size()*4);
  for (const auto& f : faces) for (int k : f.id) {
    const auto& c = corners[k];
    VoxelVertex q{};
    q.normalAo = uint8_t(0x80 | (3 << 3) | f.dir);
    q.mat = f.material;
    auto pack = [](float pos, float n, uint8_t& whole, uint8_t& extra) {
      const int eighths = int(pos*8+.5f);
      whole = uint8_t(eighths >> 3);
      extra = uint8_t((int(n*15+15.5f) << 3) | (eighths & 7));
    };
    pack(c.pos.x, c.normal.x, q.x, q.pad[0]);
    pack(c.pos.y, c.normal.y, q.y, q.pad[1]);
    pack(c.pos.z, c.normal.z, q.z, q.pad[2]);
    out.push_back(q);
  }
}

void meshVolume(const Volume& vol, std::vector<VoxelVertex>& out) {
  Volume p(vol.nx + 2, vol.ny + 2, vol.nz + 2);
  for (int y = 0; y < vol.ny; y++)
    for (int z = 0; z < vol.nz; z++)
      std::copy_n(&vol.v[vol.idx(0, y, z)], vol.nx, &p.v[p.idx(1, y + 1, z + 1)]);
  meshPadded(p, out);
}

std::array<int, 7> faceStarts(const std::vector<VoxelVertex>& v) {
  std::array<int, 7> s{};
  for (size_t i = 0; i < v.size(); i += 4) s[size_t(v[i].normalAo & 7) + 1]++;
  for (size_t i = 1; i < 7; i++) s[i] += s[i - 1];
  return s;
}

Volume halved(const Volume& v, bool border) {
  const int b = border ? 1 : 0;
  auto size = [&](int n) { return (n - 2 * b + 1) / 2 + 2 * b; };
  Volume h(size(v.nx), size(v.ny), size(v.nz));
  // The source cells behind output cell i: two, or the single border cell.
  auto span = [&](int i, int n, int src, int& a, int& c) { if (b && i == 0) a = c = 0; else if (b && i == n - 1) a = c = src - 1; else { a = (i - b) * 2 + b; c = a + 1; } };
  for (int y = 0; y < h.ny; y++) for (int z = 0; z < h.nz; z++) for (int x = 0; x < h.nx; x++) {
    int x0, x1, y0, y1, z0, z1, filled = 0, cells = 0, best = 0;
    span(x, h.nx, v.nx, x0, x1); span(y, h.ny, v.ny, y0, y1); span(z, h.nz, v.nz, z0, z1);
    uint8_t m[8], pick = 0;
    for (int j = y1; j >= y0; j--) for (int k = z0; k <= z1; k++) for (int i = x0; i <= x1; i++) { cells++; if (uint8_t c = v.get(i, j, k)) m[filled++] = c; }
    if (filled * 2 < cells) continue;
    for (int i = 0; i < filled; i++) { int n = 0; for (int k = 0; k < filled; k++) n += m[k] == m[i]; if (n > best) { best = n; pick = m[i]; } }
    h.set(x, y, z, pick);
  }
  return h;
}

void meshPadded(const Volume& p, std::vector<VoxelVertex>& out) {
  const int dim[3] = {p.nx - 2, p.ny - 2, p.nz - 2};
  const ptrdiff_t stride[3] = {1, ptrdiff_t(p.nx) * p.nz, p.nx};
  const uint8_t* vox = p.v.data();
  std::vector<uint32_t> mask;  // material | ao corners << 8; 0 = no face
  for (int axis = 0; axis < 3; axis++) {
    const int u = axis == 0 ? 2 : 0, w = axis == 1 ? 2 : 1;  // in-plane axes
    const int nu = dim[u], nw = dim[w];
    const ptrdiff_t su = stride[u], sw = stride[w], sn = stride[axis];
    mask.assign(size_t(nu) * size_t(nw), 0);
    for (int side = 0; side < 2; side++) {
      const ptrdiff_t out1 = side ? -sn : sn;
      for (int d = 0; d < dim[axis]; d++) {
        bool any = false;
        for (int j = 0; j < nw; j++) {
          const uint8_t* c = vox + sn * (d + 1) + sw * (j + 1) + su;
          for (int i = 0; i < nu; i++, c += su) {
            uint32_t key = 0;
            if (*c && !c[out1]) {
              const uint8_t* o = c + out1;
              const bool l = o[-su], r = o[su], b = o[-sw], t = o[sw];
              auto ao = [](bool s1, bool s2, bool cr) { return uint32_t(s1 && s2 ? 0 : 3 - (int(s1) + int(s2) + int(cr))); };
              key = *c | ao(l, b, o[-su - sw]) << 8 | ao(r, b, o[su - sw]) << 10 | ao(r, t, o[su + sw]) << 12 | ao(l, t, o[-su + sw]) << 14;
              any = true;
            }
            mask[size_t(j) * size_t(nu) + size_t(i)] = key;
          }
        }
        if (!any) continue;
        for (int j = 0; j < nw; j++)
          for (int i = 0; i < nu;) {
            uint32_t key = mask[size_t(j) * size_t(nu) + size_t(i)];
            if (!key) { i++; continue; }
            uint32_t a0 = key >> 8 & 3, a1 = key >> 10 & 3, a2 = key >> 12 & 3, a3 = key >> 14 & 3;
            int wi = 1, hj = 1;
            if (a0 == a1 && a3 == a2) while (i + wi < nu && mask[size_t(j) * size_t(nu) + size_t(i + wi)] == key) wi++;
            if (a0 == a3 && a1 == a2)
              for (; j + hj < nw; hj++) {
                bool same = true;
                for (int k = 0; k < wi && same; k++) same = mask[size_t(j + hj) * size_t(nu) + size_t(i + k)] == key;
                if (!same) break;
              }
            for (int y = 0; y < hj; y++) std::fill_n(&mask[size_t(j + y) * size_t(nu) + size_t(i)], wi, 0u);

            VoxelVertex q[4];
            const int cu[4] = {i, i + wi, i + wi, i}, cw[4] = {j, j, j + hj, j + hj};
            const uint32_t aos[4] = {a0, a1, a2, a3};
            for (int k = 0; k < 4; k++) {
              int pos[3];
              pos[axis] = d + (side ? 0 : 1);
              pos[u] = cu[k];
              pos[w] = cw[k];
              q[k] = {uint8_t(pos[0]), uint8_t(pos[1]), uint8_t(pos[2]), uint8_t((axis * 2 + side) | aos[k] << 3), uint8_t(key & 255), {0, 0, 0}};
            }
            // Wind counter-clockwise seen from outside, and split along the smoother AO diagonal.
            const bool flip = (axis == 2) == (side == 1);
            int order[4] = {0, 1, 2, 3};
            if (flip) std::swap(order[1], order[3]);
            const int start = a0 + a2 < a1 + a3 ? 1 : 0;
            for (int k = 0; k < 4; k++) out.push_back(q[order[(k + start) & 3]]);
            i += wi;
          }
      }
    }
  }
}

}  // namespace neo
