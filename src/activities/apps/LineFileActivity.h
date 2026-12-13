#pragma once

#include <string>
#include <vector>

#include "activities/UiListActivity.h"

// A list of one-line entries kept in a plain text file on the SD card, one
// entry per line, so the file can also be edited from a computer.
// Checklist mode (To-do) stores "[ ] text" / "[x] text"; Select toggles an
// entry, open ones are listed first and finished ones under "Done".
// Plain mode (Notes) stores the text as-is; Select edits it and saving an
// empty entry deletes it.
class LineFileActivity final : public UiListActivity {
 public:
  struct Entry {
    std::string text;
    bool done = false;
  };
  // Reads `path` (missing file = empty list).
  static std::vector<Entry> load(const char* path, bool checklist);

  LineFileActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const char* title, const char* path,
                   bool checklist);

  void onEnter() override;

 private:
  // Row kinds besides an entry index (>= 0).
  static constexpr int ROW_ADD = -1;
  static constexpr int ROW_CLEAR = -2;
  static constexpr int ROW_EMPTY = -3;

  int listCount() const override { return static_cast<int>(rows.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void drawChrome() override;

  void save() const;
  void rebuildRows();
  void editEntry(int entryIndex);  // -1 adds a new entry

  const char* title;
  const char* path;
  const bool checklist;
  std::vector<Entry> entries;
  std::vector<freeink::ui::ListItem> rows;
  std::vector<int> rowTarget;  // per row: entry index or ROW_*
  std::string subtitle;
};
