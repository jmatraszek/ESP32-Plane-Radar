#pragma once

#include <cstddef>
#include <cstdint>

namespace ui::radar {

/**
 * Range presets (label on ring 3 = ¾ of outer radius).
 *
 * Recommended for ADS-B on a 1.28″ display:
 *   5 km  — pattern / very local (airfield vicinity)
 *  10 km  — default; neighborhood spotting
 *  15 km  — wider local area
 *  25 km  — metro / regional picture
 *
 * Outer radius (for aircraft math) is ring-3 distance ÷ 0.75.
 */
struct RangePreset {
  /** Distance shown on ring 3 (¾ of outer radius), always stored in km. */
  float ring3_km;
  float outer_km;
};

constexpr float kRing3ToOuterKm = 4.0f / 3.0f;

constexpr RangePreset kRangePresets[] = {
    {5.0f, 5.0f * kRing3ToOuterKm},
    {10.0f, 10.0f * kRing3ToOuterKm},
    {15.0f, 15.0f * kRing3ToOuterKm},
    {25.0f, 25.0f * kRing3ToOuterKm},
};

constexpr size_t kRangePresetCount =
    sizeof(kRangePresets) / sizeof(kRangePresets[0]);

/** Load saved range and distance units from flash. Call once after boot. */
void rangeInit();
/** Cycle preset and save to flash. */
void rangeNext();
const RangePreset& rangeCurrent();
uint8_t rangeIndex();
/** ADSB fetch radius (km): scaled to screen edge so beyond-ring dots have data. */
float fetchRadiusKm();

bool useMiles();
bool showRunways();
/** True when aircraft altitudes are shown in metres instead of feet. */
bool altitudeMeters();
/** True when aircraft are coloured by altitude (tar1090 scale), not fixed red. */
bool altitudeColors();
/** True when the animated radar sweep is drawn. */
bool sweepEnabled();
/** Sweep revolution time (ms) and trail width (degrees), from the portal. */
unsigned long sweepPeriodMs();
/** Which aircraft tag lines are shown (callsign, type, altitude). */
bool tagShowCallsign();
bool tagShowType();
bool tagShowAltitude();
float sweepTrailDeg();
/** True bearing (deg, 0-359) the top of the screen faces; 0 = north up. */
uint16_t screenUpBearingDeg();
/** Rotate a true-north offset (east, north) so +y points to the top of the screen. */
void rotateToScreen(float* dx, float* dy);
/** True bearing to a screen angle (0 = up, clockwise). */
float trueToScreenDeg(float true_deg);
/** WiFi portal checkbox: "T" = miles, otherwise km. */
void saveMilesFromPortal(const char* checkbox_value);
void saveRunwaysFromPortal(const char* checkbox_value);
void saveAltitudeUnitsFromPortal(const char* checkbox_value);
void saveAltitudeColorsFromPortal(const char* checkbox_value);
void saveSweepFromPortal(const char* checkbox_value);
/** WiFi portal number fields; out-of-range values are clamped, junk is ignored. */
void saveSweepPeriodFromPortal(const char* seconds);
void saveTagLinesFromPortal(const char* callsign_checkbox, const char* type_checkbox,
                            const char* altitude_checkbox);
void saveSweepTrailFromPortal(const char* degrees);
/** Any whole number of degrees; wrapped into 0-359 (e.g. -157 = 203). */
void saveScreenUpBearingFromPortal(const char* degrees);
void formatRing3Label(char* buf, size_t len, float ring3_km, bool use_miles);
void formatCurrentRing3Label(char* buf, size_t len);
/** Reset distance units to km (e.g. with WiFi credential wipe). */
void unitsReset();

}  // namespace ui::radar
