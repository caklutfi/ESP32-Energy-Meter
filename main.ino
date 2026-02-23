#include <WiFi.h>
#include <WiFiManager.h>
#include <PubSubClient.h>
#include <PZEM004Tv30.h>
#include <ArduinoJson.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Preferences.h> // Untuk simpan data saat mati lampu
#include "time.h"
#include <LittleFS.h>
#include <ArduinoOTA.h>
#include <WebServer.h>

// ================= CONFIG =================
char mqtt_topic[50] = "caklutfi/power/pzem_main";
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define BTN_PIN 18
#define RESET_HOLD_TIME 10000
#define PZEM_RX_PIN 7
#define PZEM_TX_PIN 5
#define I2C_SDA_PIN 9
#define I2C_SCL_PIN 11

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
HardwareSerial pzemSerial(1);
PZEM004Tv30 pzem(pzemSerial, PZEM_RX_PIN, PZEM_TX_PIN);
WiFiClient espClient;
PubSubClient client(espClient);
Preferences pref;
WebServer server(80);

// ================= VARIABLES =================
float v, i, p, e_total, e_month, f, pf, e_today, e_yesterday, e_prev_month;
float energyMonthStart = 0;
float energyDayStart = 0;
int lastMonth = -1;
int lastDay = -1;
int displayPage = 0;
bool screenOn = true;
unsigned long lastInteraction = 0;
unsigned long lastMqttPull = 0;

// ================= UI FUNCTIONS =================
void drawDashboard()
{
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  if (displayPage == 0)
  {
    // Page 0: Main Dashboard
    display.drawRect(0, 0, 64, 16, SSD1306_WHITE);
    display.setCursor(4, 4);
    display.printf("V %.1f", v);
    display.drawRect(64, 0, 64, 16, SSD1306_WHITE);
    display.setCursor(68, 4);
    display.printf("A %.2f", i);
    display.drawRect(0, 16, 64, 16, SSD1306_WHITE);
    display.setCursor(4, 20);
    display.printf("W %.0f", p);
    display.drawRect(64, 16, 64, 16, SSD1306_WHITE);
    display.setCursor(68, 20);
    display.printf("Hz %.1f", f);
    display.drawRect(0, 32, 128, 16, SSD1306_WHITE);
    display.setCursor(4, 36);
    display.printf("Day:%.2f Mo:%.1f", e_today, e_month);
  }
  else if (displayPage == 1)
  {
    display.setTextSize(2);
    display.setCursor(0, 0);
    display.print("VOLTAGE");
    display.setTextSize(3);
    display.setCursor(0, 25);
    display.printf("%.1f", v);
    display.setTextSize(1);
    display.print("V");
  }
  else if (displayPage == 2)
  {
    display.setTextSize(2);
    display.setCursor(0, 0);
    display.print("CURRENT");
    display.setTextSize(3);
    display.setCursor(0, 25);
    display.printf("%.2f", i);
    display.setTextSize(1);
    display.print("A");
  }
  else if (displayPage == 3)
  {
    display.setTextSize(2);
    display.setCursor(0, 0);
    display.print("POWER");
    display.setTextSize(3);
    display.setCursor(0, 25);
    display.printf("%.0f", p);
    display.setTextSize(1);
    display.print("W");
  }
  else if (displayPage == 4)
  {
    display.setTextSize(2);
    display.setCursor(0, 0);
    display.print("FREQ");
    display.setTextSize(3);
    display.setCursor(0, 25);
    display.printf("%.1f", f);
    display.setTextSize(1);
    display.print("Hz");
  }
  else if (displayPage == 5)
  {
    display.setTextSize(2);
    display.setCursor(0, 0);
    display.print("P.FACTOR");
    display.setTextSize(3);
    display.setCursor(0, 25);
    display.printf("%.2f", pf);
  }
  else if (displayPage == 6)
  {
    display.setTextSize(2);
    display.setCursor(0, 0);
    display.println("ENERGY");
    display.setTextSize(1);
    display.setCursor(0, 25);
    display.printf("Today: %.2f kWh\n\nMonth: %.2f kWh", e_today, e_month);
  }
  else if (displayPage == 7)
  {
    display.setTextSize(2);
    display.setCursor(0, 0);
    display.println("HISTORY");
    display.setTextSize(1);
    display.setCursor(0, 25);
    display.printf("Yest : %.2f kWh\n\nPrvMo: %.2f kWh", e_yesterday, e_prev_month);
  }
  display.setTextSize(1);
  display.setCursor(0, 56);
  display.print(WiFi.localIP());
  display.display();
}

