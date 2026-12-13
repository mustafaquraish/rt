// Specialize the shared pixel loop for the active renderer.
using namespace metal;
#include <gpu/trace.h>

kernel void trace(constant gpu::Frame &f [[buffer(0)]],
                  const device gpu::Object *objects [[buffer(1)]],
                  const device int *lights [[buffer(2)]],
                  const device gpu::Node *nodes [[buffer(3)]],
                  const device gpu::Triangle *triangles [[buffer(4)]],
                  const device float *texels [[buffer(5)]],
                  device packed_float3 *output [[buffer(6)]],
                  uint2 pos [[thread_position_in_grid]]) {
  gpu::World world{f.world, objects, nodes, triangles, texels};
  gpu::tracePixel(gpu::Integrator(RT_RENDERER), f, world, lights, output, pos.x, pos.y);
}
