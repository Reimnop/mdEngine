#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include "core/Orchestrator.h"

int main()
{
  auto orchestrator = mdEngine::Orchestrator();
  orchestrator.start();

  return 0;
}
