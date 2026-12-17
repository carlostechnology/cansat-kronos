/****************************************************
  KRONOS - EAGLE AI | IES Gonzalo Torrente Ballester
  Práctica 2: temperatura y presión en la OLED
  Heltec WiFi LoRa 32 V3.2 + BMP580 por I2C

  VCC -> 3V3
  GND -> GND
  SDI -> GPIO6 (SDA)
  SCK -> GPIO5 (SCL)
  CS, SDO e INT -> Sin conectar
  Dirección I2C: 0x47
****************************************************/

#include <Wire.h>
#include <Adafruit_BMP5xx.h>
#include <math.h>
#include "HT_SSD1306Wire.h"

// Bus I2C independiente para el sensor
TwoWire busSensor(1);
Adafruit_BMP5xx bmp;

// Pantalla OLED integrada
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
  Serial.begin(115200);
  delay(2000);

  // Alimentación de la pantalla OLED
  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);
  delay(100);

  // Inicialización de la pantalla
  pantalla.init();
  pantalla.flipScreenVertically();
  pantalla.setTextAlignment(TEXT_ALIGN_LEFT);

  aviso("Buscando BMP580...");

  // Inicialización del bus I2C del sensor
  busSensor.begin(6, 5, 100000);

  // Inicialización del BMP580
  if (!bmp.begin(0x47, &busSensor)) {
    while (true) {
      aviso("ERROR BMP580 / 0x47");
      Serial.println("BMP580 no detectado");
      delay(2000);
    }
  }

  // Configuración del sensor
  bmp.enablePressure(true);

  if (!bmp.setPowerMode(BMP5XX_POWERMODE_NORMAL)) {
    while (true) {
      aviso("Error al iniciar medida");
      delay(2000);
    }
  }

  aviso("BMP580 OK - 0x47");
  Serial.println("BMP580 OK");
  delay(1000);
}

void loop() {

  // Lectura y validación de los datos
  if (!bmp.performReading() ||
      !isfinite(bmp.temperature) ||
      !isfinite(bmp.pressure) ||
      bmp.pressure <= 0) {

    aviso("Lectura no valida");
    delay(1000);
    return;
  }

  // Mostrar datos en la OLED
  pantalla.clear();

  pantalla.setFont(ArialMT_Plain_10);
  pantalla.drawString(0, 0, "KRONOS - BMP580");

  pantalla.setFont(ArialMT_Plain_16);
  pantalla.drawString(0, 15,
                     String(bmp.temperature, 2) + " C");

  pantalla.setFont(ArialMT_Plain_10);
  pantalla.drawString(0, 36,
                     "P: " + String(bmp.pressure, 2) + " hPa");

  pantalla.display();

  // Mostrar datos en el monitor serie
  Serial.print("Temperatura: ");
  Serial.print(bmp.temperature, 2);
  Serial.println(" C");

  Serial.print("Presion: ");
  Serial.print(bmp.pressure, 2);
  Serial.println(" hPa");

  delay(1000);
}
