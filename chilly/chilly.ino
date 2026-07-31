/*
 * Chilly Storm Indicator - Waveshare ESP32-S3-Matrix Board
 *
 * For Chilly the Penguin - A severe weather storm indicator
 *
 * This program fetches weather alert data from OpenWeatherMap One Call API 3.0
 * and displays colors on the LED matrix based on active weather alert severity:
 * - Green: No threat (no active alerts)
 * - Yellow: Moderate severity (winter storm predicted)
 * - Red: Severe severity (currently in severe weather event)
 * - Blue: Extreme severity (really bad emergency weather)
 *
 * Hardware: Waveshare ESP32-S3-Matrix
 * Matrix: 8x8 WS2812B RGB LED matrix (64 pixels total)
 * Reference: https://www.waveshare.com/wiki/ESP32-S3-Matrix
 *
 * Libraries Required:
 * - WiFi (built-in ESP32)
 * - HTTPClient (built-in ESP32)
 * - ArduinoJson by Benoit Blanchon (install via Library Manager)
 * - Adafruit NeoPixel by Adafruit (install via Library Manager)
 *
 * Copyright (c) 2025 Chris Krueger
 * Licensed under the MIT License - see LICENSE file for details
 */

// ============================================================================
// LIBRARY INCLUDES
// ============================================================================
#include <WiFi.h>                    // ESP32 WiFi functionality
#include <WiFiClientSecure.h>        // Secure WiFi client for HTTPS
#include <HTTPClient.h>              // HTTP client for API requests
#include <ArduinoJson.h>             // JSON parsing library
#include <Adafruit_NeoPixel.h>       // NeoPixel library for WS2812B LEDs
#include <WebServer.h>               // Web server for WiFi provisioning
#include <DNSServer.h>               // DNS server for captive portal
#include <Preferences.h>             // Non-volatile storage for credentials
#include <time.h>                    // Time functions for NTP/scheduled updates

// ============================================================================
// WAVESHARE ESP32-S3-MATRIX HARDWARE CONFIGURATION
// ============================================================================
// Waveshare ESP32-S3-Matrix uses GPIO14 for LED data
#define MATRIX_PIN      14           // GPIO14 = LED data pin (confirmed working)
#define MATRIX_WIDTH    8            // 8 columns
#define MATRIX_HEIGHT   8            // 8 rows
#define NUM_LEDS        (MATRIX_WIDTH * MATRIX_HEIGHT)  // 64 LEDs total

// ============================================================================
// 🐧 CHILLY SETUP - WiFi Provisioning Mode
// ============================================================================
//
// FIRST TIME SETUP:
// Chilly will automatically enter setup mode if no WiFi is configured.
//
// TO RECONFIGURE WiFi:
// 1. Plug in Chilly and wait for the matrix to initialize
// 2. When you see "Press and HOLD the BOOT button within 5 seconds" in serial
//    (or when the matrix flashes purple), press and HOLD the BOOT button
// 3. Keep holding for about 1 second until Chilly enters setup mode
// 4. The matrix will glow PURPLE and create WiFi network "Tiny-Chilly-Setup"
// 5. Connect your phone/computer to "Tiny-Chilly-Setup" (password: snowflake)
// 6. A setup page will appear (or go to http://192.168.4.1)
// 7. Enter your WiFi name, password, location, and OpenWeatherMap API key
// 8. Click Save & Connect - Chilly will reboot and connect to your WiFi!
//
// FACTORY RESET:
// In the setup page, scroll down and click "Factory Reset" to erase all settings.
//
// LOCATION FORMAT:
// - ZIP code: "60004" (assumes US)
// - City format: "Chicago,US" or "London,UK" or "Tokyo,JP"
//
// ============================================================================

// ----------------------------------------------------------------------------
// SETUP MODE CONFIGURATION (optional - defaults work fine)
// ----------------------------------------------------------------------------
const char* apSSID = "Tiny-Chilly-Setup";  // WiFi network name in setup mode
const char* apPassword = "snowflake";      // Password for setup network (min 8 chars)
const int setupButtonPin = 0;              // GPIO0 = Boot button on Waveshare ESP32-S3-Matrix
const uint8_t setupModeColor[3] = {150, 0, 255};  // Purple glow during setup

// ----------------------------------------------------------------------------
// DEFAULT VALUES (used if nothing is configured yet)
// ----------------------------------------------------------------------------
// These are fallback defaults - real values come from WiFi provisioning
const char* defaultUnits = "imperial";     // "metric" (Celsius/mm) or "imperial" (Fahrenheit/inches)

// ----------------------------------------------------------------------------
// API KEY
// ----------------------------------------------------------------------------
// No default API key is provided. Each user must enter their own OpenWeatherMap
// API key during setup. Get a free key at: https://openweathermap.org/api
// (Requires signing up and subscribing to One Call API 3.0 - free tier available)
const char* defaultApiKey = "";  // No default - user must enter their own during setup

// Update settings
const int httpTimeout = 10000;                // API timeout (10 seconds)
const int jsonBufferSize = 16384;             // Memory for weather data

// Scheduled update times (every 30 minutes at :00 and :30 past each hour)
// Chilly will update at: 12:00, 12:30, 1:00, 1:30, 2:00, 2:30, etc.
const unsigned long updateInterval = 1800000;  // Fallback interval if NTP not synced (30 min)
const char* ntpServer = "pool.ntp.org";        // NTP server for time sync
long timezoneOffset_sec = 0;                   // Timezone offset from API (auto-detected from location)
bool timezoneConfigured = false;               // Track if timezone has been set from API

// ----------------------------------------------------------------------------
// FIRMWARE VERSION
// ----------------------------------------------------------------------------
const char* firmwareVersion = "3.1.0";

// ----------------------------------------------------------------------------
// MATRIX BRIGHTNESS
// ----------------------------------------------------------------------------
// 0-255 scale. WARNING: High brightness causes rapid heating on Waveshare board!
// Keep it low (50 or less recommended) to prevent damage.
const uint8_t matrixBrightness = 30;  // ~12% brightness - safe for continuous use

// ----------------------------------------------------------------------------
// STORM INDICATOR COLORS
// ----------------------------------------------------------------------------
// RGB values: {Red, Green, Blue} each 0-255
// These colors indicate storm severity levels from weather alerts

const uint8_t colorNoThreat[3] = {0, 255, 0};           // Green - No threat
const uint8_t colorWinterStorm[3] = {255, 255, 0};      // Yellow - Winter storm predicted
const uint8_t colorSevereWeather[3] = {255, 0, 0};      // Red - Currently in severe weather
const uint8_t colorEmergency[3] = {0, 0, 255};          // Blue - Really bad emergency weather

// ----------------------------------------------------------------------------
// WIFI TIMING (optional)
// ----------------------------------------------------------------------------
const int wifiMaxAttempts = 20;              // How many times to try connecting (10 sec total)
const int wifiReconnectDelay = 5000;         // Delay before reconnect attempt (5 seconds)

// ----------------------------------------------------------------------------
// SERIAL MONITOR (optional)
// ----------------------------------------------------------------------------
const unsigned long serialBaudRate = 115200;  // For debugging - leave as-is

