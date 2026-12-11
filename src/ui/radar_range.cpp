#include "ui/radar_range.h"

#include "ui/radar_theme.h"

#include <Preferences.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ui::radar {

namespace {

constexpr char kPrefsNamespace[] = "planeradar";
constexpr char kPrefsRangeKey[] = "rangeIdx";
constexpr char kPrefsMilesKey[] = "useMiles";
constexpr char kPrefsRunwaysKey[] = "showRwys";
constexpr char kPrefsAltMetersKey[] = "altMeters";
constexpr char kPrefsSweepKey[] = "sweep";
constexpr char kPrefsSweepPeriodKey[] = "sweepSec";
constexpr char kPrefsSweepTrailKey[] = "sweepDeg";
constexpr char kPrefsTagCallsignKey[] = "tagCall";
constexpr char kPrefsTagTypeKey[] = "tagType";
constexpr char kPrefsTagAltitudeKey[] = "tagAlt";
constexpr char kPrefsUpBearingKey[] = "upBearing";
constexpr char kPrefsAltColorsKey[] = "altColors";
constexpr uint8_t kDefaultRangeIndex = 1;  // 10 km ring
constexpr float kKmPerMile = 1.609344f;

Preferences s_prefs;
uint8_t s_range_index = kDefaultRangeIndex;
bool s_use_miles = false;
bool s_show_runways = true;
bool s_alt_meters = false;
bool s_sweep = true;
uint8_t s_sweep_period_s = kSweepPeriodDefaultS;
uint8_t s_sweep_trail_deg = kSweepTrailDefaultDeg;
bool s_tag_callsign = true;
bool s_tag_type = true;
bool s_tag_altitude = true;
bool s_alt_colors = false;
uint16_t s_up_bearing_deg = 0;
// Cached for rotateToScreen(), which runs per aircraft and runway end every frame.
float s_up_sin = 0.0f;
float s_up_cos = 1.0f;

void saveRangeIndex() {
  if (!s_prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  s_prefs.putUChar(kPrefsRangeKey, s_range_index);
  s_prefs.end();
}

void saveUseMiles() {
  if (!s_prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  s_prefs.putBool(kPrefsMilesKey, s_use_miles);
  s_prefs.end();
}

void saveShowRunways() {
  if (!s_prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  s_prefs.putBool(kPrefsRunwaysKey, s_show_runways);
  s_prefs.end();
}

void saveAltMeters() {
  if (!s_prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  s_prefs.putBool(kPrefsAltMetersKey, s_alt_meters);
  s_prefs.end();
}

void saveAltColors() {
  if (!s_prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  s_prefs.putBool(kPrefsAltColorsKey, s_alt_colors);
  s_prefs.end();
}

void saveSweep() {
  if (!s_prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  s_prefs.putBool(kPrefsSweepKey, s_sweep);
  s_prefs.end();
}

void saveSweepShape() {
  if (!s_prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  s_prefs.putUChar(kPrefsSweepPeriodKey, s_sweep_period_s);
  s_prefs.putUChar(kPrefsSweepTrailKey, s_sweep_trail_deg);
  s_prefs.end();
}

void saveTagLines() {
  if (!s_prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  s_prefs.putBool(kPrefsTagCallsignKey, s_tag_callsign);
  s_prefs.putBool(kPrefsTagTypeKey, s_tag_type);
  s_prefs.putBool(kPrefsTagAltitudeKey, s_tag_altitude);
  s_prefs.end();
}

void setUpBearing(long degrees) {
  constexpr float kDegToRad = 3.14159265f / 180.0f;
  s_up_bearing_deg = static_cast<uint16_t>(((degrees % 360) + 360) % 360);
  s_up_sin = sinf(static_cast<float>(s_up_bearing_deg) * kDegToRad);
  s_up_cos = cosf(static_cast<float>(s_up_bearing_deg) * kDegToRad);
}

void saveUpBearing() {
  if (!s_prefs.begin(kPrefsNamespace, false)) {
    return;
  }
  s_prefs.putUShort(kPrefsUpBearingKey, s_up_bearing_deg);
  s_prefs.end();
}

uint8_t clampU8(long value, uint8_t lo, uint8_t hi) {
  return static_cast<uint8_t>(value < lo ? lo : (value > hi ? hi : value));
}

/** Parse a whole number from a portal field; false on empty or junk input. */
bool parsePortalInt(const char* text, long* out) {
  if (text == nullptr || text[0] == '\0') {
    return false;
  }
  char* end = nullptr;
  const long value = strtol(text, &end, 10);
  if (end == text || *end != '\0') {
    return false;
  }
  *out = value;
  return true;
}

bool portalCheckboxChecked(const char* value) {
  if (value == nullptr || value[0] == '\0') {
    return false;
  }
  // WiFiManager checkbox submits its value= attribute ("T", or "F" if we prefilled F).
  if ((value[0] == 'T' || value[0] == 't' || value[0] == 'F' || value[0] == 'f') &&
      value[1] == '\0') {
    return true;
  }
  return strcmp(value, "on") == 0;
}

}  // namespace

void rangeInit() {
  if (!s_prefs.begin(kPrefsNamespace, true)) {
    return;
  }
  const uint8_t saved = s_prefs.getUChar(kPrefsRangeKey, kDefaultRangeIndex);
  s_range_index =
      (saved < kRangePresetCount) ? saved : kDefaultRangeIndex;
  s_use_miles = s_prefs.getBool(kPrefsMilesKey, false);
  s_show_runways = s_prefs.getBool(kPrefsRunwaysKey, true);
  s_alt_meters = s_prefs.getBool(kPrefsAltMetersKey, false);
  s_sweep = s_prefs.getBool(kPrefsSweepKey, true);
  s_sweep_period_s =
      clampU8(s_prefs.getUChar(kPrefsSweepPeriodKey, kSweepPeriodDefaultS),
              kSweepPeriodMinS, kSweepPeriodMaxS);
  s_sweep_trail_deg =
      clampU8(s_prefs.getUChar(kPrefsSweepTrailKey, kSweepTrailDefaultDeg),
              kSweepTrailMinDeg, kSweepTrailMaxDeg);
  s_tag_callsign = s_prefs.getBool(kPrefsTagCallsignKey, true);
  s_tag_type = s_prefs.getBool(kPrefsTagTypeKey, true);
  s_tag_altitude = s_prefs.getBool(kPrefsTagAltitudeKey, true);
  setUpBearing(s_prefs.getUShort(kPrefsUpBearingKey, 0));
  s_alt_colors = s_prefs.getBool(kPrefsAltColorsKey, false);
  s_prefs.end();
}

void rangeNext() {
  s_range_index = static_cast<uint8_t>((s_range_index + 1) % kRangePresetCount);
  saveRangeIndex();
}

const RangePreset& rangeCurrent() { return kRangePresets[s_range_index]; }

uint8_t rangeIndex() { return s_range_index; }

float fetchRadiusKm() {
  const float outer_km = rangeCurrent().outer_km;
  const float screen_r_px =
      static_cast<float>(kCenterX - kBeyondRingScreenMarginPx);
  return outer_km * (screen_r_px / static_cast<float>(kGridOuterRadius));
}

bool useMiles() { return s_use_miles; }

bool showRunways() { return s_show_runways; }

bool altitudeMeters() { return s_alt_meters; }

bool altitudeColors() { return s_alt_colors; }

bool sweepEnabled() { return s_sweep; }

unsigned long sweepPeriodMs() { return s_sweep_period_s * 1000UL; }

float sweepTrailDeg() { return static_cast<float>(s_sweep_trail_deg); }

bool tagShowCallsign() { return s_tag_callsign; }

bool tagShowType() { return s_tag_type; }

bool tagShowAltitude() { return s_tag_altitude; }

uint16_t screenUpBearingDeg() { return s_up_bearing_deg; }

void rotateToScreen(float* dx, float* dy) {
  // Turn the map counterclockwise by the bearing, so that bearing ends up on top.
  const float x = *dx;
  const float y = *dy;
  *dx = x * s_up_cos - y * s_up_sin;
  *dy = x * s_up_sin + y * s_up_cos;
}

float trueToScreenDeg(float true_deg) {
  return true_deg - static_cast<float>(s_up_bearing_deg);
}

void saveMilesFromPortal(const char* checkbox_value) {
  s_use_miles = portalCheckboxChecked(checkbox_value);
  saveUseMiles();
  Serial.printf("Distance units: %s\n", s_use_miles ? "miles" : "km");
}

void saveRunwaysFromPortal(const char* checkbox_value) {
  s_show_runways = portalCheckboxChecked(checkbox_value);
  saveShowRunways();
  Serial.printf("Runway overlay: %s\n", s_show_runways ? "on" : "off");
}

void saveAltitudeUnitsFromPortal(const char* checkbox_value) {
  s_alt_meters = portalCheckboxChecked(checkbox_value);
  saveAltMeters();
  Serial.printf("Altitude units: %s\n", s_alt_meters ? "m" : "ft");
}

void saveAltitudeColorsFromPortal(const char* checkbox_value) {
  s_alt_colors = portalCheckboxChecked(checkbox_value);
  saveAltColors();
  Serial.printf("Altitude colours: %s\n", s_alt_colors ? "on" : "off");
}

void saveSweepFromPortal(const char* checkbox_value) {
  s_sweep = portalCheckboxChecked(checkbox_value);
  saveSweep();
  Serial.printf("Radar sweep: %s\n", s_sweep ? "on" : "off");
}

void saveSweepPeriodFromPortal(const char* seconds) {
  long value = 0;
  if (!parsePortalInt(seconds, &value)) {
    return;
  }
  s_sweep_period_s = clampU8(value, kSweepPeriodMinS, kSweepPeriodMaxS);
  saveSweepShape();
  Serial.printf("Sweep period: %u s\n", s_sweep_period_s);
}

void saveSweepTrailFromPortal(const char* degrees) {
  long value = 0;
  if (!parsePortalInt(degrees, &value)) {
    return;
  }
  s_sweep_trail_deg = clampU8(value, kSweepTrailMinDeg, kSweepTrailMaxDeg);
  saveSweepShape();
  Serial.printf("Sweep trail: %u deg\n", s_sweep_trail_deg);
}

void saveTagLinesFromPortal(const char* callsign_checkbox, const char* type_checkbox,
                            const char* altitude_checkbox) {
  s_tag_callsign = portalCheckboxChecked(callsign_checkbox);
  s_tag_type = portalCheckboxChecked(type_checkbox);
  s_tag_altitude = portalCheckboxChecked(altitude_checkbox);
  saveTagLines();
  Serial.printf("Aircraft tags: callsign %s, type %s, altitude %s\n",
                s_tag_callsign ? "on" : "off", s_tag_type ? "on" : "off",
                s_tag_altitude ? "on" : "off");
}

void saveScreenUpBearingFromPortal(const char* degrees) {
  long value = 0;
  if (!parsePortalInt(degrees, &value)) {
    return;
  }
  setUpBearing(value);
  saveUpBearing();
  Serial.printf("Screen top faces: %u deg\n", s_up_bearing_deg);
}

void formatRing3Label(char* buf, size_t len, float ring3_km, bool use_miles) {
  if (use_miles) {
    const int mi = static_cast<int>(lroundf(ring3_km / kKmPerMile));
    snprintf(buf, len, "%dmi", mi);
  } else {
    const int km = static_cast<int>(lroundf(ring3_km));
    snprintf(buf, len, "%dkm", km);
  }
}

void formatCurrentRing3Label(char* buf, size_t len) {
  formatRing3Label(buf, len, rangeCurrent().ring3_km, s_use_miles);
}

void unitsReset() {
  s_use_miles = false;
  s_show_runways = true;
  s_alt_meters = false;
  s_sweep = true;
  s_sweep_period_s = kSweepPeriodDefaultS;
  s_sweep_trail_deg = kSweepTrailDefaultDeg;
  s_tag_callsign = true;
  s_tag_type = true;
  s_tag_altitude = true;
  setUpBearing(0);
  s_alt_colors = false;
  if (s_prefs.begin(kPrefsNamespace, false)) {
    s_prefs.remove(kPrefsMilesKey);
    s_prefs.remove(kPrefsRunwaysKey);
    s_prefs.remove(kPrefsAltMetersKey);
    s_prefs.remove(kPrefsSweepKey);
    s_prefs.remove(kPrefsSweepPeriodKey);
    s_prefs.remove(kPrefsSweepTrailKey);
    s_prefs.remove(kPrefsTagCallsignKey);
    s_prefs.remove(kPrefsTagTypeKey);
    s_prefs.remove(kPrefsTagAltitudeKey);
    s_prefs.remove(kPrefsUpBearingKey);
    s_prefs.remove(kPrefsAltColorsKey);
    s_prefs.end();
  }
}

}  // namespace ui::radar
