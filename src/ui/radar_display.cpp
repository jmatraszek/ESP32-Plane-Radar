#include "ui/radar_display.h"

#include <Arduino.h>
#include <lgfx/v1/lgfx_fonts.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "config.h"
#include "hardware/display.h"
#include "hardware/display_font.h"
#include "services/adsb_client.h"
#include "services/radar_location.h"
#include "ui/radar_range.h"
#include "ui/radar_theme.h"
#include "ui/runway_overlay.h"

namespace ui {
namespace radar {

uint16_t kColorBackground = 0x0000;
uint16_t kColorGrid = 0x0320;
uint16_t kColorLabel = 0xFFFF;
uint16_t kColorCenter = 0xFFFF;
uint16_t kColorAircraft = 0x001F;
uint16_t kColorTrackVector = 0xFFFF;
uint16_t kColorTagType = 0x5DFF;
uint16_t kColorTagAltitude = 0xFFE0;
uint16_t kColorRunway = 0x4D5F;
uint16_t kColorRunwayLabel = 0x7DFF;
uint16_t kColorSweep = 0x07E0;

}  // namespace radar

namespace {

bool s_label_metrics_ready = false;
bool s_cardinal_use_vlw = false;
bool s_scale_use_vlw = false;
float s_cardinal_vlw_size = 0.56f;
float s_scale_vlw_size = 0.50f;
float s_tag_vlw_size = 0.56f;
const lgfx::GFXfont* s_cardinal_gfx = &fonts::FreeSansBold12pt7b;
const lgfx::GFXfont* s_scale_gfx = &fonts::FreeSansBold9pt7b;
const lgfx::GFXfont* s_tag_gfx = &fonts::FreeSansBold12pt7b;

bool s_tag_label_metrics_ready = false;
bool s_tag_use_vlw = false;

int s_scale_label_max_w = 0;
int s_scale_label_h = 0;

lgfx::LovyanGFX* s_draw = &tft;
LGFX_Sprite s_frame(&tft);
bool s_frame_ready = false;

class DrawScope {
 public:
  explicit DrawScope(lgfx::LovyanGFX& gfx) : prev_(s_draw) { s_draw = &gfx; }
  ~DrawScope() { s_draw = prev_; }

