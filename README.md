# 🐧 Tiny Chilly — Severe Weather Storm Indicator

Tiny Chilly is a 3D-printed penguin-shaped desk indicator that glows different colors based on real-time severe weather alerts in your area. Plug it in, connect it to your WiFi, and get an instant at-a-glance view of incoming weather — no phone required.

![Tiny Chilly](chilly.png)

---

## How It Works

Tiny Chilly checks the [OpenWeatherMap One Call API 3.0](https://openweathermap.org/api/one-call-3) every 30 minutes and lights up its 8×8 LED matrix with a color that reflects the current weather situation:

| Color | Meaning |
|-------|---------|
| 🟢 **Green** | No threat — clear skies |
| 🟡 **Yellow** | Snow predicted in the next 12 hours, or moderate weather advisory |
| 🔴 **Red** | Currently snowing, or severe weather alert |
| 🔵 **Blue** | Extreme conditions — tornado, blizzard, hurricane, etc. |
| 🟣 **Purple (pulsing)** | Setup mode — waiting for configuration |

---

## Hardware

### Required

| Part | Details |
|------|---------|
| **Waveshare ESP32-S3-Matrix** | Main board with 8×8 WS2812B LED matrix built in |
| **USB-A to USB-C cable** | Data-capable cable (not charge-only) |
| **USB power supply** | 5V, 500mA minimum (phone charger works) |

> **Board link:** [Waveshare ESP32-S3-Matrix](https://www.waveshare.com/wiki/ESP32-S3-Matrix)

### Optional (for the penguin enclosure)

| Part | Details |
|------|---------|
| **3D printer** | FDM printer with white/black filament recommended |
| **PLA or PETG filament** | PLA works well; PETG is more heat-resistant |
| **Light diffuser** | The board's acrylic cover or a piece of white paper behind the body |

---

## 3D Printing

All print files are in the `3d-models/` folder. The project went through several body revisions — here's what to print:

| File | Description |
|------|-------------|
| `Body8.stl` | Latest penguin body (recommended) |
| `Base5.stl` | Latest base (recommended) |
| `Chilly Hollow.stl` | Hollow body variant for better light diffusion |
| `Chilly Prints.3mf` | Full project file with all parts and settings |
| `Final Body Print.3mf` | Final body print configuration |

### Print Settings (recommended)

- **Layer height:** 0.2 mm
- **Infill:** 15–20%
- **Supports:** Not needed for most parts
- **Material:** White PLA for the body (diffuses LED light nicely), black PLA for accents
- **Colors:** Print the body in white or light grey for the best LED glow effect

---

## Software Setup

### 1. Install Arduino IDE

Download and install [Arduino IDE 2.x](https://www.arduino.cc/en/software).

### 2. Install ESP32 Board Support

1. Open Arduino IDE → **File → Preferences**
2. Add this URL to **Additional boards manager URLs**:
   ```
   https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   ```
3. Go to **Tools → Board → Boards Manager**, search for `esp32`, and install **esp32 by Espressif Systems**

### 3. Install Required Libraries

Open **Tools → Manage Libraries** and install:

| Library | Author | Install Name |
|---------|--------|--------------|
| ArduinoJson | Benoit Blanchon | `ArduinoJson` |
| Adafruit NeoPixel | Adafruit | `Adafruit NeoPixel` |

The following are built into the ESP32 board package (no install needed):
- `WiFi`
- `HTTPClient`
- `WebServer`
- `DNSServer`
- `Preferences`

### 4. Get an OpenWeatherMap API Key

Tiny Chilly uses the **One Call API 3.0** from OpenWeatherMap.

1. Go to [openweathermap.org](https://openweathermap.org) and create a free account
2. Navigate to your [API keys page](https://home.openweathermap.org/api_keys)
3. Copy your API key — you'll enter it during device setup
4. Subscribe to **One Call API 3.0** (free tier available under your account)

> **Note:** New API keys can take up to 2 hours to activate after signing up.

### 5. Flash the Firmware

1. Open `chilly/chilly.ino` in Arduino IDE
2. Select **Tools → Board → ESP32 Arduino → ESP32S3 Dev Module**
3. Set these board settings:
   - **USB Mode:** CDC and JTAG
   - **USB CDC On Boot:** Enabled
   - **Flash Size:** 8MB (or match your board)
   - **Partition Scheme:** 8M Flash (3MB APP/1.5MB SPIFFS) or similar
4. Connect the board via USB and select the correct **Port**
5. Click **Upload**

---

## First-Time Configuration

After flashing, Tiny Chilly needs to be configured with your WiFi credentials, location, and API key.

### Step 1: Power On

Plug Chilly into any USB power source. If no WiFi is configured, it will automatically enter **setup mode** (pulsing purple glow).

### Step 2: Connect to Chilly's WiFi

On your phone or computer, connect to:

- **Network:** `Tiny-Chilly-Setup`
- **Password:** `snowflake`

### Step 3: Open the Setup Page

A setup page should appear automatically (captive portal). If it doesn't, open a browser and navigate to:

```
http://192.168.4.1
```

### Step 4: Enter Your Details

Fill in the form:

- **WiFi Network Name** — Your home WiFi (2.4 GHz only; 5 GHz is not supported)
- **WiFi Password** — Your WiFi password
- **Location** — ZIP code (e.g. `60004`) or City,Country (e.g. `Chicago,US` or `London,UK`)
- **OpenWeatherMap API Key** — The key you got in Step 4 above

Click **Save & Connect**. Chilly will reboot and connect to your WiFi.

### Step 5: Done

After a few seconds, the matrix will display the current weather alert status for your location.

---

## Reconfiguring

### Change WiFi or Location

1. Plug in Chilly and wait 1–2 seconds
2. When the matrix **flashes purple**, press and **hold the BOOT button**
3. Hold for ~1 second until the matrix stays purple
4. Connect to `Tiny-Chilly-Setup` WiFi (password: `snowflake`)
5. Open `http://192.168.4.1` and update your settings

### Factory Reset

1. Enter setup mode (see above)
2. Open `http://192.168.4.1`
3. Expand **Advanced Settings** at the bottom
4. Click **Factory Reset** and confirm

---

## Error Codes

Chilly blinks to indicate problems. Count the blinks and note the color:

| Color | Blinks | Problem |
|-------|--------|---------|
| 🔴 Red | 1 | Cannot connect to WiFi — check SSID/password |
| 🔴 Red | 2 | Lost WiFi connection |
| 🟠 Orange | 1 | Network request failed — check internet |
| 🟠 Orange | 2 | Bad API key — check your OpenWeatherMap key |
| 🟠 Orange | 3 | Location not found — check ZIP or city format |
| 🟠 Orange | 4 | Rate limited — wait an hour and try again |
| 🟠 Orange | 5 | Server error — try again later |
| 🟡 Yellow | 1 | Failed to parse weather data |

After the error blink sequence, Chilly will hold a solid color and retry on the next 30-minute cycle.

---

## Troubleshooting

**Orange blinking after setup**
- Double-check your API key is correct and has been activated (can take up to 2 hours after signup)
- Make sure you subscribed to One Call API 3.0 in your OpenWeatherMap account
- Verify your location format: `60004` (ZIP) or `Chicago,US` (City,Country)

**Red blinking**
- Confirm your WiFi name and password are correct
- Make sure you're using a **2.4 GHz** network (5 GHz is not supported)
- Move Chilly closer to your router

**Matrix stays dark**
- Try a different USB cable (must support data, not charge-only)
- Try a different power source

**Can't enter setup mode**
- Plug in Chilly, wait 1–2 seconds, then press and HOLD the BOOT button
- The purple flash lasts 5 seconds — you have that window to press

---

## Customization

The top section of `chilly.ino` contains easy-to-change settings:

```cpp
// Change LED brightness (0-255, keep below 50 to prevent overheating)
const uint8_t matrixBrightness = 30;

// Change colors (RGB values)
const uint8_t colorNoThreat[3] = {0, 255, 0};       // Green
const uint8_t colorWinterStorm[3] = {255, 255, 0};  // Yellow
const uint8_t colorSevereWeather[3] = {255, 0, 0};  // Red
const uint8_t colorEmergency[3] = {0, 0, 255};      // Blue

// Change setup WiFi name/password
const char* apSSID = "Tiny-Chilly-Setup";
const char* apPassword = "snowflake";
```

> ⚠️ Keep brightness at 50 or below. The Waveshare ESP32-S3-Matrix runs hot at high brightness and can be damaged by sustained high power draw.

---

## Project Structure

```
chilly/
  chilly.ino              — Main firmware (Arduino sketch)
  CHILLY_USER_GUIDE.md    — Detailed user guide
  QUICK_START_STICKER.md  — Quick reference card

3d-models/                — STL and 3MF print files

README.md                 — This file
LICENSE                   — MIT License
QUICK_START_GUIDE.md      — Printable quick start guide
```

---

## License

MIT License — see [LICENSE](LICENSE) for details.

Copyright (c) 2025 Chris Krueger
