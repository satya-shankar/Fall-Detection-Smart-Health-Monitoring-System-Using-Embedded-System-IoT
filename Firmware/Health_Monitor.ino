// ESP32 IoT Health Monitor -> Blynk (SIM800L part NOT included)
// Virtual pins: V0 HR | V1 SpO2 | V2 Room Temp (DHT11) | V3 Humidity | V4 Fall | V5 Lat | V6 Lng
//               V7 ECG | V8 Body Temp (NTC 10K) | V9 ECG leads status
 
// ---- Blynk credentials (paste from Blynk Console) ----
#define BLYNK_TEMPLATE_ID   "TMPLxxxxxxx"
#define BLYNK_TEMPLATE_NAME "Health Monitor"
#define BLYNK_AUTH_TOKEN    "YOUR_AUTH_TOKEN"
#define BLYNK_PRINT Serial
 
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include "MAX30100_PulseOximeter.h"   // library: "MAX30100lib" by OXullo Intersecans
#include <DHT.h>
#include <TinyGPSPlus.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
 
char ssid[] = "YOUR_WIFI_NAME";   // 2.4 GHz only
char pass[] = "YOUR_WIFI_PASSWORD";
 
// ---- CircuitDigest GeoLinker (get key: circuitdigest.cloud -> My Account -> API Keys) ----
const char* GEO_API_KEY   = "YOUR_GEOLINKER_API_KEY";
const char* GEO_DEVICE_ID = "health_monitor";
#define GEO_INTERVAL_MS 30000UL      // upload every 30 s (API allows max 1 request / 10 s)
#define GEO_OFFSET_MIN  330          // local time offset from UTC in minutes (330 = India +5:30)
 
// MAX30100 LED current: if HR/SpO2 stay 0, try MAX30100_LED_CURR_24MA, then 50MA
#define IR_CURRENT MAX30100_LED_CURR_24MA
 
// ---- Pins ----
#define DHT_PIN      4           // DHT11 data (room temp + humidity)
#define NTC_PIN      34          // NTC 10K divider midpoint (body temp), ADC1
#define BUZZER_PIN   25
#define ECG_PIN      35
#define LO_PLUS      33          // AD8232 LO+ -> GPIO33
#define LO_MINUS     32          // AD8232 LO- -> GPIO32
#define ECG_SERIAL_PLOT false    // set true to see ECG on Arduino Serial Plotter (disables other Serial prints)
#define GPS_RX       16          // ESP32 RX2 <- GPS TX
#define GPS_TX       17          // ESP32 TX2 -> GPS RX
 
// ---- Body temperature settings (NTC 10K, beta equation) ----
#define SERIES_R     10000.0     // fixed resistor in the divider (ohm)
#define NOMINAL_R    10000.0     // NTC resistance at 25 C (ohm)
#define NOMINAL_T    25.0
#define BETA         3950.0      // check the datasheet of your probe
#define BODY_OFFSET  0.0         // skin reads lower than core: compare with a thermometer, then set (often +1 to +2)
#define FEVER_LIMIT  38.0        // deg C
 
// ---- Objects ----
BlynkTimer timer;
PulseOximeter pox;
DHT dht(DHT_PIN, DHT11);
TinyGPSPlus gps;
Adafruit_SSD1306 display(128, 64, &Wire, -1);
 
// ---- Data ----
int32_t heartRate = 0, spo2 = 0;
bool fingerOn = false;
float tempC = 0, humidity = 0;      // room temp + humidity (DHT11)
float bodyTemp = 0;                 // body temp (NTC 10K)
bool bodyValid = false;
double lat = 0, lng = 0;
bool fallDetected = false;
bool ecgLeadsOff = true;
int  ecgValue = 0;
unsigned long lastBeat = 0;
unsigned long fallTime = 0;
unsigned long lastMpu = 0;
 
// ---------- MPU6050/6500 raw read ----------
void mpuInit() {
  Wire.beginTransmission(0x68);
  Wire.write(0x6B);   // PWR_MGMT_1
  Wire.write(0);      // wake up
  Wire.endTransmission(true);
}
 
int16_t readWord() {
  int16_t hi = Wire.read();
  int16_t lo = Wire.read();
  return (hi << 8) | lo;
}
 
