/****************************************************
  KRONOS - EAGLE AI | IES Gonzalo Torrente Ballester
  Practica 1: acelerometro y giroscopio
  Heltec WiFi LoRa 32 V3.2 + GY-601N1 (BMI323)

  VCC -> 3V3
  GND -> GND
  SDA -> GPIO6
  SCL -> GPIO5
  Direccion I2C: 0x68

  Monitor serie: 115200 baudios
  Biblioteca: Wire
****************************************************/

#include <Wire.h>
#include <math.h>

const uint8_t IMU = 0x68;

// Escribir un registro de 16 bits
bool escribir(uint8_t reg, uint16_t valor) {
  Wire.beginTransmission(IMU);
  Wire.write(reg);
  Wire.write(valor & 0xFF);
  Wire.write(valor >> 8);
  return Wire.endTransmission() == 0;
}

// Leer registros de 16 bits
bool leer(uint8_t reg, int16_t *datos, uint8_t n) {
  Wire.beginTransmission(IMU);
  Wire.write(reg);

  if (Wire.endTransmission(false) != 0)
    return false;

  uint8_t bytes = 2 + n * 2;

  if (Wire.requestFrom(IMU, bytes) != bytes)
    return false;

  // Descartar los dos bytes de relleno del BMI323
  Wire.read();
  Wire.read();

  for (uint8_t i = 0; i < n; i++) {
    uint8_t low = Wire.read();
    uint8_t high = Wire.read();
    datos[i] = (int16_t)((high << 8) | low);
  }

  return true;
}

void setup() {
  Serial.begin(115200);
  delay(2000);

  Wire.begin(6, 5, 100000);

  // Comprobar la identidad del sensor
  int16_t id;

  if (!leer(0x00, &id, 1) ||
      (id & 0xFF) != 0x43) {

    while (true) {
      Serial.println("ERROR: BMI323 no detectado");
      delay(2000);
    }
  }

  Serial.println("BMI323 OK");

  // Reiniciar el sensor
  escribir(0x7E, 0xDEAF);
  delay(100);

  // Acelerometro: modo normal, +/-8 g, 100 Hz
  bool accOK = escribir(0x20, 0x4028);
  delay(10);

  // Giroscopio: modo normal, +/-2000 grados/s, 100 Hz
  bool gyrOK = escribir(0x21, 0x4048);

  if (!accOK || !gyrOK) {
    while (true) {
      Serial.println("ERROR de configuracion");
      delay(2000);
    }
  }

  delay(500);

  Serial.println("Sensor configurado");
}

void loop() {

  int16_t datos[6];

  // Leer los seis ejes consecutivamente
  if (!leer(0x03, datos, 6)) {
    Serial.println("ERROR de lectura");
    delay(1000);
    return;
  }

  // Convertir las lecturas del acelerometro a g
  float ax = datos[0] / 4096.0f;
  float ay = datos[1] / 4096.0f;
  float az = datos[2] / 4096.0f;

  // Convertir las lecturas del giroscopio a grados/s
  float gx = datos[3] * 2000.0f / 32768.0f;
  float gy = datos[4] * 2000.0f / 32768.0f;
  float gz = datos[5] * 2000.0f / 32768.0f;

  // Calcular el modulo de la aceleracion
  float aTotal = sqrtf(ax * ax + ay * ay + az * az);

  Serial.println("ACELEROMETRO (g)");
  Serial.printf("X: %.3f  Y: %.3f  Z: %.3f\n", ax, ay, az);
  Serial.printf("Total: %.3f g\n", aTotal);

  Serial.println("GIROSCOPIO (grados/s)");
  Serial.printf("X: %.2f  Y: %.2f  Z: %.2f\n", gx, gy, gz);

  Serial.println("--------------------------");

  delay(500);
}
