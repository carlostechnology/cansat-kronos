/****************************************************
 KRONOS - Simulador del indicador general, con OLED.
 Mismo cableado WS2812 que P01: 5V, GND y DI a GPIO42.
 Bibliotecas: Adafruit NeoPixel y Heltec ESP32 Dev-Boards.
 Mantener Indicador.h junto a este .ino.
 Monitor 115200. Teclas 0..7. No mide sensores ni bateria.
****************************************************/
#include "Indicador.h"
#include "HT_SSD1306Wire.h"
Indicador indicador;
SSD1306Wire oled(0x3C,400000,SDA_OLED,SCL_OLED,GEOMETRY_128_64,RST_OLED);
const char* nombres[]={"ENCENDIDO","PENDIENTE","OK","BATERIA BAJA",
 "ERROR","RECUPERACION","REGISTRO PARADO","VUELO: LED OFF"};
void seleccionar(uint8_t n){
 indicador.fijar(static_cast<Indicador::Estado>(n));
 oled.clear();oled.drawString(0,0,"KRONOS - SIMULACION");
 oled.drawString(0,20,nombres[n]);oled.drawString(0,44,"Monitor: teclas 0..7");oled.display();
 Serial.print("SIMULADO: ");Serial.println(nombres[n]);
}
void setup(){
 Serial.begin(115200);indicador.begin();
 pinMode(Vext,OUTPUT);digitalWrite(Vext,LOW);delay(100);
 oled.init();oled.flipScreenVertically();oled.setTextAlignment(TEXT_ALIGN_LEFT);oled.setFont(ArialMT_Plain_10);
 seleccionar(0);
 Serial.println("0 encendido; 1 pendiente; 2 OK; 3 bateria; 4 error; 5 recuperacion; 6 parado; 7 vuelo");
}
void loop(){
 while(Serial.available()){char c=Serial.read();if(c>='0' && c<='7')seleccionar(c-'0');}
 indicador.actualizar();
}
