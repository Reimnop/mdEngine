#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>
#include <nlohmann/json.hpp>

#include "core/rendering/FrameReceiver.h"

class CocoExporter : public mdEngine::FrameReceiver
{
public:
  struct Instance
  {
    std::string category;
    std::string name;
  };

  // Request the next rendered frame to be exported. idToInstance maps packed id colors to an index in instances.
  void request(const std::filesystem::path& outDir, std::vector<Instance> newInstances, std::unordered_map<uint32_t, size_t> newIdToInstance);

  [[nodiscard]] bool pending() const { return isPending; }
  [[nodiscard]] const std::string& status() const { return statusText; }
  [[nodiscard]] bool failed() const { return statusFailed; }

  static uint32_t packColor(const mdEngine::Color3& c) { return (uint32_t(c.r) << 16) | (uint32_t(c.g) << 8) | c.b; }

  void receiveFrame(const uint32_t* rgbaBuffer, const float* depthBuffer, const mdEngine::Color3* idBuffer, int width, int height) override;
private:
  bool isPending = false;
  bool statusFailed = false;
  std::string statusText;

  std::filesystem::path dir;
  std::vector<Instance> instances;
  std::unordered_map<uint32_t, size_t> idToInstance;

  // dataset state, reset when the output directory changes
  std::filesystem::path datasetDir;
  nlohmann::json images = nlohmann::json::array();
  nlohmann::json annotations = nlohmann::json::array();
  std::vector<std::string> categories;
  int nextImageId = 1;
  int nextAnnotationId = 1;

  int categoryId(const std::string& name);
  void writeFrame(const uint32_t* rgbaBuffer, const float* depthBuffer, int width, int height, const mdEngine::Color3* idBuffer);
};
