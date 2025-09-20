#include <WiFi.h>
#include <WiFiManager.h>          // tzapu/WiFiManager
#include <time.h>
#include <Wire.h>
#include <TFT_eSPI.h>             // Bodmer/TFT_eSPI (includes TFT_eSprite)
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <RV-3028-C7.h>        // SparkFun RV-3028-C7
#include <Preferences.h>

#define MAX_RPM 7000
#define BOOST_SENSOR_PIN 34
#define RPM_SENSOR_PIN 35

// ---------- Globals ----------
TFT_eSPI tft = TFT_eSPI();
TFT_eSprite spr = TFT_eSprite(&tft);

Adafruit_MPU6050 mpu;
RV3028 rtc;
Preferences prefs;

float gearRatios[6] = {0, 3.5, 2.1, 1.3, 1.0, 0.8}; // dummy, replace later
int maxGear = 5;
float curRPM = 0;
int curGear = 3; // placeholder, will come from speed/RPM correlation

float boostZero = 0.0;
float boostVal = 0.0;

unsigned long apStart = 0;
bool apMode = false;
String ipStatus = "";

const char* ntpServer = "pool.ntp.org";
const long gmtOffset_sec = 3600;
const int daylightOffset_sec = 3600;

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  Wire.begin();

  // TFT
  tft.init();
  tft.setRotation(1); // Landscape 320x170
  spr.createSprite(tft.width(), tft.height());
  spr.fillScreen(TFT_BLACK);
  spr.pushSprite(0,0);

  // RTC
  if (!rtc.begin()) {
    Serial.println("RV3028 not found");
  } else {
    Serial.println("RV3028 OK");
  }

  // MPU6050
  if (!mpu.begin()) {
    Serial.println("MPU6050 not found");
  }

  // WiFi
  WiFi.mode(WIFI_STA);
  WiFiManager wm;
  bool res = wm.autoConnect("CarDash_AP");
  if (!res) {
    Serial.println("AP mode active");
    apMode = true;
    apStart = millis();
    ipStatus = "AP: " + WiFi.softAPIP().toString();
  } else {
    Serial.println("WiFi connected");
    ipStatus = "WiFi: " + WiFi.localIP().toString();
    syncTime();
  }

  // Calibrate boost sensor at idle/startup
  boostZero = analogRead(BOOST_SENSOR_PIN);

  spr.fillScreen(TFT_BLACK);
  spr.setTextColor(TFT_WHITE, TFT_BLACK);
  spr.drawString("Init complete", 10, 10, 2);
  spr.pushSprite(0,0);
  delay(1000);
}

// ---------- Loop ----------
void loop() {
  handleWiFi();
  readSensors();
  drawDashboard();
  delay(100);
}

// ---------- Functions ----------
void handleWiFi() {
  if (apMode && (millis() - apStart > 300000)) { // 5 min
    WiFi.softAPdisconnect(true);
    apMode = false;
    ipStatus = "WiFi OFF";
  }
}

void syncTime() {
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  struct tm timeinfo;
  if (getLocalTime(&timeinfo)) {
    rtc.setTime(
      timeinfo.tm_sec,
      timeinfo.tm_min,
      timeinfo.tm_hour,
      timeinfo.tm_wday,
      timeinfo.tm_mday,
      timeinfo.tm_mon + 1,
      timeinfo.tm_year + 1900
    );
    Serial.println("Time synced to RTC");
  } else {
    Serial.println("NTP failed, using RTC only");
  }
}

void readSensors() {
  // Read boost (simple linear scale for demo)
  float raw = analogRead(BOOST_SENSOR_PIN);
  boostVal = (raw - boostZero) / 1024.0 * 250.0; // crude, adjust scaling

  // Fake RPM for demo (later: hall sensor interrupt)
  curRPM = (millis() / 50) % MAX_RPM;
}

void drawDashboard() {
  spr.fillScreen(TFT_BLACK);

  // Time
  struct tm timeinfo;
  if (getLocalTime(&timeinfo)) {
    char buf[16];
    strftime(buf, sizeof(buf), "%H:%M:%S", &timeinfo);
    spr.drawString(buf, 10, 5, 4);
  }

  // WiFi/IP status
  spr.drawRect(240, 0, 80, 20, TFT_WHITE);
  spr.setTextDatum(TL_DATUM);
  spr.setTextColor(TFT_WHITE, TFT_BLACK);
  spr.drawString(ipStatus, 242, 5, 1);

  // RPM bar
  int barTop = 60;
  int barBottom = 100;
  int rpmX = map(curRPM, 0, MAX_RPM, 0, spr.width());
  spr.fillRect(0, barTop, rpmX, barBottom-barTop, TFT_WHITE);
  spr.drawRect(0, barTop, spr.width(), barBottom-barTop, TFT_WHITE);

  // Gear helper line
  if (curRPM > 0) {
    if (curRPM < 3000 && curGear > 1) {
      float nextDown = curRPM * (gearRatios[curGear] / gearRatios[curGear - 1]);
      uint16_t color = (nextDown >= 2500 && nextDown <= 4000) ? TFT_GREEN : TFT_RED;
      int x = map(nextDown, 0, MAX_RPM, 0, spr.width());
      spr.drawLine(x, barTop, x, barBottom, color);
    } else if (curRPM >= 3000 && curGear < maxGear) {
      float nextUp = curRPM * (gearRatios[curGear] / gearRatios[curGear + 1]);
      int x = map(nextUp, 0, MAX_RPM, 0, spr.width());
      spr.drawLine(x, barTop, x, barBottom, TFT_CYAN);
    }
  }

  // Boost
  spr.setTextColor(TFT_YELLOW, TFT_BLACK);
  spr.drawString("Boost: " + String(boostVal,1) + " kPa", 10, 120, 2);

  // Tilt
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);
  spr.setTextColor(TFT_GREEN, TFT_BLACK);
  spr.drawString("Tilt X:" + String(a.acceleration.x,1), 200, 120, 2);
  spr.drawString("Tilt Y:" + String(a.acceleration.y,1), 200, 140, 2);

  spr.pushSprite(0,0);
}
