#pragma once

#include "hardware/lgfx_config.hpp"

extern LGFX tft;

void displayInit();

/** drawWideLine resets the clip rect when it finishes; this restores it, so a
 *  clipped partial redraw stays clipped. */
void drawWideLineKeepClip(lgfx::LGFXBase& gfx, int32_t x0, int32_t y0, int32_t x1,
                          int32_t y1, float half_width, uint16_t color);
