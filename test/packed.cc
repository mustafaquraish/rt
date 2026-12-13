// Exercise the device entry point as plain C++ without a GPU or Apple SDK.
// c++ -std=c++17 -Isrc test/packed.cc -o build/test-packed && build/test-packed
#include <gpu/trace.h>
#include <cassert>

int main() {
  gpu::Transform identity{{1,0,0}, {0,1,0}, {0,0,1}, {0,0,0}};
  gpu::Object objects[2]{};
  auto &light = objects[0];
  light.T = light.inverse = identity;
  light.shape = gpu::Ball;
  light.material = gpu::Light;
  light.colour = {1, 0.5f, 0.25f};
  auto &blocker = objects[1];
  blocker.T = blocker.inverse = identity;
  blocker.shape = gpu::Rectangle;

  // The camera looks down -Z at a sphere centered on the origin.
  gpu::Node nodes[] = {{Vec3(-1), Vec3(1), 0, 1}, {{}, {}, 1, -1}};
  gpu::World world{{0, 2}, objects, nodes, nullptr, nullptr};
  gpu::Frame f{};
  f.camera.C2W = identity;
  f.camera.e = f.camera.C2W.translation = {0, 0, 4};
  f.width = f.height = 1;
  f.samples = 4;
  f.batchSize = 2;
  Colour pixel;
  for (f.firstSample = 0; f.firstSample < f.samples; f.firstSample += f.batchSize)
    gpu::tracePixel(gpu::Trace, f, world, nullptr, &pixel, 0, 0);
  assert(length(pixel - light.colour) == 0);

  // A plane inside the sphere must not block its front surface. Moving
  // it in front must block the same ray. Compare to a closest-hit query.
  gpu::Scene scene{&world, {objects, nullptr, 0}};
  for (float z : {0.f, 1.f, 2.f}) {
    blocker.T.translation.z = z;
    blocker.inverse.translation.z = -z;
    Ray shadow(f.camera.e, {0, 0, -1}), reference = shadow;
    gpu::HitRec hit, closest;
    bool visible = scene.visible(shadow, hit, &light);
    assert(scene.hit(reference, closest));
    assert(visible == (closest.obj == &light));
    assert(visible == (z < 1));
    if (visible) assert(hit.t == 3 && hit.obj == &light);
  }
  // Parallel rays exactly on a box face are inside; rays beyond it miss.
  for (float x : {1.f, 1.1f}) {
    Ray ray({x, 0, 4}, {0, 0, -1});
    gpu::Walker walker({0, 1}, nodes, ray);
    assert((walker.next(ray) == 0) == (x == 1));
  }
}