void checkFall() {
  if (millis() - lastMpu < 20) return;
  lastMpu = millis();
 
  Wire.beginTransmission(0x68);
  Wire.write(0x3B);   // ACCEL_XOUT_H
  Wire.endTransmission(false);
  Wire.requestFrom(0x68, 6, true);
  int16_t ax = readWord();
  int16_t ay = readWord();
  int16_t az = readWord();
 
  float g = sqrt((float)ax * ax + (float)ay * ay + (float)az * az) / 16384.0;
 
  static unsigned long freeFallAt = 0;
  if (g < 0.4) freeFallAt = millis();
  bool impact = (g > 2.5) && (millis() - freeFallAt < 1000);
  if (g > 3.5) impact = true;   // very hard hit
 
  if (impact && !fallDetected) {
    fallDetected = true;
    fallTime = millis();
    Serial.println("FALL DETECTED!");
  }
  if (fallDetected && millis() - fallTime > 10000) fallDetected = false;
 
  digitalWrite(BUZZER_PIN, fallDetected ? HIGH : LOW);
}
 
// ---------- MAX30100 ----------
void readMax() {
  pox.update();                      // must be called very often (every loop)
  float hr = pox.getHeartRate();     // 0 when no finger
  float sp = pox.getSpO2();
 
  if (hr > 40 && hr < 200) { heartRate = (int)hr; fingerOn = true; }
  else { heartRate = 0; fingerOn = false; }
 
  if (sp > 70 && sp <= 100) spo2 = (int)sp;
  else if (!fingerOn) spo2 = 0;
}
 
// ---------- GPS ----------
void readGPS() {
  while (Serial2.available()) gps.encode(Serial2.read());
  if (gps.location.isValid()) {
    lat = gps.location.lat();
    lng = gps.location.lng();
  }
}
 
// ---------- NTC 10K body temperature ----------
float readNTC() {
  long sum = 0;
  for (int i = 0; i < 16; i++) { sum += analogRead(NTC_PIN); delayMicroseconds(200); }
  float adc = sum / 16.0;
  if (adc < 50 || adc > 4045) return NAN;                 // probe open or shorted
  float r = SERIES_R * (4095.0 / adc - 1.0);              // NTC resistance
  float tK = 1.0 / (1.0 / (NOMINAL_T + 273.15) + log(r / NOMINAL_R) / BETA);
  return tK - 273.15;
}
 
void updateBodyTemp() {                       // called every 1 s by timer
  float t = readNTC();
  if (!isnan(t)) { bodyTemp = t + BODY_OFFSET; bodyValid = true; }
  else bodyValid = false;
}
 
// ================== OLED UI (128x64) ==================
#define C_ON        SSD1306_WHITE
#define C_OFF       SSD1306_BLACK
#define NUM_PAGES   5        // 0 Vitals | 1 Environment | 2 Body Temp | 3 ECG graph | 4 System status
#define PAGE_MS     4000     // each page stays 4 seconds
#define ECG_W       128
 
uint16_t ecgBuf[ECG_W];      // scrolling ECG waveform buffer
int ecgPos = 0;
 
int currentPage() { return (millis() / PAGE_MS) % NUM_PAGES; }
 
void sampleECGForScreen() {                  // ~66 samples/sec -> ~2 s of waveform on screen
  static unsigned long last = 0;
  if (millis() - last < 15) return;
  last = millis();
  ecgBuf[ecgPos] = ecgLeadsOff ? 0 : analogRead(ECG_PIN);
  ecgPos = (ecgPos + 1) % ECG_W;
}
 
void drawCentered(const String &s, int cx, int y, int size) {
  display.setTextSize(size);
  int w = s.length() * 6 * size;
  display.setCursor(cx - w / 2, y);
  display.print(s);
}
 
void drawHeart(int x, int y, bool big) {     // 16x16 icon, "big" = beat pulse
  if (big) {
    display.fillCircle(x + 4, y + 4, 4, C_ON);
    display.fillCircle(x + 11, y + 4, 4, C_ON);
    display.fillTriangle(x, y + 6, x + 15, y + 6, x + 7, y + 15, C_ON);
  } else {
    display.fillCircle(x + 5, y + 5, 3, C_ON);
    display.fillCircle(x + 10, y + 5, 3, C_ON);
    display.fillTriangle(x + 2, y + 7, x + 13, y + 7, x + 7, y + 13, C_ON);
  }
}
 
