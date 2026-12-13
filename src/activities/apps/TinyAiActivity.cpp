#include "TinyAiActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <TinyLlm.h>
#include <esp_random.h>

#include <cstring>

#include "MappedInputManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "AppUi.h"

namespace {
constexpr float TEMPERATURE = 0.8f;
constexpr int TOKENS_PER_REDRAW = 12;  // e-ink refresh is slower than a token
}  // namespace

TinyAiActivity::TinyAiActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("TinyAi", renderer, mappedInput) {}

TinyAiActivity::~TinyAiActivity() = default;

bool TinyAiActivity::modelInstalled() {
  const esp_partition_t* part =
      esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  char magic[8];
  return part && part->size > MODEL_OFFSET + sizeof(magic) &&
         esp_partition_read(part, MODEL_OFFSET, magic, sizeof(magic)) == ESP_OK && memcmp(magic, "X4LLM001", 8) == 0;
}

bool TinyAiActivity::loadModel() {
  const esp_partition_t* part =
      esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  uint8_t header[16];
  if (!part || part->size < MODEL_OFFSET + sizeof(header) ||
      esp_partition_read(part, MODEL_OFFSET, header, sizeof(header)) != ESP_OK || memcmp(header, "X4LLM001", 8) != 0) {
    return false;
  }
  uint32_t modelBytes, tokBytes;
  memcpy(&modelBytes, header + 8, 4);
  memcpy(&tokBytes, header + 12, 4);
  const size_t total = sizeof(header) + static_cast<size_t>(modelBytes) + tokBytes;
  if (MODEL_OFFSET + total > part->size) return false;
  const void* ptr = nullptr;
  if (esp_partition_mmap(part, MODEL_OFFSET, total, ESP_PARTITION_MMAP_DATA, &ptr, &mapHandle) != ESP_OK) {
    LOG_ERR("TINYAI", "mmap of %u bytes failed", static_cast<unsigned>(total));
    return false;
  }
  mapped = true;
  llm.reset(new (std::nothrow) TinyLlm());
  return llm && llm->begin(static_cast<const uint8_t*>(ptr), total);
}

void TinyAiActivity::onEnter() {
  Activity::onEnter();
  startActivityForResult(
      std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_TINY_AI), "Once upon a time", 120,
                                              InputType::Text),
      [this](const ActivityResult& result) {
        if (result.isCancelled) {
          finish();
          return;
        }
        const std::string prompt = std::get<KeyboardResult>(result.data).text;
        if (!loadModel()) {
          status = tr(STR_TINY_AI_NO_MODEL);
        } else if (!llm->start(prompt, esp_random())) {
          status = tr(STR_AI_FAILED);
        } else {
          generating = true;
          status = tr(STR_AI_THINKING);
        }
        requestUpdate();
      });
}

void TinyAiActivity::onExit() {
  Activity::onExit();
  llm.reset();
  if (mapped) esp_partition_munmap(mapHandle);
  mapped = false;
}

void TinyAiActivity::finishStory() {
  generating = false;
  Storage.ensureDirectoryExists("/AI");
  std::string path;
  for (int n = 1; path.empty() || Storage.exists(path.c_str()); ++n) path = "/AI/story-" + std::to_string(n) + ".txt";
  Storage.writeFile(path.c_str(), (text + "\n").c_str());
  status = std::string(tr(STR_TINY_AI_SAVED)) + " " + path;
  requestUpdate();
}

void TinyAiActivity::loop() {
  if (generating) {
    std::string piece;
    const bool more = llm->next(piece, TEMPERATURE);
    {
      RenderLock lock(*this);
      text += piece;
    }
    if (!more) {
      finishStory();
    } else if (++sinceRender >= TOKENS_PER_REDRAW) {
      sinceRender = 0;
      requestUpdate();
    }
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (generating) {
      finishStory();  // keep what was written so far
    } else {
      finish();
    }
  }
}

void TinyAiActivity::render(RenderLock&&) {
  const Rect area = appui::drawFrame(renderer, mappedInput, tr(STR_TINY_AI), tr(STR_TINY_AI_READY),
                                     generating ? tr(STR_APPS_STOP) : tr(STR_EXIT));
  int y = area.y;
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  if (generating && llm) {
    GUI.drawProgressBar(renderer, Rect{area.x, y, area.width, 6}, llm->position(), TinyLlm::MAX_SEQ - 1);
    y += 6 + lineHeight / 2;
  }
  renderer.drawText(UI_10_FONT_ID, area.x, y, status.c_str(), true, EpdFontFamily::ITALIC);
  y += lineHeight * 2;
  appui::drawParagraphs(renderer, Rect{area.x, y, area.width, area.y + area.height - y}, y, text);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
