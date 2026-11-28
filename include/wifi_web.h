#pragma once
#include <Arduino.h>
#include <ESP8266WebServer.h>

extern ESP8266WebServer server;

void setup_wifi();
void setup_webserver();
