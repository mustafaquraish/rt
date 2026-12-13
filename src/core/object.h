#pragma once

#include <core/math.h>
#include <core/primitive.h>

struct BSDF;
struct Texture;
struct Ray;
struct RNG;

struct Object : Primitive {
  Object() {};
  Object(BSDF *bsdf): bsdf(bsdf) {};
  ~Object();

  // Public API for transforming objects
  void RotateX(float t);
  void RotateY(float t);
  void RotateZ(float t);
  void Scale(float x, float y, float z);
  void Scale(float s);
  void Translate(float x, float y, float z);
  
  void addNormalMap(Texture *tx);
  void addTextureMap(Texture *tx);
  void setMaterial(BSDF *_bsdf, bool override = false);

  virtual void finalize();

  // Internal utiliies
  Vec3 normalMapped(const Vec3& canon_n, HitRec& rec);
  Ray rayTransform(const Ray& r);
  Vec3 normalTransform(const Vec3& n);
  
  virtual BSDF *getBSDF(HitRec& rec) { return bsdf; }
  // On a device a temporary shape view refers back to the packed object.
  Object *hitObject() { return this; }
  virtual bool hit(Ray& r, HitRec &rec) = 0;
  virtual Vec3 sample(float *pdf, RNG& rng);

  BSDF *bsdf = NULL;
  Texture *normalMap = NULL;
  float surfaceArea = 1;
  Primitive *prim = NULL;
  Matrix4 T, T_inv;
  int both = 0;
};

