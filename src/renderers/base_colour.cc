#ifndef RT_PACKED
#include <renderers/base_colour.h>
#include <core/ray.h>
#include <core/scene.h>
#include <core/object.h>
#include <core/rng.h>
#include <core/bsdf.h>
#endif

#define PATH_MAX_BOUNCES 30

Colour BaseColour::Li(RT_THREAD Ray &r, RT_THREAD Scene *scene, RT_THREAD RNG &rng) {
  HitRec rec;
  Colour throughput = 1;

  Ray ray = Ray(r.p, r.d);
  for (int bounce = 0; bounce < PATH_MAX_BOUNCES; bounce++) {    
    if (!scene->hit(ray, rec)) break;
    
    auto bsdf = rec.obj->getBSDF(rec);
    rec.wo = -ray.d;

    throughput = throughput * bsdf->col(rec);

    if (!bsdf->isSpecular(rec)) return throughput;

    bsdf->sample(rec, rng);
    ray = Ray(rec.p, rec.wi);    
  }
  return 0;
}
#undef PATH_MAX_BOUNCES