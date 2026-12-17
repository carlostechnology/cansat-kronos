/****************************************************
  Proyecto: KRONOS - EAGLE AI
  Centro: IES Gonzalo Torrente Ballester (Salamanca)
  Programa 0: Identificar el chip
  Placa: Heltec WiFi LoRa 32 V3.2 (ESP32-S3)
  Salida: monitor serie por USB a 115200 baudios
  Bibliotecas: Wire (incluida con ESP32)

  Conexiones GY-601N1 -> Heltec (USB desconectado al cablear):
    VCC      -> 3V3    (J3, pin 3 o 4; alimentación)
    GND      -> GND    (J3, pin 1; tierra común)
    SCL/SCLK -> GPIO5  (J3, pin 16; reloj I2C)
    SDA/SDI  -> GPIO6  (J3, pin 17; datos I2C)
    SA0/SDO  -> GND    (compartir tierra; dirección 0x68)
    CS       -> 3V3    (compartir alimentación; modo I2C)
    INT1     -> libre  (el programa consulta la IMU)
    INT2     -> libre  (segunda salida de interrupción)
  Usad la fila de ocho pines. La otra fila (VCC, GND, RX/CL,
  TX/DA, INT y PS) se deja entera sin conectar en esta práctica.
****************************************************/
#include <Wire.h>

// Indicamos el registro y, sin soltar el bus, leemos sus bytes de respuesta.
bool leer(uint8_t dir, uint8_t reg, uint8_t *datos, size_t n) {
  Wire.beginTransmission(dir);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(dir, n) != n) return false;
  for (size_t i = 0; i < n; i++) datos[i] = Wire.read();
  return true;
}

void setup() {
  Serial.begin(115200);
  Wire.begin(6, 5, 100000);
  delay(500);
}

void loop() {
  // Una dirección que responde confirma comunicación. El ID distingue el chip.
  bool encontrado = false;
  for (uint8_t dir = 0x68; dir <= 0x69; dir++) {
    Wire.beginTransmission(dir);
    if (Wire.endTransmission() != 0) continue;
    encontrado = true;
    Serial.printf("Direccion 0x%02X - ", dir);
    // En el BMI323 los dos primeros bytes de la lectura I2C son de relleno.
    uint8_t b[4];
    if (leer(dir, 0x75, b, 1) && b[0] == 0x47)
      Serial.println("ID compatible con ICM-42688-P");
    else if (leer(dir, 0x72, b, 1) && b[0] == 0xE9)
      Serial.println("ID compatible con ICM-45686");
    else if (leer(dir, 0x00, b, 4) && b[2] == 0x43)
      Serial.println("ID compatible con BMI323");
    else
      Serial.println("Hay respuesta, pero el chip sigue sin identificar");
  }
  if (!encontrado) Serial.println("Sin respuesta en 0x68 ni 0x69");
  delay(3000);
}
```
