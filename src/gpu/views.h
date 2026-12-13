#pragma once

// Compile the same method bodies against plain records instead of virtual
// base classes. This is a separate translation unit from the host scene.
#include <core/ray.h>
#include <core/image_view.h>
#include <gpu/packed.h>

namespace gpu {
using ObjectPtr = const RT_DEVICE Object *;
#include <core/primitive.h>
#include <core/reflection.h>

inline Vec3 direction(Transform m, Vec3 v) {
  return Vec3(m.x) * v.x + Vec3(m.y) * v.y + Vec3(m.z) * v.z;
}
inline Vec3 operator*(Transform m, Vec3 v) {
  return direction(m, v) + Vec3(m.translation);
}

#include <core/camera.cc>
#include <objects/triangle.cc>

Colour lookup(Texture texture, RT_THREAD HitRec &rec) {
  ImageView image{rec.texels + texture.offset, texture.width, texture.height};
  return image.get(rec.uv);
}

// Precompute inverse directions once per walk. For parallel rays, test
// whether the origin lies inside the slab instead of dividing by zero.
struct Slabs {
  Vec3 invD;
  Slabs(Ray ray) {
    for (int i = 0; i < 3; ++i)
      invD[i] = ray.d[i] == 0 ? 1 : 1 / ray.d[i];
  }
  bool hit(Ray ray, Vec3 lo, Vec3 hi, RT_THREAD float &nearT, RT_THREAD float &farT) {
    Vec3 a = (lo - ray.p) * invD;
    Vec3 b = (hi - ray.p) * invD;
    nearT = -INFINITY;
    farT = INFINITY;
    for (int i = 0; i < 3; ++i) {
      bool parallel = ray.d[i] == 0;
      bool outside = ray.p[i] < lo[i] || ray.p[i] > hi[i];
      // Parallel slabs either have no effect or make the interval empty.
      float parallelEnd = outside ? -INFINITY : INFINITY;
      nearT = max(nearT, parallel ? -INFINITY : min(a[i], b[i]));
      farT = min(farT, parallel ? parallelEnd : max(a[i], b[i]));
    }
    return max(TOL, nearT) <= min(ray.tMax, farT);
  }
};

// Lightweight views adapt the existing shape methods to a packed object.
struct Surface {
  ObjectPtr object;
  Surface(ObjectPtr o) : object(o) {}
  Ray rayTransform(Ray r) {
    Transform m = object->inverse;
    return Ray(m * r.p, direction(m, r.d), r.tMax);
  }
  Vec3 normalTransform(Vec3 n) {
    Transform m = object->inverse;
    return normalized(Vec3(dot(m.x, n), dot(m.y, n), dot(m.z, n)));
  }
  Vec3 normalMapped(Vec3 n, RT_THREAD HitRec &rec) {
    // Only planes have mapped normals here; their canonical normal is +Z.
    if (!object->normalMap.width) return n;
    return normalized(2 * lookup(object->normalMap, rec) - 1);
  }
};
// Without inheritance, delegate the Object API to the same Surface view.
#define SHAPE_VIEW(Name) \
  Surface surface; \
  Transform T; \
  float surfaceArea; \
  Name(ObjectPtr o) : surface(o), T(o->T), surfaceArea(o->surfaceArea) {} \
  ObjectPtr hitObject() { return surface.object; } \
  Ray rayTransform(Ray r) { return surface.rayTransform(r); } \
  Vec3 normalTransform(Vec3 n) { return surface.normalTransform(n); } \
  Vec3 normalMapped(Vec3 n, RT_THREAD HitRec &rec) { return surface.normalMapped(n, rec); } \
  bool hit(RT_THREAD Ray &, RT_THREAD HitRec &); \
  Vec3 sample(RT_THREAD float *, RT_THREAD RNG &);

struct Sphere { SHAPE_VIEW(Sphere) };
struct Plane { SHAPE_VIEW(Plane) };
struct Disc { SHAPE_VIEW(Disc) };
struct Cylinder {
  SHAPE_VIEW(Cylinder)
  bool hitBase(float, RT_THREAD Ray &, RT_THREAD HitRec &);
  bool hitSide(RT_THREAD Ray &, RT_THREAD HitRec &);
};
struct Implicit {
  SHAPE_VIEW(Implicit)
  float offset = surface.object->offset;
  float F(float x, float y, float z);
  struct Bounds {
    bool hit(Ray ray, RT_THREAD float &nearT, RT_THREAD float &farT) {
      return Slabs(ray).hit(ray, Vec3(-3), Vec3(3), nearT, farT);
    }
  } localBouds;
};
using TangleCube = Implicit;
#undef SHAPE_VIEW
#include <objects/sphere.cc>
#include <objects/plane.cc>
#include <objects/disc.cc>
#include <objects/cylinder.cc>
#include <objects/implicit.cc>

bool Object::hit(RT_THREAD Ray &ray, RT_THREAD HitRec &rec) const RT_DEVICE {
  switch (shape) {
    case Ball: return Sphere(this).hit(ray, rec);
    case Rectangle: return Plane(this).hit(ray, rec);
    case Disk: return Disc(this).hit(ray, rec);
    case Tube: return Cylinder(this).hit(ray, rec);
    case Tangle: return Implicit(this).hit(ray, rec);
    case Mesh:
    case Branches: return false; // Handled by World::hitAggregate.
  }
  return false;
}

Vec3 Object::sample(RT_THREAD float *pdf, RT_THREAD RNG &rng) const RT_DEVICE {
  if (shape == Ball) return Sphere(this).sample(pdf, rng);
  if (shape == Disk) return Disc(this).sample(pdf, rng);
  return Plane(this).sample(pdf, rng);
}

Colour Object::col(RT_THREAD HitRec &rec) const RT_DEVICE {
  if (!texture.width) return colour;
  return Vec3(colour) * lookup(texture, rec);
}
Colour Object::emittance(RT_THREAD HitRec &rec) const RT_DEVICE {
  return isEmitter() ? col(rec) : Colour(0);
}

// The views provide only the state expected by the original BSDFs.
struct Lambertian {
  ObjectPtr object;
  Colour col(RT_THREAD HitRec &rec) { return object->col(rec); }
  Colour sample(RT_THREAD HitRec &, RT_THREAD RNG &);
  Colour eval(RT_THREAD HitRec &);
  float pdf(RT_THREAD HitRec &);
};
struct Mirror {
  ObjectPtr object;
  Colour col(RT_THREAD HitRec &rec) { return object->col(rec); }
  Colour sample(RT_THREAD HitRec &, RT_THREAD RNG &);
};
struct Transmissive {
  ObjectPtr object;
  float m_ior;
  Colour col(RT_THREAD HitRec &rec) { return object->col(rec); }
  Colour sample(RT_THREAD HitRec &, RT_THREAD RNG &);
};
#include <materials/basic.cc>

Colour Object::eval(RT_THREAD HitRec &rec) const RT_DEVICE {
  return isSpecular(rec) ? Colour(0) : Lambertian{this}.eval(rec);
}
Colour Object::sample(RT_THREAD HitRec &rec, RT_THREAD RNG &rng) const RT_DEVICE {
  switch (material) {
    case Specular: return Mirror{this}.sample(rec, rng);
    case Glass: return Transmissive{this, ior}.sample(rec, rng);
    case Light:
    case Diffuse: return Lambertian{this}.sample(rec, rng);
  }
  return Colour(0);
}
} // namespace gpu