void drawDrop(int x, int y) {                // water-drop icon (SpO2 / humidity)
  display.fillCircle(x + 7, y + 10, 5, C_ON);
  display.fillTriangle(x + 7, y, x + 2, y + 8, x + 12, y + 8, C_ON);
}
 
void drawThermo(int x, int y) {              // thermometer icon
  display.drawRoundRect(x + 5, y, 6, 12, 3, C_ON);
  display.fillRect(x + 7, y + 5, 2, 8, C_ON);
  display.fillCircle(x + 8, y + 13, 4, C_ON);
}
 
void drawHeader(const char *title) {         // inverted title bar + WiFi signal bars
  display.fillRect(0, 0, 128, 12, C_ON);
  display.setTextColor(C_OFF);
  display.setTextSize(1);
  display.setCursor(4, 2);
  display.print(title);
  int bars = 0;
  if (WiFi.status() == WL_CONNECTED) {
    int r = WiFi.RSSI();
    bars = (r > -55) ? 4 : (r > -65) ? 3 : (r > -75) ? 2 : 1;
  }
  for (int i = 0; i < 4; i++) {
    int h = 3 + i * 2, x = 106 + i * 5;
    if (i < bars) display.fillRect(x, 10 - h, 3, h, C_OFF);
    else          display.drawRect(x, 10 - h, 3, h, C_OFF);
  }
  display.setTextColor(C_ON);
}
 
void drawDots(int page) {                    // page indicator
  for (int i = 0; i < NUM_PAGES; i++) {
    int x = 64 + (i - NUM_PAGES / 2) * 8 + 4;
    if (i == page) display.fillCircle(x, 62, 1, C_ON);
    else           display.drawPixel(x, 62, C_ON);
  }
}
 
void pageVitals() {
  drawHeader("VITAL SIGNS");
  display.drawFastVLine(64, 16, 40, C_ON);
  drawHeart(24, 15, (millis() - lastBeat) < 150);   // pulses on every detected beat
  drawDrop(89, 15);
  drawCentered((fingerOn && heartRate > 0) ? String(heartRate) : String("--"), 32, 34, 2);
  drawCentered((fingerOn && spo2 > 0) ? String(spo2) : String("--"), 96, 34, 2);
  drawCentered("BPM", 32, 53, 1);
  drawCentered("SpO2 %", 96, 53, 1);
}
 
void pageEnv() {
  drawHeader("ENVIRONMENT");
  display.drawFastVLine(64, 16, 40, C_ON);
  drawThermo(24, 15);
  drawDrop(89, 15);
  drawCentered(String(tempC, 1), 32, 34, 2);
  drawCentered(String((int)humidity), 96, 34, 2);
  drawCentered("ROOM C", 32, 53, 1);
  drawCentered("HUMIDITY %", 96, 53, 1);
}
 
void pageBody() {
  drawHeader("BODY TEMP");
  if (!bodyValid) {
    drawCentered("SENSOR ERROR", 64, 28, 1);
    drawCentered("Check NTC probe", 64, 40, 1);
    return;
  }
  drawCentered(String(bodyTemp, 1) + "C", 64, 22, 3);
  drawCentered(bodyTemp >= FEVER_LIMIT ? "HIGH - FEVER" : "Normal", 64, 50, 1);
}
 
void pageECG() {
  drawHeader("ECG MONITOR");
  if (ecgLeadsOff) {
    drawCentered("ELECTRODES OFF", 64, 26, 1);
    drawCentered("Attach RA / LA / RL", 64, 40, 1);
    return;
  }
  uint16_t mn = 4095, mx = 0;                // auto-scale to the signal
  for (int i = 0; i < ECG_W; i++) {
    if (ecgBuf[i] == 0) continue;
    if (ecgBuf[i] < mn) mn = ecgBuf[i];
    if (ecgBuf[i] > mx) mx = ecgBuf[i];
  }
  if (mx < mn + 200) mx = mn + 200;
  int prevY = -1;
  for (int x = 0; x < ECG_W; x++) {
    uint16_t v = ecgBuf[(ecgPos + x) % ECG_W];
    int y = map(constrain((int)v, (int)mn, (int)mx), mn, mx, 58, 16);
    if (x > 0 && v != 0 && prevY >= 0) display.drawLine(x - 1, prevY, x, y, C_ON);
    prevY = y;
  }
}
 
