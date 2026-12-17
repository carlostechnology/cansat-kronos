/****************************************************
  KRONOS - EAGLE AI | IES Gonzalo Torrente Ballester
  Programa 3: ajustar el cero del giroscopio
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
const int MUESTRAS = 200;

// Bus I2C independiente para el sensor
TwoWire sensores(1);

// Pantalla OLED integrada
SSD1306Wire oled(0x3C, 400000, SDA_OLED, SCL_OLED,
                 GEOMETRY_128_64, RST_OLED);

// Sesgo de cada eje del giroscopio
float sesgoX = 0;
float sesgoY = 0;
float sesgoZ = 0;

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

// Obtener los tres ejes del giroscopio
bool leerGiro(float &gx, float &gy, float &gz) {
  int16_t datos[3];

  // Registros del giroscopio: 0x06, 0x07 y 0x08
  if (!leer(0x06, datos, 3))
    return false;

  gx = datos[0] * 2000.0f / 32768.0f;
  gy = datos[1] * 2000.0f / 32768.0f;
  gz = datos[2] * 2000.0f / 32768.0f;

  return true;
}

// Calibrar el giroscopio con la placa inmovil
bool medirSesgo() {

  float sumaX = 0;
  float sumaY = 0;
  float sumaZ = 0;

  int validas = 0;
  unsigned long inicio = millis();

  while (validas < MUESTRAS &&
         millis() - inicio < 15000) {

    float gx, gy, gz;

    if (leerGiro(gx, gy, gz)) {
      sumaX += gx;
      sumaY += gy;
      sumaZ += gz;
      validas++;
    }

    delay(10);
  }

  if (validas < MUESTRAS)
    return false;

  // Calcular la media de cada eje
  sesgoX = sumaX / validas;
  sesgoY = sumaY / validas;
  sesgoZ = sumaZ / validas;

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

  // Inicializacion del bus I2C
  sensores.begin(6, 5, 100000);

  // Comprobar la identidad del chip
  int16_t id;

  if (!leer(0x00, &id, 1) ||
      (id & 0xFF) != 0x43) {

    while (true) {
      mensaje("ERROR IMU / 0x68");
      delay(2000);
    }
  }

  // Reiniciar el sensor
  if (!escribir(0x7E, 0xDEAF)) {
    mensaje("Error de reinicio");
    while (true) delay(1000);
  }

  delay(100);

  // Acelerometro: +/-8 g, 100 Hz
  bool accOK = escribir(0x20, 0x4028);
  delay(10);

  // Giroscopio: +/-2000 grados/s, 100 Hz
  bool gyrOK = escribir(0x21, 0x4048);

  if (!accOK || !gyrOK) {
    mensaje("Error configuracion");
    while (true) delay(1000);
  }

  mensaje("BMI323 OK");
  delay(1500);

  // Preparar la calibracion
  mensaje("Dejad la placa quieta");
  delay(3000);

  mensaje("Midiendo en reposo...");

  if (!medirSesgo()) {
    mensaje("Error. Pulsar RST");
    while (true) delay(1000);
  }

  // Mostrar los sesgos calculados
  Serial.println("CALIBRACION COMPLETADA");
  Serial.printf("Sesgo X: %.3f dps\n", sesgoX);
  Serial.printf("Sesgo Y: %.3f dps\n", sesgoY);
  Serial.printf("Sesgo Z: %.3f dps\n", sesgoZ);

  mensaje("Calibracion OK");
  delay(1500);
}

void loop() {

  float gx, gy, gz;

  if (!leerGiro(gx, gy, gz)) {
    mensaje("Error de lectura");
    delay(250);
    return;
  }

  // Valores originales
  const float bruto[] = {gx, gy, gz};

  // Valores corregidos
  const float corregido[] = {
    gx - sesgoX,
    gy - sesgoY,
    gz - sesgoZ
  };

  const char *ejes[] = {"X", "Y", "Z"};

  // Mostrar tabla en la OLED
  oled.clear();
  oled.setFont(ArialMT_Plain_10);

  oled.drawString(0, 0, "Eje");
  oled.drawString(24, 0, "Bruto");
  oled.drawString(75, 0, "Correg.");
  oled.drawHorizontalLine(0, 13, 128);

  for (int k = 0; k < 3; k++) {

    int y = 16 + k * 15;

    oled.drawString(0, y, ejes[k]);

    oled.drawString(24, y,
                    String(bruto[k], 2));

    oled.drawString(75, y,
                    String(corregido[k], 2));
  }

  oled.display();

  // Mostrar tambien en el monitor serie
  Serial.printf("X: %.3f -> %.3f dps\n",
                gx, corregido[0]);

  Serial.printf("Y: %.3f -> %.3f dps\n",
                gy, corregido[1]);

  Serial.printf("Z: %.3f -> %.3f dps\n",
                gz, corregido[2]);

  Serial.println("--------------------");

  delay(100);
}
