#include <SPI.h>
#include <MFRC522.h>
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <ArduinoOTA.h>

// WiFi credentials
const char* ssid = "PhoxHome";
const char* password = "34tBu$5y69";

// MQTT Broker settings
const char* mqtt_server = "192.168.0.100";  // IP of your MQTT broker
const char* mqtt_username = "mqtt";
const char* mqtt_password = "$p4nkE101";
const char* mqtt_topic_tx = "home/condo/hallway";
const char* mqtt_topic_rx = "home/condo/alarm";
const int mqtt_port = 1883;

//Alarm Trip Parameters
bool alarmTripped;
uint8_t beepCounter = 0;
const char* alarmWord = "start";
const char* disarmWord = "stop";
uint32_t beepTime = 0;
uint32_t timeMillis = 0;

// RC522 Pins
#define RST_PIN D3
#define SS_PIN D8
#define BUZZER D2

MFRC522 mfrc522(SS_PIN, RST_PIN);

WiFiClient espClient;
PubSubClient client(espClient);

void setup_wifi(){
  delay(10);
  WiFi.begin(ssid, password);
  WiFi.setOutputPower(20.5);
  while (WiFi.status() != WL_CONNECTED){
    delay(500);
  }
}

void reconnect(){
  while (!client.connected()){
    if(client.connect("sensor.door_rfid", mqtt_username, mqtt_password)){
      //Serial.println("Connected to MQTT broker");
      client.publish(mqtt_topic_tx, "NFC Reader Connected!");
      client.subscribe(mqtt_topic_rx);
    }
    else{
      Serial.println("Attempt to connect to MQTT server failed. Retrying...");
      delay(5000);
    }
  }
}

void callback(char* topic, byte* payload, uint32_t length) {
  String message = "";
  
  for(uint32_t i = 0; i < length; i++){message += (char)payload[i];};
  //Serial.print("Message received: ");
  //Serial.println(message);
  if(message == alarmWord){
    alarmTripped = true;
    client.publish(mqtt_topic_tx, "Alarm Tripped!");
  }
  else if(message == disarmWord){
    alarmTripped = false;
    beepCounter = 0;
    client.publish(mqtt_topic_tx, "Disarmed!");
  }
  else{
    client.publish(mqtt_topic_tx, "Unrecognized Command");
  };
}

void beeperRun(bool alarm, uint32_t time){
  if(time - beepTime > 1000 && alarm && beepCounter < 60){
    beepTime = time;
    beepCounter ++;
    tone(BUZZER, 4000, 500);
  }
}

void dump_byte_array(byte *buffer, byte bufferSize) {
  String cardID = "";

  for (byte i = 0; i < bufferSize; i++) {
    Serial.print(buffer[i] < 0x10 ? " 0" : " ");
    Serial.print(buffer[i], HEX);
    cardID += String(buffer[i], HEX);
  }

  client.publish(mqtt_topic_tx, cardID.c_str());
}

void setup(){
  Serial.begin(115200);
  SPI.begin();

  pinMode(BUZZER, OUTPUT);

  mfrc522.PCD_Init();
  Serial.print(F("Reader "));
  Serial.print(F(": "));
  mfrc522.PCD_DumpVersionToSerial();

  setup_wifi();
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);

  ArduinoOTA.setPort(8046);
  ArduinoOTA.begin();
}

void loop(){
  timeMillis = millis();

  ArduinoOTA.handle();

  beeperRun(alarmTripped, timeMillis);

  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect();
    setup_wifi();
  }

  if(!client.connected()){reconnect();};
  client.loop();

  if(!mfrc522.PICC_IsNewCardPresent() || !mfrc522.PICC_ReadCardSerial()){
    return;
  }
  else{
    Serial.print(F("Reader "));
    Serial.print(F(": Card UID:"));
    dump_byte_array(mfrc522.uid.uidByte, mfrc522.uid.size);
    Serial.println();
    Serial.print(F("PICC type: "));
    MFRC522::PICC_Type piccType = mfrc522.PICC_GetType(mfrc522.uid.sak);
    Serial.println(mfrc522.PICC_GetTypeName(piccType));

    mfrc522.PICC_HaltA();
    mfrc522.PCD_StopCrypto1();

    tone(BUZZER, 1000, 50);

    delay(1000);
  }
}