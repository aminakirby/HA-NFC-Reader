#pragma once
#include <Arduino.h>
#include <MFRC522.h>

// RC522 Pins
#define RST_PIN D3
#define SS_PIN D8
#define BUZZER D2

extern MFRC522 mfrc522;

void dump_byte_array(byte *buffer, byte bufferSize);
void checkForCard();
