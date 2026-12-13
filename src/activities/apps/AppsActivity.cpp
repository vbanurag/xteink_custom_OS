#include "AppsActivity.h"

#include <BoardConfig.h>
#include <HalStorage.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "AskAiActivity.h"
#include "LineFileActivity.h"
#include "TinyAiActivity.h"
#include "activities/ActivityManager.h"
#include "CrossPointSettings.h"
#include "components/UITheme.h"
#include "util/ButtonNavigator.h"

namespace fui = freeink::ui;

const char* AppsActivity::headerTitle() const { return tr(STR_APPS); }

void AppsActivity::onBackButton() { activityManager.goHome(HomeMenuItem::APPS); }

void AppsActivity::onEnter() {
  UiListActivity::onEnter();
  refreshStatus();
}

void AppsActivity::refreshStatus() {
  char buf[48];
  int open = 0, done = 0;
  for (const auto& e : LineFileActivity::load("/todo.txt", true)) (e.done ? done : open)++;
  if (open + done == 0) {
    status[TODO] = tr(STR_APPS_EMPTY_TODO);
  } else {
    snprintf(buf, sizeof(buf), tr(STR_APPS_TODO_STATUS), open, done);
    status[TODO] = buf;
  }
  const int notes = static_cast<int>(LineFileActivity::load("/notes.txt", false).size());
  snprintf(buf, sizeof(buf), tr(STR_APPS_NOTE_COUNT), notes);
  status[NOTES] = notes ? buf : tr(STR_APPS_EMPTY_NOTES);
  status[ASK_AI] = Storage.exists("/ai.json") ? tr(STR_ASK_AI_READY) : tr(STR_APPS_NEEDS_SETUP);
  status[TINY_AI] = TinyAiActivity::modelInstalled() ? tr(STR_TINY_AI_READY) : tr(STR_TINY_AI_NO_MODEL);

  static constexpr StrId themeNames[] = {StrId::STR_THEME_CLASSIC, StrId::STR_THEME_LYRA,
                                         StrId::STR_THEME_LYRA_EXTENDED, StrId::STR_THEME_ROUNDEDRAFF,
                                         StrId::STR_THEME_COVER_GRID, StrId::STR_THEME_SLATE};
  status[DARK_MODE] = SETTINGS.screenInverted ? tr(STR_APPS_DARK) : tr(STR_APPS_LIGHT);
  status[THEME] = SETTINGS.uiTheme < std::size(themeNames) ? I18N.get(themeNames[SETTINGS.uiTheme]) : "";

  static constexpr StrId labels[APP_COUNT] = {StrId::STR_TODO,    StrId::STR_NOTES,      StrId::STR_ASK_AI,
                                              StrId::STR_TINY_AI, StrId::STR_NIGHT_MODE, StrId::STR_UI_THEME};
  for (int i = 0; i < APP_COUNT; i++) {
    items[i] = fui::ListItem{};
    items[i].label = I18N.get(labels[i]);
    items[i].subtitle = status[i].c_str();
    items[i].actionValue = static_cast<int16_t>(i);
  }
  items[TODO].sectionHeading = tr(STR_APPS_SECTION_PRODUCTIVITY);
  items[ASK_AI].sectionHeading = tr(STR_APPS_SECTION_AI);
  // Short tile labels carry the key status, since tiles have no subtitle line.
  snprintf(buf, sizeof(buf), "%s (%d)", tr(STR_TODO), open);
  tileLabel[TODO] = open ? buf : tr(STR_TODO);
  snprintf(buf, sizeof(buf), "%s (%d)", tr(STR_NOTES), notes);
  tileLabel[NOTES] = notes ? buf : tr(STR_NOTES);
  tileLabel[ASK_AI] = tr(STR_ASK_AI);
  tileLabel[TINY_AI] = "Tiny AI";
  tileLabel[DARK_MODE] = SETTINGS.screenInverted ? "Dark: On" : "Dark: Off";
  tileLabel[THEME] = status[THEME];
  items[DARK_MODE].sectionHeading = tr(STR_CAT_DISPLAY);
  items[DARK_MODE].toggle = true;
  items[DARK_MODE].toggleChecked = SETTINGS.screenInverted != 0;
}

