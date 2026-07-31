# 🐧 Tiny Chilly User Guide
## Your Severe Weather Storm Indicator

**Version 3.0** | Waveshare ESP32-S3-Matrix

---

## What is Tiny Chilly?

Tiny Chilly is a cute penguin-shaped weather alert indicator that glows different colors based on active severe weather alerts in your area. Just glance at Chilly to know if a storm is coming!

---

## LED Color Guide

### Normal Operation (Solid Colors)

| Color | Meaning | What to Do |
|-------|---------|------------|
| 🟢 **Green** | No threat | Skies are clear! No severe weather alerts. |
| 🟡 **Yellow** | Moderate alert | Winter storm or weather advisory predicted. Stay informed. |
| 🔴 **Red** | Severe weather | Active severe weather event. Take precautions! |
| 🔵 **Blue** | Emergency | Extreme conditions (tornado, blizzard, hurricane). Seek shelter! |

### Setup & Status

| Color | Meaning |
|-------|---------|
| 🟣 **Purple (pulsing)** | Setup mode - Connect to "Tiny-Chilly-Setup" WiFi |
| 🟣 **Purple (flash)** | Waiting for button press to enter setup |

### Error Codes (Blinking)

| Color | Blinks | Problem |
|-------|--------|---------|
| 🔴 Red | 1 | Can't connect to WiFi |
| 🔴 Red | 2 | Lost WiFi connection |
| 🟠 Orange | 1 | Network request failed |
| 🟠 Orange | 2 | Bad API key |
| 🟠 Orange | 3 | Location not found |
| 🟠 Orange | 4 | Rate limited (wait 1 hour) |
| 🟠 Orange | 5 | Server error |
| 🟡 Yellow | 1 | Failed to parse weather data |

---

## Initial Setup

### Step 1: Power On
1. Plug Chilly into any USB power source (phone charger, computer, power bank)
2. Wait for the matrix to initialize
3. If no WiFi is configured, Chilly will automatically enter setup mode (purple glow)

### Step 2: Connect to Chilly's WiFi
1. On your phone or computer, open WiFi settings
2. Connect to the network: **`Tiny-Chilly-Setup`**
3. Password: **`snowflake`**

### Step 3: Configure Settings
1. A setup page should open automatically
   - If not, open a browser and go to: **http://192.168.4.1**
2. Enter your information:
   - **WiFi Network Name**: Your home WiFi name (exactly as it appears)
   - **WiFi Password**: Your home WiFi password
   - **Location**: ZIP code (e.g., `60004`) or City,Country (e.g., `Chicago,US`)
   - **Units**: Imperial (°F) or Metric (°C)
3. Click **Save & Connect**

### Step 4: Done!
Chilly will reboot and connect to your WiFi. After a few seconds, the matrix will show the current weather alert status.

---

## Changing WiFi Settings

Need to connect Chilly to a different WiFi network? Here's how:

### Method: Button Press During Boot
1. **Plug in Chilly** and wait for it to boot
2. **Watch for the purple flash** on the matrix (about 1 second after boot)
3. **Press and hold the BOOT button** during the 5-second countdown
4. **Keep holding for about 1 second** until the matrix stays purple
5. The matrix will pulse purple, indicating setup mode
6. Connect to **Tiny-Chilly-Setup** WiFi and configure as above

### If WiFi Connection Fails
If Chilly can't connect to your saved WiFi, it will:
1. Blink red (WiFi error)
2. Try to reconnect on the next update cycle
3. If credentials are invalid, enter setup mode after reboot

---

## Factory Reset

To completely erase all settings and start fresh:

1. Enter setup mode (see "Changing WiFi Settings" above)
2. Connect to **Tiny-Chilly-Setup** WiFi
3. Open **http://192.168.4.1** in your browser
4. Scroll down to **Factory Reset**
5. Click **Factory Reset** and confirm
6. All settings will be erased and Chilly will restart in setup mode

---

## Troubleshooting

### Chilly is blinking orange
**Problem**: Can't fetch weather data
**Solutions**:
- Check that your WiFi has internet access
- Verify your ZIP code or city name is correct
- The weather service might be temporarily down (try again later)

### Chilly is blinking red
**Problem**: WiFi connection issue
**Solutions**:
- Make sure your WiFi name and password are correct
- Move Chilly closer to your WiFi router
- Enter setup mode and reconfigure

### Chilly stays dark/off
**Problem**: Power or boot issue
**Solutions**:
- Try a different USB cable
- Try a different USB power source
- Make sure the cable supports data (not charge-only)

### Chilly shows wrong color
**Problem**: Location might be incorrect
**Solutions**:
- Enter setup mode and update your location
- Use format: `60004` (ZIP) or `Chicago,US` (City,Country)

### Can't enter setup mode
**Problem**: Button timing issue
**Solutions**:
- Plug in Chilly and wait about 1-2 seconds
- Press and HOLD the BOOT button for at least 1 second
- Look for the purple flash indicating the button window

---

## Technical Details

| Specification | Value |
|--------------|-------|
| Hardware | Waveshare ESP32-S3-Matrix |
| Display | 8x8 WS2812B RGB LED Matrix (64 LEDs) |
| Power | USB 5V, ~500mA max |
| WiFi | 2.4GHz only (5GHz not supported) |
| Update Frequency | Every 30 minutes |
| Weather API | OpenWeatherMap One Call API 3.0 |
| Data Pin | GPIO14 |
| Boot Button | GPIO0 |

---

## Tips for Best Results

1. **Place Chilly where you can see it** - On a desk, shelf, or nightstand
2. **Keep it plugged in** - Chilly needs constant power to monitor weather
3. **Good WiFi signal** - Place within range of your router
4. **Check periodically** - A quick glance tells you the weather status!

---

## Weather Alerts Monitored

Chilly monitors all National Weather Service alerts including:
- Winter Storm Warnings & Watches
- Blizzard Warnings
- Tornado Warnings & Watches
- Severe Thunderstorm Warnings
- Hurricane Warnings
- Flood Warnings
- Extreme Cold/Heat Advisories
- And many more!

---

Made with ❄️ for weather-aware penguins everywhere!
