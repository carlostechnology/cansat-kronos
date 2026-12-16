/****************************************************
  KRONOS - ITB Studios | Control Torrente y Lazaro | IES Gonzalo Torrente Ballester
  Practica: avisos de inicio, sensores y GPS con cola de audio.
  Conexion nueva: BUSY del DFPlayer -> GPIO33 (activo en LOW).
  Pistas necesarias: 0002, 0003, 0004, 0005, 0006, 0007, 0026-0029.
  DFPlayer: Heltec por USB, 5V -> VCC, GND -> GND.
  GPIO7 -> 1 kohm -> RX del DFPlayer; TX libre. GPIO2 sin cable.
  SPK1 y SPK2 -> + y - del CO-SP-36. Tarjeta FAT32: /mp3/0002_sensores_listos.mp3.
  Heltec WiFi LoRa 32 V3.2.
  GPS: VCC -> 3V3 (prueba inicial), GND -> GND,
       TX -> GPIO4. RX y PPS libres. Antena conectada.
  Alimentacion de esta placa comercial pendiente de verificar.
  BMP580 y BMI323: SDA/SDI -> GPIO6; SCL/SCK -> GPIO5.
  Ambos VCC y CS -> 3V3; GND -> GND.
  BMP580 SDO -> GND (0x46); BMI323 SA0 -> GND (0x68).
  Interrupciones y fila auxiliar de la IMU libres.
  GPS UART: 38400; monitor USB: 115200 baudios.
  Bibliotecas: Heltec ESP32 Dev-Boards, Adafruit BMP5xx, NiusIMU.
****************************************************/
#include <HardwareSerial.h>
#include <HT_TinyGPS++.h>
#include "HT_SSD1306Wire.h"
#include <Wire.h>
#include <Adafruit_BMP5xx.h>
#include <GY601N1.h>
#include <math.h>

HardwareSerial puertoGPS(1);
TinyGPSPlus gps;
const unsigned long GPS_BAUD = 38400;
unsigned long ultimoByte = 0;
unsigned long ultimaSalida = 0;
bool recibidos = false;
SSD1306Wire oled(0x3C, 400000, SDA_OLED, SCL_OLED,
                 GEOMETRY_128_64, RST_OLED);
TwoWire sensores(1);
Adafruit_BMP5xx bmp;
GY601N1 imu;
bool bmpDisponible = false;
String estadoBMP = "SIN INICIAR";
bool imuDisponible = false;

// Un campo vacio significa que falta una medida valida y reciente.
String numero(bool valido, double valor, int decimales) {
  return valido ? String(valor, decimales) : String("");
}

const uint16_t PISTA_SENSORES_LISTOS = 2;
const int TX_AUDIO = 7;
const int RX_AUDIO = 2;
const uint8_t VOLUMEN = 20;  // Escala de 0 a 30.

// El DFPlayer recibe una trama de diez bytes. El byte de respuesta es 0
// porque en esta practica la Heltec solo envia ordenes.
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

// Cada sensor queda marcado al entregar su primera muestra valida.
bool bmpListo = false;
bool imuLista = false;
bool avisoEnviado = false;


// Cola de frases. BUSY informa de la reproduccion, sin detener el GPS.
const int PIN_BUSY = 33;
const int NIVEL_REPRODUCIENDO = LOW;
const uint8_t CAPACIDAD_COLA = 16;
uint16_t cola[CAPACIDAD_COLA];
uint8_t pendientes = 0;
enum EstadoAudio { LIBRE, ESPERA_INICIO, REPRODUCIENDO, ERROR_AUDIO };
EstadoAudio estadoAudio = LIBRE;
unsigned long instanteAudio = 0;
unsigned long ultimaOcupacion = 0;
unsigned long finAudio = 0;

bool quitarPendiente(uint16_t pista) {
  uint8_t anteriores = pendientes;
  uint8_t destino = 0;
  for (uint8_t i = 0; i < pendientes; ++i) {
    if (cola[i] != pista) cola[destino++] = cola[i];
  }
  pendientes = destino;
  return pendientes < anteriores;
}

void encolar(uint16_t pista) {
  for (uint8_t i = 0; i < pendientes; ++i) {
    if (cola[i] == pista) return;
  }
  if (pendientes >= CAPACIDAD_COLA) {
    Serial.println("# Audio: cola llena, evento descartado");
    return;
  }
  cola[pendientes++] = pista;
  Serial.print("# Audio: pista en cola ");
  Serial.println(pista);
}

