/****************************************************
  KRONOS - Prueba basica MAX-M10S
  Placa: Heltec WiFi LoRa 32 V3.2
  GPS V -> 3V3; GPS G -> GND; GPS T/TX -> GPIO4.
  GPS R/RX -> GPIO47; PPS libre.
  Alimentacion inicial de prueba a 3,3 V.
  Biblioteca: HardwareSerial, incluida con ESP32.
  Monitor serie USB: 115200 baudios.
****************************************************/
#include <HardwareSerial.h>

HardwareSerial gps(1);

const int GPS_RX_PIN = 4;          // Entrada de la Heltec.
const unsigned long GPS_BAUD = 38400;
unsigned long ultimaRecepcion = 0;
unsigned long ultimoAviso = 0;

void setup() {
  Serial.begin(115200);
  delay(1500);

  // RX de la Heltec = GPIO4. TX de la Heltec = GPIO47.
  // En esta primera prueba observamos los mensajes NMEA.
  gps.begin(GPS_BAUD, SERIAL_8N1, GPS_RX_PIN, 47);
  ultimaRecepcion = millis();
  ultimoAviso = millis();

  Serial.println("\nKRONOS - Prueba GPS");
  Serial.println("GPS TX -> GPIO4. Escuchando a 38400 baudios...");
}

void loop() {
  // Copiamos los mensajes originales del GPS al ordenador.
  while (gps.available() > 0) {
    Serial.write(gps.read());
    ultimaRecepcion = millis();
  }

  // Aviso cada cinco segundos mientras falten datos.
  unsigned long ahora = millis();
  if (ahora - ultimaRecepcion >= 5000 &&
      ahora - ultimoAviso >= 5000) {
    Serial.println("\nSin datos UART: revisar TX, GND, alimentacion y baudios.");
    ultimoAviso = ahora;
  }
}
