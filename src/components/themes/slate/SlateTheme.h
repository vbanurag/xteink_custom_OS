#pragma once

#include "components/themes/lyra/LyraTheme.h"

class GfxRenderer;

// Slate: a paper-white, BOOX-inspired look. Near-square corners, full-width
// rows split by hairlines, and a borderless icon launcher on Home and Apps.
namespace SlateMetrics {
constexpr ThemeMetrics values = [] {
  ThemeMetrics v = LyraMetrics::values;
  v.contentSidePadding = 20;
  v.headerSidePadding = 20;
  v.listRowHeight = 52;
  v.listWithSubtitleRowHeight = 68;
  v.listRowRadius = 4;
  v.listInset = 0;
  v.listSidePadding = 20;
  v.listSelectionStyle = 0;  // invert fill
  v.popupCornerRadius = 4;
  v.popupFrameThickness = 2;
  v.controlRadius = 4;
  v.sheetRadius = 4;
  v.capsuleRadius = 4;
  v.keyboardKeySpacing = 2;
  return v;
}();
}  // namespace SlateMetrics

class SlateTheme : public LyraTheme {
 public:
  void drawButtonMenu(GfxRenderer& renderer, Rect rect, int buttonCount, int selectedIndex,
                      const std::function<std::string(int index)>& buttonLabel,
                      const std::function<UIIcon(int index)>& rowIcon) const override;
  void drawButtonHints(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3,
                       const char* btn4) const override;
};