 private:
  lgfx::LovyanGFX* prev_;
};

int absDiff(int a, int b) { return std::abs(a - b); }

int measureGfxHeight(const lgfx::GFXfont& font) {
  tft.setFont(&font);
  tft.setTextSize(1);
  return tft.fontHeight();
}

int measureVlwHeight(float size) {
  tft.setTextSize(size);
  return tft.fontHeight();
}

float findVlwSizeForHeight(int target_px) {
  float lo = 0.25f;
  float hi = 1.2f;
  for (int i = 0; i < 16; ++i) {
    const float mid = (lo + hi) * 0.5f;
    if (measureVlwHeight(mid) < target_px) {
      lo = mid;
    } else {
      hi = mid;
    }
  }
  return hi;
}

void applyScaleStyle();

const lgfx::GFXfont* pickGfxFontClosest(
    int target_px, const lgfx::GFXfont* const* candidates, size_t count) {
  const lgfx::GFXfont* best = candidates[0];
  int best_diff = absDiff(measureGfxHeight(*best), target_px);

  for (size_t i = 1; i < count; ++i) {
    const int diff = absDiff(measureGfxHeight(*candidates[i]), target_px);
    if (diff < best_diff) {
      best_diff = diff;
      best = candidates[i];
    }
  }
  return best;
}

void initLabelMetrics() {
  if (s_label_metrics_ready) {
    return;
  }

  const int cardinal_target = radar::kCardinalLabelHeightPx;

  if (displayFontIsSmooth()) {
    s_cardinal_use_vlw = true;
    s_cardinal_vlw_size = findVlwSizeForHeight(cardinal_target);
    const int cardinal_h = measureVlwHeight(s_cardinal_vlw_size);
    const int scale_target = cardinal_h - radar::kScaleBelowCardinalPx;
    s_scale_use_vlw = true;
    s_scale_vlw_size = findVlwSizeForHeight(scale_target);
  } else {
    const lgfx::GFXfont* cardinal_candidates[] = {&fonts::FreeSansBold12pt7b,
                                                  &fonts::FreeSansBold9pt7b};
    s_cardinal_gfx =
        pickGfxFontClosest(cardinal_target, cardinal_candidates, 2);
    s_cardinal_use_vlw = false;

    const int cardinal_h = measureGfxHeight(*s_cardinal_gfx);
    const int scale_target = cardinal_h - radar::kScaleBelowCardinalPx;
    const lgfx::GFXfont* scale_candidates[] = {&fonts::FreeSansBold9pt7b,
                                               &fonts::FreeSansBold12pt7b};
    s_scale_gfx = pickGfxFontClosest(scale_target, scale_candidates, 2);
    s_scale_use_vlw = false;
  }

  applyScaleStyle();
  s_scale_label_h = tft.fontHeight();
  s_scale_label_max_w = 0;
  char label[12];
  for (size_t i = 0; i < radar::kRangePresetCount; ++i) {
    for (bool miles : {false, true}) {
      radar::formatRing3Label(label, sizeof(label), radar::kRangePresets[i].ring3_km,
                              miles);
      const int w = tft.textWidth(label);
      if (w > s_scale_label_max_w) {
        s_scale_label_max_w = w;
      }
    }
  }

  s_label_metrics_ready = true;
}

void initTagLabelMetrics() {
  if (s_tag_label_metrics_ready) {
    return;
  }

  const int target = radar::kAircraftTagLabelHeightPx;
  if (displayFontIsSmooth()) {
    s_tag_use_vlw = true;
    s_tag_vlw_size = findVlwSizeForHeight(target);
  } else {
    const lgfx::GFXfont* tag_candidates[] = {&fonts::FreeSansBold12pt7b,
                                               &fonts::FreeSansBold9pt7b};
    s_tag_gfx = pickGfxFontClosest(target, tag_candidates, 2);
    s_tag_use_vlw = false;
  }

  s_tag_label_metrics_ready = true;
}

void initPalette() {
  radar::kColorBackground = tft.color565(radar::kBgR, radar::kBgG, radar::kBgB);
  radar::kColorGrid = tft.color565(radar::kGridR, radar::kGridG, radar::kGridB);
  radar::kColorLabel = tft.color565(255, 255, 255);
  radar::kColorCenter = tft.color565(255, 255, 255);
  // GC9A01 BGR panel: swap R/B in color565 so logical red renders red on screen.
  if (config::kDisplayRgbOrder) {
    radar::kColorAircraft =
        tft.color565(radar::kAircraftB, radar::kAircraftG, radar::kAircraftR);
    radar::kColorSweep = tft.color565(radar::kSweepB, radar::kSweepG, radar::kSweepR);
  } else {
    radar::kColorAircraft =
        tft.color565(radar::kAircraftR, radar::kAircraftG, radar::kAircraftB);
    radar::kColorSweep = tft.color565(radar::kSweepR, radar::kSweepG, radar::kSweepB);
  }
  radar::kColorTrackVector =
      tft.color565(radar::kTrackR, radar::kTrackG, radar::kTrackB);
  radar::kColorTagType =
      tft.color565(radar::kTagTypeR, radar::kTagTypeG, radar::kTagTypeB);
  radar::kColorTagAltitude =
      tft.color565(radar::kTagAltR, radar::kTagAltG, radar::kTagAltB);
  radar::kColorRunway =
      tft.color565(radar::kRunwayR, radar::kRunwayG, radar::kRunwayB);
  radar::kColorRunwayLabel = tft.color565(radar::kRunwayLabelR, radar::kRunwayLabelG,
                                          radar::kRunwayLabelB);
}

constexpr float kKmPerDeg = 111.0f;
constexpr float kDegToRad = 3.14159265f / 180.0f;

void offsetKmFromCenter(float lat, float lon, float* dx_km, float* dy_km,
                        float* dist_km) {
  // Longitude degrees shrink toward the poles; scale by cos(latitude) so
  // east-west distance isn't overstated away from the equator.
  const float center_lat_rad =
      static_cast<float>(services::location::lat()) * kDegToRad;
  *dx_km = static_cast<float>(lon - services::location::lon()) * kKmPerDeg *
           cosf(center_lat_rad);
  *dy_km =
      static_cast<float>(lat - services::location::lat()) * kKmPerDeg;
  *dist_km = sqrtf((*dx_km) * (*dx_km) + (*dy_km) * (*dy_km));
}

/**
 * Dead-reckon an aircraft's position from its last-fetched fix along its ground
 * track, so it moves smoothly between ADS-B updates. Uses the same flat
 * 1° ≈ 111 km projection as offsetKmFromCenter(), so it round-trips exactly.
 */
void extrapolatedLatLon(const services::adsb::Aircraft& plane,
                        unsigned long base_ms, unsigned long now_ms, float* lat,
                        float* lon) {
  *lat = plane.lat;
  *lon = plane.lon;
  if (base_ms == 0 || plane.gs_knots <= 0.0f) {
    return;
  }
  // Elapsed since the fix was measured = time since fetch + the fix's own age.
  const unsigned long elapsed_ms = (now_ms - base_ms) + plane.pos_age_ms;
  const float elapsed_h = static_cast<float>(elapsed_ms) / 3600000.0f;
  const float dist_km = plane.gs_knots * 1.852f * elapsed_h;  // knots -> km
  if (dist_km <= 0.0f) {
    return;
  }
  constexpr float kDegToRad = 0.01745329252f;
  const float rad = plane.track_deg * kDegToRad;  // track: 0 = N, 90 = E
  *lat = plane.lat + (dist_km * cosf(rad)) / kKmPerDeg;
  *lon = plane.lon + (dist_km * sinf(rad)) / kKmPerDeg;
}

float innerRingMaxKm() {
  const float outer_km = radar::rangeCurrent().outer_km;
  return outer_km * (static_cast<float>(radar::kGridOuterRadius -
                                       radar::kAircraftInsideRingInsetPx) /
                     static_cast<float>(radar::kGridOuterRadius));
}

/** Flat lat/lon as x/y: 1° ≈ 111 km, rotated so the configured bearing is up. */
void latLonToScreen(float lat, float lon, int* out_x, int* out_y) {
  const float outer_km = radar::rangeCurrent().outer_km;
  const float px_per_km = static_cast<float>(radar::kGridOuterRadius) / outer_km;

  float dx_km = 0.0f;
  float dy_km = 0.0f;
  float dist_km = 0.0f;
  offsetKmFromCenter(lat, lon, &dx_km, &dy_km, &dist_km);
  radar::rotateToScreen(&dx_km, &dy_km);

  *out_x = radar::kCenterX + static_cast<int>(lroundf(dx_km * px_per_km));
  *out_y = radar::kCenterY - static_cast<int>(lroundf(dy_km * px_per_km));
}

bool isInsideOuterRingKm(float dist_km) { return dist_km <= innerRingMaxKm(); }

int distSqFromCenter(int x, int y) {
  const int dx = x - radar::kCenterX;
  const int dy = y - radar::kCenterY;
  return dx * dx + dy * dy;
}

bool isInsideOuterRing(int x, int y) {
  const int max_r = radar::kGridOuterRadius - radar::kAircraftInsideRingInsetPx;
  return distSqFromCenter(x, y) <= max_r * max_r;
}

/** Rim dot from true bearing; always on screen edge (even if target is 50+ km away). */
bool beyondRingEdgeDotFromLatLon(float lat, float lon, int* out_x, int* out_y) {
  float dx_km = 0.0f;
  float dy_km = 0.0f;
  float dist_km = 0.0f;
  offsetKmFromCenter(lat, lon, &dx_km, &dy_km, &dist_km);
  if (dist_km < 0.01f) {
    return false;
  }
  if (isInsideOuterRingKm(dist_km)) {
    return false;
  }

  const int cx = radar::kCenterX;
  const int cy = radar::kCenterY;
  const int rim_r = radar::kCenterX - radar::kBeyondRingScreenMarginPx;
  radar::rotateToScreen(&dx_km, &dy_km);
  const float angle_rad = atan2f(dx_km, dy_km);

  *out_x = cx + static_cast<int>(lroundf(sinf(angle_rad) * rim_r));
  *out_y = cy - static_cast<int>(lroundf(cosf(angle_rad) * rim_r));
  return true;
}

/** Linear interpolation over a table of {x, y} stops; clamps outside it. */
template <typename Stop, size_t N, typename X, typename Y>
float interpolateStops(const Stop (&stops)[N], float x, X Stop::*key, Y Stop::*val) {
  if (x <= stops[0].*key) {
    return stops[0].*val;
  }
  for (size_t i = 1; i < N; ++i) {
    if (x <= stops[i].*key) {
      const float t = (x - stops[i - 1].*key) / (stops[i].*key - stops[i - 1].*key);
      return stops[i - 1].*val + (stops[i].*val - stops[i - 1].*val) * t;
    }
  }
  return stops[N - 1].*val;
}

/** HSL (h in degrees, s and l in %) to RGB565, R/B swapped like kColorAircraft. */
uint16_t hslToColor565(float h, float s, float l) {
  s /= 100.0f;
  l /= 100.0f;
  const float c = (1.0f - fabsf(2.0f * l - 1.0f)) * s;
  const float hp = fmodf(h, 360.0f) / 60.0f;
  const float x = c * (1.0f - fabsf(fmodf(hp, 2.0f) - 1.0f));
  float r = 0.0f;
  float g = 0.0f;
  float b = 0.0f;
  if (hp < 1.0f) {
    r = c; g = x;
  } else if (hp < 2.0f) {
    r = x; g = c;
  } else if (hp < 3.0f) {
    g = c; b = x;
  } else if (hp < 4.0f) {
    g = x; b = c;
  } else if (hp < 5.0f) {
    r = x; b = c;
  } else {
    r = c; b = x;
  }
  const float m = l - c / 2.0f;
  const auto to8 = [m](float v) {
    return static_cast<uint8_t>(lroundf((v + m) * 255.0f));
  };
  // GC9A01 BGR panel: same swap as initPalette() applies to kColorAircraft.
  if (config::kDisplayRgbOrder) {
    return tft.color565(to8(b), to8(g), to8(r));
  }
  return tft.color565(to8(r), to8(g), to8(b));
}

/** tar1090's altitude colour: orange low, through green and blue, magenta at
 *  ~12 km, red above ~15.5 km; grey on the ground or with no altitude.
 *  Fixed kColorAircraft when altitude colours are off in the portal. */
uint16_t altitudeColor(const services::adsb::Aircraft& plane) {
  using services::adsb::AltitudeKind;
  if (!radar::altitudeColors()) {
    return radar::kColorAircraft;
  }
  if (plane.alt_kind == AltitudeKind::kGround) {
    return hslToColor565(0.0f, 0.0f, radar::kAltGroundLightness);
  }
  if (plane.alt_kind == AltitudeKind::kUnknown) {
    return hslToColor565(0.0f, 0.0f, radar::kAltUnknownLightness);
  }
  const float hue = interpolateStops(radar::kAltHueStops, plane.alt_m,
                                     &radar::AltitudeHueStop::alt_m,
                                     &radar::AltitudeHueStop::hue);
  const float lightness = interpolateStops(radar::kAltLightness, hue,
                                           &radar::HueLightnessStop::hue,
                                           &radar::HueLightnessStop::lightness);
  return hslToColor565(hue, radar::kAltSaturation, lightness);
}

void drawBeyondRingDot(int x, int y, uint16_t color) {
  s_draw->fillSmoothCircle(x, y, radar::kBeyondRingDotRadiusPx, color);
}

void clipPointToOuterRing(int x0, int y0, int* x1, int* y1) {
  const int max_r = radar::kGridOuterRadius;
  const int max_r_sq = max_r * max_r;
  if (distSqFromCenter(*x1, *y1) <= max_r_sq) {
    return;
  }

  const int dx = *x1 - x0;
  const int dy = *y1 - y0;
  float t = 1.0f;
  for (int step = 0; step < 20; ++step) {
    const int px = x0 + static_cast<int>(lroundf(dx * t));
    const int py = y0 + static_cast<int>(lroundf(dy * t));
    if (distSqFromCenter(px, py) <= max_r_sq) {
      *x1 = px;
      *y1 = py;
      return;
    }
    t -= 0.05f;
    if (t <= 0.0f) {
      *x1 = x0;
      *y1 = y0;
      return;
    }
  }
}

int speedLineLengthPx(float gs_knots) {
  if (gs_knots <= 0.0f) {
    return 0;
  }

  // Fixed screen scale: 60 s horizon at gs, not tied to current range zoom.
  constexpr float kKmPerKnotPerHorizon =
      1.852f * radar::kAircraftTrackHorizonSec / 3600.0f;
  const float px =
      gs_knots * kKmPerKnotPerHorizon * radar::kGridOuterRadius /
      radar::kAircraftTrackRefOuterKm * radar::kAircraftTrackLengthScale;

  const int len = static_cast<int>(px + 0.5f);
  if (len < radar::kAircraftSpeedLineMinPx) {
    return radar::kAircraftSpeedLineMinPx;
  }
  return len;
}

void noseTip(int cx, int cy, float heading_deg, int* tip_x, int* tip_y) {
  constexpr float kDegToRad = 0.01745329252f;
  const float rad = heading_deg * kDegToRad;
  *tip_x = cx + static_cast<int>(lroundf(sinf(rad) * radar::kAircraftNoseLenPx));
  *tip_y = cy - static_cast<int>(lroundf(cosf(rad) * radar::kAircraftNoseLenPx));
}

void drawHeadingTriangle(int cx, int cy, float heading_deg, uint16_t color) {
  constexpr float kDegToRad = 0.01745329252f;
  const float rad = heading_deg * kDegToRad;
  const float sin_h = sinf(rad);
  const float cos_h = cosf(rad);

  int tip_x = 0;
  int tip_y = 0;
  noseTip(cx, cy, heading_deg, &tip_x, &tip_y);

  const int base_x =
      cx - static_cast<int>(lroundf(sin_h * static_cast<float>(radar::kAircraftTailLenPx)));
  const int base_y =
      cy + static_cast<int>(lroundf(cos_h * static_cast<float>(radar::kAircraftTailLenPx)));

  const int wing_x = static_cast<int>(lroundf(cos_h * radar::kAircraftTailHalfPx));
  const int wing_y = static_cast<int>(lroundf(sin_h * radar::kAircraftTailHalfPx));

  s_draw->fillTriangle(tip_x, tip_y, base_x + wing_x, base_y + wing_y,
                       base_x - wing_x, base_y - wing_y, color);
}

/** Line of `half_width * 2` px, as parallel 1-px lines offset across its minor
 *  axis. Integer only: drawWideLine does per-pixel float math, which is slow
 *  without an FPU (~1 ms per speed vector). */
void drawStrokeLine(int x0, int y0, int x1, int y1, float half_width, uint16_t color) {
  const int stroke = std::max(1, static_cast<int>(half_width * 2.0f));
  const bool steep = std::abs(y1 - y0) > std::abs(x1 - x0);
  for (int k = 0; k < stroke; ++k) {
    const int ox = steep ? k : 0;
    const int oy = steep ? 0 : k;
    s_draw->drawLine(x0 + ox, y0 + oy, x1 + ox, y1 + oy, color);
  }
}

void drawSpeedVector(int cx, int cy, float heading_deg, float track_deg,
                     float gs_knots, uint16_t color) {
  const int len = speedLineLengthPx(gs_knots);
  if (len <= 0) {
    return;
  }

  int tip_x = 0;
  int tip_y = 0;
  noseTip(cx, cy, heading_deg, &tip_x, &tip_y);

  constexpr float kDegToRad = 0.01745329252f;
  const float rad = track_deg * kDegToRad;
  int ex = tip_x + static_cast<int>(lroundf(sinf(rad) * len));
  int ey = tip_y - static_cast<int>(lroundf(cosf(rad) * len));
  clipPointToOuterRing(tip_x, tip_y, &ex, &ey);
  if (ex == tip_x && ey == tip_y) {
    return;
  }
  drawStrokeLine(tip_x, tip_y, ex, ey, radar::kAircraftTrackLineHalfWidth, color);
}

/** Speed vector and nose triangle, turned from true bearings to the screen. */
void drawAircraftSymbol(int x, int y, const services::adsb::Aircraft& plane) {
  const float nose_deg = radar::trueToScreenDeg(plane.nose_deg);
  // White with altitude colours: magenta would match aircraft at ~12 km.
  const uint16_t vector_color =
      radar::altitudeColors() ? radar::kColorLabel : radar::kColorTrackVector;
  drawSpeedVector(x, y, nose_deg, radar::trueToScreenDeg(plane.track_deg),
                  plane.gs_knots, vector_color);
  drawHeadingTriangle(x, y, nose_deg, altitudeColor(plane));
}

/** Screen box (inclusive): the area a sweep frame redraws, or what an aircraft
 *  covers. */
struct ScreenBox {
  int l = 0;
  int t = 0;
  int r = -1;
  int b = -1;