void atenderAudio() {
  unsigned long ahora = millis();
  bool ocupado = digitalRead(PIN_BUSY) == NIVEL_REPRODUCIENDO;
  if (estadoAudio == ERROR_AUDIO) return;

  if (estadoAudio == LIBRE) {
    if (!pendientes || ocupado || ahora - finAudio < 400) return;
    uint16_t pista = cola[0];
    for (uint8_t i = 1; i < pendientes; ++i) cola[i - 1] = cola[i];
    --pendientes;
    enviarOrden(0x12, pista);
    Serial.print("# Audio: orden enviada, pista ");
    Serial.println(pista);
    instanteAudio = ahora;
    estadoAudio = ESPERA_INICIO;
  } else if (estadoAudio == ESPERA_INICIO) {
    if (ocupado) {
      estadoAudio = REPRODUCIENDO;
      ultimaOcupacion = ahora;
    } else if (ahora - instanteAudio > 3000) {
      // Sin BUSY no podemos asegurar que la siguiente frase no interrumpa.
      Serial.println("# AUDIO DETENIDO: revisar BUSY, tarjeta y pista. Pulsar RST.");
      estadoAudio = ERROR_AUDIO;
    }
  } else {
    if (ocupado) ultimaOcupacion = ahora;
    if (!ocupado && ahora - ultimaOcupacion >= 200) {
      estadoAudio = LIBRE;
      finAudio = ahora;
    } else if (ahora - instanteAudio > 60000) {
      Serial.println("# AUDIO DETENIDO: BUSY activo mas de 60 s. Revisar y pulsar RST.");
      estadoAudio = ERROR_AUDIO;
    }
  }
}

// Las comprobaciones se hacen una vez por segundo.
// Cinco lecturas fallidas consecutivas evitan avisar por un fallo aislado.
uint8_t fallosBMP = 0, fallosIMU = 0;
uint8_t buenasBMP = 0, buenasIMU = 0;
bool alarmaBMP = false, alarmaIMU = false;
bool gpsTuvoPosicion = false, gpsPerdido = false;
bool esperaGPSAnunciada = false;
uint8_t posicionesBuenas = 0, posicionesMalas = 0;
unsigned long inicioVigilancia = 0;

void actualizarAvisoSensor(bool valido, uint8_t& fallos, uint8_t& buenas,
                           bool& alarma, uint16_t pistaFallo) {
  if (valido) {
    fallos = 0;
    if (buenas < 3) ++buenas;
    if (buenas >= 3) {
      alarma = false;
      quitarPendiente(pistaFallo);
    }
  } else {
    buenas = 0;
    if (fallos < 5) ++fallos;
    if (fallos >= 5 && !alarma) {
      alarma = true;
      encolar(pistaFallo);
    }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BUSY, INPUT_PULLUP);
  Serial2.begin(9600, SERIAL_8N1, RX_AUDIO, TX_AUDIO);
  delay(3000);  // Esperar a que el reproductor reconozca la tarjeta.
  enviarOrden(0x06, VOLUMEN);
  delay(250);
  puertoGPS.setRxBufferSize(2048);
  puertoGPS.begin(GPS_BAUD, SERIAL_8N1, 4, -1);
  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);
  delay(100);
  oled.init();
  oled.flipScreenVertically();
  oled.setTextAlignment(TEXT_ALIGN_LEFT);
  oled.setFont(ArialMT_Plain_10);
  sensores.begin(6, 5, 100000);
  // Diagnostico: comprobar si existe respuesta electrica en el bus.
  Serial.println("# Bus sensores: SDA=6, SCL=5");
  for (uint8_t dir = 1; dir < 127; ++dir) {
    sensores.beginTransmission(dir);
    if (sensores.endTransmission() == 0) {
      Serial.print("# I2C responde en 0x");
      Serial.println(dir, HEX);
    }
  }
  estadoBMP = "NO RESPONDE";
  const uint8_t direccionesBMP[] = {0x46, 0x47};
  for (uint8_t dir : direccionesBMP) {
    sensores.beginTransmission(dir);
    if (sensores.endTransmission() != 0) continue;
    Serial.print("# BMP: intentando 0x");
    Serial.println(dir, HEX);
    if (!bmp.begin(dir, &sensores)) {
      estadoBMP = "FALLO INICIO";
      continue;
    }
    // begin() ya activa la presion y el modo normal en Adafruit BMP5xx.
    bmpDisponible = true;
    estadoBMP = "INICIADO";
    break;
  }
  Serial.println("# BMP: " + estadoBMP);
  imuDisponible = imu.beginI2C(sensores, 0x68);
  if (imuDisponible) {
    bool aOK = imu.setAccelRangeG(4);
    bool gOK = imu.setGyroRangeDps(500);
    imuDisponible = aOK && gOK;
  }
  inicioVigilancia = millis();
  encolar(4);  // Inicio de las comprobaciones.
  Serial.println("t_ms;estado;lat;lon;alt_m;sats;hdop;vel_kmh;T_C;P_hPa;Ax_g;Ay_g;Az_g;Gx_dps;Gy_dps;Gz_dps");
}

