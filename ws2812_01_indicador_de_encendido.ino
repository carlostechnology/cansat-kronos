/****************************************************
 KRONOS - Indicador de encendido. TORREX SPACE.
 Heltec WiFi LoRa 32 V3.2 alimentada por USB.
 Breakout WS2812: 5V -> 5V; GND -> GND; DI -> GPIO42;
 DO libre. Prueba corta del montaje directo de aula.
 No se exige resistencia externa en esta practica.
 La conexion directa de datos 3.3V a un LED a 5V debe comprobarse
 con la unidad concreta; consultar nota de niveles en el blog.
 Biblioteca: Adafruit NeoPixel. Monitor: 115200.
****************************************************/
#include <Adafruit_NeoPixel.h>
Adafruit_NeoPixel led(1,42,NEO_GRB+NEO_KHZ800);
void setup(){
 Serial.begin(115200);
 led.begin();led.setBrightness(255);
 // Azul tenue: confirma que setup ha llegado hasta aqui.
 led.setPixelColor(0,led.Color(0,0,16));led.show();
 Serial.println("KRONOS: programa iniciado; indicador azul");
}
void loop(){}
