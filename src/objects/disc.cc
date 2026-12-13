#ifndef RT_PACKED
#include <objects/disc.h>
#include <core/rng.h>
#endif

bool Disc::hit(RT_THREAD Ray &r, RT_THREAD HitRec &rec) {
  Ray transformed = rayTransform(r);

  float t = -transformed.p.z / transformed.d.z;
  if (t < TOL || t > r.tMax) return false;

  Vec3 it = transformed.at(t);
  float xy_dist = it.x * it.x + it.y * it.y;
  if (fabs(xy_dist) > 1+TOL) return false;

  rec.p = r.at(t);
  rec.t = t;
  rec.uv = (Vec2(it.x, it.y) + 1) / 2;
  rec.obj = hitObject();

  Vec3 canon_n = normalMapped(Vec3(0, 0, 1), rec);
  rec.n = normalTransform(canon_n);
  if (dot(r.d, rec.n) > 0) rec.n = -rec.n;
  r.tMax = min(r.tMax, rec.t);

  return true;
}

Vec3 Disc::sample(RT_THREAD float *pdf, RT_THREAD RNG &rng) {
  float x, y;
  do {
    x = 2 * rng.rand01() - 1;
    y = 2 * rng.rand01() - 1;
  } while (x*x + y*y > 1);

  *pdf = 1 / surfaceArea;
  return T * Vec3(x, y, 0);
}