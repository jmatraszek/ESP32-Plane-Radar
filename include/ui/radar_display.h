#pragma once

namespace ui {

/** Draw the static sonar/radar grid (black disc, green overlay, labels). */
void radarDisplayDraw();

/** Redraw aircraft only (blits cached grid; no full-screen clear). */
void radarDisplayRefreshAircraft();

/** Advance the radar sweep; call every loop. Rate-limits itself and redraws and
 *  pushes only the box the sweep moved through. */
void radarDisplayAnimate();

}  // namespace ui
