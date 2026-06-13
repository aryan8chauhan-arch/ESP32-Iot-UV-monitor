/*
  ESP32-C5: ML8511 UV + NTP time + IP-location + Google Sheets + Firebase RTDB + Buzzer + OLED Display
  Improved UI + Full Timestamp + Clean Serial Output + UV Voltage upload/print
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include "time.h"
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "secrets.h" // contains my WIFI_SSID, PASSWORD, SHEETS_URL and FIREBASE_URL
// use the secrets_template.h file inside ESP32_config folder for reference.


#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// ========== CONFIG ==========
const char* NTP_SERVER = "time.google.com";
const long GMT_OFFSET_SEC = 19800;
const int DAYLIGHT_OFFSET_SEC = 0;

const int UV_PIN = 2;
const int BUZZER_PIN = 9;
const int SDA_PIN = 6;
const int SCL_PIN = 7;

// ============================

// ---- Draw WiFi signal strength bars ----
void drawWiFiSignal(int x, int y) {
  long rssi = WiFi.RSSI();
  int strength = map(rssi, -100, -50, 0, 4);
  strength = constrain(strength, 0, 4);
  for (int i = 0; i < 4; i++) {
    int h = (i + 1) * 3;
    if (i < strength) display.fillRect(x + (i * 4), y - h, 3, h, SSD1306_WHITE);
    else display.drawRect(x + (i * 4), y - h, 3, h, SSD1306_WHITE);
  }
}

// ---- Connect to WiFi ----
void wifiConnect() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(10, 10);
  display.println("Connecting to WiFi...");
  display.display();

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int tries = 0;

  // ---- Progress bar setup ----
  int barWidth = 100;
  int barX = 14;
  int barY = 30;
  int barHeight = 8;

  // ---- Animated connection attempt ----
  while (WiFi.status() != WL_CONNECTED && tries < 40) {
    int progress = map(tries, 0, 40, 0, barWidth);

    // Draw progress bar outline
    display.drawRect(barX, barY, barWidth, barHeight, SSD1306_WHITE);

    // Fill progress portion
    display.fillRect(barX, barY, progress, barHeight, SSD1306_WHITE);

    // Draw animated dots (...) after "Connecting"
    display.setCursor(10, 10);
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.print("Connecting");
    for (int i = 0; i < (tries % 4); i++) display.print(".");
    display.display();

    delay(200);
    display.fillRect(barX, barY, progress, barHeight, SSD1306_BLACK); // clear progress for next frame

    tries++;
  }

  display.clearDisplay();
  display.setTextSize(2);
  display.setCursor(15, 25);

  if (WiFi.status() == WL_CONNECTED) {
    // ✅ Success message
    display.setTextColor(SSD1306_WHITE);
    display.println("WiFi OK");
    display.setTextSize(1);
    display.setCursor(5, 50);
    display.println("IP: " + WiFi.localIP().toString());
    display.display();

    // Small blink animation
    for (int i = 0; i < 3; i++) {
      display.invertDisplay(true);
      delay(200);
      display.invertDisplay(false);
      delay(200);
    }

  } else {
    // ❌ Failure message
    display.setTextColor(SSD1306_WHITE);
    display.println("WiFi Failed");
    display.setTextSize(1);
    display.setCursor(15, 50);
    display.println("Check credentials!");
    display.display();

    // Flash alert
    for (int i = 0; i < 2; i++) {
      display.invertDisplay(true);
      delay(300);
      display.invertDisplay(false);
      delay(300);
    }
  }

  delay(1000);
  display.clearDisplay();
}



// ---- Get formatted time ----
String getTimeString() {
  struct tm t; if (!getLocalTime(&t)) return "NTP_FAIL";
  char buf[20]; strftime(buf, sizeof(buf), "%H:%M:%S", &t);
  return String(buf);
}
String getDateString() {
  struct tm t; if (!getLocalTime(&t)) return "NTP_FAIL";
  char buf[20]; strftime(buf, sizeof(buf), "%d-%m-%Y", &t);
  return String(buf);
}
String getFullTimestamp() {
  struct tm t; if (!getLocalTime(&t)) return "NTP_FAIL";
  char buf[25]; strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
  return String(buf);
}

// ---- Read ML8511 sensor: returns both voltage and index ----
void readUV(int pin, float &uvVoltage, float &uvIndex) {
  int raw = analogRead(pin);                     // 0..4095
  uvVoltage = (raw / 4095.0f) * 3.3f;            // sensor output in volts
  float uvV = uvVoltage - 1.0f;                  // ~1.0V baseline at no UV
  if (uvV < 0.0f) uvV = 0.0f;
  uvIndex = uvV * (10.0f / 1.8f);                // ~1.8V span maps to UVI 0..10
}

String uvCategory(float uvi) {
  if (uvi <= 2.0f) return "LOW";
  if (uvi <= 5.0f) return "MODERATE";
  if (uvi <= 7.0f) return "HIGH";
  if (uvi <= 10.0f) return "VERY HIGH";
  return "EXTREME";
}

// ---- Get location using IP ----
bool getLocation(String &country, String &city, double &lat, double &lon) {
  if (WiFi.status() != WL_CONNECTED) return false;
  HTTPClient http; http.begin("http://ip-api.com/json/");
  int code = http.GET();
  if (code != 200) { http.end(); return false; }
  String payload = http.getString(); http.end();

  StaticJsonDocument<512> doc;
  if (deserializeJson(doc, payload)) return false;
  country = doc["country"].as<String>();
  city = doc["city"].as<String>();
  lat = doc["lat"].as<double>();
  lon = doc["lon"].as<double>();
  return true;
}

// ---- Send to Google Sheets (now also sends uvVoltage) ----
bool sendToGoogleSheets(const String &timestamp, const String &country, const String &city,
                        double lat, double lon, float uvVoltage, float uvIndex, const String &uvLevel
                        ) {
  WiFiClientSecure client; client.setInsecure();
  HTTPClient http;
  http.begin(client, SHEETS_WEBAPP_URL);
  http.addHeader("Content-Type", "application/json");

  StaticJsonDocument<300> json;
  json["timestamp"] = timestamp;
  json["country"] = country;
  json["city"] = city;
  json["lat"] = lat;
  json["lon"] = lon;
  json["uvVoltage"] = uvVoltage;
  json["uvIndex"] = uvIndex;
  json["uvLevel"] = uvLevel;
  String payload; serializeJson(json, payload);
  int code = http.POST(payload);
  http.end();
  return (code == 200 || code == 201 || code == 302);
}

// ---- Send to Firebase (now also sends uvVoltage) ----
bool sendToFirebase(const String &timestamp, const String &country, const String &city,
                    double lat, double lon, float uvIndex, const String &uvLevel,
                    float uvVoltage) {
  if (WiFi.status() != WL_CONNECTED) return false;

  StaticJsonDocument<300> doc;
  doc["timestamp"] = timestamp; // full date + time
  doc["country"]   = country;
  doc["city"]      = city;
  doc["lat"]       = lat;
  doc["lon"]       = lon;
  doc["uvIndex"]   = uvIndex;
  doc["uvLevel"]   = uvLevel;
  doc["uvVoltage"] = uvVoltage; // <—— NEW

  String payload; serializeJson(doc, payload);

  WiFiClientSecure client; client.setInsecure();
  HTTPClient http;
  String url = String(FIREBASE_DATABASE_URL) + "/uv_readings.json";
  http.begin(client, url);
  http.addHeader("Content-Type", "application/json");

  int httpCode = http.POST(payload);
  http.end();
  return (httpCode == 200 || httpCode == 201);
}

// ---- Small WiFi Icon Bitmap (16x10 pixels) ----
static const unsigned char PROGMEM wifi_icon_bmp[] = {
  0x03, 0xE0,
  0x0F, 0xF8,
  0x1C, 0x1C,
  0x38, 0x0E,
  0x70, 0x07,
  0x63, 0xC3,
  0x67, 0xE3,
  0x00, 0x00,
  0x00, 0x18,
  0x00, 0x18
};

// ---- Spinner frames (simple rotating line) ----
const char spinnerFrames[4] = {'|', '/', '-', '\\'};
int spinnerIndex = 0;

// ---- Function to perform fade-out transition ----
void fadeOutScreen() {
  for (int i = 0; i < 5; i++) {
    display.invertDisplay(true);
    delay(100);
    display.invertDisplay(false);
    delay(100);
  }
  display.clearDisplay();
  display.display();
}

// ---- READY SCREEN with spinner + WiFi bitmap ----
void showReadyScreen() {
  display.clearDisplay();

  // Draw WiFi Icon
  display.drawBitmap(0, 0, wifi_icon_bmp, 16, 10, SSD1306_WHITE);

  // Time and Date (top right)
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(75, 0);
  display.print(getTimeString());
  display.setCursor(62, 8);
  display.print(getDateString());

  // Static "Ready to Connect" text
  display.setTextSize(2);
  display.setCursor(6, 28);
  display.print("Ready");

  // Spinner animation beside text
  display.setTextSize(2);
  display.setCursor(86, 28);
  display.print(spinnerFrames[spinnerIndex]);
  spinnerIndex = (spinnerIndex + 1) % 4;  // rotate through spinner frames

  display.display();
  delay(200);
}

// ---- READING SCREEN with fade-in transition ----
void showReadingScreen(String city, String country, float uv, String intensity, double lat, double lon) {
  fadeOutScreen();  // smooth fade transition from ready → reading

  // --- Slide 1: City + Country ---
  display.clearDisplay();
  display.drawBitmap(0, 0, wifi_icon_bmp, 16, 10, SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 20); display.println("City: " + city);
  display.setCursor(0, 32); display.println("Country: " + country);
  display.display();
  delay(2500);

  // --- Slide 2: UV Index + Intensity ---
  fadeOutScreen();
  display.clearDisplay();
  display.drawBitmap(0, 0, wifi_icon_bmp, 16, 10, SSD1306_WHITE);
  display.setTextSize(2);
  display.setCursor(0, 22);
  display.print("UV:");
  display.setTextSize(2);
  display.setCursor(40, 22);
  display.print(uv, 1);
  display.setTextSize(1);
  display.setCursor(0, 48);
  display.print("Intensity: " + intensity);
  display.display();
  delay(2500);

  // --- Slide 3: Latitude + Longitude (large font, centered) ---
  fadeOutScreen();
  display.clearDisplay();
  display.drawBitmap(0, 0, wifi_icon_bmp, 16, 10, SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 20);
  display.print("Latitude:");
  display.setTextSize(2);
  display.setCursor(54, 20);
  display.print(String(lat, 2));

  display.setTextSize(1);
  display.setCursor(0, 46);
  display.print("Longitude:");
  display.setTextSize(2);
  display.setCursor(62, 46);
  display.print(String(lon, 2));
  display.display();
  delay(3000);
}



// ==============================

void setup() {
  Serial.begin(115200);
  delay(100);

  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  Wire.begin(SDA_PIN, SCL_PIN);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(" OLED not found");
    while (true);
  }

  wifiConnect();
  configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, NTP_SERVER);
  display.clearDisplay(); display.display();
}

void loop() {
  showReadyScreen();
  delay(1000);

  if (Serial.available() > 0) {
    Serial.readString(); // consume input

    Serial.println("\n--- SENSOR TRIGGERED ---");

    // Read UV voltage + index
    float uvVoltage = 0.0f, uvIndex = 0.0f;
    readUV(UV_PIN, uvVoltage, uvIndex);
    String uvLevel = uvCategory(uvIndex);

    String country, city;
    double lat = 0.0, lon = 0.0;
    bool locOk = getLocation(country, city, lat, lon);
    if (!locOk) { city = "N/A"; country = "N/A"; }

    String timestamp = getFullTimestamp();

    // Serial output (clean format) — now includes UV voltage
    Serial.println("Timestamp: " + timestamp);
    Serial.println("City: " + city);
    Serial.println("Country: " + country);
    Serial.printf("UV Voltage: %.3f V\n", uvVoltage);       // <—— NEW
    Serial.printf("UV Index: %.2f (%s)\n", uvIndex, uvLevel.c_str());
    Serial.printf("Latitude: %.2f\n", lat);
    Serial.printf("Longitude: %.2f\n", lon);

    if (uvIndex > 7.0f) {
      Serial.println(":( High UV detected! Buzzer ON!");
      digitalWrite(BUZZER_PIN, HIGH);
      delay(2000);
      digitalWrite(BUZZER_PIN, LOW);
    }

    bool s1 = sendToGoogleSheets(timestamp, country, city, lat, lon, uvVoltage, uvIndex, uvLevel);
    bool s2 = sendToFirebase   (timestamp, country, city, lat, lon, uvIndex, uvLevel, uvVoltage);

    Serial.print("Sheets upload: ");   Serial.println(s1 ? "OK" : "FAILED");
    Serial.print("Firebase upload: "); Serial.println(s2 ? "OK" : "FAILED");
    Serial.println("------------------------\n");

    showReadingScreen(city, country, uvIndex, uvLevel, lat, lon);
    delay(4000);
  }
}
