/****************************************************
  KRONOS - EAGLE AI | IES Gonzalo Torrente Ballester
  Practica 3: altitud en la OLED con QNH local
  Heltec WiFi LoRa 32 V3.2 + modulo BMP580 por I2C
  SDI -> GPIO6, SCK -> GPIO5, CS -> 3V3, SDO -> GND
  VCC -> 3V3, GND -> GND, INT libre
****************************************************/
#include <Wire.h>
#include <Adafruit_BMP5xx.h>
#include <math.h>
#include "HT_SSD1306Wire.h"

// Sustituye la referencia estandar por el QNH local antes de subir.
// Ejemplo: si el METAR indica Q1021, escribe 1021.0f.
const float QNH_LOCAL_HPA = 1013.25f;

TwoWire busSensor(1);  // Bus externo; Wire queda disponible para la OLED.
Adafruit_BMP5xx bmp;
SSD1306Wire pantalla(0x3C, 400000, SDA_OLED, SCL_OLED,
                     GEOMETRY_128_64, RST_OLED);

void aviso(const String &mensaje) {
  pantalla.clear();
  pantalla.setFont(ArialMT_Plain_10);
  pantalla.drawString(0, 0, "KRONOS - BMP580");
  pantalla.drawString(0, 22, mensaje);
  pantalla.display();
}

void setup() {
  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);  // Enciende la alimentacion de la OLED.
  delay(100);
  pantalla.init();
  pantalla.flipScreenVertically();
  pantalla.setTextAlignment(TEXT_ALIGN_LEFT);
  aviso("Buscando BMP580...");
  busSensor.begin(6, 5, 100000);  // SDA, SCL, frecuencia en Hz
  if (!bmp.begin(0x46, &busSensor)) {  // SDO conectado a GND
    while (true) {
      aviso("Revisad cables / 0x46");
      delay(2000);
    }
  }
  if (!bmp.setPowerMode(BMP5XX_POWERMODE_NORMAL)) {
    while (true) {
      aviso("Error al iniciar medida");
      delay(2000);
    }
  }
  aviso("QNH: " + String(QNH_LOCAL_HPA, 2) + " hPa");
  delay(3000);
}

void loop() {
  if (!bmp.performReading() || !isfinite(bmp.temperature) ||
      !isfinite(bmp.pressure) || bmp.pressure <= 0) {
    aviso("Lectura no valida");
    delay(1000);
    return;
  }

  float altM = 44330.0f * (1.0f - powf(bmp.pressure / QNH_LOCAL_HPA, 0.1903f));

  pantalla.clear();
  pantalla.setFont(ArialMT_Plain_10);
  pantalla.drawString(0, 0, "KRONOS - BMP580");
  pantalla.setFont(ArialMT_Plain_16);
  pantalla.drawString(0, 15, String(bmp.temperature, 1) + " C");
  pantalla.setFont(ArialMT_Plain_10);
  pantalla.drawString(0, 36, "P: " + String(bmp.pressure, 2) + " hPa");
  pantalla.drawString(0, 50, "Alt. est.: " + String(altM, 1) + " m");
  pantalla.display();
  delay(1000);
}
