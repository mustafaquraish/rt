#include <core/scene.h>
#include <core/renderer.h>
#include <util/sysutil.h>
#include <memory>
#include <stdexcept>
#ifdef RT_HAS_METAL
#include <gpu/metal.h>
#endif

static void render(RenderParams &params) {
  bool metal = std::string(params.get<const char *>("backend")) == "metal";
#ifndef RT_HAS_METAL
  if (metal) throw std::runtime_error("Metal is not enabled in this build");
#endif
  std::unique_ptr<Scene> scene(RTSceneFactory::Create(params));
#ifdef RT_HAS_METAL
  if (metal) return renderMetal(*scene);
#endif
  if (scene->renderer) scene->renderer->render(scene.get());
}

int main(int argc, char **argv) try {
  RenderParams params(argc, argv);
  
  if (!params.get<bool>("animate")) {

    render(params);

  } else {

    int frameBegin = params.get<int>("frameBegin");
    int frameEnd = params.get<int>("frameEnd");

    char origOut[1024];
    const char *of = params.get<char *>("output");
    strcpy(origOut, of);
    printf("Orig output is : %s\n", origOut);


    char buffer[1024];
    params.set<const char *>("output", "temp.ppm");
    for (int frame = frameBegin; frame < frameEnd; frame++) {
      printf("\n================ Frame %d ===================\n", frame);
      params.update_frame(frame);

      render(params);
      
      run_command("convert temp.ppm frames/%03d.png", frame);
    }
    run_command("convert frames/*.png %s", origOut);
  }

  return 0;
} catch (const std::exception &error) {
  fprintf(stderr, "Error: %s\n", error.what());
  return 1;
}