void pageStatus() {
  drawHeader("SYSTEM STATUS");
  display.setTextSize(1);
  display.setCursor(4, 18); display.print("WiFi : "); display.print(WiFi.status() == WL_CONNECTED ? "Connected" : "Offline");
  display.setCursor(4, 28); display.print("Blynk: "); display.print(Blynk.connected() ? "Online" : "Offline");
  display.setCursor(4, 38); display.print("GPS  : ");
  if (gps.location.isValid()) display.print("Fix");
  else { display.print("Searching ("); display.print(gps.satellites.value()); display.print(")"); }
  display.setCursor(4, 48); display.print("Fall : "); display.print(fallDetected ? "ALERT" : "Normal");
}
 
void drawFallAlert() {                       // full-screen flashing alert
  bool inv = (millis() / 400) % 2;
  display.fillScreen(inv ? C_ON : C_OFF);
  display.setTextColor(inv ? C_OFF : C_ON);
  drawCentered("! ALERT !", 64, 2, 1);
  drawCentered("FALL", 64, 14, 3);
  drawCentered("DETECTED", 64, 42, 2);
  display.setTextColor(C_ON);
}
 
void drawSplash(const char *msg) {
  display.clearDisplay();
  display.setTextColor(C_ON);
  drawHeart(56, 3, true);
  drawCentered("HEALTH", 64, 22, 2);
  drawCentered("MONITOR SYSTEM", 64, 40, 1);
  drawCentered(msg, 64, 54, 1);
  display.display();
}
 
void updateOLED() {
  display.clearDisplay();
  display.setTextColor(C_ON);
  if (fallDetected) {
    drawFallAlert();
    display.display();
    return;
  }
  int pg = currentPage();
  switch (pg) {
    case 0: pageVitals(); break;
    case 1: pageEnv();    break;
    case 2: pageBody();   break;
    case 3: pageECG();    break;
    case 4: pageStatus(); break;
  }
  drawDots(pg);
  display.display();
}
 
// ---------- Send to Blynk (every 2 s) ----------
void sendData() {
  float t = dht.readTemperature();             // DHT11 temp (room/ambient, not body temp)
  if (!isnan(t)) tempC = t;
 
  float h = dht.readHumidity();
  if (!isnan(h)) humidity = h;
 
  if (fingerOn) {
    Blynk.virtualWrite(V0, heartRate);
    Blynk.virtualWrite(V1, spo2);
  }
  Blynk.virtualWrite(V2, tempC);
  Blynk.virtualWrite(V3, humidity);
  Blynk.virtualWrite(V4, fallDetected ? "FALL DETECTED" : "Normal");
  if (lat != 0 && lng != 0) {
    Blynk.virtualWrite(V5, lat);
    Blynk.virtualWrite(V6, lng);
  }
 
  if (bodyValid) {
    Blynk.virtualWrite(V8, bodyTemp);
    static unsigned long lastFever = 0;       // fever notification at most once per 10 min
    if (bodyTemp >= FEVER_LIMIT && (lastFever == 0 || millis() - lastFever > 600000UL)) {
      lastFever = millis();
      Blynk.logEvent("fever_alert", "High body temperature!");
    }
  }
 
  if (!ECG_SERIAL_PLOT) Serial.printf("HR:%d SpO2:%d Room:%.1f Body:%.1f Hum:%.0f Fall:%d Lat:%.5f Lng:%.5f\n",
                heartRate, spo2, tempC, bodyValid ? bodyTemp : 0.0, humidity, fallDetected, lat, lng);
}
 
// ---------- ECG AD8232 ----------
int readECG() {                       // average 8 samples to reduce noise
  long sum = 0;
  for (int i = 0; i < 8; i++) sum += analogRead(ECG_PIN);
  return sum / 8;
}
 
void sendECG() {                      // every 200 ms
  static int lastState = -1;          // send status only when it changes (saves Blynk message limit)
  ecgLeadsOff = (digitalRead(LO_PLUS) == HIGH || digitalRead(LO_MINUS) == HIGH);
  if (lastState != (int)ecgLeadsOff) {
    lastState = (int)ecgLeadsOff;
    Blynk.virtualWrite(V9, ecgLeadsOff ? "Leads OFF" : "Connected");
  }
  if (ecgLeadsOff) return;
  ecgValue = readECG();
  Blynk.virtualWrite(V7, ecgValue);
}
 
