#include <WiFi.h>
#include <WebServer.h>
#include <ThingSpeak.h>
#include <Adafruit_Sensor.h>
#include <DHT.h>
#include <LiquidCrystal_I2C.h>
#include <elapsedMillis.h>
#include "LittleFS.h"

#define DHTPIN 4 // pin DHT
#define DHTTYPE DHT21

#define RELAY1_PIN 17
#define RELAY2_PIN 25
#define RELAY3_PIN 26

const char* ssid = "UGMURO-INET";    // ganti
const char* password = "Gepuk15000";// ganti
const char* writeAPIKey = "WAHL0ORQ9Q8506QP";      // ganti
const unsigned long channelID = 3086495; // ganti

// INTERVALS (ms)
unsigned long thingSpeakInterval = 20000; // Naikkan ke 20 detik agar lebih stabil
unsigned long sensorInterval = 1000;      // Naikkan ke 1 detik untuk DHT
unsigned long displayInterval = 1000;

// PISAHKAN CLIENT NYA AGAR TIDAK BENTROK
WiFiClient webClient;
WiFiClient tsClient; 

WebServer server(80);

DHT dht(DHTPIN, DHTTYPE);
elapsedMillis thingSpeakMillis;
elapsedMillis sensorMillis;
elapsedMillis displayMillis;
LiquidCrystal_I2C lcd(0x27, 20, 4);

const int soilPin = 34; // ADC input
int soilValue = 0;
int soilPercentage = 0;
float temperature = 0;
float humidity = 0;

// state kontrol
bool modeAuto = true;   // default Auto
bool fanState = false;  // relay1
bool pumpState = false; // relay3

// ========================== JSON =============================
String jsonCurrentData() {
  String payload = "{";
  payload += "\"temperature\":" + String(temperature,2) + ",";
  payload += "\"humidity\":" + String(humidity,2) + ",";
  payload += "\"soil\":" + String(soilPercentage) + ",";
  payload += "\"mode\":\"" + String(modeAuto ? "auto" : "manual") + "\",";
  payload += "\"fan\":" + String(fanState ? 1 : 0) + ",";
  payload += "\"pump\":" + String(pumpState ? 1 : 0);
  payload += "}";
  return payload;
}

// ========================== WEB HANDLER =======================
void handleRoot() {
  if (!LittleFS.exists("/index.html")) {
    server.send(500, "text/plain", "index.html tidak ditemukan di LittleFS. Silakan upload folder data.");
    return;
  }
  File f = LittleFS.open("/index.html", "r");
  server.streamFile(f, "text/html");
  f.close();
}

void handleData() {
  // Tambahkan Header CORS agar browser tidak memblokir request
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", jsonCurrentData());
}

void handleControl() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  if (server.hasArg("mode")) {
    String m = server.arg("mode");
    if (m == "auto") modeAuto = true;
    if (m == "manual") modeAuto = false;
  }
  if (server.hasArg("fan")) {
    fanState = (server.arg("fan") == "1");
  }
  if (server.hasArg("pump")) {
    pumpState = (server.arg("pump") == "1");
  }
  server.send(200, "application/json", "{\"status\":\"ok\"}");
}

void handleNotFound(){
  String uri = server.uri();
  if (uri == "/") uri = "/index.html";
  
  if (LittleFS.exists(uri)) {
    String contentType = "text/plain";
    if (uri.endsWith(".html")) contentType = "text/html";
    else if (uri.endsWith(".css")) contentType = "text/css";
    else if (uri.endsWith(".js")) contentType = "application/javascript";
    
    File f = LittleFS.open(uri, "r");
    server.streamFile(f, contentType);
    f.close();
    return;
  }
  server.send(404, "text/plain", "Not found");
}

// ========================== SETUP =============================
void setup() {
  Serial.begin(921600);

  // Perbaikan inisialisasi LCD khusus ESP32
  lcd.init();
  lcd.backlight();
  lcd.setCursor(2, 0); lcd.print("Agroteknologi IoT");
  delay(1500); lcd.clear();

  pinMode(RELAY1_PIN, OUTPUT);
  pinMode(RELAY2_PIN, OUTPUT);
  pinMode(RELAY3_PIN, OUTPUT);
  digitalWrite(RELAY1_PIN, LOW);
  digitalWrite(RELAY2_PIN, LOW);
  digitalWrite(RELAY3_PIN, LOW);

  dht.begin();

  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS mount failed!");
  } else {
    Serial.println("LittleFS mounted.");
  }

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500); Serial.print(".");
  }
  Serial.println("\nConnected! IP Address: " + WiFi.localIP().toString());
  
  // Daftarkan tsClient khusus untuk ThingSpeak
  ThingSpeak.begin(tsClient);

  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.on("/control", handleControl);
  server.onNotFound(handleNotFound);
  
  server.begin();
  Serial.println("Web Server AKTIF di Port 80!");
}

// ========================== LOOP ==============================
void loop() {
  server.handleClient();

  if (sensorMillis >= sensorInterval) {
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t)) temperature = t;
    if (!isnan(h)) humidity = h;

    soilValue = analogRead(soilPin);
    soilPercentage = map(soilValue, 4095, 0, 0, 100);
    soilPercentage = constrain(soilPercentage, 0, 100);

    sensorMillis = 0;
  }

  // kontrol relay
  if (modeAuto) {
    if (temperature > 30) fanState = true; else fanState = false;
    if (soilPercentage < 40) pumpState = true; else pumpState = false;
  }
  digitalWrite(RELAY1_PIN, fanState ? HIGH : LOW);
  digitalWrite(RELAY3_PIN, pumpState ? HIGH : LOW);

  if (displayMillis >= displayInterval) {
    lcd.setCursor(0,0); lcd.print("T:"); lcd.print(temperature,1); lcd.print("C   ");
    lcd.setCursor(0,1); lcd.print("H:"); lcd.print(humidity,1); lcd.print("%   ");
    lcd.setCursor(0,2); lcd.print("S:"); lcd.print(soilPercentage); lcd.print("%   ");
    lcd.setCursor(0,3); lcd.print(modeAuto ? "MODE: AUTO   " : "MODE: MANUAL ");
    displayMillis = 0;
  }

  if (thingSpeakMillis >= thingSpeakInterval) {
    ThingSpeak.setField(1, temperature);
    ThingSpeak.setField(2, humidity);
    ThingSpeak.setField(3, soilPercentage);
    int x = ThingSpeak.writeFields(channelID, writeAPIKey);
    Serial.println(x == 200 ? "ThingSpeak OK" : "ThingSpeak FAIL: " + String(x));
    thingSpeakMillis = 0;
  }

  delay(2); // Menjaga stabilitas background task ESP32
}