/****************************************************
  KRONOS - EAGLE AI | IES Gonzalo Torrente Ballester
  Práctica 1: temperatura y presión en el monitor serie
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

Adafruit_BMP5xx bmp;

void setup() {
  Serial.begin(115200);
  delay(2000);

  // Inicialización del bus I2C
  Wire.begin(6, 5);
  Wire.setClock(100000);

  // Inicialización del BMP580
  if (!bmp.begin(0x47, &Wire)) {
    while (true) {
      Serial.println("ERROR: BMP580 no detectado");
      delay(2000);
    }
  }

  // Configuración del sensor
  bmp.enablePressure(true);
  bmp.setPowerMode(BMP5XX_POWERMODE_NORMAL);

  Serial.println("BMP580 OK");
  delay(1000);
}

void loop() {
  if (bmp.performReading()) {

    Serial.print("Temperatura: ");
    Serial.print(bmp.temperature, 2);
    Serial.println(" C");

    Serial.print("Presion: ");
    Serial.print(bmp.pressure, 2);
    Serial.println(" hPa");

  } else {
    Serial.println("ERROR de lectura");
  }

  delay(1000);
}
