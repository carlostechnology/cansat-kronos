/*
  Proyecto KRONOS | IES Gonzalo Torrente Ballester, Santa Marta de Tormes
  ITB Studios - Frecuencia Torrente | Control Torrente y Lazaro
  Heltec WiFi LoRa 32 V3.2 alimentada por USB.
  DFPlayer VCC -> 5V; GND -> GND.
  GPIO7 -> resistencia 1 kohm -> RX del DFPlayer. TX del DFPlayer libre.
  Altavoz CO-SP-36: (+) -> SPK1; (-) -> SPK2.
  GPIO2 reservado como RX de UART2, sin cable.
  microSD FAT32, archivos en /mp3 con prefijo de cuatro cifras.
  USB: 115200 baudios. DFPlayer: 9600 baudios.
*/
#include <Arduino.h>

const int TX_AUDIO = 7;
const int RX_AUDIO = 2;
const uint8_t VOLUMEN = 20;  // De 0 a 30; reducir si el sonido distorsiona.
const uint16_t PISTA_PRUEBA = 1;

// Trama UART del DFPlayer. Se envia una orden sin solicitar respuesta.
void enviarOrden(uint8_t orden, uint16_t parametro) {
  uint8_t trama[] = {0x7E, 0xFF, 0x06, orden, 0x00,
                    highByte(parametro), lowByte(parametro), 0, 0, 0xEF};
  uint16_t suma = 0;
  for (int i = 1; i <= 6; ++i) suma += trama[i];
  uint16_t comprobacion = 0 - suma;
  trama[7] = highByte(comprobacion);
  trama[8] = lowByte(comprobacion);
  Serial2.write(trama, sizeof(trama));
}

#include "HT_SSD1306Wire.h"

SSD1306Wire pantalla(0x3C, 400000, SDA_OLED, SCL_OLED,
                    GEOMETRY_128_64, RST_OLED);
String entrada;
bool entradaDemasiadoLarga = false;

void mostrar(const String& mensaje) {
  pantalla.clear();
  pantalla.drawString(0, 0, "KRONOS - ITB Studios");
  pantalla.drawString(0, 16, "Control Torrente");
  pantalla.drawString(0, 32, mensaje);
  pantalla.drawString(0, 48, "Monitor: pistas 1 a 50");
  pantalla.display();
}

void procesarEntrada() {
  bool valida = !entradaDemasiadoLarga && entrada.length() > 0;
  for (unsigned int i = 0; i < entrada.length(); ++i) {
    if (entrada[i] < '0' || entrada[i] > '9') valida = false;
  }
  int pista = entrada.toInt();
  if (!valida || pista < 1 || pista > 50) {
    Serial.println("Introduce un numero entero entre 1 y 50.");
    mostrar("Numero no valido");
  } else {
    enviarOrden(0x12, pista);
    Serial.print("Orden enviada para la pista ");
    Serial.println(pista);
    mostrar("Orden enviada: " + String(pista));
  }
  entrada = "";
  entradaDemasiadoLarga = false;
}

void setup() {
  Serial.begin(115200);
  Serial2.begin(9600, SERIAL_8N1, RX_AUDIO, TX_AUDIO);
  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);  // Alimentacion de la OLED.
  delay(100);
  pantalla.init();
  pantalla.flipScreenVertically();
  pantalla.setTextAlignment(TEXT_ALIGN_LEFT);
  pantalla.setFont(ArialMT_Plain_10);
  mostrar("Preparando audio...");
  delay(3000);
  enviarOrden(0x06, VOLUMEN);
  delay(250);
  mostrar("Elige una pista");
  Serial.println("Monitor a 115200, terminacion Nueva linea.");
  Serial.println("Escribe un numero de 1 a 50 y pulsa Enviar.");
}

void loop() {
  // Acumulamos caracteres hasta recibir Enter, sin esperar con parseInt().
  while (Serial.available()) {
    char tecla = Serial.read();
    if (tecla == '\n' || tecla == '\r') {
      if (entrada.length() || entradaDemasiadoLarga) procesarEntrada();
    } else if (entrada.length() < 4) {
      entrada += tecla;
    } else {
      entradaDemasiadoLarga = true;
    }
  }
}
