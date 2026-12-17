#pragma once
#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
// Indicador general. No mide bateria ni detecta aterrizajes.
class Indicador {
 public:
 enum Estado { ENCENDIDO, PENDIENTE, OK, BATERIA, ERROR, RECUPERACION, PARADO, APAGADO };
 void begin() {led.begin();led.setBrightness(255);mostrar(0,0,16);}
 void fijar(Estado nuevo) {if(nuevo!=estado){estado=nuevo;inicio=millis();}}
 void actualizar() {
   uint32_t ahora=millis();
   if((uint32_t)(ahora-ultima)<20) return;
   ultima=ahora;
   uint32_t t=ahora-inicio;
   uint8_t r=0,g=0,b=0;
   switch(estado) {
    case ENCENDIDO:b=16;break;
    case PENDIENTE:if(t%1600<800){r=16;g=12;}break;
    case OK:g=16;break;
    case BATERIA:if(t%2500<180){r=24;g=7;}break;
    case ERROR:if(t%1800<160 || (t%1800>=360 && t%1800<520))r=32;break;
    case RECUPERACION:if(t%3000<150){r=24;g=24;b=24;}break;
    case PARADO:r=5;g=5;b=5;break;
    case APAGADO:break;
   }
   mostrar(r,g,b);
 }
 private:
 Adafruit_NeoPixel led{1,42,NEO_GRB+NEO_KHZ800};
 Estado estado=ENCENDIDO;
 uint32_t inicio=0,ultima=0,colorAnterior=0xFFFFFFFF;
 void mostrar(uint8_t r,uint8_t g,uint8_t b){
   uint32_t color=led.Color(r,g,b);
   if(color!=colorAnterior){led.setPixelColor(0,color);led.show();colorAnterior=color;}
 }
};
