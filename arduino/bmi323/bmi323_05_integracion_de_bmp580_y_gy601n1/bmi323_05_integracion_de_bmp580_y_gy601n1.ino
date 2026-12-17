/****************************************************
  KRONOS - EAGLE AI | IES Gonzalo Torrente Ballester
  Programa 4: integración del BMP580 y BMI323
  Heltec WiFi LoRa 32 V3.2

  BMP580:
    VCC -> 3V3
    GND -> GND
    SDI -> GPIO6
    SCK -> GPIO5
    CS, SDO e INT -> Sin conectar
    Dirección I2C: 0x47

  GY-601N1 (BMI323):
    VCC -> 3V3
    GND -> GND
    SDA -> GPIO6
    SCL -> GPIO5
    CS  -> 3V3
    SDO -> GND
    INT1 e INT2 -> Sin conectar
    Dirección I2C: 0x68

  OLED integrada: 128 x 64 píxeles
  Monitor serie: 115200 baudios

  Bibliotecas:
    Wire
    Adafruit BMP5xx
    Heltec ESP32 Dev-Boards
****************************************************/

#include <Wire.h>
#include <Adafruit_BMP5xx.h>
#include <math.h>
#include "HT_SSD1306Wire.h"

const uint8_t IMU = 0x68;

// Bus I2C compartido por los dos sensores
TwoWire sensores(1);

Adafruit_BMP5xx bmp;

// Pantalla OLED integrada
SSD1306Wire oled(0x3C, 400000, SDA_OLED, SCL_OLED,
                 GEOMETRY_128_64, RST_OLED);

// Mostrar mensajes en la OLED
void aviso(const char *linea1, const char *linea2) {
  oled.clear();
  oled.drawString(0, 5, linea1);
  oled.drawString(0, 24, linea2);
  oled.display();
}

// Mostrar una fila de datos de la IMU
void filaEje(int y, const char *eje,
             float aceleracion, float giro) {

  oled.drawString(0, y, eje);
  oled.drawString(24, y, String(aceleracion, 2));
  oled.drawString(75, y, String(giro, 1));
}

// Escribir un registro de 16 bits del BMI323
bool escribir(uint8_t reg, uint16_t valor) {

  sensores.beginTransmission(IMU);
  sensores.write(reg);
  sensores.write(valor & 0xFF);
  sensores.write(valor >> 8);

  return sensores.endTransmission() == 0;
}

// Leer registros de 16 bits del BMI323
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

// Inicializar el BMI323
bool iniciarIMU() {

  int16_t id;

  // Comprobar la identidad del chip
  if (!leer(0x00, &id, 1) ||
      (id & 0xFF) != 0x43)
    return false;

  // Reiniciar el sensor
  if (!escribir(0x7E, 0xDEAF))
    return false;

  delay(100);

  // Acelerometro: +/-8 g, 100 Hz
  if (!escribir(0x20, 0x4028))
    return false;

  delay(10);

  // Giroscopio: +/-2000 grados/s, 100 Hz
  if (!escribir(0x21, 0x4048))
    return false;

  delay(500);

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

  aviso("KRONOS - EAGLE AI", "Buscando sensores...");

  // Inicializar una sola vez el bus compartido
  sensores.begin(6, 5, 100000);

  // Inicializar el BMP580
  bool bmpOK = bmp.begin(0x47, &sensores);

  if (bmpOK) {
    bmp.enablePressure(true);
    bmpOK = bmp.setPowerMode(BMP5XX_POWERMODE_NORMAL);
  }

  // Inicializar el BMI323
  bool imuOK = iniciarIMU();

  // Comprobar los dos sensores
  while (!bmpOK || !imuOK) {

    aviso(
      bmpOK ? "BMP580 OK" : "ERROR BMP580 0x47",
      imuOK ? "BMI323 OK" : "ERROR BMI323 0x68"
    );

    if (!bmpOK)
      Serial.println("ERROR BMP580");

    if (!imuOK)
      Serial.println("ERROR BMI323");

    Serial.println("Revisar conexiones y pulsar RST");

    delay(2000);
  }

  aviso("BMP580 OK - 0x47", "BMI323 OK - 0x68");
  delay(2000);

  // Cabecera del registro CSV
  Serial.println(
    "t_ms;T_C;P_hPa;Ax_g;Ay_g;Az_g;Gx_dps;Gy_dps;Gz_dps"
  );
}

void loop() {

  unsigned long inicio = millis();

  // Lectura del BMP580
  bool bmpOK = bmp.performReading();

  // Lectura de los seis ejes del BMI323
  int16_t datos[6];
  bool imuOK = leer(0x03, datos, 6);

  // Validacion de las lecturas
  if (!bmpOK || !imuOK ||
      !isfinite(bmp.temperature) ||
      !isfinite(bmp.pressure) ||
      bmp.pressure <= 0) {

    aviso("Lectura incompleta", "Reintentando...");
    Serial.println("# Lectura incompleta");

    delay(1000);
    return;
  }

  // Temperatura y presion
  float temperatura = bmp.temperature;
  float presion = bmp.pressure;

  // Aceleracion en g
  float ax = datos[0] / 4096.0f;
  float ay = datos[1] / 4096.0f;
  float az = datos[2] / 4096.0f;

  // Velocidad angular en grados/s
  float gx = datos[3] * 2000.0f / 32768.0f;
  float gy = datos[4] * 2000.0f / 32768.0f;
  float gz = datos[5] * 2000.0f / 32768.0f;

  // Mostrar todos los datos en la OLED
  oled.clear();

  oled.drawString(0, 0,
                  String(temperatura, 1) + " C");

  oled.drawString(53, 0,
                  String(presion, 2) + " hPa");

  oled.drawHorizontalLine(0, 12, 128);

  oled.drawString(0, 14, "Eje");
  oled.drawString(24, 14, "A (g)");
  oled.drawString(75, 14, "G (dps)");

  filaEje(26, "X", ax, gx);
  filaEje(38, "Y", ay, gy);
  filaEje(50, "Z", az, gz);

  oled.display();

  // Enviar una trama CSV al monitor serie
  Serial.printf(
    "%lu;%.2f;%.2f;%.3f;%.3f;%.3f;%.2f;%.2f;%.2f\n",
    inicio,
    temperatura,
    presion,
    ax, ay, az,
    gx, gy, gz
  );

  // Mantener un periodo nominal de 1000 ms
  unsigned long transcurrido = millis() - inicio;

  if (transcurrido < 1000)
    delay(1000 - transcurrido);
}
