# ESP32 Smart Energy Meter

A comprehensive IoT energy monitoring solution based on the ESP32 and PZEM-004T v3.0 sensor. This project provides real-time electrical monitoring via an OLED display, a web-based dashboard, and MQTT integration for Home Assistant or other IoT platforms.

## 🌟 Features

- **Real-Time Monitoring**: Measures Voltage (V), Current (A), Power (W), Frequency (Hz), Power Factor (PF), and Energy (kWh).
- **Dual Dashboard**:
  - **OLED Display**: 8-page physical interface for on-device monitoring.
  - **Web Dashboard**: Modern, dark-mode web interface hosted on the ESP32.
- **Data & Control**:
  - Tracks **Today**, **Yesterday**, **Current Month**, **Previous Month**, and **Total** energy usage.
  - Logs daily energy consumption to an internal CSV file, downloadable from the web dashboard.
  - Remote device reboot and log file deletion via the web dashboard.
- **Connectivity**:
  - **WiFiManager**: Easy WiFi configuration via a captive portal (no hardcoding credentials).
  - **MQTT**: Publishes JSON data to a broker (e.g., Mosquitto, Home Assistant).
  - **MQTT Control**: Remotely reboot the device by sending an MQTT command.
  - **OTA Updates**: Update firmware wirelessly over WiFi.
- **Robustness**:
  - **Data Persistence**: Saves energy counters to Non-Volatile Storage (NVS) to survive power outages.
  - **Auto-Recovery**: Handles sensor disconnection and network dropouts gracefully.
  - **Screen Saver**: Turns off OLED after 5 minutes to prevent burn-in.

## 🛠️ Hardware Requirements

1.  **ESP32 Development Board** (e.g., ESP32 DevKit V1)
2.  **PZEM-004T v3.0** (AC Voltage/Current Sensor)
3.  **SSD1306 OLED Display** (0.96" I2C, 128x64)
4.  **Push Button** (Tactile switch)
5.  **Wires & Breadboard/PCB**

## 🔌 Wiring Diagram

| Component Pin | ESP32 Pin | Notes                                          |
| :------------ | :-------- | :--------------------------------------------- |
| **PZEM TX**   | GPIO 7    | HardwareSerial RX                              |
| **PZEM RX**   | GPIO 5    | HardwareSerial TX                              |
| **PZEM VCC**  | 5V        | **Danger**: PZEM requires AC mains to measure! |
| **PZEM GND**  | GND       |                                                |
| **OLED SDA**  | GPIO 9    | I2C Data                                       |
| **OLED SCL**  | GPIO 11   | I2C Clock                                      |
| **OLED VCC**  | 3.3V      |                                                |
| **OLED GND**  | GND       |                                                |
| **Button**    | GPIO 18   | Connect other leg to GND                       |

> **⚠️ WARNING**: Working with AC mains voltage is dangerous. Ensure the PZEM-004T is properly isolated and enclosed. Do not touch the sensor while connected to mains power.

## 💻 Software Setup

### Prerequisites

Install the following libraries via the Arduino Library Manager:

1.  **WiFiManager** by tzapu
2.  **PubSubClient** by Nick O'Leary
3.  **PZEM004Tv30** by Jakub Mandula
4.  **ArduinoJson** by Benoit Blanchon
5.  **Adafruit GFX Library**
6.  **Adafruit SSD1306**

### Installation

1.  Open `main.ino` in Arduino IDE or VS Code (PlatformIO).
2.  Select your board (e.g., **DOIT ESP32 DEVKIT V1**).
3.  **Partition Scheme**: Select "Huge APP (3MB No OTA/1MB SPIFFS)" or similar if you run out of space, though default usually works.
4.  Upload the code.

## 🚀 Usage

### 1. Initial Configuration

- On first boot, the OLED will show "Connecting WiFi...".
- Connect your phone/PC to the WiFi hotspot named **`ESP32-Energy-Meter`**.
- A portal should open automatically (or go to `192.168.4.1`).
- Select your WiFi network, enter the password, and configure your **MQTT Topic**.

### 2. Physical Interface (OLED)

- **Short Press**: Wakes up the screen and cycles through 8 pages:
  - **P0**: Dashboard (Summary)
  - **P1-P5**: Large detail views (Voltage, Current, Power, Freq, PF)
  - **P6**: Energy (Today & Month)
  - **P7**: History (Yesterday & Prev Month)
- **Long Press (10s)**: Factory resets WiFi settings and reboots.

### 3. Web Dashboard

- Find the ESP32's IP address on **Page 0** of the OLED.
- Open a browser and navigate to `http://<ESP_IP_ADDRESS>/`.
- **Features**:
  - Live data cards (updates every 10s).
  - **Download Log**: A button to download the `data.csv` file containing daily energy history.
  - **Remote Controls**: Buttons to remotely reboot the device and to delete the CSV log file.

### 4. MQTT Integration

The device publishes a JSON payload to the configured topic (default: `caklutfi/power/pzem_main`) every 10 seconds.

**Example Payload:**

```json
{
  "timestamp": "2024-02-23 16:15:33",
  "v": 220.5, // Voltage (V)
  "i": 1.25, // Current (A)
  "p": 275, // Power (W)
  "f": 50.0, // Frequency (Hz)
  "pf": 0.95, // Power Factor
  "e_today": 2.5, // Energy Today (kWh)
  "e_yest": 2.4, // Energy Yesterday (kWh)
  "e_month": 50.2, // Energy This Month (kWh)
  "e_prev_m": 48.0, // Energy Previous Month (kWh)
  "e_total": 1205.5 // Total Lifetime Energy (kWh)
}
```

### 5. OTA Updates

- The device broadcasts as `esp32-energy-meter`.
- You can upload new firmware wirelessly via the Arduino IDE network port selection.

## 📂 File System (LittleFS)

- **`data.csv`**: Stores daily energy logs.
- Format: `YYYY-MM-DD HH:MM, Daily_kWh, Total_Accumulator_kWh`

## 📝 License

This project is open-source. Feel free to modify and distribute.

---

_Created with ❤️ using ESP32 & PZEM-004T_
