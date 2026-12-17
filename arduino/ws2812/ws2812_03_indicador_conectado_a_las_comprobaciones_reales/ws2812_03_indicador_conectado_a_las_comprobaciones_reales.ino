/* KRONOS: indicador de estado general, version de aula.
 WS2812: 5V -> 5V USB, GND comun, DI -> GPIO42, DO libre.
 Prueba directa sin resistencia externa; ver nota electrica del blog.
 Biblioteca adicional Adafruit NeoPixel; conservar Indicador.h.
 a=AULA, p=PREVUELO, v=VUELO (LED apagado), r=RECUPERACION manual.
 s=parar SD; t=sonido. Todos los comandos por USB a 115200.
 NO hay detector de vuelo/aterrizaje ni medida de bateria implementados.
 OK valida solo BMP580, BMI323, SD y comunicacion GPS; en PREVUELO
 exige tambien posicion reciente. No certifica radio, bateria ni audio.
*/
#include "Indicador.h"
Indicador indicador;
// 0 aula, 1 prevuelo, 2 vuelo, 3 recuperacion (seleccion manual).
uint8_t contexto=0;
bool ultimoBMP=false,ultimoIMU=false,ultimaUART=false,ultimaPos=false;
/****************************************************
  KRONOS - Control Torrente y Lazaro | IES Gonzalo Torrente Ballester
  Practica 3: GPS + BMP580 + BMI323, OLED, audio y microSD.
  BMP580: VCC y CS -> 3V3; GND y SDO -> GND;
          SDI -> GPIO6; SCK -> GPIO5; INT libre.
  BMI323 GY-601N1: VCC y CS -> 3V3; GND y SA0 -> GND;
                  SDA -> GPIO6; SCL -> GPIO5; INT1/INT2 libres.
  BMP580 en 0x46 o 0x47; BMI323 en 0x68.
  BMI323 configurado a +/-4 g y +/-500 grados/s.
  Registro aproximado de 1 fila/s, incluso sin posicion GPS.
  La grabacion de IMU a 1 Hz sirve para la practica; puede omitir
  impactos o giros breves. No es un registro de alta frecuencia.
  Tarjeta de datos: 3V -> 3V3; GND -> GND; CLK -> GPIO38;
  SO -> GPIO39; SI -> GPIO40; CS -> GPIO41. DET/SDIO libres.
  Mantener PRG pulsado 1,5 segundos para detener el registro.
  Alternativa: enviar s en el monitor a 115200.
  Archivos nuevos DATOS0001.csv, DATOS0002.csv, etc.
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
  Bibliotecas: Heltec ESP32 Dev-Boards, Adafruit BMP5xx y NiusIMU.
  SD, SPI y Wire incluidas con el nucleo ESP32.
****************************************************/
#include <Wire.h>
#include <Adafruit_BMP5xx.h>
#include <GY601N1.h>
#include <math.h>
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

// Bus I2C externo para ambos sensores; OLED en su bus interno.
TwoWire sensores(1);
Adafruit_BMP5xx bmp;
GY601N1 imu;
bool bmpDisponible = false;
bool imuDisponible = false;
String estadoBMP = "SIN INICIAR";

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

void actualizarEstadoGeneral() {
  // En vuelo se apaga solo el indicador. Sensores, audio y SD siguen.
  if(contexto==2) {indicador.fijar(Indicador::APAGADO);return;}
  bool falloSD=!grabando && estadoSD!="SD detenida";
  if(!ultimoBMP || !ultimoIMU || falloSD || !ultimaUART)
    indicador.fijar(Indicador::ERROR);
  else if(contexto==3) indicador.fijar(Indicador::RECUPERACION);
  else if(!grabando) indicador.fijar(Indicador::PARADO);
  else if(contexto==1 && !ultimaPos) indicador.fijar(Indicador::PENDIENTE);
  else indicador.fijar(Indicador::OK);
}

void setup() {
  Serial.begin(115200);
  indicador.begin();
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

  Serial.println(imuDisponible ? "# BMI323 iniciado" : "# BMI323 fallo inicio");
  inicioVigilancia = millis();
  Serial.println("# Escribe t para repetir la prueba de sonido.");
  iniciarTarjeta("DATOS", "t_ms;estado;lat;lon;alt_m;sats;hdop;vel_kmh;T_C;P_hPa;Ax_g;Ay_g;Az_g;Gx_dps;Gy_dps;Gz_dps");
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
    if (tecla == 'a' || tecla == 'A') contexto=0;
    if (tecla == 'p' || tecla == 'P') contexto=1;
    if (tecla == 'v' || tecla == 'V') contexto=2;
    if (tecla == 'r' || tecla == 'R') contexto=3;
    actualizarEstadoGeneral();
  }
  atenderParadaSD();
  atenderAudio();
  indicador.actualizar();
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


  // Descartar el conjunto de seis ejes si algun valor es invalido.
  if (!imuOK) {
    ax = ""; ay = ""; az = "";
    gx = ""; gy = ""; gz = "";
  }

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
  ultimoBMP=bmpOK;ultimoIMU=imuOK;ultimaUART=uartOK;ultimaPos=posOK;
  actualizarEstadoGeneral();
  // Diagnostico textual: el LED resume, el monitor permite investigar.
  Serial.print("# Contexto: ");Serial.print(contexto);
  Serial.print(" BMP:");Serial.print(bmpOK);Serial.print(" IMU:");Serial.print(imuOK);
  Serial.print(" UART:");Serial.print(uartOK);Serial.print(" POS:");Serial.println(posOK);
  oled.clear();
  // Dos paginas alternan cada tres segundos. La ultima linea muestra la SD.
  if ((ahora / 3000) % 2 == 0) {
    oled.drawString(0, 0, estado);
    oled.drawString(0, 12, "Lat " + (lat.length() ? lat : "--"));
    oled.drawString(0, 24, "Lon " + (lon.length() ? lon : "--"));
    oled.drawString(0, 36, String(contexto==0?"AULA ":contexto==1?"PREVUELO ":contexto==2?"VUELO ":"RECUP ") + "Sat " + sats);
  } else {
    oled.drawString(0, 0, "T " + (temp.length() ? temp : "--") + " C");
    oled.drawString(0, 12, "P " + (pres.length() ? pres : "--") + " hPa");
    if (imuOK) {
      oled.drawString(0, 24, "A " + ax + " " + ay + " " + az);
      oled.drawString(0, 36, "G " + gx + " " + gy + " " + gz);
    } else {
      oled.drawString(0, 24, "BMI323 sin lectura");
    }
  }
  oled.drawString(0, 50, estadoSD + " " + String(filasGuardadas));
  oled.display();
}
