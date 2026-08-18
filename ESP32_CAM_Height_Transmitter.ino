/*
  ESP32-CAM  ->  Ultrasonic sensor + SD card (voice files) + WiFi Hotspot
  ------------------------------------------------------------------------
  Kaam:
   1) HC-SR04 se distance measure karke height nikalta hai (0-200 cm range
      display ke liye clamp hota hai).
   2) WiFi hotspot (Access Point) banata hai jisse DevKit V1 connect ho.
   3) Browser mein IP address khol ke height number + voice (audio file)
      dono milte hain (webpage HTML + <audio> tag).
   4) DevKit V1 GET /height se number lega, aur GET /audio.wav se voice
      file bhi CAM se download/stream kar sakta hai.

  SD Card Wiring:
    ESP32-CAM ka BUILT-IN microSD slot use ho raha hai (koi extra SD
    module nahi chahiye). Hum 1-BIT mode mein SD_MMC chala rahe hain,
    isliye sirf GPIO 14 (CLK), 15 (CMD), 2 (D0) use hote hain.
    GPIO 12 aur 13 free rehte hain -> humare ultrasonic sensor ke liye.

    *** 4-bit mode mat use karna, warna GPIO 12/13 clash ho jayenge ***

  HC-SR04 Wiring (same as pehle):
    VCC  -> 5V
    GND  -> GND
    TRIG -> GPIO13
    ECHO -> GPIO12  (5V se 3.3V ke liye 1k+2k resistor divider lagao)

  SD Card mein voice files:
    Root folder mein rakho, naam height ke number jaisa:
      /50.mp3  /51.mp3  /52.mp3 ... /200.mp3
    (sirf 50-200 range ki files chahiye — neeche 50 se koi voice nahi)

  Libraries (sab built-in ESP32 core ke saath aate hain, extra install
  nahi karna):
    WiFi.h, WebServer.h, SD_MMC.h, FS.h
*/

#include <WiFi.h>
#include <WebServer.h>
#include <SD_MMC.h>
#include <FS.h>

#define TRIG_PIN 13
#define ECHO_PIN 12

// ---- WiFi Hotspot settings ----
const char* ssid     = "HeightMeter";
const char* password = "12345678";   // kam se kam 8 char

// Sensor ground se kitni height (cm) par fix laga hai
const float SENSOR_HEIGHT_CM = 200.0;

// Voice files sirf isi range ke liye available hain
const int VOICE_MIN_CM = 50;
const int VOICE_MAX_CM = 200;

WebServer server(80);

float lastHeight = 0;      // 0-200 clamp, display ke liye
bool  sdReady = false;

// -------------------- Ultrasonic --------------------
float measureDistanceCM() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 30000); // 30ms timeout
  if (duration == 0) return -1; // koi object nahi mila
  return duration * 0.0343 / 2.0;
}

// -------------------- Web handlers --------------------

// Sirf number chahiye (DevKit V1 isko poll karega)
void handleHeight() {
  server.send(200, "text/plain", String((int)lastHeight));
}

// Root page: number + audio player
void handleRoot() {
  int h = (int)lastHeight;
  String html = "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
  html += "<meta http-equiv='refresh' content='2'>"; // har 2 sec auto refresh
  html += "<title>Height Meter</title></head><body style='text-align:center;font-family:sans-serif'>";
  html += "<h1>Height: " + String(h) + " cm</h1>";

  if (h >= VOICE_MIN_CM && h <= VOICE_MAX_CM && sdReady) {
    html += "<audio autoplay controls src='/audio.mp3'></audio>";
  } else if (!sdReady) {
    html += "<p>SD card not ready</p>";
  } else {
    html += "<p>Voice sirf " + String(VOICE_MIN_CM) + "-" + String(VOICE_MAX_CM) + " cm ke liye available hai</p>";
  }

  html += "</body></html>";
  server.send(200, "text/html", html);
}

// Current height ki mp3 file stream karo
void handleAudio() {
  int h = (int)lastHeight;

  if (!sdReady || h < VOICE_MIN_CM || h > VOICE_MAX_CM) {
    server.send(404, "text/plain", "Audio not available for this height");
    return;
  }

  // Yahan String hatakar char array aur snprintf ka use kiya gaya hai (GitHub / ArduinoDroid error fix)
  char path[16];
  snprintf(path, sizeof(path), "/%d.mp3", h);

  if (!SD_MMC.exists(path)) {
    server.send(404, "text/plain", "Voice file missing");
    return;
  }

  File f = SD_MMC.open(path, FILE_READ);
  if (!f) {
    server.send(500, "text/plain", "File open failed");
    return;
  }

  server.streamFile(f, "audio/mpeg");
  f.close();
}

// -------------------- Setup / Loop --------------------
void setup() {
  Serial.begin(115200);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  // SD card: 1-bit mode zaroori hai taaki GPIO 12,13 free rahein
  if (!SD_MMC.begin("/sdcard", true)) {
    Serial.println("SD card mount FAILED");
    sdReady = false;
  } else {
    Serial.println("SD card mounted OK");
    sdReady = true;
  }

  WiFi.softAP(ssid, password);
  Serial.print("Hotspot ON. IP address: ");
  Serial.println(WiFi.softAPIP());  // normally 192.168.4.1

  server.on("/", handleRoot);
  server.on("/height", handleHeight);
  server.on("/audio.mp3", handleAudio);
  server.begin();
  Serial.println("HTTP server started");
}

void loop() {
  server.handleClient();

  float distance = measureDistanceCM();
  if (distance > 0) {
    float height = SENSOR_HEIGHT_CM - distance;
    // 0-200 cm range mein clamp karo display ke liye
    if (height < 0) height = 0;
    if (height > 200) height = 200;
    lastHeight = height;
    Serial.print("Height: ");
    Serial.println(lastHeight);
  }
  delay(300);
}
