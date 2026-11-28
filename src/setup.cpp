#include <Arduino.h>
#include <SPI.h>
#include <ESP8266WiFi.h>
#include <EEPROM.h>
#include <ArduinoOTA.h>
#include "setup.h"
#include "wifi_web.h"
#include "mqtt.h"
#include "nfc.h"

DeviceConfig config;

uint32_t restartAt = 0;          // non-zero = reboot scheduled at this millis()

// ---------------------------------------------------------------------------
// Config load / save
// ---------------------------------------------------------------------------
void copyStr(char* dst, const char* src, size_t size){
  strncpy(dst, src, size - 1);
  dst[size - 1] = '\0';
}

void setIp(uint8_t* dst, uint8_t a, uint8_t b, uint8_t c, uint8_t d){
  dst[0] = a; dst[1] = b; dst[2] = c; dst[3] = d;
}

void loadDefaults(){
  memset(&config, 0, sizeof(config));
  config.magic = CONFIG_MAGIC;
  copyStr(config.wifiSsid, DEFAULT_WIFI_SSID, sizeof(config.wifiSsid));
  copyStr(config.wifiPass, DEFAULT_WIFI_PASS, sizeof(config.wifiPass));
  config.useStatic = 0;
  setIp(config.ip,      192, 168, 0, 50);
  setIp(config.gateway, 192, 168, 0, 1);
  setIp(config.subnet,  255, 255, 255, 0);
  setIp(config.dns,     192, 168, 0, 1);
  copyStr(config.webUser, DEFAULT_WEB_USER, sizeof(config.webUser));
  copyStr(config.webPass, DEFAULT_WEB_PASS, sizeof(config.webPass));
  copyStr(config.mqttServer,  mqtt_server,   sizeof(config.mqttServer));
  copyStr(config.mqttUser,    mqtt_username, sizeof(config.mqttUser));
  copyStr(config.mqttPass,    mqtt_password, sizeof(config.mqttPass));
  copyStr(config.mqttTopicTx, mqtt_topic_tx, sizeof(config.mqttTopicTx));
  copyStr(config.mqttTopicRx, mqtt_topic_rx, sizeof(config.mqttTopicRx));
  config.mqttPort = mqtt_port;
}

void saveConfig(){
  EEPROM.put(0, config);
  EEPROM.commit();
}

void loadConfig(){
  EEPROM.begin(sizeof(DeviceConfig));
  EEPROM.get(0, config);
  if(config.magic != CONFIG_MAGIC){
    Serial.println(F("No valid config found, writing defaults"));
    loadDefaults();
    saveConfig();
  }
  // Guarantee termination in case of corrupted flash
  config.wifiSsid[sizeof(config.wifiSsid) - 1] = '\0';
  config.wifiPass[sizeof(config.wifiPass) - 1] = '\0';
  config.webUser[sizeof(config.webUser) - 1] = '\0';
  config.webPass[sizeof(config.webPass) - 1] = '\0';
  config.mqttServer[sizeof(config.mqttServer) - 1] = '\0';
  config.mqttUser[sizeof(config.mqttUser) - 1] = '\0';
  config.mqttPass[sizeof(config.mqttPass) - 1] = '\0';
  config.mqttTopicTx[sizeof(config.mqttTopicTx) - 1] = '\0';
  config.mqttTopicRx[sizeof(config.mqttTopicRx) - 1] = '\0';
}

String ipToString(const uint8_t* ip){
  return IPAddress(ip).toString();
}

// ---------------------------------------------------------------------------
// USB serial settings console
// Log in with the same username/password as the web UI, then type "help".
// ---------------------------------------------------------------------------
enum SerialState { SERIAL_USER, SERIAL_PASS, SERIAL_READY };
SerialState serialState = SERIAL_USER;
String serialLine;
String serialLoginUser;
DeviceConfig serialPending;      // edits made with "set", applied by "save"
bool serialLastWasCR = false;
bool serialLiveFeed = false;

