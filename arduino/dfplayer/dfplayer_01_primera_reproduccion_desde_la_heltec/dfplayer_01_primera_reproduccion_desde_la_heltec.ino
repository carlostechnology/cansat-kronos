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

void reproducirPrueba() {
  enviarOrden(0x12, PISTA_PRUEBA);  // /mp3/0001_prueba_sonido.mp3
  Serial.println("Orden enviada para la pista 001.");
}

void setup() {
  Serial.begin(115200);
  Serial2.begin(9600, SERIAL_8N1, RX_AUDIO, TX_AUDIO);
  delay(3000);  // Esperar a que el DFPlayer reconozca la tarjeta.
  enviarOrden(0x06, VOLUMEN);
  delay(250);
  reproducirPrueba();
  Serial.println("Escribe r y pulsa Enviar para repetir.");
}

void loop() {
  if (Serial.available()) {
    char tecla = Serial.read();
    if (tecla == 'r' || tecla == 'R') reproducirPrueba();
  }
}
