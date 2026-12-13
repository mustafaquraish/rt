#ifndef RT_PACKED
#include <renderers/ambient_occlusion.h>
#include <core/ray.h>
#include <core/scene.h>
#include <core/object.h>
#include <core/rng.h>
#include <core/bsdf.h>
#endif

Colour AmbientOcclusion::Li(RT_THREAD Ray &ray, RT_THREAD Scene *scene, RT_THREAD RNG &rng) {
  HitRec rec, tmp;
  if (!scene->world->hit(ray, rec))
    return Vec3(0);

  Colour col = rec.obj->getBSDF(rec)->col(rec);

  if (dot(ray.d, rec.n) > 0) rec.n = -rec.n;

  Vec3 dir = rng.randomVectorCosineHemisphere(rec.n);
  Ray rr = Ray(rec.p, dir);
  if ( !scene->world->hit(rr, tmp) ) {
    return col;
  }
  
  return Vec3(0);
}