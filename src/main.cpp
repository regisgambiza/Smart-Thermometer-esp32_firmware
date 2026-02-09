#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <WebServer.h>
#include <WiFiManager.h>
#include <esp_sleep.h>
#include <Adafruit_SHT31.h>

// ================= CONFIG =================
#define SLEEP_DURATION_SEC 60
#define AWAKE_WINDOW_MS 20000

// I2C
static const uint8_t kSdaPin = 8;
static const uint8_t kSclPin = 9;

// Battery ADC
static const uint8_t kAdcPin = 2;
static const float kAdcRefV = 3.3f;
static const float kAdcMax = 4095.0f;
static const float kBattRTop = 10000.0f;
static const float kBattRBottom = 10000.0f;
static const float kBattDivider =
    (kBattRTop + kBattRBottom) / kBattRBottom;

// calibration from your previous project
static const float kAdcCal = 0.712f;

// ================= GLOBALS =================
WebServer server(80);
Adafruit_SHT31 sht31 = Adafruit_SHT31();

float temperature = 0;
float humidity = 0;
float battery_v = 0;

// ================= STATIC IP =================
// Adjust these to match your LAN.
static const IPAddress kStaticIp(192, 168, 1, 50);
static const IPAddress kGateway(192, 168, 1, 1);
static const IPAddress kSubnet(255, 255, 255, 0);
static const IPAddress kDns1(8, 8, 8, 8);
static const IPAddress kDns2(1, 1, 1, 1);

// ================= BATTERY % =================
int batteryPercent(float v)
{
    if (v >= 4.20f) return 100;
    if (v <= 3.20f) return 0;

    return (int)((v - 3.2f) / (4.2f - 3.2f) * 100.0f);
}

// ================= HTTP =================
void handleData()
{
    String json = "{";
    json += "\"temperature\":" + String(temperature, 1) + ",";
    json += "\"humidity\":" + String(humidity, 1) + ",";
    json += "\"battery_v\":" + String(battery_v, 2) + ",";
    json += "\"battery_pct\":" + String(batteryPercent(battery_v));
    json += "}";

    server.send(200, "application/json", json);
}

// ================= SETUP =================
void setup()
{
    Serial.begin(115200);
    delay(300);

    // I2C
    Wire.begin(kSdaPin, kSclPin);
    sht31.begin(0x44);

    analogReadResolution(12);
    analogSetAttenuation(ADC_11db);

    // -------- READ SENSOR --------
    temperature = sht31.readTemperature();
    humidity = sht31.readHumidity();

    float adc = analogRead(kAdcPin);

    battery_v = (adc / kAdcMax) *
                kAdcRefV *
                kBattDivider *
                kAdcCal;

    // -------- WIFI MANAGER --------
    WiFi.mode(WIFI_STA);

    WiFiManager wm;
    bool res = wm.autoConnect(
        "SmartThermo-Setup",
        "12345678"
    );

    if (!res)
    {
        ESP.restart();
    }

    if (!WiFi.config(kStaticIp, kGateway, kSubnet, kDns1, kDns2))
    {
        Serial.println("WARN: Static IP config failed");
    }

    Serial.print("IP: ");
    Serial.println(WiFi.localIP());

    // -------- WEB SERVER --------
    server.on("/data", handleData);
    server.begin();
}

// ================= LOOP =================
void loop()
{
    server.handleClient();

    static unsigned long start = millis();

    // keep awake so PC can read
    if (millis() - start > AWAKE_WINDOW_MS)
    {
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);

        esp_sleep_enable_timer_wakeup(
            (uint64_t)SLEEP_DURATION_SEC * 1000000ULL
        );

        esp_deep_sleep_start();
    }
}
