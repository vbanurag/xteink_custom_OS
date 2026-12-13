#include "AskAiActivity.h"

#include <ArduinoJson.h>
#include <CrossPointState.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <SecureHttpClient.h>
#include <WiFi.h>

#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "AppUi.h"

namespace {
constexpr const char* CONFIG_PATH = "/ai.json";
constexpr const char* CONFIG_TEMPLATE =
    "{\n"
    "  \"url\": \"http://192.168.1.10:4000/v1/chat/completions\",\n"
    "  \"model\": \"local\",\n"
    "  \"key\": \"\",\n"
    "  \"system\": \"Answer briefly in plain text, no markdown.\"\n"
    "}\n";
constexpr uint32_t REQUEST_TIMEOUT_MS = 180000;  // local models on a laptop can be slow
constexpr int MAX_ANSWER_TOKENS = 800;
}  // namespace

void AskAiActivity::onEnter() {
  Activity::onEnter();
  startActivityForResult(
      std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_ASK_AI), "", 300, InputType::Text),
      [this](const ActivityResult& result) {
        if (result.isCancelled) {
          finish();
          return;
        }
        onQuestion(std::get<KeyboardResult>(result.data).text);
      });
}

void AskAiActivity::onExit() {
  Activity::onExit();
  if (wifiUsed) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

void AskAiActivity::onQuestion(std::string text) {
  if (text.empty()) {
    finish();
    return;
  }
  question = std::move(text);
  if (!Storage.exists(CONFIG_PATH)) {
    Storage.writeFile(CONFIG_PATH, CONFIG_TEMPLATE);
    fail(tr(STR_AI_NO_CONFIG));
    return;
  }
  if (WiFi.status() == WL_CONNECTED) {
    askPending = true;
    return;
  }
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) {
                           wifiUsed = true;  // the selector may have brought Wi-Fi up even when cancelled
                           if (result.isCancelled) {
                             finish();
                             return;
                           }
                           askPending = true;
                         });
}

void AskAiActivity::loop() {
  if (askPending) {
    askPending = false;
    status = tr(STR_AI_THINKING);
    requestUpdateAndWait();
    ask();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    finish();
  }
}

void AskAiActivity::fail(const std::string& message) {
  LOG_ERR("ASKAI", "%s", message.c_str());
  status = message;
  failed = true;
  requestUpdate();
}

void AskAiActivity::ask() {
  wifiUsed = true;
  WiFi.setSleep(false);  // modem sleep stalls long requests (see KOReaderSyncActivity)

  JsonDocument config;
  String rawConfig = Storage.readFile(CONFIG_PATH);
  if (deserializeJson(config, rawConfig.c_str()) || !config["url"].is<const char*>()) {
    fail(tr(STR_AI_NO_CONFIG));
    return;
  }
  rawConfig = String();
  model = config["model"] | "local";

  std::string body;
  {
    JsonDocument req;
    req["model"] = config["model"] | "local";
    req["max_tokens"] = MAX_ANSWER_TOKENS;
    JsonArray messages = req["messages"].to<JsonArray>();
    if (const char* system = config["system"]) {
      JsonObject m = messages.add<JsonObject>();
      m["role"] = "system";
      m["content"] = system;
    }
    JsonObject m = messages.add<JsonObject>();
    m["role"] = "user";
    m["content"] = question;
    serializeJson(req, body);
  }

  freeink::SecureHttpClient http;
  http.setInsecure();  // shortcut: no certificate check for https URLs; fine on a home LAN, pin a CA for internet hosts
  http.setTimeout(REQUEST_TIMEOUT_MS);
  if (!http.begin(config["url"].as<const char*>())) {
    fail(tr(STR_AI_NO_CONFIG));
    return;
  }
  http.addHeader("Content-Type", "application/json");
  const char* key = config["key"] | "";
  if (key[0]) http.addHeader("Authorization", std::string("Bearer ") + key);
  const int code = http.POST(body);
  body.clear();

  std::string answer;
  if (code == 200) {
    JsonDocument filter;
    filter["choices"][0]["message"]["content"] = true;
    JsonDocument resp;
    if (!deserializeJson(resp, http.getString(), DeserializationOption::Filter(filter))) {
      answer = resp["choices"][0]["message"]["content"] | "";
    }
  }
  http.end();
  if (answer.empty()) {
    // Say what to fix, not just a status code.
    if (code <= 0) {
      fail(tr(STR_AI_UNREACHABLE));
    } else if (code == 401 || code == 403) {
      fail(tr(STR_AI_BAD_KEY));
    } else {
      fail(std::string(tr(STR_AI_FAILED)) + " (HTTP " + std::to_string(code) + ")");
    }
    return;
  }
  // Reasoning models (qwen3 etc.) may prefix their hidden thinking.
  const size_t think = answer.find("</think>");
  if (think != std::string::npos) answer.erase(0, think + 8);
  while (!answer.empty() && (answer.front() == '\n' || answer.front() == ' ')) answer.erase(0, 1);

  Storage.ensureDirectoryExists("/AI");
  std::string path;
  for (int n = 1; path.empty() || Storage.exists(path.c_str()); ++n) path = "/AI/ask-" + std::to_string(n) + ".txt";
  const String out = (std::string("Q: ") + question + "\n\n" + answer + "\n").c_str();
  if (!Storage.writeFile(path.c_str(), out)) {
    fail(tr(STR_AI_FAILED));
    return;
  }

  // Open the answer in the reader on a fresh heap.
  APP_STATE.openEpubPath = path;
  APP_STATE.saveToFile();
  WiFi.disconnect(false);
  delay(30);
  silentRestartToReader();
}

void AskAiActivity::render(RenderLock&&) {
  const Rect area =
      appui::drawFrame(renderer, mappedInput, tr(STR_ASK_AI), model.empty() ? nullptr : model.c_str(), tr(STR_EXIT));
  int y = appui::drawLabel(renderer, area, area.y, tr(STR_AI_YOU_ASKED));
  y = appui::drawParagraphs(renderer, area, y, question);
  y += renderer.getLineHeight(UI_10_FONT_ID);
  if (failed) y = appui::drawLabel(renderer, area, y, tr(STR_AI_PROBLEM));
  appui::drawParagraphs(renderer, area, y, status, failed ? EpdFontFamily::BOLD : EpdFontFamily::ITALIC);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