  static ScreenBox around(int x, int y, int radius) {
    ScreenBox box;
    box.l = x - radius;
    box.t = y - radius;
    box.r = x + radius;
    box.b = y + radius;
    return box;
  }
  bool empty() const { return r < l || b < t; }
  bool intersects(const ScreenBox& o) const {
    return !empty() && !o.empty() && l <= o.r && o.l <= r && t <= o.b && o.t <= b;
  }
  void add(const ScreenBox& o) {
    if (o.empty()) {
      return;
    }
    if (empty()) {
      *this = o;
      return;
    }
    l = std::min(l, o.l);
    t = std::min(t, o.t);
    r = std::max(r, o.r);
    b = std::max(b, o.b);
  }
};

void applyTagStyle() {
  if (s_tag_use_vlw) {
    displayFontSetSmoothSize(*s_draw, s_tag_vlw_size);
  } else {
    displayFontSetBitmap(*s_draw, s_tag_gfx);
  }
}

struct TagLine {
  const char* text;
  uint16_t color;
};

/** Tag lines enabled in the portal, top to bottom; hidden lines take no space.
 *  An enabled line with no data keeps its slot, so the others do not shift. */
int collectTagLines(const services::adsb::Aircraft& plane, TagLine* out) {
  int n = 0;
  if (radar::tagShowCallsign()) {
    out[n++] = {plane.callsign, radar::kColorLabel};
  }
  if (radar::tagShowType()) {
    out[n++] = {plane.type, radar::kColorTagType};
  }
  if (radar::tagShowAltitude()) {
    out[n++] = {plane.alt, radar::kColorTagAltitude};
  }
  return n;
}

/** Returns the box the tag covers (empty when every line is hidden). */
ScreenBox drawAircraftTag(int x, int y, const services::adsb::Aircraft& plane) {
  TagLine lines[3];
  const int line_count = collectTagLines(plane, lines);
  if (line_count == 0) {
    return {};
  }
  initTagLabelMetrics();
  applyTagStyle();

  const int line_h = s_draw->fontHeight();
  int block_w = 0;
  for (int i = 0; i < line_count; ++i) {
    if (lines[i].text[0] != '\0') {
      block_w = std::max(block_w, static_cast<int>(s_draw->textWidth(lines[i].text)));
    }
  }
  const int block_h = line_h * line_count;
  int ly = y - block_h / 2;

  const int symbol_half =
      radar::kAircraftNoseLenPx + radar::kAircraftTailHalfPx;
  // West (left): tag toward center on the right; east (right): tag on the left.
  const bool tag_on_right = x < radar::kCenterX;
  int anchor_x = 0;
  if (tag_on_right) {
    anchor_x = x + symbol_half + radar::kAircraftLabelGapPx;
    anchor_x = std::min(anchor_x, radar::kSize - block_w - 1);
    s_draw->setTextDatum(textdatum_t::top_left);
  } else {
    anchor_x = x - symbol_half - radar::kAircraftLabelGapPx;
    anchor_x = std::max(anchor_x, block_w + 1);
    s_draw->setTextDatum(textdatum_t::top_right);
  }
  ly = std::max(1, std::min(ly, radar::kSize - block_h - 1));

  constexpr int kGlyphOverhangPx = 2;  // smooth-font antialiasing past the advance
  ScreenBox box;
  box.l = (tag_on_right ? anchor_x : anchor_x - block_w) - kGlyphOverhangPx;
  box.r = (tag_on_right ? anchor_x + block_w : anchor_x) + kGlyphOverhangPx;
  box.t = ly - kGlyphOverhangPx;
  box.b = ly + block_h + kGlyphOverhangPx;

  for (int i = 0; i < line_count; ++i) {
    if (lines[i].text[0] != '\0') {
      s_draw->setTextColor(lines[i].color, radar::kColorBackground);
      s_draw->drawString(lines[i].text, anchor_x, ly);
    }
    ly += line_h;
  }
  return box;
}

struct AircraftDrawItem {
  size_t index = 0;
  int x = 0;
  int y = 0;
  int dist_sq = 0;
  ScreenBox symbol_box;  // triangle + speed vector
  ScreenBox tag_box;
};

struct BeyondDotDrawItem {
  int x = 0;
  int y = 0;
  int dist_sq = 0;
  uint16_t color = 0;
};

void sortDrawItemsFarFirst(AircraftDrawItem* items, size_t count) {
  for (size_t i = 1; i < count; ++i) {
    const AircraftDrawItem key = items[i];
    size_t j = i;
    while (j > 0 && items[j - 1].dist_sq < key.dist_sq) {
      items[j] = items[j - 1];
      --j;
    }
    items[j] = key;
  }
}

void sortBeyondDotsFarFirst(BeyondDotDrawItem* items, size_t count) {
  for (size_t i = 1; i < count; ++i) {
    const BeyondDotDrawItem key = items[i];
    size_t j = i;
    while (j > 0 && items[j - 1].dist_sq < key.dist_sq) {
      items[j] = items[j - 1];
      --j;
    }
    items[j] = key;
  }
}

// Full frames (dirty == nullptr) dead-reckon every aircraft and remember where
// each one was drawn. Sweep frames redraw only a clipped box, so they reuse those
// positions (a plane on the box edge would otherwise show twice) and skip every
// aircraft that does not overlap the box.
void drawAircraft(const ScreenBox* dirty = nullptr) {
  initLabelMetrics();

  static services::adsb::Aircraft planes[services::adsb::kMaxAircraft];
  static AircraftDrawItem items[services::adsb::kMaxAircraft];
  static BeyondDotDrawItem dots[services::adsb::kMaxAircraft];
  static size_t draw_count = 0;
  static size_t dot_count = 0;

  if (dirty != nullptr) {
    for (size_t d = 0; d < dot_count; ++d) {
      if (ScreenBox::around(dots[d].x, dots[d].y, radar::kBeyondRingDotRadiusPx + 1)
              .intersects(*dirty)) {
        drawBeyondRingDot(dots[d].x, dots[d].y, dots[d].color);
      }
    }
    for (size_t d = 0; d < draw_count; ++d) {
      const AircraftDrawItem& item = items[d];
      if (item.symbol_box.intersects(*dirty)) {
        const services::adsb::Aircraft& plane = planes[item.index];
        drawAircraftSymbol(item.x, item.y, plane);
      }
    }
    for (size_t d = 0; d < draw_count; ++d) {
      if (items[d].tag_box.intersects(*dirty)) {
        drawAircraftTag(items[d].x, items[d].y, planes[items[d].index]);
      }
    }
    return;
  }

  // Snapshot under the adsb lock (the fetch may run on another thread).
  unsigned long base_ms = 0;
  size_t n = services::adsb::snapshotAircraft(planes, services::adsb::kMaxAircraft,
                                              &base_ms);
  const unsigned long now_ms = millis();
  // Fetches keep failing (adsb.fi down, rate limit, DNS) while Wi-Fi is up:
  // hide the aircraft rather than dead-reckon old positions forever.
  if (base_ms != 0 && now_ms - base_ms > config::kAdsbStaleMs) {
    n = 0;
  }
  draw_count = 0;
  dot_count = 0;

  for (size_t i = 0; i < n; ++i) {
    // Dead-reckoned position for smooth motion between fetches.
    float lat = 0.0f;
    float lon = 0.0f;
    extrapolatedLatLon(planes[i], base_ms, now_ms, &lat, &lon);

    float dx_km = 0.0f;
    float dy_km = 0.0f;
    float dist_km = 0.0f;
    offsetKmFromCenter(lat, lon, &dx_km, &dy_km, &dist_km);

    if (isInsideOuterRingKm(dist_km)) {
      int x = 0;
      int y = 0;
      latLonToScreen(lat, lon, &x, &y);
      items[draw_count].index = i;
      items[draw_count].x = x;
      items[draw_count].y = y;
      items[draw_count].dist_sq = distSqFromCenter(x, y);
      ++draw_count;
      continue;
    }

    int dot_x = 0;
    int dot_y = 0;
    if (!beyondRingEdgeDotFromLatLon(lat, lon, &dot_x, &dot_y)) {
      continue;
    }
    dots[dot_count].x = dot_x;
    dots[dot_count].y = dot_y;
    dots[dot_count].dist_sq = distSqFromCenter(dot_x, dot_y);
    dots[dot_count].color = altitudeColor(planes[i]);
    ++dot_count;
  }

  sortBeyondDotsFarFirst(dots, dot_count);
  for (size_t d = 0; d < dot_count; ++d) {
    drawBeyondRingDot(dots[d].x, dots[d].y, dots[d].color);
  }

  sortDrawItemsFarFirst(items, draw_count);
  for (size_t d = 0; d < draw_count; ++d) {
    AircraftDrawItem& item = items[d];
    const services::adsb::Aircraft& plane = planes[item.index];
    drawAircraftSymbol(item.x, item.y, plane);
    // Nose plus the speed vector from its tip, plus the line width and rounding.
    const int reach = radar::kAircraftNoseLenPx + radar::kAircraftTailHalfPx +
                      speedLineLengthPx(plane.gs_knots) + 2;
    item.symbol_box = ScreenBox::around(item.x, item.y, reach);
  }
  for (size_t d = 0; d < draw_count; ++d) {
    items[d].tag_box = drawAircraftTag(items[d].x, items[d].y, planes[items[d].index]);
  }
}

void applyCardinalStyle() {
  if (s_cardinal_use_vlw) {
    displayFontSetSmoothSize(*s_draw, s_cardinal_vlw_size);
  } else {
    displayFontSetBitmap(*s_draw, s_cardinal_gfx);
  }
}

void applyScaleStyle() {
  if (s_scale_use_vlw) {
    displayFontSetSmoothSize(*s_draw, s_scale_vlw_size);
  } else {
    displayFontSetBitmap(*s_draw, s_scale_gfx);
  }
}

void drawCardinalLabel(const char* text, int x, int y, textdatum_t datum) {
  applyCardinalStyle();
  s_draw->setTextDatum(datum);
  // Transparent: the sweep passes under the labels, so no background box.
  s_draw->setTextColor(radar::kColorLabel);
  s_draw->drawString(text, x, y);
}

void drawScaleLabelWithBackground(const char* text, int x, int y) {
  applyScaleStyle();
  s_draw->setTextDatum(textdatum_t::middle_right);

  const int tw = s_draw->textWidth(text);
  const int th = s_draw->fontHeight();
  constexpr int kPadX = 3;
  constexpr int kPadY = 2;

  const int left = x - tw - kPadX;
  const int top = y - th / 2 - kPadY;

  s_draw->fillRect(left, top, tw + kPadX * 2, th + kPadY * 2,
                   radar::kColorBackground);
  s_draw->setTextColor(radar::kColorGrid, radar::kColorBackground);
  s_draw->drawString(text, x, y);
}

void drawGridRing(int cx, int cy, int r, uint16_t color) {
  if (r <= 0) {
    return;
  }
  const int thickness =
      std::max(1, static_cast<int>(radar::kGridStrokeHalfWidth * 2.0f));
  for (int i = 0; i < thickness && r - i > 0; ++i) {
    s_draw->drawCircle(cx, cy, r - i, color);
  }
}

void drawRings(int cx, int cy, int outer_radius) {
  for (int i = 1; i <= radar::kRingCount; ++i) {
    const int r = (outer_radius * i) / radar::kRingCount;
    drawGridRing(cx, cy, r, radar::kColorGrid);
  }
}

// Axis-aligned, so plain rects match drawWideLine without its per-pixel float
// math (the C3 has no FPU).
void drawCrosshairs(int cx, int cy, int radius, uint16_t color) {
  const int stroke =
      std::max(1, static_cast<int>(radar::kGridStrokeHalfWidth * 2.0f));
  const int off = stroke / 2;
  s_draw->fillRect(cx - off, cy - radius, stroke, radius * 2 + 1, color);
  s_draw->fillRect(cx - radius, cy - off, radius * 2 + 1, stroke, color);
}

void drawCenterDot(int cx, int cy) {
  s_draw->fillSmoothCircle(cx, cy, radar::kCenterDotRadius, radar::kColorCenter);
}

void drawCardinalLabels() {
  const int cx = radar::kCenterX;
  const int cy = radar::kCenterY;
  const int edge = radar::kSize - 1;

  if (radar::screenUpBearingDeg() != 0) {
    // Rotated: centre each letter on a circle between the outer ring and the rim.
    static const char* const kNames[] = {"N", "E", "S", "W"};
    const float label_r = static_cast<float>(
        radar::kCenterX - radar::kCardinalLabelHeightPx / 2 - 1);
    for (int i = 0; i < 4; ++i) {
      const float rad = radar::trueToScreenDeg(i * 90.0f) * kDegToRad;
      const int x = cx + static_cast<int>(lroundf(sinf(rad) * label_r));
      const int y = cy - static_cast<int>(lroundf(cosf(rad) * label_r));
      drawCardinalLabel(kNames[i], x, y, textdatum_t::middle_center);
    }
    return;
  }

  drawCardinalLabel("N", cx, radar::kCardinalNorthOffsetY, textdatum_t::top_center);
  drawCardinalLabel("S", cx, edge + radar::kCardinalSouthOffsetY,
                    textdatum_t::bottom_center);
  drawCardinalLabel("W", 0, cy, textdatum_t::middle_left);
  drawCardinalLabel("E", edge, cy, textdatum_t::middle_right);
}

int scaleLabelAnchorX(int cx, int outer_radius) {
  return cx + outer_radius - radar::kScaleGapFromOuterRing;
}

void drawScaleLabel(int cx, int cy, int outer_radius) {
  char scale_label[12];
  radar::formatCurrentRing3Label(scale_label, sizeof(scale_label));
  drawScaleLabelWithBackground(scale_label,
                               scaleLabelAnchorX(cx, outer_radius), cy);
}

float s_sweep_head_deg = 0.0f;
ScreenBox s_sweep_box;
unsigned long s_last_sweep_ms = 0;

float sweepHeadDeg(unsigned long now_ms) {
  const unsigned long period_ms = radar::sweepPeriodMs();
  return static_cast<float>(now_ms % period_ms) * 360.0f /
         static_cast<float>(period_ms);
}

ScreenBox sweepBoxAt(float head_deg) {
  constexpr int kSamples = 12;
  constexpr int kPadPx = 2;  // leading edge line width + rounding
  const int cx = radar::kCenterX;
  const int cy = radar::kCenterY;
  const int radius = radar::kSweepRadius;
  const float trail_deg = radar::sweepTrailDeg();
  ScreenBox box;
  box.l = box.r = cx;
  box.t = box.b = cy;
  for (int i = 0; i <= kSamples; ++i) {
    const float deg = head_deg - trail_deg *
                                     (static_cast<float>(i) / kSamples);
    const float rad = (deg - 90.0f) * kDegToRad;
    const int x = cx + static_cast<int>(lroundf(cosf(rad) * radius));
    const int y = cy + static_cast<int>(lroundf(sinf(rad) * radius));
    box.l = std::min(box.l, x);
    box.t = std::min(box.t, y);
    box.r = std::max(box.r, x);
    box.b = std::max(box.b, y);
  }
  box.l = std::max(0, box.l - kPadPx);
  box.t = std::max(0, box.t - kPadPx);
  box.r = std::min(radar::kSize - 1, box.r + kPadPx);
  box.b = std::min(radar::kSize - 1, box.b + kPadPx);
  return box;
}

void sweepPoint(int cx, int cy, int radius, float deg, int* x, int* y) {
  const float rad = (deg - 90.0f) * kDegToRad;  // compass: 0 = N, clockwise
  *x = cx + static_cast<int>(lroundf(cosf(rad) * radius));
  *y = cy + static_cast<int>(lroundf(sinf(rad) * radius));
}

// Drawn before the grid so rings, runways and labels stay readable on top of it.
// Wedges are triangle fans and the edge is a plain line: fillArc and drawWideLine
// do per-pixel float math, which is slow without an FPU.
void drawSweep(int cx, int cy, int radius) {
  if (!radar::sweepEnabled()) {
    return;
  }
  constexpr float kMaxFanStepDeg = 4.0f;  // chord sags < 0.3 px at r = 120
  const float head_deg = s_sweep_head_deg;
  const float slice_deg =
      radar::sweepTrailDeg() / static_cast<float>(radar::kSweepTrailSlices);
  const int steps = std::max(1, static_cast<int>(ceilf(slice_deg / kMaxFanStepDeg)));
  const float step_deg = slice_deg / static_cast<float>(steps);

  int px = 0;
  int py = 0;
  sweepPoint(cx, cy, radius, head_deg, &px, &py);
  for (int i = 0; i < radar::kSweepTrailSlices; ++i) {
    const uint16_t color = tft.color565(0, radar::kSweepTrailG[i], 0);
    const float start = head_deg - static_cast<float>(i) * slice_deg;
    for (int s = 1; s <= steps; ++s) {
      int nx = 0;
      int ny = 0;
      sweepPoint(cx, cy, radius, start - static_cast<float>(s) * step_deg, &nx, &ny);
      s_draw->fillTriangle(cx, cy, px, py, nx, ny, color);
      px = nx;
      py = ny;
    }
  }

  int hx = 0;
  int hy = 0;
  sweepPoint(cx, cy, radius, head_deg, &hx, &hy);
  drawStrokeLine(cx, cy, hx, hy, radar::kSweepLineHalfWidth, radar::kColorSweep);
}

template <typename Gfx>
void drawStaticGrid(Gfx& gfx) {
  initLabelMetrics();
  const DrawScope scope(gfx);
  displayFontEnsureLoaded(gfx);
  const int cx = radar::kCenterX;
  const int cy = radar::kCenterY;
  const int grid_r = radar::kGridOuterRadius;

  gfx.fillScreen(radar::kColorBackground);
  drawSweep(cx, cy, radar::kSweepRadius);
  drawRings(cx, cy, grid_r);
  drawCrosshairs(cx, cy, grid_r, radar::kColorGrid);
  initPalette();
  runway::drawLargeAirportRunways(gfx);
  drawCenterDot(cx, cy);
  drawCardinalLabels();
  drawScaleLabel(cx, cy, grid_r);
  gfx.setTextDatum(textdatum_t::top_left);
}

bool ensureFrameSprite() {
  if (s_frame_ready) {
    return true;
  }
  s_frame.setColorDepth(lgfx::color_depth_t::rgb332_1Byte);
  if (!s_frame.createSprite(radar::kSize, radar::kSize)) {
    Serial.println("radar: frame sprite alloc failed");
    return false;
  }
  s_frame_ready = true;
  return true;
}

// Double-buffered frame: composite the grid AND aircraft into the off-screen
// sprite, then blit it to the panel in a single pushSprite. Because the panel
// is updated in one pass, labels never show an erase/redraw gap — no flicker.
void renderFrame() {
  s_sweep_head_deg = sweepHeadDeg(millis());
  s_sweep_box = sweepBoxAt(s_sweep_head_deg);
  drawStaticGrid(s_frame);  // opens its own DrawScope(s_frame)
  {
    const DrawScope scope(s_frame);
    drawAircraft();
  }
  s_frame.pushSprite(0, 0);
  tft.setTextDatum(textdatum_t::top_left);
}

// Sweep-only frame: redraw the whole scene clipped to the box the wedge left and
// entered, then push just that box. Everything outside it is unchanged since the
// last full frame, and aircraft reuse that frame's positions.
void renderSweepFrame() {
  s_sweep_head_deg = sweepHeadDeg(millis());
  const ScreenBox next = sweepBoxAt(s_sweep_head_deg);
  ScreenBox dirty = s_sweep_box;
  dirty.add(next);
  s_sweep_box = next;

  const int w = dirty.r - dirty.l + 1;
  const int h = dirty.b - dirty.t + 1;
  s_frame.setClipRect(dirty.l, dirty.t, w, h);
  drawStaticGrid(s_frame);
  {
    const DrawScope scope(s_frame);
    drawAircraft(&dirty);
  }
  s_frame.clearClipRect();

  tft.setClipRect(dirty.l, dirty.t, w, h);
  s_frame.pushSprite(0, 0);
  tft.clearClipRect();
  tft.setTextDatum(textdatum_t::top_left);
}

}  // namespace

void radarDisplayDraw() {
  initPalette();
  initLabelMetrics();

  if (ensureFrameSprite()) {
    renderFrame();
    return;
  }

  // Fallback when the sprite can't be allocated: draw straight to the panel.
  const DrawScope scope(tft);
  drawStaticGrid(tft);
  drawAircraft();
  tft.setTextDatum(textdatum_t::top_left);
}

void radarDisplayRefreshAircraft() {
  initPalette();

  if (ensureFrameSprite()) {
    renderFrame();
    return;
  }

  radarDisplayDraw();
}

void radarDisplayAnimate() {
  if (!radar::sweepEnabled() || !s_frame_ready) {
    return;
  }
  const unsigned long now = millis();
  if (now - s_last_sweep_ms < radar::kSweepFrameIntervalMs) {
    return;
  }
  s_last_sweep_ms = now;
  renderSweepFrame();
}

}  // namespace ui
