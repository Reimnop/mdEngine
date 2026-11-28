#pragma once

#include <vector>

#include "Grid.h"
#include "core/Scene.h"
#include "core/OrbitCamera.h"
#include "core/Window.h"
#include "core/data/CameraObj.h"
#include "core/data/DrawObj.h"
#include "core/data/LightingObj.h"
#include "core/rendering/Renderer.h"

constexpr const char* FILL_MODE_NAMES[2] = {"Solid", "Wireframe"};

class SceneBase : public mdEngine::Scene
{
public:
  SceneBase(mdEngine::Renderer* rendererPtr, mdEngine::Window* windowPtr);

  void renderGui() override;
protected:
  mdEngine::Renderer* rendererPtr;
  mdEngine::OrbitCamera camera;

  // return a receiver to capture the frame being rendered, or nullptr
  virtual mdEngine::FrameReceiver* getFrameReceiver() { return nullptr; }

  virtual void render(std::vector<mdEngine::DrawObj>& drawObjs, mdEngine::CameraObj& cameraObj, mdEngine::LightingObj& lightingObj, mdEngine::PostProcessingObj& postProcessingObj);
private:
  std::vector<mdEngine::DrawObj> drawObjs;
  mdEngine::CameraObj cameraObj;
  mdEngine::LightingObj lightingObj;
  mdEngine::PostProcessingObj postProcessingObj;
  Grid grid;

  bool gridEnabled = true;
};
