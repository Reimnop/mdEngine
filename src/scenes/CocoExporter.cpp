#include "CocoExporter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <climits>
#include <cstdio>
#include <fstream>
#include <stb_image_write.h>

#include "core/data/CameraObj.h"

namespace
{
  struct Run
  {
    size_t start, length;
  };

  struct Mask
  {
    std::vector<Run> runs; // column-major, top-down
    size_t area = 0;
    int minX = INT_MAX, minY = INT_MAX, maxX = -1, maxY = -1;
  };

  void writePng(const std::filesystem::path& path, const int width, const int height, const int channels, const uint8_t* data)
  {
    const auto s = path.string();
    if (!stbi_write_png(s.c_str(), width, height, channels, data, width * channels))
      throw std::runtime_error("failed writing " + s);
  }
}

void CocoExporter::request(const std::filesystem::path& outDir, std::vector<Instance> newInstances, std::unordered_map<uint32_t, size_t> newIdToInstance)
{
  dir = outDir;
  instances = std::move(newInstances);
  idToInstance = std::move(newIdToInstance);
  isPending = true;
}

int CocoExporter::categoryId(const std::string& name)
{
  const auto it = std::ranges::find(categories, name);
  if (it != categories.end())
    return static_cast<int>(it - categories.begin()) + 1;
  categories.push_back(name);
  return static_cast<int>(categories.size());
}

void CocoExporter::receiveFrame(const uint32_t* rgbaBuffer, const float* depthBuffer, const mdEngine::Color3* idBuffer, const int width, const int height)
{
  isPending = false;
  try
  {
    writeFrame(rgbaBuffer, depthBuffer, width, height, idBuffer);
    statusFailed = false;
  }
  catch (const std::exception& e)
  {
    statusText = std::string("Export failed: ") + e.what();
    statusFailed = true;
  }
}