void serialPrompt(){
  if(serialState == SERIAL_USER)      Serial.print(F("Username: "));
  else if(serialState == SERIAL_PASS) Serial.print(F("Password: "));
  else                                Serial.print(F("> "));
}

void serialHelp(){
  Serial.println(F("Commands:"));
  Serial.println(F("  show                    show settings (including unsaved changes)"));
  Serial.println(F("  set ssid <name>         WiFi SSID"));
  Serial.println(F("  set wifipass [password] WiFi password (leave empty for an open network)"));
  Serial.println(F("  set ipmode dhcp|static  IP address mode"));
  Serial.println(F("  set ip <a.b.c.d>        static IP address"));
  Serial.println(F("  set gw <a.b.c.d>        static gateway"));
  Serial.println(F("  set mask <a.b.c.d>      static subnet mask"));
  Serial.println(F("  set dns <a.b.c.d>       static DNS server"));
  Serial.println(F("  set mqttserver <host>   MQTT broker hostname or IP"));
  Serial.println(F("  set mqttport <port>     MQTT broker port"));
  Serial.println(F("  set mqttuser [name]     MQTT username"));
  Serial.println(F("  set mqttpass [password] MQTT password"));
  Serial.println(F("  set mqtttx <topic>      MQTT TX (publish) topic"));
  Serial.println(F("  set mqttrx <topic>      MQTT RX (subscribe) topic"));
  Serial.println(F("  set user <name>         web UI / console username"));
  Serial.println(F("  set pass <password>     web UI / console password"));
  Serial.println(F("  log                     show recent MQTT messages"));
  Serial.println(F("  monitor                 live feed of MQTT messages (press Enter to stop)"));
  Serial.println(F("  save                    save changes and reboot"));
  Serial.println(F("  discard                 throw away unsaved changes"));
  Serial.println(F("  logout                  log out of the console"));
}

void serialShow(){
  const DeviceConfig& c = serialPending;
  Serial.print(F("WiFi SSID     : ")); Serial.println(c.wifiSsid);
  Serial.print(F("WiFi password : ")); Serial.println(c.wifiPass[0] ? F("(set)") : F("(none - open network)"));
  Serial.print(F("IP mode       : ")); Serial.println(c.useStatic ? F("static") : F("dhcp"));
  Serial.print(F("IP address    : ")); Serial.println(ipToString(c.ip));
  Serial.print(F("Gateway       : ")); Serial.println(ipToString(c.gateway));
  Serial.print(F("Subnet mask   : ")); Serial.println(ipToString(c.subnet));
  Serial.print(F("DNS server    : ")); Serial.println(ipToString(c.dns));
  Serial.print(F("MQTT server   : ")); Serial.println(c.mqttServer);
  Serial.print(F("MQTT port     : ")); Serial.println(c.mqttPort);
  Serial.print(F("MQTT username : ")); Serial.println(c.mqttUser);
  Serial.print(F("MQTT password : ")); Serial.println(c.mqttPass[0] ? F("(set)") : F("(none)"));
  Serial.print(F("MQTT TX topic : ")); Serial.println(c.mqttTopicTx);
  Serial.print(F("MQTT RX topic : ")); Serial.println(c.mqttTopicRx);
  Serial.print(F("Username      : ")); Serial.println(c.webUser);
  Serial.println(F("Password      : (set)"));
  Serial.print(F("Current IP    : ")); Serial.println(WiFi.localIP());
  Serial.print(F("MAC address   : ")); Serial.println(WiFi.macAddress());
  if(memcmp(&serialPending, &config, sizeof(config)) != 0){
    Serial.println(F("* There are unsaved changes. Type 'save' to apply them."));
  }
}

bool serialSetIp(const String& value, uint8_t* out){
  IPAddress ip;
  if(!ip.fromString(value)){
    Serial.println(F("Invalid address, expected a.b.c.d"));
    return false;
  }
  for(int i = 0; i < 4; i++) out[i] = ip[i];
  return true;
}

