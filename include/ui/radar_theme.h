#pragma once

#include <cstdint>

namespace ui::radar {

constexpr int kSize = 240;
constexpr int kCenterX = kSize / 2;
constexpr int kCenterY = kSize / 2;

/** Outermost grid ring (inside edge labels). */
constexpr int kGridOuterRadius = 107;

/** N: offset from top edge (top_center, negative = up). */
constexpr int kCardinalNorthOffsetY = -1;
/** S: offset from bottom edge (bottom_center, positive = down). */
constexpr int kCardinalSouthOffsetY = 3;

/** Gap between scale label right edge and outer ring on the east spoke (px). */
constexpr int kScaleGapFromOuterRing = 6;

/** Target cap height (px) for N/S/E/W. */
constexpr int kCardinalLabelHeightPx = 14;
/** Scale label is this many px shorter than cardinals. */
constexpr int kScaleBelowCardinalPx = 3;

constexpr int kRingCount = 4;

/** Shared grid stroke: drawWideLine half-width (~2 px total); rings use the same px count. */
constexpr float kGridStrokeHalfWidth = 1.0f;

constexpr int kCenterDotRadius = 2;

/** Filled aircraft symbol (nose triangle). */
constexpr int kAircraftNoseLenPx = 8;
constexpr int kAircraftTailLenPx = 3;
constexpr int kAircraftTailHalfPx = 4;
/** Track vector: ground distance covered in this many seconds at current gs. */
constexpr float kAircraftTrackHorizonSec = 60.0f;
/** Minimum visible vector when gs > 0 (px). */
constexpr int kAircraftSpeedLineMinPx = 2;
/** Track line length uses this outer_km, not the active range preset. */
constexpr float kAircraftTrackRefOuterKm = 13.3f;
/** Shorter than full 60 s horizon at ref scale; ×1.5 length boost applied. */
constexpr float kAircraftTrackLengthScale = 1.5f / 5.0f;
/** drawWideLine half-width for speed vectors (~2 px total). */
constexpr float kAircraftTrackLineHalfWidth = 1.0f;

constexpr float kRunwayLineWidthPx = 2.0f;
constexpr float kRunwayLineHalfWidth = kRunwayLineWidthPx * 0.5f;
constexpr int kRunwayLabelHeightPx = kCardinalLabelHeightPx;
constexpr int kRunwayLabelGapPx = 3;
/** Gap from triangle edge to tag block (px). */
constexpr int kAircraftLabelGapPx = 1;
/** Keep symbol centroid inside outer ring by at least this inset (px). */
constexpr int kAircraftInsideRingInsetPx =
    kAircraftNoseLenPx + kAircraftTailHalfPx + 1;

/** Beyond-ring traffic: bearing cues on screen rim (correct direction, fixed radius). */
constexpr int kBeyondRingDotRadiusPx = 4;
constexpr int kBeyondRingScreenMarginPx = 2;
/** Target cap height (px) for aircraft tags (bold, slightly above scale label). */
constexpr int kAircraftTagLabelHeightPx = 13;

/** Radar sweep: seconds per revolution, and the animation tick that drives it.
 *  The period is set in the portal (radar::sweepPeriodMs), within these limits. */
constexpr uint8_t kSweepPeriodDefaultS = 8;
constexpr uint8_t kSweepPeriodMinS = 3;
constexpr uint8_t kSweepPeriodMaxS = 30;
constexpr unsigned long kSweepFrameIntervalMs = 40;
/** Trail behind the leading edge in degrees, drawn as one wedge per kSweepTrailG
 *  entry; set in the portal (radar::sweepTrailDeg). A wider trail widens the box
 *  each sweep frame redraws, so the maximum keeps frames inside the 40 ms tick. */
constexpr uint8_t kSweepTrailDefaultDeg = 30;
constexpr uint8_t kSweepTrailMinDeg = 10;
constexpr uint8_t kSweepTrailMaxDeg = 60;
/** Trail green per wedge, head first. The frame buffer is RGB332, so green has
 *  8 levels (n * 255 / 7): the trail takes the six between black and the edge.
 *  109 is also the grid's level, so rings fade out in that one wedge. */
constexpr uint8_t kSweepTrailG[] = {219, 182, 146, 109, 73, 36};
constexpr int kSweepTrailSlices = sizeof(kSweepTrailG) / sizeof(kSweepTrailG[0]);
constexpr float kSweepLineHalfWidth = 1.0f;
/** Sweep reaches the screen rim, past the outer ring and the N/E/S/W labels. */
constexpr int kSweepRadius = kSize / 2;

/** RGB565 palette targets (applied in initPalette). */
constexpr uint8_t kBgR = 4;
constexpr uint8_t kBgG = 10;
constexpr uint8_t kBgB = 28;
constexpr uint8_t kGridR = 16;
constexpr uint8_t kGridG = 100;
constexpr uint8_t kGridB = 32;
constexpr uint8_t kAircraftR = 255;
constexpr uint8_t kAircraftG = 0;
constexpr uint8_t kAircraftB = 0;
/** Magenta with a fixed aircraft colour. With altitude colours the speed
 *  vector is white instead, so it stays apart from magenta at ~12 km. */
constexpr uint8_t kTrackR = 255;
constexpr uint8_t kTrackG = 0;
constexpr uint8_t kTrackB = 255;
constexpr uint8_t kTagTypeR = 255;
constexpr uint8_t kTagTypeG = 200;
constexpr uint8_t kTagTypeB = 0;
constexpr uint8_t kTagAltR = 90;
constexpr uint8_t kTagAltG = 200;
constexpr uint8_t kTagAltB = 255;
constexpr uint8_t kRunwayR = 56;
constexpr uint8_t kRunwayG = 150;
constexpr uint8_t kRunwayB = 170;
/** Lighter teal for ICAO labels (vs runway lines). */
constexpr uint8_t kRunwayLabelR = 110;
constexpr uint8_t kRunwayLabelG = 210;
constexpr uint8_t kRunwayLabelB = 230;
/** Sweep leading edge. */
constexpr uint8_t kSweepR = 40;
constexpr uint8_t kSweepG = 255;  // level above the trail's brightest wedge
constexpr uint8_t kSweepB = 90;

/** Aircraft colour by altitude, from tar1090's ColorByAlt (html/defaults.js).
 *  Hue is interpolated between these stops (tar1090's feet, converted to m),
 *  then lightness between kAltLightness's hue stops; saturation is fixed. */
struct AltitudeHueStop {
  float alt_m;
  float hue;
};
constexpr AltitudeHueStop kAltHueStops[] = {
    {0.0f, 20.0f},       // orange
    {610.0f, 32.5f},     // yellow
    {1219.0f, 43.0f},    // yellow
    {1829.0f, 54.0f},    // yellow
    {2438.0f, 72.0f},    // yellow
    {2743.0f, 85.0f},    // green yellow
    {3353.0f, 140.0f},   // light green
    {12192.0f, 300.0f},  // magenta
    {15545.0f, 360.0f},  // red
};
struct HueLightnessStop {
  float hue;
  float lightness;
};
constexpr HueLightnessStop kAltLightness[] = {
    {0, 53},   {20, 50},  {32, 54},  {40, 52},  {46, 51},  {50, 46},  {60, 43},
    {80, 41},  {100, 41}, {120, 41}, {140, 41}, {160, 40}, {180, 40}, {190, 44},
    {198, 50}, {200, 58}, {220, 58}, {240, 58}, {255, 55}, {266, 55}, {270, 58},
    {280, 58}, {290, 47}, {300, 43}, {310, 48}, {320, 48}, {340, 52}, {360, 53},
};
constexpr float kAltSaturation = 88.0f;
/** HSL lightness (%) for aircraft on the ground and with no altitude (grey). */
constexpr float kAltGroundLightness = 30.0f;
constexpr float kAltUnknownLightness = 75.0f;

extern uint16_t kColorBackground;
extern uint16_t kColorGrid;
extern uint16_t kColorLabel;
extern uint16_t kColorCenter;
extern uint16_t kColorAircraft;
extern uint16_t kColorTrackVector;
extern uint16_t kColorTagType;
extern uint16_t kColorTagAltitude;
extern uint16_t kColorRunway;
extern uint16_t kColorRunwayLabel;
extern uint16_t kColorSweep;

}  // namespace ui::radar