void CocoExporter::writeFrame(const uint32_t* rgbaBuffer, const float* depthBuffer, const int width, const int height, const mdEngine::Color3* idBuffer)
{
  if (datasetDir != dir)
  {
    datasetDir = dir;
    images = nlohmann::json::array();
    annotations = nlohmann::json::array();
    categories.clear();
    nextImageId = 1;
    nextAnnotationId = 1;
  }

  std::filesystem::create_directories(dir / "images");
  std::filesystem::create_directories(dir / "depth");
  std::filesystem::create_directories(dir / "masks");

  char name[32];
  std::snprintf(name, sizeof(name), "%06d.png", nextImageId);

  const auto w = static_cast<size_t>(width), h = static_cast<size_t>(height);
  const auto* rgba = reinterpret_cast<const uint8_t*>(rgbaBuffer);

  // RGB + linear depth in meters, flipped to top-down
  std::vector<uint8_t> rgb(w * h * 3);
  std::vector<float> meters(w * h, 0.0f);
  constexpr float NEAR = mdEngine::NEAR_PLANE, FAR = mdEngine::FAR_PLANE;
  float minDepth = FAR, maxDepth = NEAR;
  for (size_t y = 0; y < h; y++)
  {
    const size_t src = (h - 1 - y) * w;
    for (size_t x = 0; x < w; x++)
    {
      const size_t dst = y * w + x;
      for (int c = 0; c < 3; c++)
        rgb[dst * 3 + c] = rgba[(src + x) * 4 + c];

      const float d = depthBuffer[src + x];
      if (d < 1.0f)
      {
        const float m = NEAR * FAR / (FAR - d * (FAR - NEAR));
        meters[dst] = m;
        minDepth = std::min(minDepth, m);
        maxDepth = std::max(maxDepth, m);
      }
    }
  }

  // normalize per frame: nearest = 255, farthest = 1, no geometry = 0
  std::vector<uint8_t> depth(w * h, 0);
  const float range = maxDepth - minDepth;
  for (size_t i = 0; i < w * h; i++)
  {
    if (meters[i] <= 0.0f)
      continue;
    const float t = range > 0.0f ? (meters[i] - minDepth) / range : 0.0f;
    depth[i] = static_cast<uint8_t>(1.0f + (1.0f - t) * 254.0f + 0.5f);
  }
  const bool hasDepth = maxDepth >= minDepth;

  // instance masks, scanned column-major as required by COCO RLE
  std::unordered_map<size_t, Mask> masks;
  std::vector<size_t> order;
  for (size_t x = 0; x < w; x++)
  {
    for (size_t y = 0; y < h; y++)
    {
      const auto it = idToInstance.find(packColor(idBuffer[(h - 1 - y) * w + x]));
      if (it == idToInstance.end())
        continue;

      const size_t pos = x * h + y;
      auto& mask = masks[it->second];
      if (mask.area == 0)
        order.push_back(it->second);
      if (!mask.runs.empty() && mask.runs.back().start + mask.runs.back().length == pos)
        mask.runs.back().length++;
      else
        mask.runs.push_back({pos, 1});
      mask.area++;
      mask.minX = std::min(mask.minX, static_cast<int>(x));
      mask.maxX = std::max(mask.maxX, static_cast<int>(x));
      mask.minY = std::min(mask.minY, static_cast<int>(y));
      mask.maxY = std::max(mask.maxY, static_cast<int>(y));
    }
  }

  // instance mask image: black = background, otherwise a distinct color per instance in this frame
  // (stored as "mask_color" on each annotation)
  std::vector<size_t> rank(instances.size(), 0);
  for (size_t i = 0; i < order.size(); i++)
    rank[order[i]] = i;
  std::vector<std::array<uint8_t, 3>> palette(instances.size());
  for (const auto idx : order)
  {
    // golden-ratio hue spacing, HSV(h, 0.8, 1)
    const float h6 = std::fmod(static_cast<float>(rank[idx]) * 0.61803398875f, 1.0f) * 6.0f;
    const float f = h6 - std::floor(h6);
    const float v = 1.0f, p = 0.2f, q = 1.0f - 0.8f * f, t = 1.0f - 0.8f * (1.0f - f);
    const float rgbf[6][3] = {{v, t, p}, {q, v, p}, {p, v, t}, {p, q, v}, {t, p, v}, {v, p, q}};
    const auto& c = rgbf[static_cast<int>(h6) % 6];
    palette[idx] = {static_cast<uint8_t>(c[0] * 255), static_cast<uint8_t>(c[1] * 255), static_cast<uint8_t>(c[2] * 255)};
  }
  std::vector<uint8_t> maskImage(w * h * 3, 0);
  for (size_t y = 0; y < h; y++)
    for (size_t x = 0; x < w; x++)
    {
      const auto it = idToInstance.find(packColor(idBuffer[(h - 1 - y) * w + x]));
      if (it != idToInstance.end())
        std::copy_n(palette[it->second].data(), 3, &maskImage[(y * w + x) * 3]);
    }

  writePng(dir / "images" / name, width, height, 3, rgb.data());
  writePng(dir / "depth" / name, width, height, 1, depth.data());
  writePng(dir / "masks" / name, width, height, 3, maskImage.data());

  const int imageId = nextImageId++;
  images.push_back({
    {"id", imageId},
    {"file_name", std::string("images/") + name},
    {"depth_file_name", std::string("depth/") + name},
    {"mask_file_name", std::string("masks/") + name},
    {"width", width},
    {"height", height}});
  if (hasDepth)
  {
    images.back()["depth_near"] = minDepth;
    images.back()["depth_far"] = maxDepth;
  }

  for (const auto instanceIdx : order)
  {
    const auto& mask = masks[instanceIdx];

    std::vector<size_t> counts;
    size_t cursor = 0;
    for (const auto& run : mask.runs)
    {
      counts.push_back(run.start - cursor);
      counts.push_back(run.length);
      cursor = run.start + run.length;
    }
    counts.push_back(w * h - cursor);

    annotations.push_back({
      {"id", nextAnnotationId++},
      {"image_id", imageId},
      {"name", instances[instanceIdx].name},
      {"category_id", categoryId(instances[instanceIdx].category)},
      {"mask_color", {palette[instanceIdx][0], palette[instanceIdx][1], palette[instanceIdx][2]}},
      {"iscrowd", 1},
      {"area", mask.area},
      {"bbox", {mask.minX, mask.minY, mask.maxX - mask.minX + 1, mask.maxY - mask.minY + 1}},
      {"segmentation", {{"size", {height, width}}, {"counts", counts}}}});
  }

  nlohmann::json cats = nlohmann::json::array();
  for (size_t i = 0; i < categories.size(); i++)
    cats.push_back({{"id", i + 1}, {"name", categories[i]}, {"supercategory", "object"}});

  const nlohmann::json root = {
    {"info", {{"description", "mdEngine export"}}},
    {"images", images},
    {"annotations", annotations},
    {"categories", cats}};

  std::ofstream file(dir / "annotations.json");
  if (!file)
    throw std::runtime_error("cannot write annotations.json");
  file << root.dump();

  statusText = "Exported " + std::string(name) + " (" + std::to_string(order.size()) + " instances) to " + dir.string();
}
