#include "hardware/display.h"

#include "hardware/display_font.h"

LGFX tft;

void displayInit() {
  tft.init();
  tft.setRotation(0);
  tft.setBrightness(255);
  tft.setTextWrap(false);
  displayFontInit();
}

void drawWideLineKeepClip(lgfx::LGFXBase& gfx, int32_t x0, int32_t y0, int32_t x1,
                          int32_t y1, float half_width, uint16_t color) {
  int32_t cx = 0;
  int32_t cy = 0;
  int32_t cw = 0;
  int32_t ch = 0;
  gfx.getClipRect(&cx, &cy, &cw, &ch);
  gfx.drawWideLine(x0, y0, x1, y1, half_width, color);
  gfx.setClipRect(cx, cy, cw, ch);
}
