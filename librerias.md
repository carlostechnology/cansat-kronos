# KRONOS · Librerías y entorno de aula

Instala el soporte de placa siguiendo la [guía de Heltec](https://wiki.heltec.org/docs/devices/open-source-hardware/esp32-series/esp32-quick-start). Selecciona la definición que corresponda a WiFi LoRa 32 V3/V3.2 y no elijas una placa V2. Registra las versiones del núcleo, biblioteca y editor con las que compruebes cada práctica: este paquete no declara una matriz de versiones ensayada en la placa.

| Instalación / referencia | Encabezado | Uso en el proyecto |
| --- | --- | --- |
| [Heltec ESP32 Dev-Boards](https://github.com/HelTecAutomation/Heltec_ESP32) | HT_SSD1306Wire.h, HT_TinyGPS++.h | OLED integrada y decodificación NMEA. Mantén los encabezados que usa el sketch. |
| [Adafruit BMP5xx](https://github.com/adafruit/Adafruit_BMP5xx) | Adafruit_BMP5xx.h | BMP580 y ejemplos combinados. Instala Adafruit BusIO y Adafruit Unified Sensor si el IDE no los instala al resolver dependencias. El BMP580 no usa la librería BMP280. |
| [NiusIMU](https://github.com/dunknowcoding/ArduinoNRF-IMU) | GY601N1.h | Ejemplos con BMI323 que importan la biblioteca. Los ejercicios iniciales de la IMU acceden a registros usando Wire. Verifica qué chip lleva tu GY-601N1. |
| [Adafruit NeoPixel](https://github.com/adafruit/Adafruit_NeoPixel) | Adafruit_NeoPixel.h | WS2812. |
| Núcleo ESP32 y cabeceras estándar | Arduino.h, HardwareSerial.h, Wire.h, SPI.h, SD.h, math.h | Serie, I²C, SPI, microSD y cálculo. |
| Copia incluida en la carpeta de la práctica | Indicador.h | Módulo WS2812. No se instala por separado. |

Los ejemplos de audio transmiten comandos al DFPlayer directamente. Antes de probar el audio, prepara una microSD de acuerdo con el tutorial de la práctica. El material público de esta edición no incluye las voces originales del alumnado. No confundir la microSD de datos del CanSat con la del DFPlayer.

## Diagnóstico rápido
- **Archivo .h no encontrado:** instala la biblioteca que contiene ese encabezado o extrae el ZIP completo si es un archivo auxiliar.
- **No aparece el GNSS:** empieza por la lectura NMEA y verifica el cruce TX/RX y la velocidad del módulo; después prueba la decodificación.
- **No aparecen sensores I²C:** verifica alimentación, masa y los GPIO del tutorial. Escanea el bus externo antes de combinarlo con la OLED.
- **Falla microSD:** comprueba el cableado SPI y CS de esa práctica; prueba primero crear, escribir y volver a abrir un archivo.
