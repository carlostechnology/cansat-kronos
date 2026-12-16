/****************************************************
  KRONOS - EAGLE AI | IES Gonzalo Torrente Ballester
  Programa 2: mostrar los seis ejes en la OLED
  Heltec WiFi LoRa 32 V3.2 + GY-601N1 (BMI323)

  Conexiones:
  VCC      -> 3V3
  GND      -> GND
  SDA/SDI  -> GPIO6
  SCL/SCLK -> GPIO5
  SA0/SDO  -> GND
  CS       -> 3V3
  INT1 e INT2 -> Sin conectar

  Direccion I2C: 0x68
  OLED integrada: 128 x 64 pixeles
  Monitor serie: 115200 baudios

  Bibliotecas:
  - Wire
  - Heltec ESP32 Dev-Boards
****************************************************/

#include <Wire.h>
#include "HT_SSD1306Wire.h"

const uint8_t IMU = 0x68;

// Bus I2C independiente para el sensor
TwoWire sensores(1);

// Pantalla OLED integrada
SSD1306Wire oled(0x3C, 400000, SDA_OLED, SCL_OLED,
                 GEOMETRY_128_64, RST_OLED);

// Mostrar mensajes en la OLED
void mensaje(const String &texto) {
  oled.clear();
  oled.setFont(ArialMT_Plain_10);
  oled.drawString(0, 0, "KRONOS - BMI323");
  oled.drawString(0, 22, texto);
  oled.display();
}

// Escribir un registro de 16 bits
bool escribir(uint8_t reg, uint16_t valor) {
  sensores.beginTransmission(IMU);
  sensores.write(reg);
  sensores.write(valor & 0xFF);
  sensores.write(valor >> 8);
  return sensores.endTransmission() == 0;
}

// Leer registros de 16 bits
bool leer(uint8_t reg, int16_t *datos, uint8_t n) {
  sensores.beginTransmission(IMU);
  sensores.write(reg);

  if (sensores.endTransmission(false) != 0)
    return false;

  uint8_t bytes = 2 + n * 2;

  if (sensores.requestFrom(IMU, bytes) != bytes)
    return false;

  // Descartar los dos bytes de relleno
  sensores.read();
  sensores.read();

  for (uint8_t i = 0; i < n; i++) {
    uint8_t low = sensores.read();
    uint8_t high = sensores.read();
    datos[i] = (int16_t)((high << 8) | low);
  }

  return true;
}

void setup() {
  Serial.begin(115200);
  delay(2000);

  // Alimentacion de la OLED
  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);
  delay(100);

  // Inicializacion de la OLED
  oled.init();
  oled.flipScreenVertically();
  oled.setTextAlignment(TEXT_ALIGN_LEFT);
  oled.setFont(ArialMT_Plain_10);

  mensaje("Buscando BMI323...");

  // Inicializacion del bus I2C del sensor
  sensores.begin(6, 5, 100000);

  // Comprobar la identidad del chip
  int16_t id;

  if (!leer(0x00, &id, 1) ||
      (id & 0xFF) != 0x43) {

    while (true) {
      mensaje("ERROR IMU / 0x68");
      Serial.println("BMI323 no detectado");
      delay(2000);
    }
  }

  // Reiniciar el sensor
  if (!escribir(0x7E, 0xDEAF)) {
    while (true) {
      mensaje("Error de reinicio");
      delay(2000);
    }
  }

  delay(100);

  // Acelerometro: modo normal, +/-8 g, 100 Hz
  bool accOK = escribir(0x20, 0x4028);
  delay(10);

  // Giroscopio: modo normal, +/-2000 grados/s, 100 Hz
  bool gyrOK = escribir(0x21, 0x4048);

  if (!accOK || !gyrOK) {
    while (true) {
      mensaje("Error configuracion");
      delay(2000);
    }
  }

  mensaje("BMI323 OK - 0x68");
  Serial.println("BMI323 OK");
  delay(1500);
}

void loop() {

  int16_t datos[6];

  // Leer los seis ejes
  if (!leer(0x03, datos, 6)) {
    mensaje("Error de lectura");
    Serial.println("Error de lectura");
    delay(250);
    return;
  }

  // Conversion de aceleracion a g
  float ax = datos[0] / 4096.0f;
  float ay = datos[1] / 4096.0f;
  float az = datos[2] / 4096.0f;

  // Conversion de velocidad angular a grados/s
  float gx = datos[3] * 2000.0f / 32768.0f;
  float gy = datos[4] * 2000.0f / 32768.0f;
  float gz = datos[5] * 2000.0f / 32768.0f;

  // Organizar los datos en arrays
  const float aceleracion[] = {ax, ay, az};
  const float giro[] = {gx, gy, gz};
  const char *ejes[] = {"X", "Y", "Z"};

  // Cabecera de la tabla
  oled.clear();
  oled.setFont(ArialMT_Plain_10);

  oled.drawString(0, 0, "Eje");
  oled.drawString(24, 0, "A (g)");
  oled.drawString(72, 0, "G (dps)");
  oled.drawHorizontalLine(0, 13, 128);

  // Una fila por cada eje
  for (int k = 0; k < 3; k++) {
    int y = 16 + k * 15;

    oled.drawString(0, y, ejes[k]);
    oled.drawString(24, y,
                    String(aceleracion[k], 2));
    oled.drawString(72, y,
                    String(giro[k], 1));
  }

  oled.display();

  // Mostrar tambien en el monitor serie
  Serial.printf("ACC: %.3f  %.3f  %.3f g\n",
                ax, ay, az);

  Serial.printf("GYR: %.2f  %.2f  %.2f dps\n",
                gx, gy, gz);

  delay(100);
}
