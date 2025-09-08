#include <WiFi.h>
#include <WebServer.h>
#include "DHTesp.h"
#include "RTClib.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ------------------- WiFi -------------------
const char* SSID = "Wokwi-GUEST";
const char* password = "";

// ------------------- OpenAI API -------------------
const char* openaiApiKey = "b453666eb3d04c1fa7c608375d88f7fc"; // свій ключ

// ------------------- RTC, DHT22, Gas -------------------
RTC_DS1307 rtc;
DHTesp dhtSensor;
const int DHT_PIN = 15;
const int GAS_PIN = 34;
WebServer server(80);

// ------------------- OLED -------------------
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
TwoWire I2COLED = TwoWire(1);
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &I2COLED);

// ------------------- Дані -------------------
String dataValue = "Loading...";
String recommendation = "No recommendation yet";

// ------------------- HTML -------------------
void sendHtml() {
  String html = "<!DOCTYPE html><html lang='en'>";
  html += "<head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1'>";
  html += "<title>SafeCap</title>";
  html += "<style>";
  html += "body { font-family: Arial, sans-serif; margin:0; padding:0; background:#f9fafb; color:#333; }";
  html += "header { background:#2563eb; color:white; padding:1em; text-align:center; }";
  html += "h1 { margin:0; font-size:1.8em; }";
  html += "main { display:flex; flex-direction:column; align-items:center; padding:1em; }";
  html += ".card { background:white; box-shadow:0 2px 6px rgba(0,0,0,0.1); border-radius:10px; padding:1em; margin:1em 0; width:90%; max-width:500px; word-wrap:break-word; }";
  html += ".card h2 { margin-top:0; font-size:1.2em; color:#2563eb; }";
  html += "pre { font-size:1em; white-space:pre-wrap; word-wrap:break-word; margin:0; }";
  html += ".buttons { display:flex; justify-content:center; gap:1em; margin-top:1em; flex-wrap:wrap; }";
  html += "button { background:#2563eb; color:white; border:none; padding:0.7em 1.2em; border-radius:6px; font-size:1em; cursor:pointer; transition:0.2s; }";
  html += "button:hover { background:#1e40af; }";
  html += "</style></head>";
  
  html += "<body>";
  html += "<header><h1>SafeCap Monitor</h1></header>";
  html += "<main>";
  html += "<div class='card'><h2>Sensor Data</h2><pre>" + dataValue + "</pre></div>";
  html += "<div class='card'><h2>AI Recommendation</h2><pre>" + recommendation + "</pre></div>";
  html += "<div class='buttons'>";
  html += "<button onclick='location.href=\"/update?value=rec\"'>Get Recommendation</button>";
  html += "<button onclick='location.reload()'>Refresh Data</button>";
  html += "</div>";
  html += "</main></body></html>";

  server.send(200, "text/html", html);
}


void handleRoot() { sendHtml(); }

// ------------------- GPT запит -------------------
void request_gpt(String prompt) {
  DynamicJsonDocument jsonDocument(2048);
  jsonDocument["model"] = "gpt-3.5-turbo";
  JsonArray messages = jsonDocument.createNestedArray("messages");

  JsonObject sys = messages.createNestedObject();
  sys["role"] = "system";
  sys["content"] = "You are an AI system for SafeCap that analyzes environmental and health data.";

  JsonObject usr = messages.createNestedObject();
  usr["role"] = "user";
  usr["content"] = prompt;

  HTTPClient http;
  String apiUrl = "https://artificialintelligence.openai.azure.com/openai/deployments/test/chat/completions?api-version=2023-05-15";
  http.begin(apiUrl);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("api-key", openaiApiKey);

  String body;
  serializeJson(jsonDocument, body);

  int httpCode = http.POST(body);
  if (httpCode == 200) {
    String response = http.getString();
    DynamicJsonDocument resDoc(8192);
    deserializeJson(resDoc, response);
    recommendation = resDoc["choices"][0]["message"]["content"].as<String>();
    Serial.println("AI Recommendation: " + recommendation);
  } else {
    recommendation = "Failed: " + String(httpCode);
    Serial.println(recommendation);
  }
  http.end();
}

void handleUpdate() {
  if (server.hasArg("value")) {
    if (server.arg("value") == "rec") {
      request_gpt("Analyze SafeCap data:\n" + dataValue);
    }
  }
  sendHtml();
}

// ------------------- SETUP -------------------
void setup() {
  Serial.begin(115200);

  dhtSensor.setup(DHT_PIN, DHTesp::DHT22);

  // RTC
  Wire.begin(21, 22);
  if (!rtc.begin()) Serial.println("Couldn't find RTC");

  // OLED
  I2COLED.begin(14, 12);
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) Serial.println("SSD1306 fail");
  display.clearDisplay();

  // WiFi
  WiFi.begin(SSID, password);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.println("\nConnected, IP: " + WiFi.localIP().toString());

  // WebServer
  server.on("/", handleRoot);
  server.on("/update", handleUpdate);
  server.begin();
}
// ------------------- Gas Sensor -------------------
const float VCC = 3.3;
const float RL = 10000.0; // 10kΩ

float getGasPPM() {
  int adc = analogRead(GAS_PIN);
  float voltage = adc * (VCC / 4095.0);

  // Обчислюємо Rs
  if (voltage <= 0.1) voltage = 0.1; // захист від ділення на 0
  float Rs = (VCC - voltage) * RL / voltage;

  float R0 = 8500.0;

  float ratio = Rs / R0;

  // Спрощена формула апроксимації MQ-135 (CO2)
  // log10(ppm) = a * log10(ratio) + b
  // Значення a,b підібрані з даташиту (для CO2 приблизно a=-2.3, b=0.72)
  float a = -2.3;
  float b = 0.72;
  float ppm_log = a * log10(ratio) + b;
  float ppm = pow(10, ppm_log);

  if (ppm < 0) ppm = 0;
  return ppm;
}
// ------------------- LOOP -------------------
void loop() {
  server.handleClient();

  // RTC
  DateTime now = rtc.now();
  String Time = String(now.hour()) + ":" + String(now.minute()) + ":" + String(now.second());

  // DHT22
  TempAndHumidity th = dhtSensor.getTempAndHumidity();
  String Temp = String(th.temperature, 1) + " C";
  String Humidity = String(th.humidity, 1) + " %";

  // Gas
  float gasPPM = getGasPPM();
  String Gas = String(gasPPM, 1) + " ppm";

  // Формуємо дані
  dataValue = "Time: " + Time + "\n" +
              "Temp: " + Temp + "\n" +
              "Humidity: " + Humidity + "\n" +
              "Gas: " + Gas + "\n";

  // OLED
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(0,0);
  display.println("SafeCap Monitor");
  display.println("Time: " + Time);
  display.println("Temp: " + Temp);
  display.println("Hum: " + Humidity);
  display.println("Gas: " + Gas);
  display.display();

  delay(1000);
}
