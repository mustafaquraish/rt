#ifndef RT_PACKED
#include <renderers/debug_shader.h>
#include <core/ray.h>
#include <core/scene.h>
#include <core/object.h>
#include <core/rng.h>
#include <core/bsdf.h>
#endif

Colour DebugShader::Li(RT_THREAD Ray &ray, RT_THREAD Scene *scene, RT_THREAD RNG &rng) {
  HitRec rec;
  Colour col = 0;
  if (scene->world->hit(ray, rec)) {
    if (type == DEBUG_NORMALS) col = (rec.n + 1) / 2;
    if (type == DEBUG_DEPTH) col = 1 / rec.t;
    if (type == DEBUG_COLOUR) col = rec.obj->getBSDF(rec)->col(rec);
  }
  return col;
}