#ifndef RT_PACKED
#include <objects/plane.h>
#include <core/rng.h>
#endif

bool Plane::hit(RT_THREAD Ray &r, RT_THREAD HitRec &rec) {
  Ray transformed = rayTransform(r);
  float t = -transformed.p.z / transformed.d.z;
  Vec3 it = transformed.at(t);
  if (t < TOL || t > r.tMax || 
      fabs(it.x) > 1 || fabs(it.y) > 1) {
    return false;
  } else {
    rec.t = t;
    rec.p = r.at(t);
    rec.uv = (Vec2(it.x, it.y) + 1) / 2.0;
    Vec3 canon_n = Vec3(0, 0, 1);
    canon_n = normalMapped(canon_n, rec);
    rec.n = normalTransform(canon_n);
    if (dot(r.d, rec.n) > 0) rec.n = -rec.n;
    rec.obj = hitObject();
    r.tMax = min(r.tMax, t);
    return true;
  }
}

Vec3 Plane::sample(RT_THREAD float *pdf, RT_THREAD RNG &rng) {
  float x = rng.rand01() * 2 - 1;
  float y = rng.rand01() * 2 - 1;
  *pdf = 1 / surfaceArea;
  return T * Vec3(x, y, 0);
}

