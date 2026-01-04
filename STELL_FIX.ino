#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <ESP32Servo.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

const char* ssid = "GANTI_NAMA_WIFI_DISINI";     
const char* password = "GANTI_PASSWORD_WIFI_DISINI";  

const char* mqtt_server = "your-hivemq-cloud-endpoint";
const int mqtt_port = 8883;
const char* mqtt_user = "spark";
const char* mqtt_pass = "Spark2025";

const char* topic_data = "steel_iot/data";
const char* topic_control = "steel_iot/control";

#define TRIG_DOOR 5
#define ECHO_DOOR 18
#define TRIG_CAP  32
#define ECHO_CAP  33
#define SERVO_PIN 13
#define LED_HIJAU  15 
#define LED_KUNING 2  
#define LED_MERAH  4  
#define BUZZER_PIN 23 

LiquidCrystal_I2C lcd(0x27, 16, 2);
Servo myServo;
WiFiClientSecure espClient;
PubSubClient client(espClient);

int distDoor; 
int distCap;  
bool isOpen = false;
bool isSystemLocked = false;

unsigned long lastBeepTime = 0;
const long beepInterval = 2000;
unsigned long lastMsg = 0;

int readDistance(int trigPin, int echoPin) {
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);
  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);
  long dur = pulseIn(echoPin, HIGH);
  return dur * 0.034 / 2;
}

void setup_wifi() {
  delay(10);
  lcd.clear();
  lcd.print("WiFi Connecting");
  Serial.println();
  Serial.print("Connecting to ");
  Serial.println(ssid);

  WiFi.begin(ssid, password);

  int attempt = 0;
  while (WiFi.status() != WL_CONNECTED && attempt < 20) {
    delay(500);
    Serial.print(".");
    attempt++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi connected");
    lcd.setCursor(0, 1);
    lcd.print("Success!");
  } else {
    lcd.setCursor(0, 1);
    lcd.print("Failed!");
  }
  delay(1000);
}

void callback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  Serial.print("Pesan dari Web: ");
  Serial.println(message);

  StaticJsonDocument<200> doc;
  DeserializationError error = deserializeJson(doc, message);

  if (!error) {
    if (doc.containsKey("locked")) {
      isSystemLocked = doc["locked"];

      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("REMOTE CONTROL");
      lcd.setCursor(0, 1);
      lcd.print(isSystemLocked ? "SYSTEM LOCKED" : "SYSTEM UNLOCKED");

      digitalWrite(BUZZER_PIN, HIGH); delay(100); digitalWrite(BUZZER_PIN, LOW);
      
      delay(1500);
      lcd.clear();
    }
  }
}

void reconnect() {
  while (!client.connected()) {
    Serial.print("Menghubungkan ke MQTT HiveMQ...");
    String clientId = "ESP32_STEEL_" + String(random(0xffff), HEX);
    
    if (client.connect(clientId.c_str(), mqtt_user, mqtt_pass)) {
      Serial.println("Connected");
      client.subscribe(topic_control);
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(TRIG_DOOR, OUTPUT);
  pinMode(ECHO_DOOR, INPUT);
  pinMode(TRIG_CAP, OUTPUT);
  pinMode(ECHO_CAP, INPUT);
  
  pinMode(LED_HIJAU, OUTPUT);
  pinMode(LED_KUNING, OUTPUT);
  pinMode(LED_MERAH, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW); 

  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  myServo.setPeriodHertz(50);
  myServo.attach(SERVO_PIN, 500, 2400);
  
  myServo.write(0); 

  Wire.begin(21, 22); 
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Smart Trash Bin");
  delay(1000);

  setup_wifi();
  
  espClient.setInsecure();
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
}

void loop() {
  if (!client.connected()) {
    reconnect();
  }
  client.loop(); 

  distDoor = readDistance(TRIG_DOOR, ECHO_DOOR);
  distCap = readDistance(TRIG_CAP, ECHO_CAP);

  bool isFull = (distCap > 0 && distCap < 5);

  if (distCap > 11) {
    digitalWrite(LED_HIJAU, HIGH); digitalWrite(LED_KUNING, LOW); digitalWrite(LED_MERAH, LOW); digitalWrite(BUZZER_PIN, LOW); 
  } 
  else if (distCap >= 5 && distCap <= 11) {
    digitalWrite(LED_HIJAU, HIGH); digitalWrite(LED_KUNING, HIGH); digitalWrite(LED_MERAH, LOW); digitalWrite(BUZZER_PIN, LOW); 
  } 
  else if (isFull) {
    digitalWrite(LED_HIJAU, HIGH); digitalWrite(LED_KUNING, HIGH); digitalWrite(LED_MERAH, HIGH);

    unsigned long currentMillis = millis();
    if (currentMillis - lastBeepTime >= beepInterval) {
      digitalWrite(BUZZER_PIN, HIGH); delay(100);
      digitalWrite(BUZZER_PIN, LOW);  delay(100);
      digitalWrite(BUZZER_PIN, HIGH); delay(100);
      digitalWrite(BUZZER_PIN, LOW);
      lastBeepTime = currentMillis;
    }
  }

  unsigned long now = millis();
  if (now - lastMsg > 2000) {
    lastMsg = now;
    
    int fillPercent = map(distCap, 20, 5, 0, 100); 
    fillPercent = constrain(fillPercent, 0, 100);

    StaticJsonDocument<200> doc;
    doc["fill"] = fillPercent;
    doc["bat"] = 100; 
    doc["temp"] = 30; 
    doc["locked"] = isSystemLocked; 

    char buffer[256];
    serializeJson(doc, buffer);
    client.publish(topic_data, buffer);
  }

  if (distDoor > 0 && distDoor < 15 && !isSystemLocked && !isFull) {
    if (!isOpen) {
      myServo.write(180); // Buka
      isOpen = true;
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Silakan Buang");
    }
    delay(100);
  } 
  else if (distDoor > 0 && distDoor < 15 && isFull) {
      if (!isOpen) {
        lcd.setCursor(0, 0);
        lcd.print("MAAF TONG PENUH!");
        lcd.setCursor(0, 1);
        lcd.print("TIDAK BISA BUKA ");
      }
  }

  else {
    if (isOpen) {
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print("Terima Kasih!");
      delay(1000); 
      
      myServo.write(0);
      isOpen = false;
      lcd.clear();
    }

    static unsigned long lastLCDUpdate = 0;
    if (millis() - lastLCDUpdate > 500 && !isOpen) {
      lastLCDUpdate = millis();
      lcd.setCursor(0, 0);
      
      if (isSystemLocked) {
        lcd.print("LOCKED BY WEB   ");
      } else {
        lcd.print("Status Sampah:  ");
      }
      
      lcd.setCursor(0, 1);
      if (distCap > 11) {
        lcd.print("AMAN [OK]       ");
      } else if (distCap >= 5 && distCap <= 11) {
        lcd.print("TERISI SETENGAH ");
      } else if (isFull) {
        lcd.print("PENUH! KOSONGKAN");
      } else {
        lcd.print("SENSOR ERROR    ");
      }
    }
  }
}