void serialSet(const String& args){
  int sp = args.indexOf(' ');
  String key = sp < 0 ? args : args.substring(0, sp);
  String value = sp < 0 ? String() : args.substring(sp + 1);
  key.toLowerCase();
  bool ok = true;

  if(key == "ssid"){
    value.trim();
    if(value.length() == 0 || value.length() > 32){ Serial.println(F("SSID must be 1-32 characters.")); ok = false; }
    else copyStr(serialPending.wifiSsid, value.c_str(), sizeof(serialPending.wifiSsid));
  }
  else if(key == "wifipass"){
    if(value.length() != 0 && (value.length() < 8 || value.length() > 63)){
      Serial.println(F("WiFi password must be empty (open network) or 8-63 characters.")); ok = false;
    }
    else copyStr(serialPending.wifiPass, value.c_str(), sizeof(serialPending.wifiPass));
  }
  else if(key == "ipmode"){
    value.trim(); value.toLowerCase();
    if(value == "dhcp")        serialPending.useStatic = 0;
    else if(value == "static") serialPending.useStatic = 1;
    else { Serial.println(F("Use 'dhcp' or 'static'.")); ok = false; }
  }
  else if(key == "ip")   { value.trim(); ok = serialSetIp(value, serialPending.ip); }
  else if(key == "gw")   { value.trim(); ok = serialSetIp(value, serialPending.gateway); }
  else if(key == "mask") { value.trim(); ok = serialSetIp(value, serialPending.subnet); }
  else if(key == "dns")  { value.trim(); ok = serialSetIp(value, serialPending.dns); }
  else if(key == "mqttserver"){
    value.trim();
    if(value.length() == 0 || value.length() > 64){ Serial.println(F("MQTT server must be 1-64 characters.")); ok = false; }
    else copyStr(serialPending.mqttServer, value.c_str(), sizeof(serialPending.mqttServer));
  }
  else if(key == "mqttport"){
    value.trim();
    long port = value.toInt();
    if(value != String(port) || port < 1 || port > 65535){ Serial.println(F("Port must be a number from 1 to 65535.")); ok = false; }
    else serialPending.mqttPort = (uint16_t)port;
  }
  else if(key == "mqttuser"){
    value.trim();
    if(value.length() > 64){ Serial.println(F("MQTT username must be at most 64 characters.")); ok = false; }
    else copyStr(serialPending.mqttUser, value.c_str(), sizeof(serialPending.mqttUser));
  }
  else if(key == "mqttpass"){
    if(value.length() > 64){ Serial.println(F("MQTT password must be at most 64 characters.")); ok = false; }
    else copyStr(serialPending.mqttPass, value.c_str(), sizeof(serialPending.mqttPass));
  }
  else if(key == "mqtttx" || key == "mqttrx"){
    value.trim();
    char* dst = key == "mqtttx" ? serialPending.mqttTopicTx : serialPending.mqttTopicRx;
    if(value.length() == 0 || value.length() > 128){ Serial.println(F("Topic must be 1-128 characters.")); ok = false; }
    else copyStr(dst, value.c_str(), sizeof(serialPending.mqttTopicTx));
  }
  else if(key == "user"){
    value.trim();
    if(value.length() == 0 || value.length() > 32){ Serial.println(F("Username must be 1-32 characters.")); ok = false; }
    else copyStr(serialPending.webUser, value.c_str(), sizeof(serialPending.webUser));
  }
  else if(key == "pass"){
    if(value.length() < 4 || value.length() > 64){ Serial.println(F("Password must be 4-64 characters.")); ok = false; }
    else copyStr(serialPending.webPass, value.c_str(), sizeof(serialPending.webPass));
  }
  else{
    Serial.println(F("Unknown setting. Type 'help'."));
    ok = false;
  }

  if(ok) Serial.println(F("OK (not saved yet - type 'save' to apply)"));
}

