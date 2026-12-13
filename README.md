# RT: Ray Tracing Engine

A ray tracing engine written from scratch in C++.
The first priority of this project has been to write _readable_ code, so that it can be used
as a learning tool.

## Rendering on macOS

With Apple's command line tools, Homebrew libpng and libomp installed, run from the repo root:

```sh
make -j6
./raytrace A4 --backend metal -r 512 -s 64 -o a4-metal.png
./raytrace A4 --backend cpu   -r 512 -s 64 -o a4-cpu.png
python3 test/metal.py
```

The default backend is CPU. The macOS build includes Metal unless you run
`make METAL=0`. The shader is embedded in the executable and compiled at
runtime, so the offline Metal compiler is not required. Use `A4` for a
self-contained path tracing example. The original default scene, `Cornell`,
expects separate animation assets in `assets/bunny/obj/`.

| Scene in this checkout | What it exercises on Metal |
| --- | --- |
| `A4` | Path tracing, direct light sampling, glass, mirror and diffuse bounces |
| `A2` | Base colour, image texture, transformed spheres and OBJ mesh |
| `Scratch` | Direct lighting and a small triangle list |
| `Occlusion` | Ambient occlusion and two-level BVH traversal |
| `SOR` | Debug normals on procedurally generated meshes |
| `Lsystems` | Nested BVHs of transformed spheres and cylinders |
| `Room` | Depth of field, plane normal maps, displaced sphere, dragon, TangleCube and L-systems |

For `Room`, supply the original `brick-texture.ppm`, `brick-norm.ppm`,
`wood-texture.ppm`, `wood-norm.ppm`, `sand-bump.ppm` and `A1.ppm` through
`A4.ppm` in `assets/tex/`. They are not bundled in the repository.

Metal accepts spheres, finite planes, discs, cylinders, TangleCube, L-systems
and single-material triangle meshes. Plane image normal maps are supported.
Materials are Lambertian, mirror, transmissive and emitter;
lights can be spheres, planes or discs. Use CPU for other features such as
full OBJ material hierarchies, environment maps, CSG, SDFs,
volumes and photon mapping. An unsupported Metal request fails explicitly
rather than silently falling back. CPU and GPU random streams differ, so
compare noisy renders statistically, not byte for byte.

### How the backend fits

The CPU renderer uses the scene's objects directly. The GPU can't follow
host pointers or call their virtual methods, so it uses a second representation
of the same scene. The rendering algorithms are shared.

1. **Pack once.** `src/gpu/pack.cc` converts a finalized scene to the arrays
   in `packed.h`. Instances share meshes and images. Each BVH node gets the
   index just past its subtree, so a ray can skip a missed box without a stack.
2. **Trace one pixel.** `src/gpu/trace.h` takes these arrays and pixel coordinates.
   Its scene answers the same `hit` and `visible` queries as the CPU scene.
   A shadow ray first hits its chosen light, then stops at the first blocker
   before that hit. The integrator never needs to know how traversal works.
3. **Launch on a device.** `metal.mm` uploads buffers and dispatches batches
   of samples. `trace.metal` binds the buffers and calls `gpu::tracePixel`.
   Another backend needs its own launch code and compiler/type adaptations,
   not another implementation of the path tracer.

### Where to make a change

- **Existing behavior:** edit the original method, e.g. `Sphere::hit` in
  `src/objects/sphere.cc`, `Mirror::sample` in `src/materials/basic.cc`, or
  `Path::Li` in `src/renderers/path.cc`. The packed translation unit compiles
  the same bodies against lightweight views in `src/gpu/views.h`.
- **A new kind of object or material:** implement its math once. Add its tag
  and any new fields in `packed.h`, convert its state in `packObject` or
  `packMaterial`, and connect its view to the corresponding dispatch in
  `views.h`. No Metal changes are needed unless the buffer interface changes.
  A new scene made from supported features needs none of these steps.

`RT_PACKED` selects the plain-data views instead of host class definitions.
`RT_METAL` selects Metal types and address spaces. Keep the packed kernel in
its own translation unit: include `gpu/trace.h` before any engine headers.
To exercise this entry point in ordinary C++ without an Apple SDK or GPU:

```sh
mkdir -p build
c++ -std=c++17 -Isrc test/packed.cc -o build/test-packed
./build/test-packed
```

## Some sample renders

![Sample render 1](./renders/dragon.jpg)
![Sample render 2](./renders/living_room.jpg)
![Sample render 3](./renders/salle.jpg)
![Sample render 4](./renders/fireplace.jpg)

## Implemented Features

Geometry:
- Arbitrary object transformations
- Wavefront OBJ parser
- Two level Bounded Volume Hierarchies
- Implicit surfaces through Ray Marching
- Signed Distance Function intersections
- Parametric Surfaces (Paraboloids, etc)*
- Surfaces of revolution*
- Beveled curves and knots*
- Displacement mapped planes / spheres*
- Basic L-Systems

> \* Converted to meshes

Shading:
- Ambient Occlusion
- Path tracing with next event estimation
- Direct Lighting

Materials (Path tracing):
- Specular reflection
- Specular transmission
- Lambertian
- Oren Nayar
- Sampled BRDFs (MERL)

Misc:
- Procedurally generated textures
- Depth of Field
- Environment Maps
- Volumetric surfaces

---

Some meshes from the following resource have been tested successfully: [McGuire Computer Graphics Archive](https://casual-effects.com/data/).

Currently the engine only supports PNG/PPM/BMP3 files, so if the textures included with the `.obj` file is in a different format, then use the provided script `./scripts/convert_images.sh`