void ecgSerialPlot() {                // fast sampling for Serial Plotter (~100 Hz)
  static unsigned long last = 0;
  if (millis() - last < 10) return;
  last = millis();
  bool off = (digitalRead(LO_PLUS) == HIGH || digitalRead(LO_MINUS) == HIGH);
  Serial.println(off ? 0 : analogRead(ECG_PIN));
}
 
// ---------- CircuitDigest GeoLinker (map at circuitdigest.cloud) ----------
// Uses our own GPS data (TinyGPS) and posts it to the GeoLinker HTTP API over WiFi.
void sendGeoLinker() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (!gps.location.isValid() || !gps.date.isValid() || !gps.time.isValid()) return;  // no fix -> nothing sent
 
  // GPS time is UTC; add the local offset for the timestamp
  struct tm t = {};
  t.tm_year = gps.date.year() - 1900;
  t.tm_mon  = gps.date.month() - 1;
  t.tm_mday = gps.date.day();
  t.tm_hour = gps.time.hour();
  t.tm_min  = gps.time.minute();
  t.tm_sec  = gps.time.second();
  time_t ts = mktime(&t) + GEO_OFFSET_MIN * 60;
  struct tm lt;
  gmtime_r(&ts, &lt);
  char tsBuf[24];
  strftime(tsBuf, sizeof(tsBuf), "%Y-%m-%d %H:%M:%S", &lt);
 
  String body = "{\"device_id\":\"" + String(GEO_DEVICE_ID) + "\"";
  body += ",\"timestamp\":[\"" + String(tsBuf) + "\"]";
  body += ",\"lat\":[" + String(gps.location.lat(), 6) + "]";
  body += ",\"long\":[" + String(gps.location.lng(), 6) + "]";
  body += ",\"payload\":[{\"heart_rate\":" + String(heartRate);
  body += ",\"spo2\":" + String(spo2);
  body += ",\"temperature\":" + String(tempC, 1);
  body += ",\"body_temp\":" + String(bodyValid ? bodyTemp : 0.0, 1);
  body += ",\"humidity\":" + String(humidity, 0);
  body += ",\"fall\":" + String(fallDetected ? 1 : 0) + "}]}";
 
  WiFiClientSecure client;
  client.setInsecure();                       // skips certificate check (fine for a prototype)
  HTTPClient http;
  http.setTimeout(5000);
  if (http.begin(client, "https://www.circuitdigest.cloud/api/v1/geolinker")) {
    http.addHeader("Authorization", GEO_API_KEY);
    http.addHeader("Content-Type", "application/json");
    int code = http.POST(body);
    Serial.printf("GeoLinker HTTP: %d\n", code);
    if (code != 200 && code > 0) Serial.println(http.getString());
    http.end();
  }
}
 
void onBeatDetected() {
  lastBeat = millis();       // makes the OLED heart pulse
  Serial.println("Beat!");   // prints on every detected heartbeat (debug)
}
 
void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  Wire.setClock(100000);   // note: pox.begin() resets I2C to 400 kHz
 
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LO_PLUS, INPUT);
  pinMode(LO_MINUS, INPUT);
 
  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  drawSplash("Initializing...");
 
  if (!pox.begin()) {
    Serial.println("MAX30100 not found - check wiring");
  } else {
    Serial.println("MAX30100 OK");
  }
  pox.setIRLedCurrent(IR_CURRENT);
  pox.setOnBeatDetectedCallback(onBeatDetected);
 
  mpuInit();
  dht.begin();
  pinMode(NTC_PIN, INPUT);
  Serial2.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);
 
  drawSplash("Connecting WiFi...");
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  drawSplash("Connected!");
  delay(700);
 
  timer.setInterval(2000L, sendData);
  timer.setInterval(200L, sendECG);
  timer.setInterval(1000L, updateBodyTemp);
  timer.setInterval(GEO_INTERVAL_MS, sendGeoLinker);
}
 
void loop() {
  Blynk.run();
  timer.run();
  readMax();
  readGPS();
  checkFall();
  sampleECGForScreen();
  if (ECG_SERIAL_PLOT) ecgSerialPlot();
 
  // OLED refresh: faster on Vitals (heart pulse), ECG graph and fall alert
  static unsigned long lastOled = 0;
  int pg = currentPage();
  unsigned long iv = fallDetected ? 200 : (pg == 0) ? 120 : (pg == 3) ? 100 : 250;
  if (millis() - lastOled >= iv) {
    lastOled = millis();
    updateOLED();
  }
}
