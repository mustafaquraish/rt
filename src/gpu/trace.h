#pragma once
#define RT_PACKED
#include <gpu/views.h>

namespace gpu {
// The packer threads each subtree to its successor. Traversal needs only
// the current index, not a stack per ray. Lists use skip = -1.
struct Walker {
  Range range;
  const RT_DEVICE Node *nodes;
  Slabs slabs;
  Walker(Range r, const RT_DEVICE Node *n, Ray ray)
    : range(r), nodes(n), slabs(ray) {}

  int next(Ray ray) {
    while (range.begin < range.end) {
      Node node = nodes[range.begin++];
      if (node.skip < 0) return node.primitive;
      float nearT, farT;
      if (!slabs.hit(ray, node.lo, node.hi, nearT, farT)) range.begin = node.skip;
      else if (node.primitive >= 0) return node.primitive;
    }
    return -1;
  }
};

struct World {
  Range range;
  ObjectPtr objects;
  const RT_DEVICE Node *nodes;
  const RT_DEVICE Triangle *triangles;
  const RT_DEVICE float *texels;

  bool hitAggregate(ObjectPtr o, RT_THREAD Ray &r, RT_THREAD HitRec &rec, bool anyHit) {
    Surface surface(o);
    Ray local = surface.rayTransform(r);
    Walker walk(o->mesh, nodes, local);
    bool found = false;
    for (int i; (i = walk.next(local)) >= 0;) {
      if (o->shape == Mesh) {
        Triangle tri = triangles[i];
        if (tri.hit(local, rec)) found = true;
      } else {
        found |= objects[i].hit(local, rec);
      }
      if (anyHit && found && local.tMax < r.tMax) {
        r.tMax = local.tMax;
        return true;
      }
    }
    if (!found) return false;
    rec.p = r.at(rec.t);
    rec.n = surface.normalTransform(rec.n);
    if (o->bothSides && dot(rec.n, r.d) > 0) rec.n = -rec.n;
    if (o->shape == Mesh) rec.obj = o;
    r.tMax = local.tMax;
    return true;
  }
  bool hit(RT_THREAD Ray &r, RT_THREAD HitRec &rec, ObjectPtr target = nullptr) {
    rec.texels = texels;
    float limit = r.tMax;
    Walker walk(range, nodes, r);
    bool found = false;
    for (int i; (i = walk.next(r)) >= 0;) {
      ObjectPtr o = objects + i;
      if (o == target) continue;
      if (o->shape == Mesh || o->shape == Branches)
        found |= hitAggregate(o, r, rec, target != nullptr);
      else
        found |= o->hit(r, rec);
      if (target && found) {
        // At equal t the last primitive in traversal order wins, just as
        // for closest-hit rays. Packed world objects are in leaf order.
        if (r.tMax < limit || o > target) return true;
        found = false;
      }
    }
    return found;
  }
};

struct Lights {
  ObjectPtr objects;
  const RT_DEVICE int *indices;
  int count;
  int size() { return count; }
  ObjectPtr operator[](int i) { return objects + indices[i]; }
};

struct Scene {
  RT_THREAD World *world;
  Lights lights;
  bool hit(RT_THREAD Ray &r, RT_THREAD HitRec &rec) { return world->hit(r, rec); }
  bool visible(RT_THREAD Ray &ray, RT_THREAD HitRec &rec, ObjectPtr light) {
    // A sample on the back of a curved emitter can have a nearer front
    // intersection. Use the actual hit for both the PDF and the shadow limit.
    rec.texels = world->texels;
    HitRec blocker;
    return light->hit(ray, rec) && !world->hit(ray, blocker, light);
  }
};

struct Path { Colour Li(RT_THREAD Ray &, RT_THREAD Scene *, RT_THREAD RNG &); };
struct DirectLighting { Colour Li(RT_THREAD Ray &, RT_THREAD Scene *, RT_THREAD RNG &); };
struct BaseColour { Colour Li(RT_THREAD Ray &, RT_THREAD Scene *, RT_THREAD RNG &); };
struct AmbientOcclusion { Colour Li(RT_THREAD Ray &, RT_THREAD Scene *, RT_THREAD RNG &); };
enum DebugType { DEBUG_NORMALS, DEBUG_DEPTH, DEBUG_COLOUR };
struct DebugShader {
  int type;
  Colour Li(RT_THREAD Ray &, RT_THREAD Scene *, RT_THREAD RNG &);
};
#include <renderers/path.cc>
#include <renderers/direct_lighting.cc>
#include <renderers/ambient_occlusion.cc>
#include <renderers/base_colour.cc>
#include <renderers/debug_shader.cc>

void tracePixel(Integrator renderer, const RT_CONSTANT Frame &f,
                World world, const RT_DEVICE int *lights,
                RT_DEVICE V3 *output, unsigned x, unsigned y) {
  unsigned index = y * f.width + x;
  Scene scene{&world, {world.objects, lights, f.lightCount}};
  Camera camera = f.camera;
  Colour sum = f.firstSample ? Vec3(output[index]) : Vec3(0);
  for (int i = 0; i < f.batchSize; ++i) {
    RNG rng(index + unsigned(f.firstSample + i) * 0x9e3779b9u);
    Ray r = f.jitter ? camera.getRay(x, y, rng) : camera.getRay(x, y);
    switch (renderer) {
      case Trace: sum += Path().Li(r, &scene, rng); break;
      case Direct: sum += DirectLighting().Li(r, &scene, rng); break;
      case AO: sum += AmbientOcclusion().Li(r, &scene, rng); break;
      case Base: sum += BaseColour().Li(r, &scene, rng); break;
      case Debug: sum += DebugShader{f.debugType}.Li(r, &scene, rng); break;
    }
  }
  if (f.firstSample + f.batchSize == f.samples) sum /= f.samples;
  output[index] = sum;
}
} // namespace gpu
#undef RT_PACKED
