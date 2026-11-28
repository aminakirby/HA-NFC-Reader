#pragma once
#include <Arduino.h>
#include <PubSubClient.h>

// MQTT Broker settings
// These start as the first-boot defaults. At startup the pointers are
// redirected to the saved settings (see setup()).
extern const char* mqtt_server;
extern const char* mqtt_username;
extern const char* mqtt_password;
extern const char* mqtt_topic_tx;
extern const char* mqtt_topic_rx;
extern int mqtt_port;

//Alarm Trip Parameters
extern bool alarmTripped;

extern PubSubClient client;

// MQTT status log (RAM ring buffer, cleared on reboot)
#define MQTT_LOG_SIZE        30
#define MQTT_LOG_TOPIC_LEN   64
#define MQTT_LOG_PAYLOAD_LEN 100

struct MqttLogEntry {
  uint32_t ms;                          // millis() when logged
  char     dir[4];                      // "TX", "RX", "SUB" or "SYS"
  char     topic[MQTT_LOG_TOPIC_LEN];
  char     payload[MQTT_LOG_PAYLOAD_LEN];
};

void mqttLog(const char* dir, const char* topic, const char* payload);
bool mqttPublish(const char* topic, const char* payload);   // publish + log
String mqttLogFormat(const MqttLogEntry& e);
String mqttLogText();                   // whole log, oldest first, one per line

void reconnect();
void callback(char* topic, byte* payload, uint32_t length);
void beeperRun(bool alarm, uint32_t time);