void loop() {
  // Atendemos continuamente el GPS. La salida se limita a una vez por segundo.
  while (puertoGPS.available()) {
    gps.encode(puertoGPS.read());
    ultimoByte = millis();
    recibidos = true;
  }
  atenderAudio();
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
  // Lecturas consecutivas del mismo ciclo, con un sello temporal comun.
  bool bmpOK = false;
  if (bmpDisponible) {
    if (!bmp.performReading()) {
      estadoBMP = "FALLO LECTURA";
    } else if (!isfinite(bmp.temperature) || !isfinite(bmp.pressure) || bmp.pressure <= 0) {
      estadoBMP = "DATO INVALIDO";
    } else {
      bmpOK = true;
      estadoBMP = "OK";
    }
  }
  // Version de diagnostico: estos mensajes no son filas de telemetria.
  Serial.println("# BMP: " + estadoBMP);
  if (bmpOK) {
    temp = String(bmp.temperature, 2);
    pres = String(bmp.pressure, 2);  // Adafruit BMP5xx entrega hPa.
  }
  bool imuOK = imuDisponible && imu.update();
  if (imuOK) {
    auto a = imu.accelG();
    auto g = imu.gyroDps();
    ax = numero(isfinite(a.x), a.x, 3); ay = numero(isfinite(a.y), a.y, 3); az = numero(isfinite(a.z), a.z, 3);
    gx = numero(isfinite(g.x), g.x, 2); gy = numero(isfinite(g.y), g.y, 2); gz = numero(isfinite(g.z), g.z, 2);
  }

  imuOK = imuOK && ax.length() && ay.length() && az.length() &&
          gx.length() && gy.length() && gz.length();

  if (bmpOK && !bmpListo) {
    bmpListo = true;
    encolar(5);
  }
  if (imuOK && !imuLista) {
    imuLista = true;
    encolar(6);
  }
  if (bmpOK && imuOK && !avisoEnviado) {
    encolar(PISTA_SENSORES_LISTOS);
    avisoEnviado = true;
  }
  // Evitar que un aviso pendiente de sensor listo suene tras fallar ese sensor.
  if (!bmpOK && quitarPendiente(5)) bmpListo = false;
  if (!imuOK && quitarPendiente(6)) imuLista = false;
  if (!bmpOK || !imuOK) {
    if (quitarPendiente(2)) avisoEnviado = false;
    // Solo se rearma el aviso cancelado antes de reproducirse.
  }
  actualizarAvisoSensor(bmpOK, fallosBMP, buenasBMP, alarmaBMP, 26);
  actualizarAvisoSensor(imuOK, fallosIMU, buenasIMU, alarmaIMU, 27);

  if (posOK) {
    posicionesMalas = 0;
    if (posicionesBuenas < 3) ++posicionesBuenas;
    if (posicionesBuenas >= 3) {
      quitarPendiente(7);
      quitarPendiente(28);
      if (!gpsTuvoPosicion) {
        gpsTuvoPosicion = true;
        encolar(3);
      } else if (gpsPerdido) {
        gpsPerdido = false;
        encolar(29);
      }
    }
  } else {
    posicionesBuenas = 0;
    if (posicionesMalas < 5) ++posicionesMalas;
    if (posicionesMalas >= 5) {
      quitarPendiente(3);
      quitarPendiente(29);
      if (gpsTuvoPosicion && !gpsPerdido) {
        gpsPerdido = true;
        encolar(28);
      }
    }
    if (!gpsTuvoPosicion && !esperaGPSAnunciada &&
        uartOK && ahora - inicioVigilancia >= 10000) {
      encolar(7);
      esperaGPSAnunciada = true;
    }
  }
  if (!uartOK) quitarPendiente(7);

  String estadoArranque = "Sensores listos";
  if (!bmpListo && !imuLista) estadoArranque = "Espera BMP + BMI";
  else if (!bmpListo) estadoArranque = "Espera BMP580";
  else if (!imuLista) estadoArranque = "Espera BMI323";

  // CSV con punto decimal, separador ; y el mismo formato en P02, P03 y P04.
  String fila = String(ahora) + ";" + estado + ";" + lat + ";" + lon + ";" + alt
              + ";" + sats + ";" + hdop + ";" + vel + ";" + temp + ";" + pres
              + ";" + ax + ";" + ay + ";" + az + ";" + gx + ";" + gy + ";" + gz;
  Serial.println(fila);
  oled.clear();
  // Dos paginas alternadas cada tres segundos para conservar legibilidad.
  if ((ahora / 3000) % 2 == 1) {
    oled.drawString(0, 0, "T " + (temp.length() ? temp : "--") + " C");
    oled.drawString(0, 12, "P " + (pres.length() ? pres : "--") + " hPa");
    oled.drawString(0, 24, "A " + ax + " " + ay + " " + az);
    oled.drawString(0, 36, "G " + gx + " " + gy + " " + gz);
    if (estadoAudio == ERROR_AUDIO) {
      oled.drawString(0, 50, "Revisar audio / BUSY");
    } else if (!bmpOK || !imuOK) {
      oled.drawString(0, 50, "Revisar BMP / BMI");
    } else {
      oled.drawString(0, 50, estadoArranque);
    }
  } else {
    oled.drawString(0, 0, estado);
    oled.drawString(0, 12, "Lat " + (lat.length() ? lat : "--"));
    oled.drawString(0, 24, "Lon " + (lon.length() ? lon : "--"));
    oled.drawString(0, 36, "Alt " + (alt.length() ? alt : "--") + " m");
    oled.drawString(0, 50, "Sat " + sats + " HDOP " + hdop);
  }
  oled.display();
}
