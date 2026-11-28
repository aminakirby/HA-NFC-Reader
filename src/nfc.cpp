#include <Arduino.h>
#include <MFRC522.h>
#include "nfc.h"
#include "mqtt.h"

MFRC522 mfrc522(SS_PIN, RST_PIN);

void dump_byte_array(byte *buffer, byte bufferSize) {
  String cardID = "";

  for (byte i = 0; i < bufferSize; i++) {
    Serial.print(buffer[i] < 0x10 ? " 0" : " ");
    Serial.print(buffer[i], HEX);
    cardID += String(buffer[i], HEX);
  }

  mqttPublish(mqtt_topic_tx, cardID.c_str());
}

void checkForCard(){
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
