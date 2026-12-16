/****************************************************
  KRONOS - Control Torrente y Lazaro | IES Gonzalo Torrente Ballester
  Practica 3: GPS en OLED y monitor serie
  Heltec WiFi LoRa 32 V3.2.
  GPS: VCC -> 3V3 (prueba inicial), GND -> GND,
       TX -> GPIO4. RX -> GPIO47. PPS libre. Antena conectada.
  Alimentacion de esta placa comercial pendiente de verificar.
  GPS UART: 38400; monitor USB: 115200 baudios.
  Bibliotecas: Heltec ESP32 Dev-Boards.
****************************************************/
#include <HardwareSerial.h>
#include <HT_TinyGPS++.h>
#include "HT_SSD1306Wire.h"

HardwareSerial puertoGPS(1);
TinyGPSPlus gps;
const unsigned long GPS_BAUD = 38400;
unsigned long ultimoByte = 0;
unsigned long ultimaSalida = 0;
bool recibidos = false;
SSD1306Wire oled(0x3C, 400000, SDA_OLED, SCL_OLED,
                 GEOMETRY_128_64, RST_OLED);

// isValid() recuerda si hubo un dato valido alguna vez.
// age() permite limitar su antiguedad a tres segundos.
// Un campo vacio significa que falta una medida valida y reciente.
String numero(bool valido, double valor, int decimales) {
  return valido ? String(valor, decimales) : String("");
}

void setup() {
  Serial.begin(115200);
  puertoGPS.setRxBufferSize(2048);
  puertoGPS.begin(GPS_BAUD, SERIAL_8N1, 4, 47);
  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);
  delay(100);
  oled.init();
  oled.flipScreenVertically();
  oled.setTextAlignment(TEXT_ALIGN_LEFT);
  oled.setFont(ArialMT_Plain_10);
  Serial.println("t_ms;estado;lat;lon;alt_m;sats;hdop;vel_kmh;T_C;P_hPa;Ax_g;Ay_g;Az_g;Gx_dps;Gy_dps;Gz_dps");
}

void loop() {
  // Atendemos continuamente el GPS. La salida se limita a una vez por segundo.
  while (puertoGPS.available()) {
    gps.encode(puertoGPS.read());
    ultimoByte = millis();
    recibidos = true;
  }
  unsigned long ahora = millis();
  if (ahora - ultimaSalida < 1000) return;
  ultimaSalida = ahora;

  bool uartOK = recibidos && ahora - ultimoByte < 3000;
  bool posOK = uartOK && gps.location.isValid() && gps.location.age() < 3000;
  bool altOK = posOK && gps.altitude.isValid() && gps.altitude.age() < 3000;
  bool satOK = uartOK && gps.satellites.isValid() && gps.satellites.age() < 3000;
  bool hdopOK = uartOK && gps.hdop.isValid() && gps.hdop.age() < 3000;
  bool velOK = posOK && gps.speed.isValid() && gps.speed.age() < 3000;

  String estado = !uartOK ? "SIN_UART" : posOK ? "POS_RECIENTE" : "SIN_POSICION";
  String lat = numero(posOK, gps.location.lat(), 6);
  String lon = numero(posOK, gps.location.lng(), 6);
  String alt = numero(altOK, gps.altitude.meters(), 2);
  String sats = numero(satOK, gps.satellites.value(), 0);
  String hdop = numero(hdopOK, gps.hdop.hdop(), 2);
  String vel = numero(velOK, gps.speed.kmph(), 2);
  String temp = "", pres = "", ax = "", ay = "", az = "", gx = "", gy = "", gz = "";

  // CSV con punto decimal, separador ; y el mismo formato en P02, P03 y P04.
  String fila = String(ahora) + ";" + estado + ";" + lat + ";" + lon + ";" + alt
              + ";" + sats + ";" + hdop + ";" + vel + ";" + temp + ";" + pres
              + ";" + ax + ";" + ay + ";" + az + ";" + gx + ";" + gy + ";" + gz;
  Serial.println(fila);
  oled.clear();
    oled.drawString(0, 0, estado);
    oled.drawString(0, 12, "Lat " + (lat.length() ? lat : "--"));
    oled.drawString(0, 24, "Lon " + (lon.length() ? lon : "--"));
    oled.drawString(0, 36, "Alt " + (alt.length() ? alt : "--") + " m");
    oled.drawString(0, 50, "Sat " + sats + " HDOP " + hdop);
  oled.display();
}
