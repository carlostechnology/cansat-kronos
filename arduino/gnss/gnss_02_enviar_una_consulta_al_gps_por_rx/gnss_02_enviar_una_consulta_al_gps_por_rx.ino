/****************************************************
  KRONOS | Control Torrente y Lazaro | ITB Studios
  GPS MAX-M10S + Heltec WiFi LoRa 32 V3.2
  GPS V -> 3V3 (montaje probado); G -> GND
  GPS T/TX -> GPIO4 (RX de la Heltec)
  GPS R/RX -> GPIO47 (TX de la Heltec)
  PPS libre. Antena conectada.
  GPS UART1: 38400 baudios, 8N1. Monitor USB: 115200.
  Bibliotecas incluidas en el nucleo ESP32.
  Muestra NMEA y consulta UBX-MON-VER al pulsar v.
  La consulta lee la version del receptor.
****************************************************/
#include <Arduino.h>
#include <HardwareSerial.h>

HardwareSerial puertoGPS(1);
const int GPS_RX = 4;
const int GPS_TX = 47;
const unsigned long GPS_BAUD = 38400;

// Trama completa de consulta UBX-MON-VER, con checksum.
const uint8_t CONSULTA_VERSION[] = {
  0xB5, 0x62, 0x0A, 0x04, 0x00, 0x00, 0x0E, 0x34
};
uint8_t trama[512];
size_t recibidos = 0;
size_t totalEsperado = 0;
unsigned long ultimoByte = 0;
unsigned long ultimoAviso = 0;
unsigned long instanteConsulta = 0;
bool esperandoVersion = false;

void imprimirCampo(size_t inicio, size_t cantidad) {
  for (size_t i = 0; i < cantidad; ++i) {
    uint8_t c = trama[inicio + i];
    if (c == 0) break;
    if (c >= 32 && c <= 126) Serial.write(c);
  }
  Serial.println();
}

void interpretarUBX() {
  uint8_t sumaA = 0, sumaB = 0;
  for (size_t i = 2; i < totalEsperado - 2; ++i) {
    sumaA += trama[i];
    sumaB += sumaA;
  }
  if (sumaA != trama[totalEsperado - 2] ||
      sumaB != trama[totalEsperado - 1]) {
    Serial.println("\n# UBX: checksum incorrecto.");
    return;
  }
  size_t longitud = totalEsperado - 8;
  if (trama[2] != 0x0A || trama[3] != 0x04 || longitud < 40) return;

  esperandoVersion = false;
  Serial.println("\n# MON-VER recibido: comunicacion bidireccional comprobada.");
  Serial.print("# Software: ");
  imprimirCampo(6, 30);
  Serial.print("# Hardware: ");
  imprimirCampo(36, 10);
  for (size_t offset = 40; offset + 30 <= longitud; offset += 30) {
    Serial.print("# Extension: ");
    imprimirCampo(6 + offset, 30);
  }
}

// Separamos las tramas binarias UBX del texto NMEA para evitar
// que los bytes de una respuesta aparezcan como caracteres extranos.
void procesarByte(uint8_t dato) {
  if (recibidos == 0) {
    if (dato == 0xB5) trama[recibidos++] = dato;
    else if ((dato >= 32 && dato <= 126) || dato == '\r' || dato == '\n') {
      Serial.write(dato);
    }
    return;
  }
  if (recibidos == 1 && dato != 0x62) {
    recibidos = 0;
    procesarByte(dato);
    return;
  }
  trama[recibidos++] = dato;
  if (recibidos == 6) {
    totalEsperado = 8 + uint16_t(trama[4]) + (uint16_t(trama[5]) << 8);
    if (totalEsperado > sizeof(trama)) {
      Serial.println("\n# Trama UBX demasiado larga para este diagnostico.");
      recibidos = 0;
      totalEsperado = 0;
      return;
    }
  }
  if (totalEsperado && recibidos == totalEsperado) {
    interpretarUBX();
    recibidos = 0;
    totalEsperado = 0;
  }
}

void setup() {
  Serial.begin(115200);
  puertoGPS.setRxBufferSize(2048);
  puertoGPS.begin(GPS_BAUD, SERIAL_8N1, GPS_RX, GPS_TX);
  delay(1500);
  ultimoByte = millis();
  Serial.println("\n# KRONOS: GPS a 38400. Monitor a 115200.");
  Serial.println("# Escribe v y pulsa Enviar para consultar la version.");
}

void loop() {
  // Descartar una trama incompleta tras un segundo sin recibir bytes.
  if (recibidos && millis() - ultimoByte > 1000) {
    recibidos = 0;
    totalEsperado = 0;
  }
  while (puertoGPS.available()) {
    uint8_t dato = puertoGPS.read();
    ultimoByte = millis();
    procesarByte(dato);
  }
  while (Serial.available()) {
    char tecla = Serial.read();
    if ((tecla == 'v' || tecla == 'V') && !esperandoVersion) {
      puertoGPS.write(CONSULTA_VERSION, sizeof(CONSULTA_VERSION));
      instanteConsulta = millis();
      esperandoVersion = true;
      Serial.println("\n# Consulta MON-VER enviada.");
    }
  }
  unsigned long ahora = millis();
  if (esperandoVersion && ahora - instanteConsulta > 5000) {
    esperandoVersion = false;
    Serial.println("\n# Sin respuesta MON-VER: revisar RX, GPIO47 y protocolo UBX.");
  }
  if (ahora - ultimoByte > 5000 && ahora - ultimoAviso > 5000) {
    Serial.println("\n# Sin bytes UART: revisar alimentacion, GND, TX y baudios.");
    ultimoAviso = ahora;
  }
}
