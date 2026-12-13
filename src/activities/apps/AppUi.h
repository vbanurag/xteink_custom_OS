#pragma once

#include <GfxRenderer.h>

#include <string>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"

// Shared frame for the non-list app screens (Ask AI, Tiny AI): the theme's
// header and button hints around a padded content area, so they match the
// list screens and follow the selected theme.
namespace appui {

inline Rect drawFrame(GfxRenderer& renderer, const MappedInputManager& input, const char* title,
                      const char* subtitle, const char* backLabel, const char* confirmLabel = "") {
  const auto& m = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, m.topPadding, renderer.getScreenWidth(), m.headerHeight}, title, subtitle);
  const auto labels = input.mapLabels(backLabel, confirmLabel, "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  const int top = safe.y + m.topPadding + m.headerHeight + m.verticalSpacing;
  return Rect{safe.x + m.contentSidePadding, top, safe.width - 2 * m.contentSidePadding,
              safe.y + safe.height - m.buttonHintsHeight - m.verticalSpacing - top};
}

// Draws text word-wrapped inside `area` from `y`, keeping its line breaks as
// paragraph gaps. Returns the y below the last line drawn.
inline int drawParagraphs(const GfxRenderer& renderer, const Rect& area, int y, const std::string& text,
                          EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int bottom = area.y + area.height;
  size_t start = 0;
  while (start <= text.size() && y + lineHeight <= bottom) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    const std::string para = text.substr(start, end - start);
    if (!para.empty()) {
      const int maxLines = (bottom - y) / lineHeight;
      for (const auto& line : renderer.wrappedText(UI_10_FONT_ID, para.c_str(), area.width, maxLines, style)) {
        renderer.drawText(UI_10_FONT_ID, area.x, y, line.c_str(), true, style);
        y += lineHeight;
      }
      y += lineHeight / 2;  // paragraph gap
    }
    start = end + 1;
  }
  return y;
}

// Small caps-style section label with a hairline under it.
inline int drawLabel(const GfxRenderer& renderer, const Rect& area, int y, const char* label) {
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  renderer.drawText(UI_10_FONT_ID, area.x, y, label, true, EpdFontFamily::BOLD);
  y += lineHeight + 2;
  renderer.fillRect(area.x, y, area.width, 1);
  return y + lineHeight / 2;
}

}  // namespace appui