void serialCommand(String line){
  line.trim();
  if(line.length() == 0) return;
  int sp = line.indexOf(' ');
  String cmd = sp < 0 ? line : line.substring(0, sp);
  String args = sp < 0 ? String() : line.substring(sp + 1);
  cmd.toLowerCase();

  if(cmd == "help" || cmd == "?") serialHelp();
  else if(cmd == "show")          serialShow();
  else if(cmd == "set")           serialSet(args);
  else if(cmd == "log"){
    String text = mqttLogText();
    Serial.print(text.length() ? text : String(F("(no MQTT messages yet)\n")));
  }
  else if(cmd == "monitor"){
    Serial.println(F("Live MQTT feed. Press Enter to stop."));
    serialLiveFeed = true;
  }
  else if(cmd == "discard"){
    serialPending = config;
    Serial.println(F("Unsaved changes discarded."));
  }
  else if(cmd == "save"){
    if(serialPending.useStatic){
      Serial.print(F("Saving. Static IP: ")); Serial.println(ipToString(serialPending.ip));
    }
    else{
      Serial.println(F("Saving. IP mode: DHCP"));
    }
    config = serialPending;
    saveConfig();
    Serial.println(F("Settings saved. Rebooting..."));
    Serial.flush();
    delay(100);
    ESP.restart();
  }
  else if(cmd == "logout"){
    serialState = SERIAL_USER;
    Serial.println(F("Logged out."));
  }
  else{
    Serial.println(F("Unknown command. Type 'help'."));
  }
}

void serialProcessLine(const String& line){
  switch(serialState){
    case SERIAL_USER:
      serialLoginUser = line;
      serialLoginUser.trim();
      if(serialLoginUser.length()) serialState = SERIAL_PASS;
      break;
    case SERIAL_PASS:
      if(serialLoginUser == config.webUser && line == config.webPass){
        serialState = SERIAL_READY;
        serialPending = config;
        Serial.println(F("Logged in. Type 'help' for commands."));
      }
      else{
        serialState = SERIAL_USER;
        Serial.println(F("Login failed."));
      }
      break;
    case SERIAL_READY:
      serialCommand(line);
      break;
  }
}

void handleSerial(){
  while(Serial.available()){
    char c = Serial.read();

    if(serialLiveFeed){                          // any key stops the live feed
      serialLiveFeed = false;
      serialLastWasCR = (c == '\r');
      Serial.println(F("Live feed stopped."));
      serialPrompt();
      continue;
    }

    if(c == '\r' || c == '\n'){
      if(c == '\n' && serialLastWasCR){ serialLastWasCR = false; continue; }  // CRLF
      serialLastWasCR = (c == '\r');
      Serial.println();
      String line = serialLine;
      serialLine = "";
      serialProcessLine(line);
      if(!serialLiveFeed) serialPrompt();
      continue;
    }
    serialLastWasCR = false;

    if(c == 8 || c == 127){                      // backspace / delete
      if(serialLine.length()){
        serialLine.remove(serialLine.length() - 1);
        Serial.print(F("\b \b"));
      }
    }
    else if(c >= 32 && serialLine.length() < 128){
      serialLine += c;
      Serial.print(serialState == SERIAL_PASS ? '*' : c);  // mask password input
    }
  }
}

void setup(){
  Serial.begin(115200);
  SPI.begin();

  pinMode(BUZZER, OUTPUT);

  mfrc522.PCD_Init();
  Serial.print(F("Reader "));
  Serial.print(F(": "));
  mfrc522.PCD_DumpVersionToSerial();

  loadConfig();
  mqtt_server   = config.mqttServer;
  mqtt_username = config.mqttUser;
  mqtt_password = config.mqttPass;
  mqtt_topic_tx = config.mqttTopicTx;
  mqtt_topic_rx = config.mqttTopicRx;
  mqtt_port     = config.mqttPort;
  setup_wifi();
  setup_webserver();

  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);

  ArduinoOTA.setPort(8046);
  ArduinoOTA.begin();
}