// ================= LOGIC FUNCTIONS =================
void syncTime()
{
  configTime(7 * 3600, 0, "id.pool.ntp.org", "time.nist.gov");
  struct tm ti;
  if (getLocalTime(&ti))
    lastMonth = ti.tm_mon;
}

void loadStoredData()
{
  pref.begin("energy", false);
  energyMonthStart = pref.getFloat("start", 0);
  energyDayStart = pref.getFloat("dStart", 0);
  e_yesterday = pref.getFloat("yest", 0);
  e_prev_month = pref.getFloat("prevM", 0);
  lastMonth = pref.getInt("lMonth", -1);
  lastDay = pref.getInt("lDay", -1);
  pref.end();
}

void saveStoredData()
{
  pref.begin("energy", false);
  pref.putFloat("start", energyMonthStart);
  pref.putFloat("dStart", energyDayStart);
  pref.putFloat("yest", e_yesterday);
  pref.putFloat("prevM", e_prev_month);
  pref.putInt("lMonth", lastMonth);
  pref.putInt("lDay", lastDay);
  pref.end();
}

void logToCSV(struct tm ti, float dailyUsage, float totalAccumulator)
{
  bool needHeader = !LittleFS.exists("/data.csv");
  File file = LittleFS.open("/data.csv", FILE_APPEND);
  if (!file)
    return;

  if (needHeader)
  {
    file.println("Timestamp,Daily_kWh,Total_kWh");
  }

  // Format: YYYY-MM-DD HH:MM, Daily_kWh, Total_Accumulator_kWh
  file.printf("%04d-%02d-%02d %02d:%02d,%.2f,%.2f\n",
              ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday,
              ti.tm_hour, ti.tm_min, dailyUsage, totalAccumulator);
  file.close();
}

void checkTimeBasedResets(float currentE)
{
  struct tm ti;
  if (!getLocalTime(&ti))
    return;

  // Initialize on first run
  if (lastDay == -1)
  {
    lastDay = ti.tm_mday;
    energyDayStart = currentE;
    lastMonth = ti.tm_mon;
    energyMonthStart = currentE;
    saveStoredData();
    return;
  }

  // Day Change Logic
  if (ti.tm_mday != lastDay)
  {
    e_yesterday = currentE - energyDayStart;
    if (e_yesterday < 0)
      e_yesterday = 0;
    logToCSV(ti, e_yesterday, currentE); // Save to CSV

    energyDayStart = currentE;
    lastDay = ti.tm_mday;

    // Month Change Logic
    if (ti.tm_mon != lastMonth)
    {
      e_prev_month = currentE - energyMonthStart;
      if (e_prev_month < 0)
        e_prev_month = 0;
      energyMonthStart = currentE;
      lastMonth = ti.tm_mon;
    }
    saveStoredData(); // Save all new baselines
  }

  e_today = currentE - energyDayStart;
  if (e_today < 0)
    e_today = 0;
  e_month = currentE - energyMonthStart;
  if (e_month < 0)
    e_month = 0;
}

