#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ArduinoOTA.h>
#include "setup.h"
#include "wifi_web.h"
#include "mqtt.h"
#include "nfc.h"

uint32_t timeMillis = 0;

void loop(){
  timeMillis = millis();

  ArduinoOTA.handle();
  server.handleClient();
  handleSerial();

  if(restartAt && (int32_t)(timeMillis - restartAt) >= 0){
    ESP.restart();
  }

  beeperRun(alarmTripped, timeMillis);

  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect();
    setup_wifi();
  }

  if(!client.connected()){reconnect();};
  client.loop();

  checkForCard();
}
