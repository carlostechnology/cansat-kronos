/****************************************************
  KRONOS - Control Torrente y Lazaro | IES Gonzalo Torrente Ballester
  Practica: GPS, OLED, audio y registro en microSD Adafruit 4682.
  Tarjeta de datos: 3V -> 3V3; GND -> GND; CLK -> GPIO38;
  SO -> GPIO39; SI -> GPIO40; CS -> GPIO41. DET/SDIO libres.
  Mantener PRG pulsado 1,5 segundos para detener el registro.
  Alternativa: enviar s en el monitor a 115200.
  Archivos nuevos VUELO0001.csv, VUELO0002.csv, etc.
  DFPlayer VCC -> 5V (Heltec por USB); GND -> GND.
  GPIO7 -> resistencia de 1 kohm -> RX del DFPlayer.
  BUSY del DFPlayer -> GPIO33 (LOW durante reproduccion).
  TX del DFPlayer libre; GPIO2 reservado para RX UART2, sin cable.
  Altavoz CO-SP-36 entre SPK1 (+) y SPK2 (-).
  MicroSD FAT32 /mp3: pistas 0001, 0003, 0007, 0028, 0029.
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


// Cola de frases. BUSY informa de la reproduccion, sin detener el GPS.
const int PIN_BUSY = 33;
const int NIVEL_REPRODUCIENDO = LOW;
const uint8_t CAPACIDAD_COLA = 16;
uint16_t cola[CAPACIDAD_COLA];
uint16_t ultimaPista = 0;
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
    if (!pendientes) {
      ultimaOcupacion = ahora;
      return;
    }
    if (ocupado) {
      if (ahora - ultimaOcupacion > 60000) {
        Serial.println("# AUDIO: BUSY atascado. Revisar cable y pulsar RST.");
        estadoAudio = ERROR_AUDIO;
      }
      return;
    }
    ultimaOcupacion = ahora;
    if (ahora - finAudio < 400) return;
    uint16_t pista = cola[0];
    for (uint8_t i = 1; i < pendientes; ++i) cola[i - 1] = cola[i];
    --pendientes;
    ultimaPista = pista;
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


// Confirmamos adquisicion durante 3 ciclos y perdida durante 5 ciclos.
bool gpsTuvoPosicion = false;
bool gpsPerdido = false;
bool esperaGPSAnunciada = false;
uint8_t posicionesBuenas = 0;
uint8_t posicionesMalas = 0;
unsigned long inicioVigilancia = 0;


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

unsigned long inicioPulsacion = 0;
bool pulsando = false;

void atenderParadaSD() {
  if (digitalRead(0) == LOW) {
    if (!pulsando) {
      pulsando = true;
      inicioPulsacion = millis();
    } else if (millis() - inicioPulsacion >= 1500) {
      detenerRegistro();
    }
  } else {
    pulsando = false;
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(0, INPUT_PULLUP);
  pinMode(PIN_BUSY, INPUT_PULLUP);
  Serial2.begin(9600, SERIAL_8N1, RX_AUDIO, TX_AUDIO);
  puertoGPS.setRxBufferSize(2048);
  puertoGPS.begin(GPS_BAUD, SERIAL_8N1, 4, 47);
  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);
  delay(100);
  oled.init();
  oled.flipScreenVertically();
  oled.setTextAlignment(TEXT_ALIGN_LEFT);
  oled.setFont(ArialMT_Plain_10);
  delay(3000);  // Tiempo de arranque del DFPlayer.
  enviarOrden(0x06, VOLUMEN);
  delay(250);
  encolar(1);  // Prueba de sonido incluso sin posicion GPS.
  inicioVigilancia = millis();
  Serial.println("# Escribe t para repetir la prueba de sonido.");
  iniciarTarjeta("VUELO", "t_ms;estado;lat;lon;alt_m;sats;hdop;vel_kmh;T_C;P_hPa;Ax_g;Ay_g;Az_g;Gx_dps;Gy_dps;Gz_dps");
  Serial.println("t_ms;estado;lat;lon;alt_m;sats;hdop;vel_kmh;T_C;P_hPa;Ax_g;Ay_g;Az_g;Gx_dps;Gy_dps;Gz_dps");
}

void loop() {
  // Atendemos continuamente el GPS. La salida se limita a una vez por segundo.
  while (puertoGPS.available()) {
    gps.encode(puertoGPS.read());
    ultimoByte = millis();
    recibidos = true;
  }
  while (Serial.available()) {
    char tecla = Serial.read();
    if (tecla == 't' || tecla == 'T') encolar(1);
    if (tecla == 's' || tecla == 'S') detenerRegistro();
  }
  atenderParadaSD();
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


  // CSV con punto decimal, separador ; y el mismo formato en P02, P03 y P04.
  String fila = String(ahora) + ";" + estado + ";" + lat + ";" + lon + ";" + alt
              + ";" + sats + ";" + hdop + ";" + vel + ";" + temp + ";" + pres
              + ";" + ax + ";" + ay + ";" + az + ";" + gx + ";" + gy + ";" + gz;
  Serial.println(fila);
  if (grabando) {
    if (guardarLinea(fila)) {
      ++filasGuardadas;
    } else {
      grabando = false;
      estadoSD = "SD error escritura";
      Serial.println("# ERROR SD: registro detenido.");
    }
  }
  oled.clear();
    oled.drawString(0, 0, estado);
    oled.drawString(0, 12, "Lat " + (lat.length() ? lat : "--"));
    oled.drawString(0, 24, "Lon " + (lon.length() ? lon : "--"));
    oled.drawString(0, 36, "Alt " + (alt.length() ? alt : "--") + " m");
    if ((ahora / 3000) % 2 == 0) {
      oled.drawString(0, 50, estadoSD + " " + String(filasGuardadas));
    } else if (estadoAudio == ERROR_AUDIO) {
      oled.drawString(0, 50, "Audio: revisar BUSY");
    } else {
      oled.drawString(0, 50, "Sat " + sats + " HDOP " + hdop);
    }
  oled.display();
}
