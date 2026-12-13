#pragma once

#include <esp_partition.h>

#include <memory>
#include <string>

#include "activities/Activity.h"

class TinyLlm;

// Offline story writer: runs a tiny llama2.c model (stories260K) on the device.
// The packed model lives in the unused tail of the "spiffs" partition (see
// MODEL_OFFSET) and is memory-mapped, so weights cost no heap.
class TinyAiActivity final : public Activity {
 public:
  TinyAiActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  ~TinyAiActivity() override;

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return generating; }

  // Whether the packed model is present in flash (cheap: reads its 8-byte magic).
  static bool modelInstalled();

  // FlashBlobCache uses at most 9 x 128 KB at the start of the partition.
  static constexpr uint32_t MODEL_OFFSET = 0x180000;

 private:
  bool loadModel();
  void finishStory();

  std::unique_ptr<TinyLlm> llm;
  esp_partition_mmap_handle_t mapHandle = 0;
  bool mapped = false;
  bool generating = false;
  int sinceRender = 0;
  std::string text;
  std::string status;
};
