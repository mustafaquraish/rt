#ifndef RT_PACKED
#include <objects/cylinder.h>
#endif

bool Cylinder::hitBase(float Z, RT_THREAD Ray &r, RT_THREAD HitRec &rec) {
  float t =  (Z - r.p.z) / r.d.z;
  if (t < TOL || t > r.tMax) return false;
  Vec3 it = r.at(t);
  float xy_dist = it.x * it.x + it.y * it.y;
  if (fabs(xy_dist) > 1+TOL) return false;
  rec.t = t;
  rec.uv = (Vec2(it.x, it.y) + 1) / 2.0;
  rec.n = normalMapped(Vec3(0, 0, Z), rec);
  r.tMax = min(r.tMax, rec.t);
  return true;
}

bool Cylinder::hitSide(RT_THREAD Ray &r, RT_THREAD HitRec &rec) {
  float A = r.d.x * r.d.x + r.d.y * r.d.y;
  float B = (r.p.x * r.d.x + r.p.y * r.d.y) * 2;
  float C = (r.p.x * r.p.x + r.p.y * r.p.y) - 1;

  float t1, t2;

  if (!solve_quadratic(A, B, C, &t1, &t2)) return false;
  if (t1 < TOL && t2 < TOL) return false;
  if (t2 > TOL && (t2 < t1 || t1 < TOL)) t1 = t2;
  if (t1 < TOL || t1 > r.tMax) return false;

  Vec3 it = r.at(t1);
  if (fabs(it.z) > 1+TOL) return false;

  rec.t = t1;
  rec.uv = Vec2(atan2(it.z, it.x) / (2 * PI) + 0.5,
                0.5 + asin(it.y) / PI);
  rec.n = normalMapped(Vec3(it.x, it.y, 0), rec);
  r.tMax = min(r.tMax, rec.t);
  return true;
}

bool Cylinder::hit(RT_THREAD Ray &r, RT_THREAD HitRec &rec) {
  Ray transformed = rayTransform(r);

  bool hit = false;
  if (hitBase( 1, transformed, rec)) hit = true;
  if (hitBase(-1, transformed, rec)) hit = true;
  if (hitSide(transformed, rec)) hit = true;
  if (hit) {
    rec.p = r.at(rec.t);
    rec.n = normalTransform(rec.n);
    r.tMax = min(r.tMax, rec.t);
    rec.obj = hitObject();
  }
  return hit;
}

Vec3 Cylinder::sample(RT_THREAD float *pdf, RT_THREAD RNG &rng) {
  return T * Vec3(0, 0, 0);
}