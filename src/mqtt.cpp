#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include "setup.h"
#include "mqtt.h"
#include "nfc.h"

// MQTT Broker settings
// These are the first-boot defaults. At startup the pointers are redirected to
// the saved settings, which can be changed from the web UI or serial console.
const char* mqtt_server = "192.168.0.100";  // IP of your MQTT broker
const char* mqtt_username = "";             // blank = connect without credentials
const char* mqtt_password = "";
const char* mqtt_topic_tx = "home/condo/hallway";
const char* mqtt_topic_rx = "home/condo/alarm";
int mqtt_port = 1883;

//Alarm Trip Parameters
bool alarmTripped;
uint8_t beepCounter = 0;
const char* alarmWord = "start";
const char* disarmWord = "stop";
uint32_t beepTime = 0;

WiFiClient espClient;
PubSubClient client(espClient);

MqttLogEntry mqttLogBuf[MQTT_LOG_SIZE];
uint8_t mqttLogHead = 0;         // next slot to write
uint8_t mqttLogCount = 0;

// ---------------------------------------------------------------------------
// Status log
// ---------------------------------------------------------------------------
void mqttLog(const char* dir, const char* topic, const char* payload){
  MqttLogEntry& e = mqttLogBuf[mqttLogHead];
  e.ms = millis();
  copyStr(e.dir, dir, sizeof(e.dir));
  copyStr(e.topic, topic, sizeof(e.topic));
  copyStr(e.payload, payload, sizeof(e.payload));
  mqttLogHead = (mqttLogHead + 1) % MQTT_LOG_SIZE;
  if(mqttLogCount < MQTT_LOG_SIZE) mqttLogCount++;

  if(serialLiveFeed) Serial.println(mqttLogFormat(e));
}

bool mqttPublish(const char* topic, const char* payload){
  mqttLog("TX", topic, payload);
  return client.publish(topic, payload);
}

String mqttLogFormat(const MqttLogEntry& e){
  char ts[16];
  snprintf(ts, sizeof(ts), "[%7lu.%03lu] ", (unsigned long)(e.ms / 1000), (unsigned long)(e.ms % 1000));
  String s = ts;
  s += e.dir;
  s += ' ';
  s += e.topic;
  if(e.payload[0]){
    s += F(": ");
    s += e.payload;
  }
  return s;
}

String mqttLogText(){
  String out;
  out.reserve(mqttLogCount * 80);
  uint8_t start = (mqttLogHead + MQTT_LOG_SIZE - mqttLogCount) % MQTT_LOG_SIZE;
  for(uint8_t i = 0; i < mqttLogCount; i++){
    out += mqttLogFormat(mqttLogBuf[(start + i) % MQTT_LOG_SIZE]);
    out += '\n';
  }
  return out;
}

// ---------------------------------------------------------------------------
// MQTT
// ---------------------------------------------------------------------------
void reconnect(){
  while (!client.connected()){
    if(client.connect("sensor.door_rfid", mqtt_username[0] ? mqtt_username : NULL,
                                          mqtt_password[0] ? mqtt_password : NULL)){
      //Serial.println("Connected to MQTT broker");
      mqttLog("SYS", mqtt_server, "Connected to broker");
      mqttPublish(mqtt_topic_tx, "NFC Reader Connected!");
      client.subscribe(mqtt_topic_rx);
      mqttLog("SUB", mqtt_topic_rx, "");
    }
    else{
      Serial.println("Attempt to connect to MQTT server failed. Retrying...");
      mqttLog("SYS", mqtt_server, (String(F("Connect failed, rc=")) + client.state()).c_str());
      for(uint32_t t = millis(); millis() - t < 5000;){ handleSerial(); delay(10); }
    }
  }
}

void callback(char* topic, byte* payload, uint32_t length) {
  String message = "";
  
  for(uint32_t i = 0; i < length; i++){message += (char)payload[i];};
  //Serial.print("Message received: ");
  //Serial.println(message);
  mqttLog("RX", topic, message.c_str());
  if(message == alarmWord){
    alarmTripped = true;
    mqttPublish(mqtt_topic_tx, "Alarm Tripped!");
  }
  else if(message == disarmWord){
    alarmTripped = false;
    beepCounter = 0;
    mqttPublish(mqtt_topic_tx, "Disarmed!");
  }
  else{
    mqttPublish(mqtt_topic_tx, "Unrecognized Command");
  };
}

void beeperRun(bool alarm, uint32_t time){
  if(time - beepTime > 1000 && alarm && beepCounter < 60){
    beepTime = time;
    beepCounter ++;
    tone(BUZZER, 4000, 500);
  }
}
