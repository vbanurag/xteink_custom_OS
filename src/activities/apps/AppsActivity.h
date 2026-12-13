#pragma once

#include <string>

#include "activities/UiListActivity.h"

// Home "Apps" launcher: small on-device tools grouped as Productivity and AI,
// each row showing live status instead of a file path.
class AppsActivity final : public UiListActivity {
 public:
  AppsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : UiListActivity("Apps", renderer, mappedInput) {}

  void onEnter() override;

 private:
  enum App { TODO, NOTES, ASK_AI, TINY_AI, DARK_MODE, THEME, APP_COUNT };

  int listCount() const override { return APP_COUNT; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  const char* headerTitle() const override;
  void refreshStatus();
  // Button boards show the apps as a tile grid; touch boards keep the list (touch routing needs it).
  bool useGrid() const;
  void navigateButtons() override;
  void drawFooter() override;
  void nextTheme();

  freeink::ui::ListItem items[APP_COUNT];
  std::string status[APP_COUNT];
  std::string tileLabel[APP_COUNT];
};