void AppsActivity::nextTheme() {
  constexpr int themeCount = CrossPointSettings::SLATE + 1;
  uint8_t next = static_cast<uint8_t>((SETTINGS.uiTheme + 1) % themeCount);
  // Cover Grid needs PSRAM; skip it where UITheme would fall back to Lyra anyway.
  if (next == CrossPointSettings::COVER_GRID && !UITheme::supportsCoverGrid()) next = CrossPointSettings::SLATE;
  SETTINGS.uiTheme = next;
  UITheme::getInstance().reload();
  resetUi();
}

void AppsActivity::activateIndex(const int index) {
  nav.selected = index;
  app.clearTapFlash();
  // Refresh the status lines when the app returns.
  auto back = [this](const ActivityResult&) { refreshStatus(); };
  switch (index) {
    case TODO:
    case NOTES:
      startActivityForResult(
          std::make_unique<LineFileActivity>(renderer, mappedInput, index == TODO ? tr(STR_TODO) : tr(STR_NOTES),
                                             index == TODO ? "/todo.txt" : "/notes.txt", index == TODO),
          back);
      break;
    case ASK_AI:
      startActivityForResult(std::make_unique<AskAiActivity>(renderer, mappedInput), back);
      break;
    case TINY_AI:
      startActivityForResult(std::make_unique<TinyAiActivity>(renderer, mappedInput), back);
      break;
    case DARK_MODE:
    case THEME:
      if (index == DARK_MODE) {
        SETTINGS.screenInverted = SETTINGS.screenInverted ? 0 : 1;
      } else {
        nextTheme();
      }
      SETTINGS.saveToFile();
      refreshStatus();
      // Polarity/theme repaint every pixel: full refresh avoids ghosting.
      renderer.promoteNextRefresh(HalDisplay::FULL_REFRESH);
      requestUpdate();
      break;
    default:
      break;
  }
}

bool AppsActivity::useGrid() const { return !BoardConfig::hasTouch(); }

void AppsActivity::navigateButtons() {
  if (!useGrid()) {
    UiListActivity::navigateButtons();
    return;
  }
  buttonNavigator.onNextPress([this] {
    nav.selected = ButtonNavigator::nextIndex(nav.selected.load(), APP_COUNT);
    requestUpdate();
  });
  buttonNavigator.onPreviousPress([this] {
    nav.selected = ButtonNavigator::previousIndex(nav.selected.load(), APP_COUNT);
    requestUpdate();
  });
}

void AppsActivity::drawFooter() {
  if (useGrid()) {
    static constexpr UIIcon icons[APP_COUNT] = {UIIcon::Bookmark, UIIcon::Book,   UIIcon::Wifi,
                                                UIIcon::Blocks,   UIIcon::Recent, UIIcon::Settings};
    const auto& metrics = UITheme::getInstance().getMetrics();
    const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
    const int top = safe.y + metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
    const int sel = std::max(0, std::min(static_cast<int>(nav.selected.load()), APP_COUNT - 1));
    GUI.drawButtonMenu(
        renderer, Rect{safe.x, top, safe.width, safe.y + safe.height - metrics.buttonHintsHeight - top}, APP_COUNT,
        sel, [this](int i) { return tileLabel[i]; }, [](int i) { return icons[i]; });
  }
  UiListActivity::drawFooter();
}

void AppsActivity::buildScreen(UiScreen& screen) {
  if (useGrid()) return;  // tiles are drawn in drawFooter()
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
                  static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                  static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
                  static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = items;
  props.count = APP_COUNT;
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  syncListViewport(screen, props);
  screen.list(props);
}