// ============================================================================
// LED COLOR REFERENCE
// ============================================================================
//
// NORMAL OPERATION (solid colors):
// 🟢 GREEN  = No threat - no active weather alerts, no snow
// 🟡 YELLOW = Snow predicted - winter storm coming in next 12 hours
// 🔴 RED    = Currently snowing - snow is falling right now
// 🔵 BLUE   = Emergency - extreme weather alerts (tornado, blizzard, etc.)
//
// Priority order:
// 1. Currently snowing (RED) - highest priority
// 2. Snow predicted (YELLOW) - if not currently snowing
// 3. Weather alerts (BLUE for Extreme, RED for Severe, YELLOW for Moderate)
// 4. No threat (GREEN) - default when nothing else applies
//
// SETUP MODE:
// 🟣 PURPLE (pulsing) = WiFi setup mode - connect to "Tiny-Chilly-Setup"
// 🟣 PURPLE (flash)   = Waiting for BOOT button press (5 second window)
//
// ERROR CODES (blinking patterns):
// Count the blinks and note the color to identify the problem:
//
// 🔴 RED BLINKS - WiFi Problems
//    1 blink  = Cannot connect to WiFi (check SSID/password)
//    2 blinks = WiFi was connected but lost connection
//
// 🟠 ORANGE BLINKS - API/Network Problems
//    1 blink  = Network request failed (internet down? timeout?)
//    2 blinks = Bad API key (check your OpenWeatherMap key)
//    3 blinks = Location not found (check ZIP code or city format)
//    4 blinks = Rate limited (too many requests, wait an hour)
//    5 blinks = Other server error (try again later)
//
// 🟡 YELLOW BLINKS - Data Problems
//    1 blink  = Failed to parse weather data (API changed?)
//
// After showing the error code, Chilly will show a solid color and retry
// on the next update cycle (every 30 minutes).
// ============================================================================

// Error code colors (RGB)
const uint8_t errorWifiColor[3] = {255, 0, 0};         // Red - WiFi issues
const uint8_t errorApiColor[3] = {255, 100, 0};        // Orange - API issues
const uint8_t errorParseColor[3] = {255, 200, 0};      // Yellow - Parse issues
const uint8_t errorHardwareColor[3] = {150, 0, 255};   // Purple - Hardware issues

// Error blink timing
const int errorBlinkOnTime = 300;    // How long LED is ON during blink (ms)
const int errorBlinkOffTime = 300;   // How long LED is OFF between blinks (ms)
const int errorBlinkPause = 1500;    // Pause after blink pattern before repeat (ms)
const int errorRepeatCount = 3;      // How many times to repeat the pattern

// ============================================================================
// END OF USER CONFIGURATION
// ============================================================================
//
// ⚠️  ⚠️  ⚠️  DO NOT EDIT ANYTHING BELOW THIS LINE  ⚠️  ⚠️  ⚠️
//
// All settings are above. The code below is the program logic.
// Only edit below if you know what you're doing!
// ============================================================================

// ============================================================================
// WIFI PROVISIONING - Global Variables
// ============================================================================

// Web server and DNS for captive portal
WebServer server(80);
DNSServer dnsServer;
Preferences preferences;

// Stored credentials (loaded from flash memory)
String storedSSID = "";
String storedPassword = "";
String storedApiKey = "";
String storedCity = "";
String storedUnits = "";

// Weather API URLs (built dynamically from stored settings)
String weatherURL = "";           // One Call API 3.0 URL
String geocodeURL = "";            // Geocoding API URL to get lat/lon from city name
float latitude = 0.0;              // Latitude from geocoding
float longitude = 0.0;             // Longitude from geocoding
bool coordinatesLoaded = false;    // Flag to track if we have coordinates

// Flag to track if we're in setup mode
bool inSetupMode = false;

