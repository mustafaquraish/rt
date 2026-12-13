#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#include <gpu/metal.h>
#include <gpu/packed.h>
#include <core/renderer.h>
#include <core/scene.h>
#include <util/image.h>
#include <util/timer.h>
#include <stdexcept>

namespace {
const unsigned char shader[] = {
#include <gpu/trace.inc>
};

void check(bool success, const char *message, NSError *error = nil) {
  if (!success) throw std::runtime_error(std::string(message) +
      (error ? std::string(": ") + error.localizedDescription.UTF8String : ""));
}

struct Metal {
  id<MTLDevice> device;
  id<MTLCommandQueue> queue;
  id<MTLComputePipelineState> pipeline;
  int activeRenderer = -1;

  Metal() {
    device = MTLCreateSystemDefaultDevice();
    check(device != nil, "No Metal device available");
    queue = [device newCommandQueue];
    check(queue != nil, "Cannot create Metal command queue");
  }

  void selectRenderer(int renderer) {
    if (activeRenderer == renderer) return;
    NSError *error = nil;
    NSString *body = [[NSString alloc] initWithBytes:shader length:sizeof(shader)
                                            encoding:NSUTF8StringEncoding];
    NSString *source = [@"#include <metal_stdlib>\n" stringByAppendingString:body];
    MTLCompileOptions *options = [MTLCompileOptions new];
    options.preprocessorMacros = @{@"RT_RENDERER": @(renderer)};
    id<MTLLibrary> library = [device newLibraryWithSource:source options:options error:&error];
    check(library != nil, "Metal compilation failed", error);
    id<MTLFunction> trace = [library newFunctionWithName:@"trace"];
    check(trace != nil, "Missing Metal trace kernel");
    // Give the compiler an occupancy target, independently of dispatch size.
    MTLComputePipelineDescriptor *desc = [MTLComputePipelineDescriptor new];
    desc.computeFunction = trace;
    desc.maxTotalThreadsPerThreadgroup = device.maxThreadsPerThreadgroup.width;
    pipeline = [device newComputePipelineStateWithDescriptor:desc
        options:MTLPipelineOptionNone reflection:nil error:&error];
    check(pipeline != nil, "Cannot create Metal compute pipeline", error);
    activeRenderer = renderer;
  }

  template<typename T>
  id<MTLBuffer> upload(const std::vector<T> &data) {
    // Even an unused shader argument (e.g. triangles in A4) must be bound.
    size_t size = std::max(size_t(1), data.size()) * sizeof(T);
    id<MTLBuffer> buffer = [device newBufferWithLength:size options:MTLResourceStorageModeShared];
    check(buffer != nil, "Cannot allocate Metal scene buffer");
    if (!data.empty()) memcpy(buffer.contents, data.data(), size);
    return buffer;
  }

  void run(gpu::PackedScene &scene, Image &image) {
    auto &f = scene.frame;
    selectRenderer(f.renderer);
    printf("[+] Metal: %s, %zu objects, %zu triangles, %d spp\n",
           device.name.UTF8String, scene.objects.size(), scene.triangles.size(), f.samples);
    size_t bytes = size_t(f.width) * f.height * 3 * sizeof(float);
    id<MTLBuffer> result = [device newBufferWithLength:bytes options:MTLResourceStorageModeShared];
    check(result != nil, "Cannot allocate Metal image buffer");
    id<MTLBuffer> buffers[] = {upload(scene.objects), upload(scene.lights),
        upload(scene.nodes), upload(scene.triangles), upload(scene.texels), result};
    // A single SIMD group lets long glass paths finish independently.
    NSUInteger w = pipeline.threadExecutionWidth;
    // Limit work per submission rather than tracing an entire high-spp frame
    // in one long-running command. Continue accumulating in device memory.
    int batch = std::clamp(1024 * 1024 / (f.width * f.height), 1, 16);
    for (f.firstSample = 0; f.firstSample < f.samples; f.firstSample += f.batchSize) {
      @autoreleasepool {
        f.batchSize = std::min(batch, f.samples - f.firstSample);
        id<MTLCommandBuffer> command = [queue commandBuffer];
        id<MTLComputeCommandEncoder> enc = [command computeCommandEncoder];
        check(enc != nil, "Cannot encode Metal dispatch");
        [enc setComputePipelineState:pipeline];
        [enc setBytes:&f length:sizeof(f) atIndex:0];
        for (unsigned i = 0; i < std::size(buffers); ++i)
          [enc setBuffer:buffers[i] offset:0 atIndex:i + 1];
        [enc dispatchThreads:MTLSizeMake(f.width, f.height, 1)
            threadsPerThreadgroup:MTLSizeMake(w, 1, 1)];
        [enc endEncoding];
        [command commit];
        [command waitUntilCompleted];
        check(command.status == MTLCommandBufferStatusCompleted, "Metal dispatch failed", command.error);
        if (f.samples >= 64 && (f.firstSample + f.batchSize) % 32 == 0) {
          printf("\r- Metal samples: %d/%d", f.firstSample + f.batchSize, f.samples);
          fflush(stdout);
        }
      }
    }
    memcpy(image.m_data, result.contents, bytes);
  }
};
} // namespace

void renderMetal(Scene &scene) {
  @autoreleasepool {
    auto data = gpu::pack(scene);
    Timer timer("Metal rendering (including pipeline setup)");
    static Metal metal;
    Image image(data.frame.width, data.frame.height);
    metal.run(data, image);
    timer.stopAndDisplay();
    auto &r = *scene.renderer;
    image.save(r.params.get<const char *>("output"), r.gammaCorrect, r.exposure);
  }
}
