#include <gpu/packed.h>
#include <core/rt.h>
#include <stdexcept>
#include <typeinfo>

namespace gpu {
namespace {
[[noreturn]] void unsupported(const char *what) {
  throw std::runtime_error(std::string("GPU backend does not support ") + what +
                           "; use --backend cpu");
}

Transform transform(const Matrix4 &m) {
  auto column = [&](int i) { return Vec3(m[0][i], m[1][i], m[2][i]); };
  return {column(0), column(1), column(2), column(3)};
}

// BVH::flatten already stores nodes in preorder. Thread each subtree to its
// successor so a GPU thread can walk it without a private traversal stack.
Range appendNodes(PackedScene &out, Aggregate *tree, int first) {
  int base = int(out.nodes.size());
  if (auto *bvh = dynamic_cast<BVH *>(tree)) {
    int end = base + int(bvh->m_nodes.size());
    out.nodes.resize(end);
    out.nodes[base].skip = end;
    for (int i = base; i < end; ++i) {
      const auto &src = bvh->m_nodes[i - base];
      Node &node = out.nodes[i];
      node.lo = src.bounds.min;
      node.hi = src.bounds.max;
      if (!src.numPrims) {
        node.primitive = -1;
        int right = base + src.child2Off;
        out.nodes[i + 1].skip = right;
        out.nodes[right].skip = node.skip;
      } else {
        if (src.numPrims != 1) unsupported("multi-primitive BVH leaves");
        node.primitive = first + src.primOff;
      }
    }
  } else if (dynamic_cast<PrimitiveList *>(tree)) {
    for (auto *p : tree->m_prims)
      out.nodes.push_back({p->bounds.min, p->bounds.max, first++, -1});
  } else unsupported("this aggregate");
  return {base, int(out.nodes.size())};
}

Frame packFrame(const Scene &scene) {
  Frame f{};
  if (scene.envMap) unsupported("environment maps");
  auto *r = scene.renderer;
  if (dynamic_cast<Path *>(r)) f.renderer = Trace;
  else if (dynamic_cast<DirectLighting *>(r)) f.renderer = Direct;
  else if (dynamic_cast<AmbientOcclusion *>(r)) f.renderer = AO;
  else if (dynamic_cast<BaseColour *>(r)) f.renderer = Base;
  else if (auto *debug = dynamic_cast<DebugShader *>(r)) {
    f.renderer = Debug;
    f.debugType = debug->type;
  } else unsupported("this renderer");

  auto &params = r->params;
  f.width = params.get<int>("width");
  f.height = params.get<int>("height");
  f.samples = std::min(r->maxSamples, params.get<int>("samples"));
  if (f.width < 2 || f.height < 2 || f.samples < 1 ||
      int64_t(f.width) * f.height > INT32_MAX / 3)
    throw std::runtime_error("Invalid GPU resolution or sample count");
  if (params.get<float>("xBegin") != 0 || params.get<float>("yBegin") != 0 ||
      params.get<float>("xEnd") != 1 || params.get<float>("yEnd") != 1)
    unsupported("partial render windows");
  f.jitter = r->enableRNG;
  auto &c = scene.cam;
  f.camera = {transform(c.C2W), c.e, c.du, c.dv, c.wl, c.wt, c.DOF,
              c.DOF ? c.aperture : 0, c.DOF ? c.focus_dist : 0};
  return f;
}

// One builder per scene. Instances share geometry and texture storage.
struct Packer {
  PackedScene out;
  std::unordered_map<Aggregate *, Range> meshes;
  std::unordered_map<const Image *, Texture> images;

  Texture packImage(const Image &im) {
    if (!images.count(&im)) {
      images[&im] = {int(out.texels.size()), im.sx, im.sy};
      out.texels.insert(out.texels.end(), im.m_data, im.m_data + 3 * im.sx * im.sy);
    }
    return images.at(&im);
  }

  Range packMesh(Aggregate *tree) {
    auto it = meshes.find(tree);
    if (it != meshes.end()) return it->second;
    Range range = appendNodes(out, tree, int(out.triangles.size()));
    out.triangles.reserve(out.triangles.size() + tree->m_prims.size());
    for (auto *p : tree->m_prims) {
      auto *t = dynamic_cast<::Triangle *>(p);
      if (!t) unsupported("non-triangle mesh primitives");
      out.triangles.push_back({{t->p[0], t->p[1], t->p[2]},
                               {t->n[0], t->n[1], t->n[2]},
                               {t->uv[0], t->uv[1], t->uv[2]}});
    }
    meshes[tree] = range;
    return range;
  }