// ============================================================================
// SETUP MODE HTML PAGE
// ============================================================================
// This page is served when Chilly is in WiFi provisioning mode
// Clean, mobile-friendly design that works on phones
const char setupPageHTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Tiny Chilly Setup</title>
  <style>
    * { box-sizing: border-box; font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif; }
    body {
      margin: 0; padding: 20px;
      background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
      min-height: 100vh;
    }
    .container {
      max-width: 400px; margin: 0 auto;
      background: white; border-radius: 16px;
      padding: 30px; box-shadow: 0 10px 40px rgba(0,0,0,0.3);
    }
    h1 {
      text-align: center; color: #333; margin: 0 0 10px 0;
      font-size: 28px;
    }
    .penguin { text-align: center; font-size: 60px; margin-bottom: 10px; }
    .subtitle { text-align: center; color: #666; margin-bottom: 25px; font-size: 14px; }
    label { display: block; margin-bottom: 5px; color: #333; font-weight: 500; font-size: 14px; }
    input, select {
      width: 100%; padding: 12px; margin-bottom: 15px;
      border: 2px solid #e0e0e0; border-radius: 8px;
      font-size: 16px; transition: border-color 0.2s;
    }
    input:focus, select:focus { border-color: #667eea; outline: none; }
    button {
      width: 100%; padding: 14px;
      background: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
      color: white; border: none; border-radius: 8px;
      font-size: 16px; font-weight: 600; cursor: pointer;
      transition: transform 0.1s, box-shadow 0.2s;
    }
    button:hover { transform: translateY(-1px); box-shadow: 0 4px 12px rgba(102,126,234,0.4); }
    button:active { transform: translateY(0); }
    button.secondary {
      background: #f0f0f0;
      color: #666;
      margin-top: 5px;
      padding: 10px;
      font-size: 14px;
    }
    button.secondary:hover {
      background: #e0e0e0;
      box-shadow: none;
    }
    .help { font-size: 12px; color: #888; margin-top: -10px; margin-bottom: 15px; }
    .warning { font-size: 12px; color: #d9534f; margin-top: -10px; margin-bottom: 15px; font-weight: 500; }
    .info-box {
      background: #f8f9fa;
      border-left: 3px solid #667eea;
      padding: 12px;
      margin-bottom: 15px;
      border-radius: 4px;
      font-size: 13px;
      line-height: 1.6;
    }
    .info-box a { color: #667eea; text-decoration: none; }
    .info-box a:hover { text-decoration: underline; }
    .section { margin-top: 20px; padding-top: 20px; border-top: 1px solid #eee; }
    .section-title { font-size: 12px; color: #888; text-transform: uppercase; letter-spacing: 1px; margin-bottom: 15px; }
    .accordion { margin-top: 20px; }
    .accordion-header {
      display: flex;
      justify-content: space-between;
      align-items: center;
      padding: 12px 0;
      cursor: pointer;
      user-select: none;
      border-top: 1px solid #eee;
      transition: color 0.2s;
    }
    .accordion-header:hover {
      color: #667eea;
    }
    .accordion-title {
      font-size: 12px;
      color: #888;
      text-transform: uppercase;
      letter-spacing: 1px;
      margin: 0;
    }
    .accordion-icon {
      transition: transform 0.3s ease;
      font-size: 14px;
      color: #888;
    }
    .accordion-header.active .accordion-icon {
      transform: rotate(180deg);
    }
    .accordion-content {
      max-height: 0;
      overflow: hidden;
      transition: max-height 0.3s ease;
    }
    .accordion-content.active {
      max-height: 1000px;
    }
    .accordion-inner {
      padding-top: 15px;
    }
    .modal-overlay {
      display: none;
      position: fixed;
      top: 0; left: 0; right: 0; bottom: 0;
      background: rgba(0,0,0,0.7);
      z-index: 1000;
      align-items: center;
      justify-content: center;
    }
    .modal-overlay.active {
      display: flex;
    }
    .modal {
      background: white;
      border-radius: 16px;
      padding: 30px;
      max-width: 350px;
      margin: 20px;
      box-shadow: 0 10px 40px rgba(0,0,0,0.5);
      animation: modalSlideIn 0.3s ease;
    }
    @keyframes modalSlideIn {
      from { transform: translateY(-20px); opacity: 0; }
      to { transform: translateY(0); opacity: 1; }
    }
    .modal-icon { font-size: 48px; text-align: center; margin-bottom: 15px; }
    .modal h2 { margin: 0 0 15px 0; color: #d9534f; text-align: center; }
    .modal p { color: #666; line-height: 1.6; margin-bottom: 10px; }
    .modal-warning {
      background: #fff3cd;
      border: 2px solid #ffc107;
      border-radius: 8px;
      padding: 12px;
      margin: 15px 0;
      color: #856404;
      font-weight: 500;
    }
    .modal-buttons {
      display: flex;
      gap: 10px;
      margin-top: 20px;
    }
    .modal-button {
      flex: 1;
      padding: 12px;
      border: none;
      border-radius: 8px;
      font-size: 16px;
      font-weight: 600;
      cursor: pointer;
      transition: transform 0.1s;
    }
    .modal-button:active { transform: scale(0.98); }
    .modal-button.cancel {
      background: #f0f0f0;
      color: #666;
    }
    .modal-button.cancel:hover {
      background: #e0e0e0;
    }
    .modal-button.confirm {
      background: #d9534f;
      color: white;
    }
    .modal-button.confirm:hover {
      background: #c9302c;
    }
  </style>
</head>
<body>
  <div class="container">
    <div class="penguin">🐧</div>
    <h1>Tiny Chilly Setup</h1>
    <p class="subtitle">Configure your storm indicator penguin</p>

    <form action="/save" method="POST">
      <div class="section-title">WiFi Connection</div>
      <label>WiFi Network Name</label>
      <input type="text" name="ssid" placeholder="Your WiFi name" required>

      <label>WiFi Password</label>
      <input type="password" name="password" placeholder="Your WiFi password">

      <div class="section">
        <div class="section-title">Weather Settings</div>
        <label>Location</label>
        <input type="text" name="city" placeholder="60004 or Chicago,US" required>
        <p class="help">Enter ZIP code (e.g., 60004) or City,Country (e.g., Chicago,US or London,UK)</p>

        <label>OpenWeatherMap API Key</label>
        <input type="text" name="apikey" id="apikey" placeholder="Paste your API key here" required>
        <div class="info-box">
          <strong>Need an API key?</strong><br>
          1. Visit <a href="https://openweathermap.org/api" target="_blank">openweathermap.org/api</a><br>
          2. Sign up for a free account<br>
          3. Subscribe to <strong>One Call API 3.0</strong> (free tier available)<br>
          4. Copy your API key from the dashboard and paste it above
        </div>

        <!-- Units hidden but kept for future use and backward compatibility -->
        <select name="units" style="display: none;">
          <option value="imperial" selected>Imperial</option>
          <option value="metric">Metric</option>
        </select>
      </div>

      <button type="submit">Save & Connect</button>
    </form>

    <div class="accordion" style="margin-top: 30px;">
      <div class="accordion-header" onclick="toggleAccordion('advanced')">
        <div class="accordion-title">Advanced Settings</div>
        <div class="accordion-icon" id="advancedIcon">▼</div>
      </div>
      <div class="accordion-content" id="advancedContent">
        <div class="accordion-inner">
          <div style="padding-top: 10px;">
            <div class="section-title">Factory Reset</div>
            <p class="warning">⚠️ This will erase all saved settings!</p>
            <p class="help" style="margin-top: 0;">Clears WiFi credentials, location, API key, and all other settings. Chilly will restart in setup mode.</p>
            <button type="button" class="secondary" style="background: #d9534f; color: white;" onclick="showFactoryResetConfirm()">Factory Reset</button>
          </div>
        </div>
      </div>
    </div>
  </div>

  <!-- Factory Reset Confirmation Modal -->
  <div class="modal-overlay" id="resetModal">
    <div class="modal">
      <div class="modal-icon">⚠️</div>
      <h2>Factory Reset</h2>
      <p><strong>Are you absolutely sure?</strong></p>
      <div class="modal-warning">
        ⚠️ <strong>FINAL WARNING:</strong> This action cannot be undone!
      </div>
      <p>This will permanently erase:</p>
      <ul style="color: #666; margin: 10px 0;">
        <li>WiFi network credentials</li>
        <li>Location settings</li>
        <li>API key</li>
        <li>All other saved preferences</li>
      </ul>
      <p>Chilly will restart and return to setup mode.</p>
      <div class="modal-buttons">
        <button class="modal-button cancel" onclick="closeResetModal()">Cancel</button>
        <button class="modal-button confirm" onclick="confirmFactoryReset()">Yes, Reset Now</button>
      </div>
    </div>
  </div>
  <script>
    function toggleAccordion(section) {
      const content = document.getElementById(section + 'Content');
      const icon = document.getElementById(section + 'Icon');
      content.classList.toggle('active');
      icon.style.transform = content.classList.contains('active') ? 'rotate(180deg)' : 'rotate(0deg)';
    }

    function showFactoryResetConfirm() {
      document.getElementById('resetModal').classList.add('active');
    }

    function closeResetModal() {
      document.getElementById('resetModal').classList.remove('active');
    }

    function confirmFactoryReset() {
      window.location.href = '/factory-reset';
    }

    // Close modal when clicking outside of it
    document.getElementById('resetModal').addEventListener('click', function(e) {
      if (e.target === this) {
        closeResetModal();
      }
    });
  </script>
</body>
</html>
)rawliteral";

// Success page shown after saving
const char successPageHTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Tiny Chilly - Saved!</title>
  <style>
    * { box-sizing: border-box; font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif; }
    body {
      margin: 0; padding: 20px;
      background: linear-gradient(135deg, #11998e 0%, #38ef7d 100%);
      min-height: 100vh; display: flex; align-items: center; justify-content: center;
    }
    .container {
      max-width: 400px; text-align: center;
      background: white; border-radius: 16px;
      padding: 40px; box-shadow: 0 10px 40px rgba(0,0,0,0.3);
    }
    .checkmark { font-size: 60px; margin-bottom: 20px; }
    h1 { color: #333; margin: 0 0 15px 0; }
    p { color: #666; line-height: 1.6; }
  </style>
</head>
<body>
  <div class="container">
    <div class="checkmark">✅</div>
    <h1>Settings Saved!</h1>
    <p>Tiny Chilly is rebooting and will connect to your WiFi network.
    The LED matrix will display colors based on active weather alerts:
    Green (no threat), Yellow (winter storm), Red (severe), or Blue (emergency).</p>
    <p><strong>You can close this page.</strong></p>
  </div>
</body>
</html>
)rawliteral";

// Factory reset confirmation page
const char resetPageHTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Tiny Chilly - Factory Reset</title>
  <style>
    * { box-sizing: border-box; font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif; }
    body {
      margin: 0; padding: 20px;
      background: linear-gradient(135deg, #d9534f 0%, #c9302c 100%);
      min-height: 100vh; display: flex; align-items: center; justify-content: center;
    }
    .container {
      max-width: 400px; text-align: center;
      background: white; border-radius: 16px;
      padding: 40px; box-shadow: 0 10px 40px rgba(0,0,0,0.3);
    }
    .icon { font-size: 60px; margin-bottom: 20px; }
    h1 { color: #333; margin: 0 0 15px 0; }
    p { color: #666; line-height: 1.6; }
  </style>
</head>
<body>
  <div class="container">
    <div class="icon">🔄</div>
    <h1>Factory Reset Complete</h1>
    <p>All settings have been erased. Tiny Chilly is restarting in setup mode.</p>
    <p>Connect to <strong>Tiny-Chilly-Setup</strong> WiFi to reconfigure.</p>
  </div>
</body>
</html>
)rawliteral";

// ============================================================================
// HARDWARE OBJECTS AND STATE VARIABLES
// ============================================================================

// Matrix object - NeoPixel for Waveshare ESP32-S3-Matrix (8x8 WS2812B)
// Parameters: number of LEDs, pin, LED type
// Waveshare uses RGB color order (not GRB like most NeoPixels)
Adafruit_NeoPixel matrix(NUM_LEDS, MATRIX_PIN, NEO_RGB + NEO_KHZ800);

// Flag to track if matrix initialization was successful
// Prevents color updates if matrix failed to initialize
bool matrix_ok = false;

// Track last weather update time (milliseconds since boot) - fallback if NTP unavailable
unsigned long lastUpdate = 0;

// Track last scheduled update time (to avoid duplicate updates)
int lastScheduledMinute = -1;  // -1 means not set yet

// ============================================================================
// ERROR CODE ENUMERATION
// ============================================================================
// These codes are used internally to trigger the correct blink pattern
enum ErrorCode {
  ERROR_NONE = 0,

  // WiFi errors (Red)
  ERROR_WIFI_CONNECT = 1,      // Can't connect to any WiFi network
  ERROR_WIFI_LOST = 2,         // Lost WiFi connection

  // API errors (Orange)
  ERROR_HTTP_FAILED = 10,      // HTTP request failed (network error)
  ERROR_HTTP_UNAUTHORIZED = 11, // 401 - Bad API key
  ERROR_HTTP_NOT_FOUND = 12,   // 404 - City not found
  ERROR_HTTP_RATE_LIMIT = 13,  // 429 - Rate limited
  ERROR_HTTP_OTHER = 14,       // Other HTTP error

  // Parse errors (Yellow)
  ERROR_JSON_PARSE = 20,       // JSON parsing failed

  // Hardware errors (Purple)
  ERROR_MATRIX_INIT = 30       // Matrix initialization failed
};

// ============================================================================
// FORWARD DECLARATIONS
// ============================================================================
// Function prototypes to allow functions to call each other in any order
void setMatrixColorDirect(uint8_t r, uint8_t g, uint8_t b);
void setMatrixColor(uint8_t r, uint8_t g, uint8_t b);
void setColorFromSeverity(String severity);
void checkWeather();
bool geocodeCity();
String getTimestamp();
void configTimeSync(long offset_sec = 0);
bool isTimeToUpdate();

// ============================================================================
// BLINK ERROR CODE FUNCTION - Visual error reporting without serial monitor
// ============================================================================
// Blinks the matrix in a specific color and pattern to indicate errors
// This allows users to troubleshoot without access to the serial monitor
//
// Parameters:
//   code - The ErrorCode enum value indicating what went wrong
// ============================================================================
void blinkErrorCode(ErrorCode code) {
  // Safety check
  if (!matrix_ok && code != ERROR_MATRIX_INIT) {
    Serial.println("Cannot display error code - matrix not initialized");
    return;
  }

  // Determine color and blink count based on error code
  uint8_t r, g, b;
  int blinkCount;

  switch (code) {
    // WiFi errors - RED
    case ERROR_WIFI_CONNECT:
      r = errorWifiColor[0]; g = errorWifiColor[1]; b = errorWifiColor[2];
      blinkCount = 1;
      Serial.println("Error Code: RED x1 - WiFi connection failed");
      break;
    case ERROR_WIFI_LOST:
      r = errorWifiColor[0]; g = errorWifiColor[1]; b = errorWifiColor[2];
      blinkCount = 2;
      Serial.println("Error Code: RED x2 - WiFi connection lost");
      break;

    // API errors - ORANGE
    case ERROR_HTTP_FAILED:
      r = errorApiColor[0]; g = errorApiColor[1]; b = errorApiColor[2];
      blinkCount = 1;
      Serial.println("Error Code: ORANGE x1 - HTTP request failed");
      break;
    case ERROR_HTTP_UNAUTHORIZED:
      r = errorApiColor[0]; g = errorApiColor[1]; b = errorApiColor[2];
      blinkCount = 2;
      Serial.println("Error Code: ORANGE x2 - Bad API key (401)");
      break;
    case ERROR_HTTP_NOT_FOUND:
      r = errorApiColor[0]; g = errorApiColor[1]; b = errorApiColor[2];
      blinkCount = 3;
      Serial.println("Error Code: ORANGE x3 - City not found (404)");
      break;
    case ERROR_HTTP_RATE_LIMIT:
      r = errorApiColor[0]; g = errorApiColor[1]; b = errorApiColor[2];
      blinkCount = 4;
      Serial.println("Error Code: ORANGE x4 - Rate limited (429)");
      break;
    case ERROR_HTTP_OTHER:
      r = errorApiColor[0]; g = errorApiColor[1]; b = errorApiColor[2];
      blinkCount = 5;
      Serial.println("Error Code: ORANGE x5 - Other HTTP error");
      break;

    // Parse errors - YELLOW
    case ERROR_JSON_PARSE:
      r = errorParseColor[0]; g = errorParseColor[1]; b = errorParseColor[2];
      blinkCount = 1;
      Serial.println("Error Code: YELLOW x1 - JSON parse error");
      break;

    // Hardware errors - PURPLE (solid, not blinking)
    case ERROR_MATRIX_INIT:
      // Can't show this on matrix since matrix is broken!
      Serial.println("Error Code: PURPLE - Matrix hardware error");
      return;

    default:
      return;
  }

  // Perform the blink pattern
  for (int repeat = 0; repeat < errorRepeatCount; repeat++) {
    for (int i = 0; i < blinkCount; i++) {
      // Turn ON
      setMatrixColorDirect(r, g, b);
      delay(errorBlinkOnTime);

      // Turn OFF
      setMatrixColorDirect(0, 0, 0);
      delay(errorBlinkOffTime);
    }
    // Pause between pattern repeats
    delay(errorBlinkPause);
  }
}

// ============================================================================
// SET MATRIX COLOR DIRECT - Low-level color set (no logging)
// ============================================================================
// Same as setMatrixColor but without serial output
// Used by error blinking to avoid spamming the serial monitor
// ============================================================================
void setMatrixColorDirect(uint8_t r, uint8_t g, uint8_t b) {
  if (!matrix_ok) return;

  // Set all LEDs to the same color using NeoPixel
  uint32_t color = matrix.Color(r, g, b);
  matrix.fill(color, 0, NUM_LEDS);
  matrix.show();
}

// ============================================================================
// WIFI PROVISIONING FUNCTIONS
// ============================================================================

// ----------------------------------------------------------------------------
// Load saved credentials from flash memory
// ----------------------------------------------------------------------------
bool loadCredentials() {
  preferences.begin("chilly", true);  // Read-only mode

  storedSSID = preferences.getString("ssid", "");
  storedPassword = preferences.getString("password", "");
  storedCity = preferences.getString("city", "");
  storedUnits = preferences.getString("units", defaultUnits);
  storedApiKey = preferences.getString("apikey", "");

  preferences.end();

  // Check if we have the minimum required settings
  bool hasCredentials = (storedSSID.length() > 0 && storedCity.length() > 0 && storedApiKey.length() > 0);

  if (hasCredentials) {
    Serial.println("Loaded saved credentials:");
    Serial.printf("  SSID: %s\n", storedSSID.c_str());
    Serial.printf("  City: %s\n", storedCity.c_str());
    Serial.printf("  Units: %s\n", storedUnits.c_str());
    Serial.println("  API Key: [set]");
  } else {
    if (storedApiKey.length() == 0) {
      Serial.println("No API key configured - setup required");
    } else {
      Serial.println("No saved credentials found - setup required");
    }
  }

  return hasCredentials;
}

// ----------------------------------------------------------------------------
// Save credentials to flash memory
// ----------------------------------------------------------------------------
void saveCredentials(String ssid, String password, String apikey, String city, String units) {
  preferences.begin("chilly", false);  // Read-write mode

  preferences.putString("ssid", ssid);
  preferences.putString("password", password);
  preferences.putString("apikey", apikey);
  preferences.putString("city", city);
  preferences.putString("units", units);

  preferences.end();

  Serial.println("Credentials saved to flash memory");
}

// ----------------------------------------------------------------------------
// Check if Boot button is pressed (for entering setup mode)
// Gives user 5 seconds after boot to press and hold the button
// ----------------------------------------------------------------------------
bool isSetupButtonHeld() {
  pinMode(setupButtonPin, INPUT_PULLUP);
  delay(100);  // Let pin settle

  Serial.println();
  Serial.println(">>> Press and HOLD the BOOT button within 5 seconds to enter WiFi setup <<<");
  Serial.flush();

  // Check for button press over 5 seconds with dramatic pulsing countdown
  unsigned long startTime = millis();
  int holdCount = 0;
  int lastSecond = -1;

  while (millis() - startTime < 5000) {
    // Check button state
    if (digitalRead(setupButtonPin) == LOW) {
      holdCount++;
      // If held for 500ms (10 checks at 50ms), enter setup
      if (holdCount >= 10) {
        Serial.println();
        Serial.println(">>> BOOT button held - entering setup mode! <<<");
        // Triple flash to confirm
        if (matrix_ok) {
          for (int i = 0; i < 3; i++) {
            setMatrixColorDirect(255, 100, 255);
            delay(150);
            setMatrixColorDirect(0, 0, 0);
            delay(150);
          }
        }
        return true;
      }
    } else {
      holdCount = 0;  // Reset if button released
    }

    // Animated countdown display
    int elapsed = millis() - startTime;
    int remaining = 5 - (elapsed / 1000);

    // Print countdown to serial once per second
    if (remaining != lastSecond) {
      Serial.printf("%d seconds remaining...\n", remaining);
      Serial.flush();
      lastSecond = remaining;
    }

    // Smooth pulsing fade - faster as countdown progresses
    if (matrix_ok) {
      float progress = (float)elapsed / 5000.0;  // 0.0 to 1.0

      float pulseSpeed = 0.003 + (progress * 0.012);
      float wave = sin(elapsed * pulseSpeed);

      int minBrightness = 80 + (int)(progress * 40);
      int maxBrightness = 200 + (int)(progress * 55);
      int brightness = (int)(minBrightness + (wave + 1.0) / 2.0 * (maxBrightness - minBrightness));

      uint8_t r = (setupModeColor[0] * brightness) / 255;
      uint8_t g = (setupModeColor[1] * brightness) / 255;
      uint8_t b = (setupModeColor[2] * brightness) / 255;
      setMatrixColorDirect(r, g, b);
    }

    delay(30);  // Smoother animation
  }

  Serial.println();
  Serial.println("No button press detected - continuing normal boot");

  // Quick fade out
  if (matrix_ok) {
    for (int fade = 255; fade >= 0; fade -= 50) {
      uint8_t r = (setupModeColor[0] * fade) / 255;
      uint8_t g = (setupModeColor[1] * fade) / 255;
      uint8_t b = (setupModeColor[2] * fade) / 255;
      setMatrixColorDirect(r, g, b);
      delay(50);
    }
    setMatrixColorDirect(0, 0, 0);
  }

  return false;
}

// ----------------------------------------------------------------------------
// Web server handler - Serve the setup page with current values pre-filled
// ----------------------------------------------------------------------------
void handleRoot() {
  // Load current credentials to display in form
  Preferences tempPrefs;
  tempPrefs.begin("chilly", true);  // Read-only

  String currentSSID = tempPrefs.getString("ssid", "");
  String currentCity = tempPrefs.getString("city", "");
  String currentUnits = tempPrefs.getString("units", defaultUnits);

  tempPrefs.end();

  // Escape HTML special characters for security
  currentSSID.replace("&", "&amp;");
  currentSSID.replace("<", "&lt;");
  currentSSID.replace(">", "&gt;");
  currentSSID.replace("\"", "&quot;");

  currentCity.replace("&", "&amp;");
  currentCity.replace("<", "&lt;");
  currentCity.replace(">", "&gt;");
  currentCity.replace("\"", "&quot;");

  // Build HTML with current values
  String html = String(setupPageHTML);

  // Replace placeholders with current values
  if (currentSSID.length() > 0) {
    html.replace("placeholder=\"Your WiFi name\"", "value=\"" + currentSSID + "\" placeholder=\"Currently: " + currentSSID + "\"");
  }

  if (currentCity.length() > 0) {
    html.replace("placeholder=\"60004 or Chicago,US\"", "value=\"" + currentCity + "\" placeholder=\"Currently: " + currentCity + "\"");
  }

  // Set units dropdown to current selection
  if (currentUnits == "metric") {
    html.replace("<option value=\"imperial\">Imperial", "<option value=\"imperial\">Imperial");
    html.replace("<option value=\"metric\">Metric", "<option value=\"metric\" selected>Metric");
  } else {
    html.replace("<option value=\"imperial\">Imperial", "<option value=\"imperial\" selected>Imperial");
    html.replace("<option value=\"metric\">Metric", "<option value=\"metric\">Metric");
  }

  // Add info box showing current settings if they exist
  if (currentSSID.length() > 0 || currentCity.length() > 0) {
    String currentSettingsBox = "<div class=\"info-box\" style=\"background: #e7f3ff; border-left-color: #2196F3;\">";
    currentSettingsBox += "<strong>📋 Current Settings:</strong><br>";
    if (currentSSID.length() > 0) {
      currentSettingsBox += "WiFi: <strong>";
      currentSettingsBox += currentSSID;
      currentSettingsBox += "</strong><br>";
    }
    if (currentCity.length() > 0) {
      currentSettingsBox += "Location: <strong>";
      currentSettingsBox += currentCity;
      currentSettingsBox += "</strong>";
    }
    currentSettingsBox += "</div>";

    // Insert after subtitle, before form
    String replacement = "<p class=\"subtitle\">Configure your storm indicator penguin</p>";
    replacement += currentSettingsBox;
    html.replace("<p class=\"subtitle\">Configure your storm indicator penguin</p>", replacement);
  }

  server.send(200, "text/html", html);
}

// ----------------------------------------------------------------------------
// Web server handler - Save credentials and reboot
// ----------------------------------------------------------------------------
void handleSave() {
  // Get form values
  String ssid = server.arg("ssid");
  String password = server.arg("password");
  String apikey = server.arg("apikey");
  String city = server.arg("city");
  String units = server.arg("units");

  Serial.println("Received configuration:");
  Serial.printf("  SSID: %s\n", ssid.c_str());
  Serial.printf("  City: %s\n", city.c_str());
  Serial.printf("  Units: %s\n", units.c_str());
  if (apikey.length() > 0) {
    Serial.println("  API Key: [provided]");
  } else {
    Serial.println("  API Key: [empty - API calls will fail]");
  }

  // Save to flash
  saveCredentials(ssid, password, apikey, city, units);

  // Send success page
  server.send(200, "text/html", successPageHTML);

  // Give time for the page to load, then reboot
  delay(2000);
  Serial.println("Rebooting into normal mode...");
  ESP.restart();
}

// ----------------------------------------------------------------------------
// Web server handler - Factory reset (clear all settings)
// ----------------------------------------------------------------------------
void handleFactoryReset() {
  Serial.println();
  Serial.println("========================================");
  Serial.println("FACTORY RESET REQUESTED");
  Serial.println("========================================");

  // Clear all stored preferences
  if (preferences.begin("chilly", false)) {  // Read-write mode
    preferences.clear();  // Erase all keys
    preferences.end();
    Serial.println("✓ All preferences cleared");
  } else {
    Serial.println("✗ Failed to open preferences");
  }

  // Also clear coordinates flag to force re-geocoding
  coordinatesLoaded = false;

  Serial.println("All settings erased. Rebooting...");
  Serial.flush();

  // Send confirmation page
  server.send(200, "text/html", resetPageHTML);

  // Give time for the page to load, then reboot into setup mode
  delay(3000);
  Serial.println("Rebooting into setup mode...");
  Serial.flush();
  ESP.restart();
}

// ----------------------------------------------------------------------------
// Web server handler - Redirect all other requests to setup page (captive portal)
// ----------------------------------------------------------------------------
void handleNotFound() {
  // Redirect to the setup page
  server.sendHeader("Location", "http://192.168.4.1/", true);
  server.send(302, "text/plain", "");
}

// ----------------------------------------------------------------------------
// Start WiFi provisioning mode (AP + web server)
// ----------------------------------------------------------------------------
void startSetupMode() {
  inSetupMode = true;
  Serial.println();
  Serial.println("========================================");
  Serial.println("   ENTERING WIFI SETUP MODE");
  Serial.println("========================================");

  // Show purple color to indicate setup mode
  if (matrix_ok) {
    setMatrixColorDirect(setupModeColor[0], setupModeColor[1], setupModeColor[2]);
  }

  // Start Access Point
  WiFi.mode(WIFI_AP);
  WiFi.softAP(apSSID, apPassword);

  IPAddress apIP = WiFi.softAPIP();
  Serial.printf("Access Point started: %s\n", apSSID);
  Serial.printf("Password: %s\n", apPassword);
  Serial.printf("IP Address: %s\n", apIP.toString().c_str());

  // Start DNS server for captive portal
  // Redirects all DNS requests to our IP
  dnsServer.start(53, "*", apIP);

  // Setup web server routes
  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/factory-reset", HTTP_GET, handleFactoryReset);
  server.onNotFound(handleNotFound);

  // Start web server
  server.begin();
  Serial.println("Web server started");
  Serial.println();
  Serial.println("Connect to 'Tiny-Chilly-Setup' WiFi and open http://192.168.4.1");
  Serial.println("========================================");

  // Stay in setup mode forever (until user saves and device reboots)
  // Smooth pulsing animation - fades in and out, works great behind a diffuser!
  while (true) {
    dnsServer.processNextRequest();
    server.handleClient();

    // Smooth fade in/out pulse
    static unsigned long lastUpdate = 0;
    static int brightness = 0;
    static int direction = 5;  // Fade speed (higher = faster)

    if (millis() - lastUpdate > 30) {  // ~33 FPS for smooth animation
      brightness += direction;

      // Bounce between 80 and 255 for visible pulse (never fully off)
      if (brightness >= 255) {
        brightness = 255;
        direction = -5;
      } else if (brightness <= 80) {
        brightness = 80;
        direction = 5;
      }

      if (matrix_ok) {
        uint8_t r = (setupModeColor[0] * brightness) / 255;
        uint8_t g = (setupModeColor[1] * brightness) / 255;
        uint8_t b = (setupModeColor[2] * brightness) / 255;
        setMatrixColorDirect(r, g, b);
      }

      lastUpdate = millis();
    }

    delay(5);
  }
}

// ============================================================================
// WIFI CONNECTION FUNCTION - Connects using stored credentials
// ============================================================================
// This function attempts to connect to the WiFi network stored in flash memory.
//
// Returns: true if connection successful, false if failed
// ============================================================================
bool connectToWiFi() {
  // Check if we have stored credentials
  if (storedSSID.length() == 0) {
    Serial.println("No WiFi credentials stored!");
    return false;
  }

  // Set WiFi mode to Station (client) - connects to existing network
  WiFi.mode(WIFI_STA);

  // Disconnect any existing connection to start fresh
  WiFi.disconnect();
  delay(100);  // Brief delay to ensure disconnect completes

  Serial.println("Attempting to connect to WiFi...");
  Serial.printf("Network: %s\n", storedSSID.c_str());

  // Begin connection attempt
  WiFi.begin(storedSSID.c_str(), storedPassword.c_str());

  // Wait for connection with timeout
  int attempts = 0;
  Serial.print("Connecting");
  while (WiFi.status() != WL_CONNECTED && attempts < wifiMaxAttempts) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  // Check if connected successfully
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.println("WiFi connected successfully!");
    Serial.printf("Connected to: %s\n", storedSSID.c_str());
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
    Serial.print("Signal strength (RSSI): ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");
    return true;
  } else {
    Serial.println();
    Serial.println("Failed to connect to WiFi!");
    Serial.println("Hold BOOT button and reset to reconfigure.");
    return false;
  }
}

// ============================================================================
// SETUP FUNCTION - Runs once at startup
// ============================================================================
void setup() {
  // Initialize serial communication for debugging FIRST
  Serial.begin(serialBaudRate);

  // Wait for serial port to connect (important for CDC)
  while (!Serial && millis() < 5000) {
    delay(10);
  }

  delay(500);  // Additional delay to ensure serial monitor connects

  Serial.println("\n\n\n");
  Serial.println("========================================");
  Serial.println("BOOT STARTED - SERIAL TEST");
  Serial.println("========================================");
  Serial.flush();
  delay(100);

  Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
  Serial.printf("   🐧 Tiny Chilly Storm Indicator v%s\n", firmwareVersion);
  Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
  Serial.println();
  Serial.flush();

  // ========================================================================
  // INITIALIZE LED MATRIX (NeoPixel / WS2812B)
  // ========================================================================
  Serial.println("Initializing matrix...");
  Serial.flush();

  matrix.begin();
  matrix.setBrightness(matrixBrightness);
  matrix.clear();
  matrix.show();
  matrix_ok = true;
  Serial.printf("✅ Matrix: %dx%d @ GPIO%d (brightness: %d)\n",
                MATRIX_WIDTH, MATRIX_HEIGHT, MATRIX_PIN, matrixBrightness);
  Serial.flush();

  // ========================================================================
  // CHECK FOR SETUP MODE (press BOOT button within 5 seconds)
  // ========================================================================
  Serial.println("Checking for setup mode...");
  Serial.flush();
  if (isSetupButtonHeld()) {
    Serial.println("Entering setup mode...");
    Serial.flush();
    startSetupMode();  // This function never returns - loops until reboot
  }
  Serial.println("Continuing normal boot...");
  Serial.flush();

  // ========================================================================
  // LOAD SAVED CREDENTIALS FROM FLASH
  // ========================================================================
  bool hasCredentials = loadCredentials();

  // If no credentials saved, automatically enter setup mode
  if (!hasCredentials) {
    Serial.println("No configuration found - entering setup mode automatically");
    startSetupMode();  // This function never returns
  }

  // ========================================================================
  // CONNECT TO WIFI NETWORK
  // ========================================================================
  bool wifiConnected = connectToWiFi();

  if (!wifiConnected) {
    Serial.println();
    Serial.println("WiFi connection failed!");
    Serial.println("Hold BOOT button and press RESET to reconfigure.");
    blinkErrorCode(ERROR_WIFI_CONNECT);
  }

  // ========================================================================
  // CONFIGURE TIME SYNC (NTP) - Initial sync with UTC
  // ========================================================================
  // We'll sync to UTC initially, then update to location timezone after first weather check
  if (wifiConnected) {
    Serial.println("Configuring initial time sync (NTP - UTC)...");
    Serial.println("Timezone will be updated automatically from location after first weather check");
    configTimeSync(0);  // Start with UTC, will be updated when we get location timezone
  }

  // ========================================================================
  // INITIAL WEATHER CHECK
  // ========================================================================
  if (wifiConnected) {
    checkWeather();
  } else {
    setMatrixColor(255, 0, 0);
  }

  Serial.println("✅ Setup complete");
  Serial.println();
}

// ============================================================================
// LOOP FUNCTION - Runs continuously after setup()
// ============================================================================
void loop() {
  // Check if it's time for a scheduled update (:00 or :30 past each hour)
  if (isTimeToUpdate()) {
    checkWeather();
    lastUpdate = millis();
  }

  // Small delay to prevent watchdog timer issues
  delay(1000);
}

// ============================================================================
// GEOCODE LOCATION - Gets latitude/longitude from ZIP code or city name
// ============================================================================
// OpenWeatherMap One Call API requires coordinates, not locations
// This function converts ZIP code or city name to lat/lon using Geocoding API
// Supports: ZIP codes (60004), ZIP with country (60004,US), City,Country (Chicago,US)
// ============================================================================
// Helper function to check if a string looks like a ZIP code
bool isZipCode(String input) {
  // Check if input is all digits (US ZIP code like "60004")
  // or digits followed by comma and country code (like "60004,US")
  int commaPos = input.indexOf(',');
  String zipPart = (commaPos > 0) ? input.substring(0, commaPos) : input;

  // Check if the zip part is all digits
  for (unsigned int i = 0; i < zipPart.length(); i++) {
    if (!isDigit(zipPart.charAt(i))) {
      return false;
    }
  }
  return zipPart.length() >= 3;  // ZIP codes are at least 3 digits
}

bool geocodeCity() {
  HTTPClient http;

  // Check if input looks like a ZIP code or a city name
  bool useZipEndpoint = isZipCode(storedCity);

  if (useZipEndpoint) {
    // ZIP code geocoding endpoint
    // If no country code provided, assume US
    String zipWithCountry = storedCity;
    if (storedCity.indexOf(',') < 0) {
      zipWithCountry = storedCity + ",US";
    }
    geocodeURL = "http://api.openweathermap.org/geo/1.0/zip?zip=" +
                 zipWithCountry + "&appid=" + storedApiKey;
  } else {
    // City name geocoding endpoint
    geocodeURL = "http://api.openweathermap.org/geo/1.0/direct?q=" +
                 storedCity + "&limit=1&appid=" + storedApiKey;
  }

  http.begin(geocodeURL);
  http.setUserAgent("ESP32-S3-Matrix/1.0");
  http.setTimeout(httpTimeout);

  int httpCode = http.GET();

  if (httpCode == HTTP_CODE_OK) {
    String payload = http.getString();
    DynamicJsonDocument doc(2048);
    DeserializationError error = deserializeJson(doc, payload);

    if (error) {
      http.end();
      return false;
    }

    // ZIP code endpoint returns an object, city endpoint returns an array
    if (useZipEndpoint) {
      if (doc.containsKey("lat") && doc.containsKey("lon")) {
        latitude = doc["lat"];
        longitude = doc["lon"];
        String name = doc["name"] | "Unknown";
        Serial.printf("📍 %s → %s (%.4f, %.4f)\n",
                      storedCity.c_str(), name.c_str(), latitude, longitude);
      } else {
        http.end();
        return false;
      }
    } else {
      if (doc.is<JsonArray>() && doc.size() > 0) {
        JsonObject location = doc[0];
        latitude = location["lat"];
        longitude = location["lon"];
        Serial.printf("📍 %s → (%.4f, %.4f)\n", storedCity.c_str(), latitude, longitude);
      } else {
        http.end();
        return false;
      }
    }

    // Build One Call API URL with coordinates
    weatherURL = "https://api.openweathermap.org/data/3.0/onecall?lat=" +
                 String(latitude, 4) + "&lon=" + String(longitude, 4) +
                 "&exclude=minutely,daily&appid=" + storedApiKey;

    coordinatesLoaded = true;
    http.end();
    return true;
  } else {
    http.end();
    return false;
  }
}

// ============================================================================
// HELPER FUNCTION - Get formatted timestamp
// ============================================================================
String getTimestamp() {
  struct tm timeinfo;
  if (getLocalTime(&timeinfo)) {
    // Use real time if available
    char buffer[32];
    strftime(buffer, sizeof(buffer), "[%H:%M:%S]", &timeinfo);
    return String(buffer);
  } else {
    // Fallback to millis() if time not synced yet
    unsigned long seconds = millis() / 1000;
    unsigned long minutes = seconds / 60;
    unsigned long hours = minutes / 60;
    unsigned long days = hours / 24;

    hours = hours % 24;
    minutes = minutes % 60;
    seconds = seconds % 60;

    char buffer[32];
    if (days > 0) {
      snprintf(buffer, sizeof(buffer), "[%lud %02lu:%02lu:%02lu]", days, hours, minutes, seconds);
    } else {
      snprintf(buffer, sizeof(buffer), "[%02lu:%02lu:%02lu]", hours, minutes, seconds);
    }
    return String(buffer);
  }
}

// ============================================================================
// CONFIGURE TIME SYNC (NTP)
// ============================================================================
void configTimeSync(long offset_sec) {
  // Configure NTP server with timezone offset from location (or 0 if not set yet)
  configTime(offset_sec, 0, ntpServer);  // No DST offset - API provides absolute offset

  // Wait for time to be set (up to 10 seconds)
  struct tm timeinfo;
  int attempts = 0;
  while (!getLocalTime(&timeinfo) && attempts < 10) {
    Serial.print("Waiting for time sync");
    delay(1000);
    attempts++;
    Serial.print(".");
  }
  Serial.println();

  if (getLocalTime(&timeinfo)) {
    char buffer[64];
    strftime(buffer, sizeof(buffer), "Time synced: %Y-%m-%d %H:%M:%S", &timeinfo);
    Serial.println(buffer);
    Serial.printf("Timezone offset: %ld seconds (%+.1f hours)\n", offset_sec, offset_sec / 3600.0);
  } else {
    Serial.println("⚠️  Time sync failed - will use scheduled updates when time is available");
  }
}

// ============================================================================
// CHECK IF IT'S TIME FOR SCHEDULED UPDATE (:00 or :30 past each hour)
// ============================================================================
bool isTimeToUpdate() {
  struct tm timeinfo;

  // If time is not synced yet, fall back to interval-based updates
  if (!getLocalTime(&timeinfo)) {
    if (millis() - lastUpdate >= updateInterval) {
      return true;
    }
    return false;
  }

  // Get current minute (0-59)
  int currentMinute = timeinfo.tm_min;

  // Check if it's :00 or :30
  bool isScheduledTime = (currentMinute == 0 || currentMinute == 30);

  // Only update once per scheduled minute (avoid multiple updates in same minute)
  if (isScheduledTime && currentMinute != lastScheduledMinute) {
    lastScheduledMinute = currentMinute;
    return true;
  }

  // Reset lastScheduledMinute when we're not at a scheduled time
  if (currentMinute != 0 && currentMinute != 30) {
    lastScheduledMinute = -1;
  }

  return false;
}

// ============================================================================
// CHECK WEATHER FUNCTION - Fetches and processes weather data
// ============================================================================
void checkWeather() {
  String timestamp = getTimestamp();
  // ========================================================================
  // VERIFY WIFI CONNECTION
  // ========================================================================
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("⚠️  WiFi disconnected, reconnecting...");

    // First, try quick reconnect
    WiFi.reconnect();
    delay(wifiReconnectDelay);

    // If quick reconnect failed, try full connection
    if (WiFi.status() != WL_CONNECTED) {
      bool reconnected = connectToWiFi();

      // If reconnect failed, show error and abort
      if (!reconnected) {
        Serial.println("❌ WiFi reconnection failed! Hold BOOT + RESET to reconfigure.");
        blinkErrorCode(ERROR_WIFI_LOST);  // Red x2 = lost connection
        setMatrixColor(255, 0, 0);  // Stay red after error
        return;
      }
    }
  }

  // ========================================================================
  // GET COORDINATES IF NOT ALREADY LOADED
  // ========================================================================
  if (!coordinatesLoaded) {
    Serial.printf("📍 Geocoding: %s\n", storedCity.c_str());

    if (!geocodeCity()) {
      Serial.println("❌ Geocoding failed!");
      blinkErrorCode(ERROR_HTTP_FAILED);
      setMatrixColor(255, 100, 0);  // Stay orange after error
      return;
    }
  }

  // ========================================================================
  // CREATE HTTP CLIENT AND MAKE REQUEST
  // ========================================================================
  HTTPClient http;
  WiFiClientSecure wifiClientSecure;

  // Skip certificate validation for HTTPS (simplifies setup)
  wifiClientSecure.setInsecure();

  // Initialize HTTP connection
  http.begin(wifiClientSecure, weatherURL);
  http.setUserAgent("ESP32-S3-Matrix/1.0");
  http.setTimeout(httpTimeout);

  // Send GET request to the API
  int httpCode = http.GET();

  // ========================================================================
  // PROCESS HTTP RESPONSE
  // ========================================================================
  if (httpCode > 0) {
    // HTTP_CODE_OK (200) means successful request
    if (httpCode == HTTP_CODE_OK) {
      // Get the response body as a String
      String payload = http.getString();

      // ====================================================================
      // PARSE JSON RESPONSE
      // ====================================================================
      DynamicJsonDocument doc(jsonBufferSize);
      DeserializationError error = deserializeJson(doc, payload);

      // Check if parsing succeeded
      if (error) {
        Serial.printf("❌ JSON parse error: %s\n", error.c_str());
        blinkErrorCode(ERROR_JSON_PARSE);  // Yellow x1 = JSON parse error
        setMatrixColor(255, 200, 0);  // Stay yellow after error
        http.end();
        return;
      }

      // ====================================================================
      // EXTRACT TIMEZONE FROM API RESPONSE
      // ====================================================================
      // OpenWeatherMap One Call API 3.0 includes timezone_offset in seconds
      // This is the offset from UTC for the location being monitored
      if (doc.containsKey("timezone_offset")) {
        long apiTimezoneOffset = doc["timezone_offset"];  // Offset in seconds from UTC

        // If timezone hasn't been configured yet, or if it changed, reconfigure
        if (!timezoneConfigured || apiTimezoneOffset != timezoneOffset_sec) {
          timezoneOffset_sec = apiTimezoneOffset;
          timezoneConfigured = true;

          Serial.printf("📍 Timezone detected: %ld seconds (%+.1f hours from UTC)\n",
                       timezoneOffset_sec, timezoneOffset_sec / 3600.0);

          // Reconfigure time sync with the location's timezone
          configTimeSync(timezoneOffset_sec);
        }
      }

      // ====================================================================
      // CHECK FOR CURRENT SNOW (Priority 1 - RED)
      // ====================================================================
      bool currentlySnowing = false;

      if (doc.containsKey("current")) {
        JsonObject current = doc["current"];

        // Check if it's currently snowing
        // Method 1: Check weather condition (snow, heavy snow, etc.)
        if (current.containsKey("weather") && current["weather"].is<JsonArray>()) {
          JsonArray weather = current["weather"];
          if (weather.size() > 0) {
            JsonObject weatherObj = weather[0];
            int weatherId = weatherObj["id"] | 0;
            String main = weatherObj["main"] | "";

            // Weather IDs 600-699 are snow conditions
            if ((weatherId >= 600 && weatherId < 700) || main == "Snow") {
              currentlySnowing = true;
            }
          }
        }

        // Method 2: Check if snow accumulation data exists (indicates recent snow)
        if (!currentlySnowing && current.containsKey("snow")) {
          JsonObject snow = current["snow"];
          if (snow.containsKey("1h")) {
            float snow1h = snow["1h"];
            if (snow1h > 0) {
              currentlySnowing = true;
            }
          }
        }
      }

      // ====================================================================
      // CHECK FOR PREDICTED SNOW (Priority 2 - YELLOW)
      // ====================================================================
      bool snowPredicted = false;

      if (!currentlySnowing && doc.containsKey("hourly") && doc["hourly"].is<JsonArray>()) {
        JsonArray hourly = doc["hourly"];

        // Check next 12 hours (first 12 entries) for predicted snow
        int hoursToCheck = (hourly.size() < 12) ? hourly.size() : 12;

        for (int i = 0; i < hoursToCheck; i++) {
          JsonObject hour = hourly[i];

          // Check weather condition
          if (hour.containsKey("weather") && hour["weather"].is<JsonArray>()) {
            JsonArray weather = hour["weather"];
            if (weather.size() > 0) {
              JsonObject weatherObj = weather[0];
              int weatherId = weatherObj["id"] | 0;
              String main = weatherObj["main"] | "";

              // Weather IDs 600-699 are snow conditions
              if ((weatherId >= 600 && weatherId < 700) || main == "Snow") {
                snowPredicted = true;
                break;
              }
            }
          }

          // Check for predicted snow accumulation
          if (hour.containsKey("snow")) {
            JsonObject snow = hour["snow"];
            if (snow.containsKey("1h")) {
              float snow1h = snow["1h"];
              if (snow1h > 0) {
                snowPredicted = true;
                break;
              }
            }
          }
        }
      }

      // ====================================================================
      // EXTRACT WEATHER ALERTS (Priority 3)
      // ====================================================================
      String highestSeverity = "none";

      if (doc.containsKey("alerts") && doc["alerts"].is<JsonArray>()) {
        JsonArray alerts = doc["alerts"];

        if (alerts.size() > 0) {
          // Find the highest severity alert
          for (JsonObject alert : alerts) {
            String severity = alert["severity"] | "Minor";

            // Determine highest severity (priority: Extreme > Severe > Moderate)
            // Minor alerts are ignored (treated as no threat - green)
            if (severity == "Extreme") {
              highestSeverity = "Extreme";
              break;  // Can't get higher than Extreme
            } else if (severity == "Severe" && highestSeverity != "Extreme") {
              highestSeverity = "Severe";
            } else if (severity == "Moderate" && highestSeverity != "Extreme" && highestSeverity != "Severe") {
              highestSeverity = "Moderate";
            }
            // Minor severity is ignored - treated as "none" (green/no threat)
          }
        }
      }

      // ====================================================================
      // UPDATE MATRIX COLOR BASED ON PRIORITY
      // ====================================================================
      // Priority: Currently snowing (RED) > Predicted snow (YELLOW) > Alerts > No threat (GREEN)
      Serial.println();
      Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
      Serial.printf("%s ", timestamp.c_str());

      if (currentlySnowing) {
        setMatrixColor(colorSevereWeather[0], colorSevereWeather[1], colorSevereWeather[2]);
        Serial.println("🔴 RED - Currently snowing");
      } else if (snowPredicted) {
        setMatrixColor(colorWinterStorm[0], colorWinterStorm[1], colorWinterStorm[2]);
        Serial.println("🟡 YELLOW - Snow predicted");
      } else {
        Serial.printf("%s ", timestamp.c_str());
        setColorFromSeverity(highestSeverity);
      }

      Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
      Serial.println();

    } else {
      // HTTP error - determine specific error type for user feedback
      if (httpCode == 401) {
        Serial.println("❌ HTTP 401 - Invalid API key");
        blinkErrorCode(ERROR_HTTP_UNAUTHORIZED);
      } else if (httpCode == 404) {
        Serial.println("❌ HTTP 404 - Location not found");
        blinkErrorCode(ERROR_HTTP_NOT_FOUND);
      } else if (httpCode == 429) {
        Serial.println("❌ HTTP 429 - Rate limited (wait 1 hour)");
        blinkErrorCode(ERROR_HTTP_RATE_LIMIT);
      } else {
        Serial.printf("❌ HTTP %d - Server error\n", httpCode);
        blinkErrorCode(ERROR_HTTP_OTHER);
      }
      setMatrixColor(255, 100, 0);
    }
  } else {
    // httpCode <= 0 means request failed (network error, timeout, etc.)
    Serial.printf("❌ Request failed: %s\n", http.errorToString(httpCode).c_str());
    blinkErrorCode(ERROR_HTTP_FAILED);
    setMatrixColor(255, 100, 0);
  }

  // Always close the HTTP connection to free resources
  http.end();
}

// ============================================================================
// SET COLOR FROM SEVERITY - Maps weather alert severity to LED colors
// ============================================================================
// Color Mapping:
// - Green: No alerts (no threat)
// - Yellow: Moderate severity alerts (winter storm predicted)
// - Red: Severe severity alerts (currently in severe weather event)
// - Blue: Extreme severity alerts (really bad emergency weather)
// ============================================================================
void setColorFromSeverity(String severity) {
  if (severity == "Extreme") {
    setMatrixColor(colorEmergency[0], colorEmergency[1], colorEmergency[2]);
    Serial.println("🔵 BLUE - Extreme weather alert");
  } else if (severity == "Severe") {
    setMatrixColor(colorSevereWeather[0], colorSevereWeather[1], colorSevereWeather[2]);
    Serial.println("🔴 RED - Severe weather alert");
  } else if (severity == "Moderate") {
    setMatrixColor(colorWinterStorm[0], colorWinterStorm[1], colorWinterStorm[2]);
    Serial.println("🟡 YELLOW - Moderate weather alert");
  } else {
    setMatrixColor(colorNoThreat[0], colorNoThreat[1], colorNoThreat[2]);
    Serial.println("🟢 GREEN - No threat");
  }
}

// ============================================================================
// SET MATRIX COLOR - Updates all LEDs to the specified color
// ============================================================================
// Parameters:
//   r - Red component (0-255)
//   g - Green component (0-255)
//   b - Blue component (0-255)
// ============================================================================
void setMatrixColor(uint8_t r, uint8_t g, uint8_t b) {
  // Safety check: Don't try to update matrix if initialization failed
  if (!matrix_ok) {
    Serial.println("Warning: Matrix not initialized, cannot set color");
    return;
  }

  uint32_t color = matrix.Color(r, g, b);
  matrix.fill(color, 0, NUM_LEDS);
  matrix.show();

  Serial.printf("Matrix color set to RGB(%d, %d, %d)\n", r, g, b);
}
