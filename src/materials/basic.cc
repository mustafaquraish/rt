#ifndef RT_PACKED
#include <materials/basic.h>
#include <core/reflection.h>
#endif

Colour Lambertian::eval(RT_THREAD HitRec &rec) {
  return col(rec) * INV_PI; 
}

Colour Lambertian::sample(RT_THREAD HitRec &rec, RT_THREAD RNG &rng) {
  rec.wi = rng.randomVectorCosineHemisphere(rec.n);
  return col(rec);
}

float Lambertian::pdf(RT_THREAD HitRec &rec) {
  return dot(rec.wi, rec.n) * INV_PI;
}

Colour Mirror::sample(RT_THREAD HitRec &rec, RT_THREAD RNG &rng) {
  rec.wi = Reflection::reflect(-rec.wo, rec.n);
  return col(rec);
}

Colour Transmissive::sample(RT_THREAD HitRec &rec, RT_THREAD RNG &rng) {
  rec.wi = Reflection::refract(-rec.wo, rec.n, m_ior, rng);
  return col(rec);
}
