#include "LineFileActivity.h"

#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>

#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

namespace {
// Lists are short; the cap bounds the one-off read buffer on the C3's small heap.
constexpr size_t MAX_FILE_BYTES = 16 * 1024;
constexpr size_t MAX_ENTRY_CHARS = 200;
}  // namespace

std::vector<LineFileActivity::Entry> LineFileActivity::load(const char* path, const bool checklist) {
  std::vector<Entry> entries;
  std::string raw;
  if (!Storage.exists(path) || !Storage.readFileToString("APPS", path, MAX_FILE_BYTES, raw)) return entries;
  size_t start = 0;
  while (start < raw.size()) {
    size_t end = raw.find('\n', start);
    if (end == std::string::npos) end = raw.size();
    std::string line = raw.substr(start, end - start);
    start = end + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    Entry e;
    if (checklist && line.size() >= 3 && line[0] == '[' && line[2] == ']') {
      e.done = line[1] == 'x' || line[1] == 'X';
      line.erase(0, line.size() > 3 && line[3] == ' ' ? 4 : 3);
    }
    e.text = std::move(line);
    entries.push_back(std::move(e));
  }
  return entries;
}

LineFileActivity::LineFileActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const char* title,
                                   const char* path, const bool checklist)
    : UiListActivity("LineFile", renderer, mappedInput), title(title), path(path), checklist(checklist) {}

void LineFileActivity::onEnter() {
  UiListActivity::onEnter();
  entries = load(path, checklist);
  nav.selected = 0;
  rebuildRows();
}

void LineFileActivity::save() const {
  String out;
  for (const auto& e : entries) {
    if (checklist) out += e.done ? "[x] " : "[ ] ";
    out += e.text.c_str();
    out += '\n';
  }
  if (!Storage.writeFile(path, out)) LOG_ERR("APPS", "write failed: %s", path);
}

void LineFileActivity::rebuildRows() {
  rows.clear();
  rowTarget.clear();
  auto addRow = [this](const char* label, int target) {
    fui::ListItem item;
    item.label = label;
    rows.push_back(item);
    rowTarget.push_back(target);
    return &rows.back();
  };
  rows.reserve(entries.size() + 3);
  addRow(checklist ? tr(STR_APPS_NEW_TASK) : tr(STR_APPS_NEW_NOTE), ROW_ADD)->bold = true;

  int open = 0;
  for (int i = 0; i < static_cast<int>(entries.size()); i++) {
    if (entries[i].done) continue;
    auto* row = addRow(entries[i].text.c_str(), i);
    row->toggle = checklist;
    open++;
  }
  const int done = static_cast<int>(entries.size()) - open;
  bool first = true;
  for (int i = 0; i < static_cast<int>(entries.size()); i++) {
    if (!entries[i].done) continue;
    auto* row = addRow(entries[i].text.c_str(), i);
    row->toggle = row->toggleChecked = true;
    if (first) row->sectionHeading = tr(STR_DONE);
    first = false;
  }
  if (done > 0) addRow(tr(STR_APPS_CLEAR_DONE), ROW_CLEAR);
  if (entries.empty()) {
    addRow(checklist ? tr(STR_APPS_EMPTY_TODO) : tr(STR_APPS_EMPTY_NOTES), ROW_EMPTY)->enabled = false;
  }
  for (size_t i = 0; i < rows.size(); i++) rows[i].actionValue = static_cast<int16_t>(i);

  char buf[48];
  if (checklist) {
    snprintf(buf, sizeof(buf), tr(STR_APPS_TODO_STATUS), open, done);
  } else {
    snprintf(buf, sizeof(buf), tr(STR_APPS_NOTE_COUNT), static_cast<int>(entries.size()));
  }
  subtitle = buf;
  nav.selected = std::min(nav.selected.load(), static_cast<int>(rows.size()) - 1);
}

void LineFileActivity::drawChrome() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight}, title,
                 subtitle.c_str());
}

void LineFileActivity::activateIndex(const int index) {
  nav.selected = index;
  app.clearTapFlash();
  const int target = rowTarget[index];
  if (target == ROW_ADD) {
    editEntry(-1);
  } else if (target == ROW_CLEAR) {
    entries.erase(std::remove_if(entries.begin(), entries.end(), [](const Entry& e) { return e.done; }),
                  entries.end());
    save();
    nav.selected = 0;
    rebuildRows();
  } else if (target >= 0 && checklist) {
    entries[target].done = !entries[target].done;
    save();
    rebuildRows();
  } else if (target >= 0) {
    editEntry(target);
  }
  requestUpdate();
}

void LineFileActivity::editEntry(const int entryIndex) {
  const std::string initial = entryIndex >= 0 ? entries[entryIndex].text : "";
  startActivityForResult(
      std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, title, initial, MAX_ENTRY_CHARS, InputType::Text),
      [this, entryIndex](const ActivityResult& result) {
        if (result.isCancelled) return;
        std::string text = std::get<KeyboardResult>(result.data).text;
        std::replace(text.begin(), text.end(), '\n', ' ');  // one entry per line in the file
        if (entryIndex < 0) {
          if (text.empty()) return;
          entries.push_back(Entry{std::move(text), false});
        } else if (text.empty()) {
          entries.erase(entries.begin() + entryIndex);
        } else {
          entries[entryIndex].text = std::move(text);
        }
        save();
        rebuildRows();
      });
}

void LineFileActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
                  static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                  static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
                  static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rows.data();
  props.count = static_cast<uint16_t>(rows.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  syncListViewport(screen, props);
  screen.list(props);
}
