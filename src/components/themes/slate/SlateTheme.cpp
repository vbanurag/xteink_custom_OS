#include "SlateTheme.h"

#include <GfxRenderer.h>
#include <HalGPIO.h>

#include <algorithm>

#include "fontIds.h"

void SlateTheme::drawButtonMenu(GfxRenderer& renderer, Rect rect, int buttonCount, int selectedIndex,
                                const std::function<std::string(int index)>& buttonLabel,
                                const std::function<UIIcon(int index)>& rowIcon) const {
  // Touch boards hit-test the home menu as rows: keep Lyra's row layout there.
  if (gpio.hasTouch() || buttonCount <= 0) {
    LyraTheme::drawButtonMenu(renderer, rect, buttonCount, selectedIndex, buttonLabel, rowIcon);
    return;
  }
  // Borderless launcher grid: 3 columns, big icons, label underneath; the
  // selected cell is a solid black square with white ink.
  constexpr int cols = 3;
  constexpr int iconScale = 2;
  constexpr int inset = 4;
  const int pad = SlateMetrics::values.contentSidePadding;
  const int rows = (buttonCount + cols - 1) / cols;
  const int cellW = (rect.width - pad * 2) / cols;
  const int bottom = renderer.getScreenHeight() - SlateMetrics::values.buttonHintsHeight - 8;
  const int cellH = std::min(150, (bottom - rect.y) / rows);
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int iconPx = menuIconSize * iconScale;
  const int rowsLeft = buttonCount % cols;

  for (int i = 0; i < buttonCount; ++i) {
    const int r = i / cols;
    int c = i % cols;
    int x = rect.x + pad + c * cellW;
    // Centre a short last row.
    if (rowsLeft && r == rows - 1) x += (cols - rowsLeft) * cellW / 2;
    const Rect cell{x + inset, rect.y + r * cellH + inset, cellW - inset * 2, cellH - inset * 2};
    const bool selected = selectedIndex == i;
    if (selected) renderer.fillRoundedRect(cell.x, cell.y, cell.width, cell.height, 6, Color::Black);

    const bool hasIcon = rowIcon && iconBitmap(rowIcon(i)) && cell.height >= iconPx + lineHeight + 16;
    const int blockH = (hasIcon ? iconPx + 8 : 0) + lineHeight;
    int y = cell.y + (cell.height - blockH) / 2;
    if (hasIcon) {
      drawScaledIcon(renderer, rowIcon(i), cell.x + (cell.width - iconPx) / 2, y, iconScale, !selected);
      y += iconPx + 8;
    }
    const std::string label = renderer.truncatedText(UI_10_FONT_ID, buttonLabel(i).c_str(), cell.width - 8);
    const int w = renderer.getTextWidth(UI_10_FONT_ID, label.c_str());
    renderer.drawText(UI_10_FONT_ID, cell.x + (cell.width - w) / 2, y, label.c_str(), !selected);
  }
  // Hairline above the launcher, BOOX-style section rule; skipped right under a
  // header, which already draws its own rule.
  if (rect.y - 4 > SlateMetrics::values.topPadding + SlateMetrics::values.headerHeight + 40) {
    renderer.drawLine(rect.x + pad, rect.y - 4, rect.x + rect.width - pad, rect.y - 4, true);
  }
}

void SlateTheme::drawButtonHints(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3,
                                 const char* btn4) const {
  if (buttonHintsHidden()) return;
  const GfxRenderer::Orientation orig = renderer.getOrientation();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);

  // BOOX-style command bar: one hairline, plain labels under each key, and
  // only the Confirm key (btn2) drawn as a solid key.
  const int pageHeight = renderer.getScreenHeight();
  const int bandTop = pageHeight - SlateMetrics::values.buttonHintsHeight;
  constexpr int buttonWidth = 80;
  constexpr int keyHeight = 28;
  const int keyY = bandTop + (SlateMetrics::values.buttonHintsHeight - keyHeight) / 2 + 1;
  const int* positions = hintPositions(renderer);
  const char* labels[] = {btn1, btn2, btn3, btn4};
  const bool grayscale = renderer.getRenderMode() != GfxRenderer::BW && !renderer.grayPlanesAreAbsolute();

  if (!grayscale) {
    renderer.fillRect(0, bandTop, renderer.getScreenWidth(), pageHeight - bandTop, false);
    renderer.drawLine(0, bandTop, renderer.getScreenWidth() - 1, bandTop, true);
  }
  for (int i = 0; i < 4; i++) {
    if (labels[i] == nullptr || labels[i][0] == '\0') continue;
    const int x = positions[i];
    const bool primary = i == 1;
    if (grayscale) {
      renderer.fillRect(x, keyY, buttonWidth, keyHeight, true);
      continue;
    }
    if (primary) renderer.fillRoundedRect(x, keyY, buttonWidth, keyHeight, 4, Color::Black);
    drawHintLabel(renderer, SMALL_FONT_ID, labels[i], x, buttonWidth, keyY, keyHeight, !primary);
  }
  renderer.setOrientation(orig);
}
