#pragma once

#include <string>

#include "activities/Activity.h"

// Ask a question on the keyboard, send it over Wi-Fi to an OpenAI-compatible
// server (e.g. a LiteLLM proxy) configured in /ai.json, save the answer as
// /AI/ask-N.txt and open it in the reader. Reboots after Wi-Fi, like KOSync,
// to return the heap the network stack fragmented.
class AskAiActivity final : public Activity {
 public:
  AskAiActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("AskAi", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }

 private:
  void onQuestion(std::string text);
  void ask();
  void fail(const std::string& message);

  std::string question;
  std::string status;
  std::string model;  // shown in the header once /ai.json is read
  bool failed = false;
  bool wifiUsed = false;
  bool askPending = false;
};
