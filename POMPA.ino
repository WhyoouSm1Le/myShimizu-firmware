#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include <PZEM004Tv30.h>
#include "secret.h"

#define RELAY_PIN 23
#define RELAY_ON HIGH 
#define RELAY_OFF LOW 
#define PZEM_RX_PIN 16
#define PZEM_TX_PIN 17

PZEM004Tv30 pzem(Serial2, PZEM_RX_PIN, PZEM_TX_PIN);

FirebaseData fbdo_control;
FirebaseData fbdo_sensor;
FirebaseData fbdo_heartbeat;
FirebaseAuth auth;
FirebaseConfig config;

bool lastPumpStatus = false; 
unsigned long lastSensorSendTime = 0;
const unsigned long sensorInterval = 2000;

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n--- Menginisialisasi Sistem Pompa & PZEM ---");
  digitalWrite(RELAY_PIN, RELAY_OFF); 
  pinMode(RELAY_PIN, OUTPUT);
  Serial.println("Relay di-set MATI untuk keamanan awal.");

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi Connected");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;

  if (Firebase.signUp(&config, &auth, "", "")) {
    Serial.println("Firebase SignUp OK");
  } else {
    Serial.printf("SignUp Error: %s\n", config.signer.signupError.message.c_str());
  }

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
}

void loop() {
  if (Firebase.ready()) {
    
    if (Firebase.RTDB.getJSON(&fbdo_control, "/PUMP_DATA")) {
      FirebaseJson &json = fbdo_control.to<FirebaseJson>();
      FirebaseJsonData jsonData;
      
      json.get(jsonData, "status");
      
      if (jsonData.success && (jsonData.type == "boolean" || jsonData.type == "bool")) {
        bool currentPumpStatus = jsonData.boolValue;

        if (currentPumpStatus != lastPumpStatus) {
          lastPumpStatus = currentPumpStatus;
          
          Serial.println("\n======================================");
          Serial.print("Sinyal Diterima! Status Pompa: ");
          Serial.println(currentPumpStatus ? "NYALA (ON)" : "MATI (OFF)");

          if (currentPumpStatus == true) {
            digitalWrite(RELAY_PIN, RELAY_ON);
            Serial.println("Relay dipicu -> Pompa Shimizu Aktif!");
          } else {
            digitalWrite(RELAY_PIN, RELAY_OFF);
            Serial.println("Relay dilepas -> Pompa Shimizu Nonaktif!");
          }
          Serial.println("======================================\n");
        }
      }
    }

    if (millis() - lastSensorSendTime >= sensorInterval) {
      lastSensorSendTime = millis();

      FirebaseJson hbJson;
      hbJson.set(".sv", "timestamp");
      
      if (Firebase.RTDB.setJSON(&fbdo_heartbeat, "esp_status/last_seen", &hbJson)) {
        Serial.println("[PING] Heartbeat terupdate ke Firebase!");
      } else {
        Serial.printf("[PING-ERROR] Gagal update heartbeat: %s\n", fbdo_heartbeat.errorReason().c_str());
      }

      float voltage = pzem.voltage();
      float current = pzem.current();
      float power   = pzem.power();
      float energy  = pzem.energy(); 

      if (isnan(voltage)) {
        Serial.println("[ERROR] Gagal membaca data PZEM! Cek sambungan kabel AC / CT.");
      } else {
        Serial.println("--- Mengirim Data PZEM Terbaru ---");
        Serial.printf("V: %.1f V | A: %.2f A | W: %.1f W | Wh: %.2f kWh\n", voltage, current, power, energy);

        FirebaseJson json;
        json.set("voltage", voltage);
        json.set("current", current);
        json.set("power", power);
        json.set("energy", energy);
        
        FirebaseJson ts;
        ts.set(".sv", "timestamp");
        json.set("timestamp", ts);

        if (Firebase.RTDB.setJSON(&fbdo_sensor, "/PZEM_DATA", &json)) {
          Serial.println("Data + Timestamp Sukses Terunggah ke Firebase!");
        } else {
          Serial.printf("Gagal kirim JSON: %s\n", fbdo_sensor.errorReason().c_str());
        }
      }
      Serial.println("----------------------------------");
    }

  } else {
    static unsigned long errorLogTime = 0;
    if (millis() - errorLogTime > 5000) {
      Serial.println("Menunggu kesiapan Firebase...");
      errorLogTime = millis();
    }
  }
}