/*
  KRONOS | Control Torrente | Heltec WiFi LoRa 32 V3.2
  Adafruit 4682: 3V -> 3V3; GND -> GND.
  CLK -> GPIO38; SO -> GPIO39; SI -> GPIO40; CS -> GPIO41.
  DET y los contactos adicionales de SDIO quedan libres.
  Tarjeta de datos FAT32, distinta de la tarjeta de audio del DFPlayer.
  Monitor a 115200. SD y SPI incluidas con el nucleo ESP32.
*/
#include <Arduino.h>
#include "HT_SSD1306Wire.h"
SSD1306Wire oled(0x3C, 400000, SDA_OLED, SCL_OLED,
                 GEOMETRY_128_64, RST_OLED);

#include <SPI.h>
#include <SD.h>

// Bus SPI dedicado a la tarjeta, independiente del SPI usado por LoRa.
const int SD_CLK = 38;
const int SD_SO = 39;  // MISO: datos de la tarjeta hacia la Heltec.
const int SD_SI = 40;  // MOSI: datos de la Heltec hacia la tarjeta.
const int SD_CS = 41;
SPIClass spiTarjeta(HSPI);
String estadoSD = "SD pendiente";
String nombreArchivo;
bool grabando = false;
unsigned long filasGuardadas = 0;

bool guardarLinea(const String& linea) {
  File archivo = SD.open(nombreArchivo.c_str(), FILE_APPEND);
  if (!archivo) return false;
  size_t escritos = archivo.print(linea);
  size_t salto = archivo.print("\n");
  archivo.flush();
  archivo.close();
  return escritos == linea.length() && salto == 1;
}

bool iniciarTarjeta(const char* prefijo, const String& cabecera) {
  pinMode(SD_CS, OUTPUT);
  digitalWrite(SD_CS, HIGH);
  spiTarjeta.begin(SD_CLK, SD_SO, SD_SI, SD_CS);
  if (!SD.begin(SD_CS, spiTarjeta, 1000000)) {
    estadoSD = "SD error montaje";
    return false;
  }
  // Buscar un nombre libre para conservar los archivos anteriores.
  bool encontrado = false;
  for (unsigned int i = 1; i <= 9999; ++i) {
    char candidato[24];
    snprintf(candidato, sizeof(candidato), "/%s%04u.csv", prefijo, i);
    if (!SD.exists(candidato)) {
      nombreArchivo = candidato;
      encontrado = true;
      break;
    }
  }
  if (!encontrado) {
    estadoSD = "SD sin nombres";
    return false;
  }
  if (!guardarLinea(cabecera)) {
    estadoSD = "SD error escritura";
    return false;
  }
  Serial.print("# Archivo: ");
  Serial.println(nombreArchivo);
  estadoSD = "SD grabando";
  grabando = true;
  return true;
}

void detenerRegistro() {
  if (!grabando) return;
  grabando = false;
  SD.end();  // Los archivos se cierran al terminar cada fila.
  estadoSD = "SD detenida";
  Serial.println("# Registro detenido. Apagar antes de retirar tarjeta.");
}

void mostrar(const String& mensaje) {
  Serial.println(mensaje);
  oled.clear();
  oled.drawString(0, 0, "KRONOS - Prueba SD");
  oled.drawString(0, 20, mensaje);
  oled.drawString(0, 40, nombreArchivo);
  oled.display();
}

void setup() {
  Serial.begin(115200);
  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);
  delay(100);
  oled.init();
  oled.flipScreenVertically();
  oled.setTextAlignment(TEXT_ALIGN_LEFT);
  oled.setFont(ArialMT_Plain_10);
  if (!iniciarTarjeta("TEST", "mensaje;valor")) {
    mostrar(estadoSD);
    return;
  }
  if (!guardarLinea("Control Torrente;123")) {
    mostrar("Error escritura");
    return;
  }
  // Reabrir y comparar el contenido, para verificar lectura y escritura.
  File lectura = SD.open(nombreArchivo.c_str(), FILE_READ);
  if (!lectura) {
    mostrar("Error lectura");
    return;
  }
  String contenido = lectura.readString();
  lectura.close();
  bool correcto = contenido == "mensaje;valor\nControl Torrente;123\n";
  grabando = false;
  SD.end();
  mostrar(correcto ? "Escritura/lectura OK" : "Contenido incorrecto");
}

void loop() {
  // Esta prueba escribe una sola vez por arranque.
}