const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE HTML><html>
<head>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>ESP32 Energy</title>
  <style>
    body { font-family: sans-serif; text-align: center; margin:0; padding:20px; background-color: #222; color: #fff; }
    .card { background: #333; padding: 20px; margin: 10px; border-radius: 10px; display: inline-block; min-width: 120px; box-shadow: 0 4px 8px 0 rgba(0,0,0,0.2); }
    h2 { font-size: 1rem; margin-top: 0; color: #aaa; }
    .val { font-size: 1.8rem; font-weight: bold; color: #00e5ff; }
    .unit { font-size: 0.9rem; color: #ccc; }
    .btn { color: white; border: none; padding: 10px 20px; font-size: 1rem; border-radius: 5px; cursor: pointer; margin: 10px 5px; text-decoration: none; display: inline-block; }
    .btn-primary { background-color: #008CBA; }
    .btn-danger { background-color: #d32f2f; }
  </style>
</head>
<body>
  <h1>Energy Monitor</h1>
  <div class="card"><h2>Voltage</h2><div id="v" class="val">--</div><div class="unit">V</div></div>
  <div class="card"><h2>Current</h2><div id="i" class="val">--</div><div class="unit">A</div></div>
  <div class="card"><h2>Power</h2><div id="p" class="val">--</div><div class="unit">W</div></div>
  <div class="card"><h2>Freq</h2><div id="f" class="val">--</div><div class="unit">Hz</div></div>
  <div class="card"><h2>PF</h2><div id="pf" class="val">--</div><div class="unit"></div></div>
  <br>
  <div class="card"><h2>Today</h2><div id="e_today" class="val">--</div><div class="unit">kWh</div></div>
  <div class="card"><h2>Month</h2><div id="e_month" class="val">--</div><div class="unit">kWh</div></div>
  <div class="card"><h2>Total</h2><div id="e_total" class="val">--</div><div class="unit">kWh</div></div>
  <div style="margin-top: 20px;">
    <button onclick="fetch('/next-page');" class="btn btn-primary">Next Page</button>
    <a href="/data.csv" class="btn btn-primary">Download Log</a>
    <button onclick="if(confirm('Delete Log File?')) fetch('/reset-log').then(r => r.text()).then(t => alert(t));" class="btn btn-danger">Reset Log</button>
    <button onclick="if(confirm('Reboot Device?')) fetch('/reset');" class="btn btn-danger">Remote Reset</button>
  </div>
  <script>
    setInterval(function() {
      fetch('/json').then(r => r.json()).then(d => {
        for(let k in d) { if(document.getElementById(k)) document.getElementById(k).innerText = (d[k] === null) ? "NaN" : d[k].toFixed(k.startsWith('p') || k === 'v' ? 1 : 2); }
      });
    }, 10000);
  </script>
</body></html>)rawliteral";

// ================= MAIN SETUP & LOOP =================
void mqttCallback(char *topic, byte *payload, unsigned int length)
{
  // Reset if payload is '1' or starts with 'r' (e.g. "reset")
  if (length > 0 && ((char)payload[0] == '1' || (char)payload[0] == 'r'))
  {
    ESP.restart();
  }
}

void setup()
{
  setCpuFrequencyMhz(80); // Reduce CPU clock to 80MHz to lower temperature
  Serial.begin(115200);
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C))
    for (;;)
      ;

  // Boot Animation
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  for (int i = 0; i <= 100; i += 2)
  {
    display.clearDisplay();
    display.setCursor(10, 10);
    display.print("ESP32 Energy Meter");
    display.setCursor(30, 25);
    display.print("by Caklutfi");
    display.drawRect(14, 45, 100, 10, SSD1306_WHITE);
    display.fillRect(14, 45, i, 10, SSD1306_WHITE);
    display.display();
    delay(20);
  }
  delay(500);

  // Mount LittleFS
  if (!LittleFS.begin(true))
  {
    Serial.println("LittleFS Mount Failed");
  }

  display.clearDisplay();
  display.setCursor(0, 20);
  display.print("Connecting WiFi...");
  display.display();

  WiFiManager wm;
  WiFiManagerParameter custom_topic("topic", "MQTT Topic", mqtt_topic, 50);
  wm.addParameter(&custom_topic);

  if (!wm.autoConnect("ESP32-Energy-Meter"))
    ESP.restart();
  strcpy(mqtt_topic, custom_topic.getValue());

  syncTime();
  loadStoredData();
  client.setServer("test.mosquitto.org", 1883);
  client.setCallback(mqttCallback);

  // Web Server Setup
  server.on("/", []()
            { server.send(200, "text/html", index_html); });
  server.on("/json", []()
            {
    StaticJsonDocument<300> doc;
    doc["v"] = v; doc["i"] = i; doc["p"] = p; doc["f"] = f; doc["pf"] = pf; 
    doc["e_today"] = e_today; doc["e_month"] = e_month; doc["e_total"] = e_total;
    char buf[250];
    serializeJson(doc, buf);
    server.send(200, "application/json", buf); });
  server.on("/data.csv", []()
            {
    if (LittleFS.exists("/data.csv")) {
      File file = LittleFS.open("/data.csv", "r");
      server.streamFile(file, "text/csv");
      file.close();
    } else server.send(404, "text/plain", "No Data"); });
  server.on("/next-page", []()
            {
    displayPage = (displayPage + 1) % 8;
    screenOn = true;
    lastInteraction = millis();
    drawDashboard();
    server.send(200, "text/plain", "OK"); });
  server.on("/reset-log", []()
            {
    if (LittleFS.exists("/data.csv")) {
      LittleFS.remove("/data.csv");
      server.send(200, "text/plain", "Log file deleted.");
    } else {
      server.send(200, "text/plain", "No log file to delete.");
    } });
  server.on("/reset", []()
            {
    server.send(200, "text/plain", "Resetting...");
    delay(1000);
    ESP.restart(); });
  server.begin();

  // OTA (Over-the-Air) Update Setup
  ArduinoOTA.setHostname("esp32-energy-meter");
  // For security, it is highly recommended to set a password
  // ArduinoOTA.setPassword("your_password_here");

  ArduinoOTA
      .onStart([]()
               {
      // Stop other tasks and prepare display for update
      display.clearDisplay();
      display.setTextSize(2);
      display.setCursor(0, 0);
      display.print("OTA UPDATE");
      display.display(); })
      .onEnd([]()
             {
      display.clearDisplay();
      display.setCursor(0, 20);
      display.setTextSize(1);
      display.print("Update Complete!");
      display.setCursor(0, 40);
      display.print("Rebooting...");
      display.display(); })
      .onProgress([](unsigned int progress, unsigned int total)
                  {
      int percentage = (progress / (total / 100));
      display.clearDisplay();
      display.setTextSize(1);
      display.setCursor(0, 0); display.print("Receiving Update...");
      display.setTextSize(2);
      display.setCursor(35, 20); display.printf("%d%%", percentage);
      display.drawRect(14, 50, 100, 10, SSD1306_WHITE);
      display.fillRect(14, 50, percentage, 10, SSD1306_WHITE);
      display.display(); })
      .onError([](ota_error_t error)
               {
      display.clearDisplay();
      display.setTextSize(2);
      display.setCursor(0,0); display.print("OTA ERROR");
      display.setTextSize(1);
      display.setCursor(0,25);
      if (error == OTA_AUTH_ERROR) display.print("Authentication Failed");
      else if (error == OTA_CONNECT_ERROR) display.print("Connection Failed");
      else display.print("Update Failed");
      display.display(); });
  ArduinoOTA.begin();
}

void loop()
{
  server.handleClient(); // Handle Web Requests
  ArduinoOTA.handle();   // Handle incoming OTA requests
  if (!client.connected())
  {
    static unsigned long lastRecon = 0;
    if (millis() - lastRecon > 5000)
    {
      lastRecon = millis();
      if (client.connect("ESP32_Meter_Client"))
      {
        char subTopic[60];
        snprintf(subTopic, sizeof(subTopic), "%s/reset", mqtt_topic);
        client.subscribe(subTopic);
      }
    }
  }
  else
    client.loop();

  // Sensor & MQTT (Every 10s)
  if (millis() - lastMqttPull > 10000)
  {
    lastMqttPull = millis();
    static int failCount = 0;
    float temp_v = pzem.voltage();

    if (!isnan(temp_v))
    {
      failCount = 0; // Reset counter on success
      v = temp_v;
      i = pzem.current();
      p = pzem.power();
      f = pzem.frequency();
      pf = pzem.pf();
      e_total = pzem.energy();
    }
    else
    {
      failCount++;
      Serial.printf("PZEM Read Failed. Count: %d\n", failCount);
      // If failed 3 times (30 seconds), assume sensor is off/disconnected
      if (failCount >= 3)
      {
        v = NAN;
        i = NAN;
        p = NAN;
        f = NAN;
        pf = NAN;
        // Note: We do NOT reset e_total, as energy history should persist.
      }
      // If read fails for 1 minute (6 consecutive failures), reboot the device to recover.
      if (failCount >= 6)
      {
        Serial.println("PZEM communication failed repeatedly. Rebooting to recover.");
        ESP.restart();
      }
    }

    // This block is now outside the if/else, so it always runs
    checkTimeBasedResets(e_total);
    StaticJsonDocument<400> doc;

    struct tm ti;
    if (getLocalTime(&ti))
    {
      char timeStr[25];
      strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", &ti);
      doc["timestamp"] = timeStr;
    }

    // ArduinoJson will serialize NAN float values as 'null' in the JSON output.
    doc["v"] = v;
    doc["i"] = i;
    doc["p"] = p;
    doc["f"] = f;
    doc["pf"] = pf;
    doc["e_today"] = e_today;
    doc["e_yest"] = e_yesterday;
    doc["e_month"] = e_month;
    doc["e_prev_m"] = e_prev_month;
    doc["e_total"] = e_total;
    char buf[400];
    serializeJson(doc, buf);
    client.publish(mqtt_topic, buf);

    if (screenOn)
      drawDashboard();
  }

  // Screen Timeout (5 Min)
  if (screenOn && (millis() - lastInteraction > 300000))
  {
    screenOn = false;
    display.clearDisplay();
    display.display();
  }
  delay(10); // Small delay to allow CPU to idle/sleep
}