/****************************************************
  KRONOS - EAGLE AI | IES Gonzalo Torrente Ballester
  Programa 5: KRONOS Flight Display

  Heltec WiFi LoRa 32 V3.2
  BMP580 + BMI323 (GY-601N1)

  Bus I2C externo:
    SDA -> GPIO6
    SCL -> GPIO5

  BMP580: 0x47
  BMI323: 0x68
  OLED:   0x3C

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

TwoWire sensores(1);
Adafruit_BMP5xx bmp;

SSD1306Wire oled(0x3C, 400000, SDA_OLED, SCL_OLED,
                 GEOMETRY_128_64, RST_OLED);

// Variables de calibracion
float sesgoX = 0;
float sesgoY = 0;
float sesgoZ = 0;
float presionInicial = 0;

// Variables de navegacion
float roll = 0;
float pitch = 0;
float altitud = 0;
float aceleracion = 1;
float rotacion = 0;
float temperatura = 0;
float presion = 0;

bool actitudInicializada = false;
bool imuValida = false;
bool bmpValido = false;

// Temporizadores
unsigned long tiempoIMU = 0;
unsigned long tiempoBMP = 0;
unsigned long tiempoOLED = 0;
unsigned long tiempoSerie = 0;
unsigned long tiempoAnterior = 0;

// Mostrar mensajes
void mensaje(String linea1, String linea2) {
  oled.clear();
  oled.setFont(ArialMT_Plain_10);
  oled.drawString(0, 5, linea1);
  oled.drawString(0, 25, linea2);
  oled.display();
}

void error(String texto) {
  mensaje("KRONOS - ERROR", texto);
  Serial.println(texto);

  while (true) delay(1000);
}

// Escribir registro BMI323
bool escribir(uint8_t reg, uint16_t valor) {
  sensores.beginTransmission(IMU);
  sensores.write(reg);
  sensores.write(valor & 0xFF);
  sensores.write(valor >> 8);
  return sensores.endTransmission() == 0;
}

// Leer registros BMI323
bool leer(uint8_t reg, int16_t *datos, uint8_t n) {
  sensores.beginTransmission(IMU);
  sensores.write(reg);

  if (sensores.endTransmission(false) != 0)
    return false;

  uint8_t bytes = 2 + n * 2;

  if (sensores.requestFrom(IMU, bytes) != bytes)
    return false;

  // Descartar bytes de relleno
  sensores.read();
  sensores.read();

  for (uint8_t i = 0; i < n; i++) {
    uint8_t low = sensores.read();
    uint8_t high = sensores.read();

    datos[i] = (int16_t)((high << 8) | low);
  }

  return true;
}

// Inicializar la IMU
bool iniciarIMU() {
  int16_t id;

  if (!leer(0x00, &id, 1) ||
      (id & 0xFF) != 0x43)
    return false;

  if (!escribir(0x7E, 0xDEAF))
    return false;

  delay(100);

  // Acelerometro: +/-8 g, 100 Hz
  if (!escribir(0x20, 0x4028))
    return false;

  delay(10);

  // Giroscopio: +/-2000 dps, 100 Hz
  if (!escribir(0x21, 0x4048))
    return false;

  delay(500);

  return true;
}

// Calibrar ambos sensores
bool calibrar() {

  mensaje("CALIBRANDO", "No mover el CanSat");

  delay(3000);

  // Calibracion del giroscopio
  float sumaX = 0;
  float sumaY = 0;
  float sumaZ = 0;

  for (int i = 0; i < 200; i++) {

    int16_t datos[3];

    if (!leer(0x06, datos, 3))
      return false;

    sumaX += datos[0] * 2000.0f / 32768.0f;
    sumaY += datos[1] * 2000.0f / 32768.0f;
    sumaZ += datos[2] * 2000.0f / 32768.0f;

    delay(15);
  }

  sesgoX = sumaX / 200.0f;
  sesgoY = sumaY / 200.0f;
  sesgoZ = sumaZ / 200.0f;

  // Calibracion de la presion inicial
  float sumaP = 0;

  mensaje("CALIBRANDO", "Altimetro...");

  for (int i = 0; i < 30; i++) {

    if (!bmp.performReading() ||
        !isfinite(bmp.pressure) ||
        bmp.pressure <= 0)
      return false;

    sumaP += bmp.pressure;

    delay(100);
  }

  presionInicial = sumaP / 30.0f;

  return true;
}

// Ajustar un angulo al intervalo -180 a +180
float normalizar(float angulo) {

  while (angulo > 180) angulo -= 360;
  while (angulo < -180) angulo += 360;

  return angulo;
}

// Actualizar orientacion y movimiento
bool actualizarIMU() {

  int16_t datos[6];

  if (!leer(0x03, datos, 6))
    return false;

  float ax = datos[0] / 4096.0f;
  float ay = datos[1] / 4096.0f;
  float az = datos[2] / 4096.0f;

  float gx = datos[3] * 2000.0f / 32768.0f - sesgoX;
  float gy = datos[4] * 2000.0f / 32768.0f - sesgoY;
  float gz = datos[5] * 2000.0f / 32768.0f - sesgoZ;

  // Modulo de la aceleracion
  aceleracion = sqrtf(ax * ax + ay * ay + az * az);

  // Modulo de la velocidad angular
  rotacion = sqrtf(gx * gx + gy * gy + gz * gz);

  // Angulos estimados con el acelerometro
  float rollAcc = atan2f(ay, az) * RAD_TO_DEG;

  float pitchAcc =
    atan2f(-ax, sqrtf(ay * ay + az * az))
    * RAD_TO_DEG;

  // Tiempo real entre lecturas
  unsigned long ahora = micros();

  float dt = (ahora - tiempoAnterior) / 1000000.0f;

  tiempoAnterior = ahora;

  // Primera estimacion
  if (!actitudInicializada || dt > 0.2f) {

    roll = rollAcc;
    pitch = pitchAcc;
    actitudInicializada = true;

    return true;
  }

  // Prediccion mediante el giroscopio
  roll = normalizar(roll + gx * dt);
  pitch = pitch + gy * dt;

  // Filtro complementario.
  // Usar el acelerometro cuando la medida
  // se encuentra cerca de 1 g.
  if (fabsf(aceleracion - 1.0f) < 0.15f) {

    float alpha = 0.5f / (0.5f + dt);

    roll = normalizar(
      roll + (1.0f - alpha) *
      normalizar(rollAcc - roll)
    );

    pitch = alpha * pitch +
            (1.0f - alpha) * pitchAcc;
  }

  pitch = constrain(pitch, -90.0f, 90.0f);

  return true;
}

// Actualizar altimetro barometrico
bool actualizarBMP() {

  if (!bmp.performReading() ||
      !isfinite(bmp.pressure) ||
      !isfinite(bmp.temperature) ||
      bmp.pressure <= 0)
    return false;

  temperatura = bmp.temperature;
  presion = bmp.pressure;

  float nuevaAltitud = 44330.0f *
    (1.0f - powf(presion / presionInicial, 0.1903f));

  // Suavizar las variaciones de altitud
  altitud = 0.8f * altitud + 0.2f * nuevaAltitud;

  return true;
}

// Dibujar horizonte artificial
void horizonte(int cx, int cy, int radio) {

  float angulo = -roll * DEG_TO_RAD;

  float c = cosf(angulo);
  float s = sinf(angulo);

  float desplazamiento = constrain(
    pitch * 0.65f,
    -40.0f,
    40.0f
  );

  oled.setColor(WHITE);

  // Dibujar terreno dentro del horizonte circular
  for (int y = -radio; y <= radio; y++) {

    for (int x = -radio; x <= radio; x++) {

      // Limitar el dibujo al interior del circulo
      if (x * x + y * y > radio * radio)
        continue;

      // Transformar coordenadas segun la inclinacion
      float u = x * c + y * s;
      float v = -x * s + y * c;

      float nivel = v - desplazamiento;

      // Linea principal del horizonte
      if (fabsf(nivel) < 0.8f) {
        oled.setPixel(cx + x, cy + y);
      }

      // Terreno mediante trama de puntos
      else if (nivel > 0 &&
               (x + radio) % 3 == 0 &&
               (y + radio) % 3 == 0) {

        oled.setPixel(cx + x, cy + y);
      }

      // Lineas de referencia de cabeceo
      if (fabsf(u) < 10 &&
          (fabsf(nivel - 7) < 0.6f ||
           fabsf(nivel + 7) < 0.6f)) {

        oled.setPixel(cx + x, cy + y);
      }

      if (fabsf(u) < 6 &&
          (fabsf(nivel - 14) < 0.6f ||
           fabsf(nivel + 14) < 0.6f)) {

        oled.setPixel(cx + x, cy + y);
      }
    }
  }

  // Marco circular
  oled.drawCircle(cx, cy, radio);

  // Simbolo fijo de la aeronave
  oled.setColor(BLACK);
  oled.fillRect(cx - 17, cy - 2, 35, 6);

  oled.setColor(WHITE);

  oled.drawLine(cx - 17, cy, cx - 6, cy);
  oled.drawLine(cx - 6, cy, cx - 3, cy + 3);
  oled.drawLine(cx - 3, cy + 3, cx, cy);

  oled.drawLine(cx, cy, cx + 3, cy + 3);
  oled.drawLine(cx + 3, cy + 3, cx + 6, cy);
  oled.drawLine(cx + 6, cy, cx + 17, cy);

  // Indicador superior
  oled.drawLine(cx - 3, cy - radio + 2,
                cx, cy - radio + 6);

  oled.drawLine(cx + 3, cy - radio + 2,
                cx, cy - radio + 6);
}

// Dibujar pantalla de vuelo
void flightDisplay() {

  if (!imuValida || !bmpValido) {
    mensaje("SENSOR ERROR", "Reintentando...");
    return;
  }

  oled.clear();
  oled.setColor(WHITE);
  oled.setFont(ArialMT_Plain_10);

  // Cabecera
  oled.drawString(0, 0, "KRONOS PFD");
  oled.drawString(82, 0, "IMU OK");
  oled.drawHorizontalLine(0, 11, 128);

  // Horizonte artificial
  horizonte(33, 36, 22);

  // Separador vertical
  oled.drawVerticalLine(65, 14, 48);

  // Altitud relativa
  oled.drawString(69, 12, "ALT REL");

  oled.setFont(ArialMT_Plain_16);
  oled.drawString(69, 22, String(altitud, 1) + "m");

  oled.setFont(ArialMT_Plain_10);

  // Modulo de aceleracion
  oled.drawString(69, 40,
                  "A:" + String(aceleracion, 2) + "g");

  // Estado experimental de movimiento
  if (aceleracion > 1.5f) {

    oled.fillRect(69, 52, 59, 12);

    oled.setColor(BLACK);
    oled.drawString(72, 52, "HIGH G");
    oled.setColor(WHITE);

  } else if (rotacion > 30.0f) {

    oled.drawString(69, 52, "ROTACION");

  } else {

    oled.drawString(69, 52, "NORMAL");
  }

  oled.display();
}

void setup() {

  Serial.begin(115200);
  delay(2000);

  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);

  delay(100);

  oled.init();
  oled.flipScreenVertically();
  oled.setTextAlignment(TEXT_ALIGN_LEFT);
  oled.setFont(ArialMT_Plain_10);

  mensaje("TORREX SPACE", "KRONOS Flight System");

  delay(2000);

  sensores.begin(6, 5, 100000);

  // Inicializar BMP580
  if (!bmp.begin(0x47, &sensores))
    error("BMP580 no detectado");

  bmp.enablePressure(true);

  if (!bmp.setPowerMode(BMP5XX_POWERMODE_NORMAL))
    error("Error BMP580");

  // Inicializar BMI323
  if (!iniciarIMU())
    error("BMI323 no detectado");

  mensaje("SENSORES OK", "BMP580 + BMI323");

  delay(1500);

  if (!calibrar())
    error("Error calibracion");

  mensaje("SYSTEM READY", "KRONOS PFD");

  delay(1500);

  tiempoAnterior = micros();

  Serial.println(
    "t_ms;T_C;P_hPa;Alt_m;Roll_deg;"
    "Pitch_deg;Acc_g;Rot_dps"
  );
}

void loop() {

  unsigned long ahora = millis();

  // IMU: objetivo de 50 Hz
  if (ahora - tiempoIMU >= 20) {

    tiempoIMU = ahora;
    imuValida = actualizarIMU();
  }

  // Barometro: objetivo de 5 Hz
  if (ahora - tiempoBMP >= 200) {

    tiempoBMP = ahora;
    bmpValido = actualizarBMP();
  }

  // OLED: objetivo de 10 Hz
  if (ahora - tiempoOLED >= 100) {

    tiempoOLED = ahora;
    flightDisplay();
  }

  // Telemetria USB: 1 Hz
  if (ahora - tiempoSerie >= 1000) {

    tiempoSerie = ahora;

    if (imuValida && bmpValido) {

      Serial.printf(
        "%lu;%.2f;%.2f;%.2f;%.2f;%.2f;%.3f;%.2f\n",
        ahora,
        temperatura,
        presion,
        altitud,
        roll,
        pitch,
        aceleracion,
        rotacion
      );

    } else {

      Serial.println("# Lectura incompleta");
    }
  }
}