  void packMaterial(Object &o, BSDF *b) {
    if (!b) unsupported("missing materials");
    if (typeid(*b) == typeid(Lambertian)) o.material = Diffuse;
    else if (typeid(*b) == typeid(Mirror)) o.material = Specular;
    else if (typeid(*b) == typeid(Transmissive)) {
      o.material = Glass;
      o.ior = static_cast<Transmissive *>(b)->m_ior;
    } else if (typeid(*b) == typeid(Emitter)) {
      if (o.shape != Ball && o.shape != Rectangle && o.shape != Disk)
        unsupported("this light shape");
      o.material = Light;
    } else unsupported("this material");

    o.colour = b->m_col;
    if (auto *tx = b->m_tx) {
      if (typeid(*tx) == typeid(ConstantTexture)) o.colour = tx->get(Vec2(0));
      else if (auto *image = dynamic_cast<ImageTexture *>(tx)) {
        o.texture = packImage(image->image());
        auto *tint = dynamic_cast<TintedImageTexture *>(tx);
        o.colour = tint ? tint->m_col : Colour(1);
      } else unsupported("this texture");
    }
  }

  Object packObject(::Object *obj, std::vector<Primitive *> &pending) {
    Object o{};
    if (obj->normalMap) {
      if (typeid(*obj) != typeid(Plane) || typeid(*obj->normalMap) != typeid(ImageTexture))
        unsupported("normal maps other than plane image maps");
      o.normalMap = packImage(static_cast<ImageTexture *>(obj->normalMap)->image());
    }
    o.T = transform(obj->T);
    o.inverse = transform(obj->T_inv);
    o.surfaceArea = obj->surfaceArea;
    if (typeid(*obj) == typeid(Sphere)) o.shape = Ball;
    else if (typeid(*obj) == typeid(Plane)) o.shape = Rectangle;
    else if (typeid(*obj) == typeid(Disc)) o.shape = Disk;
    else if (typeid(*obj) == typeid(Cylinder)) o.shape = Tube;
    else if (auto *tangle = dynamic_cast<TangleCube *>(obj)) {
      o.shape = Tangle;
      o.offset = tangle->offset;
    } else if (auto *system = dynamic_cast<LSystem *>(obj)) {
      o.shape = Branches;
      o.mesh = appendNodes(out, system->objs, int(pending.size()));
      for (auto *child : system->objs->m_prims) {
        if (typeid(*child) != typeid(Sphere) && typeid(*child) != typeid(Cylinder))
          unsupported("this L-system primitive");
        pending.push_back(child);
      }
      return o; // L-system leaves have their own materials.
    } else if (auto *mesh = dynamic_cast<TriangleMesh *>(obj)) {
      if (mesh->m_type != Simple) unsupported("multi-material meshes");
      o.shape = Mesh;
      o.bothSides = mesh->bothSides;
      o.mesh = packMesh(mesh->mesh);
    } else unsupported("this shape");

    packMaterial(o, obj->bsdf);
    return o;
  }
};
} // namespace

PackedScene pack(const Scene &scene) {
  Packer builder;
  auto &out = builder.out;
  out.frame = packFrame(scene);
  out.frame.world = appendNodes(out, scene.world, 0);
  // Append L-system children after the top-level objects. Both BVHs keep
  // their original primitive order and local coordinate systems.
  auto pending = scene.world->m_prims;
  for (size_t i = 0; i < pending.size(); ++i) {
    auto *obj = dynamic_cast<::Object *>(pending[i]);
    if (!obj) unsupported("non-object world primitives");
    out.objects.push_back(builder.packObject(obj, pending));
  }
  auto &prims = scene.world->m_prims;
  for (auto *light : scene.lights) {
    auto it = std::find(prims.begin(), prims.end(), light);
    if (it == prims.end()) unsupported("lights outside the world");
    out.lights.push_back(int(it - prims.begin()));
  }
  out.frame.lightCount = int(out.lights.size());
  return std::move(builder.out);
}
} // namespace gpu
