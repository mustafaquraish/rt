#pragma once

// The wire format contains only 32-bit values and buffer indices. Keep the
// original object graph (including ownership and virtual dispatch) on the CPU.
#include <core/math.h>
struct Ray;
#ifndef RT_METAL
#include <vector>
struct Scene;
#endif

namespace gpu {
struct RNG;
struct HitRec;

#ifdef RT_METAL
using V3 = packed_float3;
using V2 = packed_float2;
#else
using V3 = Vec3;
using V2 = Vec2;
#endif

enum Shape : int { Ball, Rectangle, Disk, Tube, Mesh, Branches, Tangle };
enum Material : int { Diffuse, Specular, Glass, Light };
enum Integrator : int { Trace, Direct, AO, Base, Debug };

struct Transform {
  V3 x, y, z, translation; // Columns of the affine transform
};

struct Camera {
  Transform C2W;
  V3 e;
  float du, dv, wl, wt;
  int DOF;
  float aperture, focus_dist;
  Ray getRay(int, int, RT_THREAD RNG &);
  Ray getRay(int, int);
};

struct Triangle {
  V3 p[3], n[3];
  V2 uv[3];
  bool hit(RT_THREAD Ray &, RT_THREAD HitRec &);
};

struct Range { int begin, end; };
struct Node {
  V3 lo, hi;
  int primitive; // Object or triangle index, -1 for an interior node
  int skip;      // First node after this subtree
};

struct Texture { int offset, width, height; };

struct Object {
  Transform T, inverse;
  Shape shape;
  Material material;
  V3 colour;
  float ior, surfaceArea;
  Range mesh;
  int bothSides;
  Texture texture, normalMap;
  float offset;

  bool hit(RT_THREAD Ray &, RT_THREAD HitRec &) const RT_DEVICE;
  const RT_DEVICE Object *getBSDF(RT_THREAD HitRec &) const RT_DEVICE { return this; }
  bool isEmitter() const RT_DEVICE { return material == Light; }
  bool isSpecular(RT_THREAD HitRec &) const RT_DEVICE { return material == Specular || material == Glass; }
  void initSample(RT_THREAD HitRec &, RT_THREAD RNG &) const RT_DEVICE {}
  Colour col(RT_THREAD HitRec &) const RT_DEVICE;
  Colour emittance(RT_THREAD HitRec &) const RT_DEVICE;
  Colour eval(RT_THREAD HitRec &) const RT_DEVICE;
  Colour sample(RT_THREAD HitRec &, RT_THREAD RNG &) const RT_DEVICE;
  Vec3 sample(RT_THREAD float *, RT_THREAD RNG &) const RT_DEVICE;
};

struct Frame {
  Camera camera;
  Range world;
  Integrator renderer;
  int debugType, lightCount, jitter;
  int width, height, samples;
  int firstSample, batchSize;
};

static_assert(sizeof(Node) == 32 && sizeof(Triangle) == 96 && sizeof(Transform) == 48,
              "Unexpected geometry buffer layout");
static_assert(sizeof(Object) == 164 && sizeof(Frame) == 132, "Unexpected scene buffer layout");
#ifndef RT_METAL
struct PackedScene {
  Frame frame{};
  std::vector<Object> objects;
  std::vector<int> lights;
  std::vector<Node> nodes;
  std::vector<Triangle> triangles;
  std::vector<float> texels;
};
PackedScene pack(const Scene &scene);
#endif
} // namespace gpu
