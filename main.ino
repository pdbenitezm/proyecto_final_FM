/*
  ===== Inclusión de librerías =====
*/
#include "AudioTools.h"  // https://github.com/pschatzmann/arduino-audio-tools/ (externo al Arduino IDE)
#include <TFT_eSPI.h>    // TFT_eSPI
#include <SPI.h>
#include <ESP32Encoder.h>  // ESP32Encoder
#include <Wire.h>
#include <Adafruit_Si4713.h>    // Adafruit SI4713
#include "ESP_I2S.h"            // https://github.com/pschatzmann/ESP32-A2DP (externo al Arduino IDE)
#include "BluetoothA2DPSink.h"  // https://github.com/pschatzmann/ESP32-A2DP
/*
  ===== Definición de pines SI4713 =====
*/
#define RESETPIN 4
#define CSPIN 0
#define SCLPIN 2
#define SDAPIN 15
int FMSTATION = 8750;  // Frecuencia predeterminada
Adafruit_Si4713 radio = Adafruit_Si4713(CSPIN);
/*
  ===== Definición de pines DAC UDA1334A =====
*/
const uint8_t WSELPIN = 18;  // Audio data left and right clock (WSEL)
const uint8_t DINPIN = 5;    // ESP32 audio data output (to speakers) (DIN)
const uint8_t BCLKPIN = 19;  // Audio data bit clock (BCLK)
I2SClass i2s;
BluetoothA2DPSink a2dp_sink(i2s);
/*
  ===== Definición de pines Encoder KY-040 =====
*/
#define CLKPIN 32
#define DTPIN 33
#define SWPIN 13
ESP32Encoder encoder;
bool btnPrev = HIGH;
unsigned long btnT = 0;
/*
  ===== Dfinición de pines Display ILI9341_V2 =====
*/
#define TFT_CS 25
#define TFT_DC 26
#define TFT_RST 27
#define TFT_MOSI 14
#define TFT_SCLK 12
#define TFT_WIDTH 240
#define TFT_HEIGHT 320
TFT_eSPI tft = TFT_eSPI();
TFT_eSprite vumeterSpriteL = TFT_eSprite(&tft);
TFT_eSprite vumeterSpriteR = TFT_eSprite(&tft);
/*
  ===== Parámetros del VUmetro =====
*/
#define VU_X_L 20     // Posición(L) X en la pantalla
#define VU_Y_L 70     // Posición(L) Y en la pantalla
#define VU_X_R 20     // Posición(R) X en la pantalla
#define VU_Y_R 95     // Posición(R) Y en la pantalla
#define VU_WIDTH 200  // Ancho de la barra
#define VU_HEIGHT 20  // Altura máxima de la barra
/*
  ===== Colores (TFT_eSPI usa nombres de color predefinidos) =====
*/
#define VU_COLOR_BAR TFT_GREEN
#define VU_COLOR_PEAK TFT_BLACK
#define VU_COLOR_BG TFT_WHITE
#define VU_COLOR_OUTLINE TFT_DARKGREY
/*
  ===== Variables auxiliares =====
*/
#define THRESHOLD 20  // Ruido máximo aceptable (autoscan)
int radio_on = 1;
int menorRuido, mejorFrecuencia;
float smoothL = 0, smoothR = 0;    // Variables suavizado
int peakL = 0, peakR = 0;          // Variables de pico
unsigned long lastPeakUpdate = 0;  // Variables de pico
int x_frec = 20;                   // Posicion X en la pantalla para desplegar el texto de frecuencia
int y_frec = 30;                   // Posicion X en la pantalla para desplegar el texto de frecuencia
static char buffer_fm[10];
static char FMSTATION_STR[10];  // buffer global
const char *FMSTATION_C = FMSTATION_STR;
/*
  ===== Conversion de colores =====
  NO CAMBIAR LOS COLORES, el driver del display interpreta de otra manera los colores
*/
uint16_t obtenerColor(const char *nombreColor) {
  if (!nombreColor)
    return TFT_WHITE;  // devuelve negro en caso de no coinidir ningun "if"
  if (strcmp(nombreColor, "BLACK") == 0)
    return TFT_WHITE;
  if (strcmp(nombreColor, "WHITE") == 0)
    return TFT_BLACK;
  if (strcmp(nombreColor, "RED") == 0)
    return TFT_CYAN;
  if (strcmp(nombreColor, "GREEN") == 0)
    return TFT_MAGENTA;
  if (strcmp(nombreColor, "BLUE") == 0)
    return TFT_YELLOW;
  if (strcmp(nombreColor, "CYAN") == 0)
    return TFT_RED;
  if (strcmp(nombreColor, "MAGENTA") == 0)
    return TFT_GREEN;
  if (strcmp(nombreColor, "YELLOW") == 0)
    return TFT_BLUE;
  if (strcmp(nombreColor, "ORANGE") == 0)
    return TFT_ORANGE;
  return TFT_WHITE;  // color por defecto
}
/*
  =====Función para configurar los parámetros del LCD=====
*/
void configurarLCD(int tamano_texto, int rotacion_texto, const char *color_texto,
                   const char *color_fondo, int pos_x, int pos_y, int txt_refresh, int txt_reset) {

  // Valores predeterminados (lógica centralizada en un solo lugar)
  if (tamano_texto == -1) tamano_texto = 1;
  if (rotacion_texto == -1) rotacion_texto = 1;
  if (!color_texto) color_texto = "BLACK";
  if (!color_fondo) color_fondo = "WHITE";
  if (pos_x == -1) pos_x = 0;
  if (pos_y == -1) pos_y = 0;
  if (txt_refresh == 1) {
  }
  if (txt_reset == 1) tft.fillScreen(TFT_WHITE);
  tft.setRotation(rotacion_texto);
  tft.setTextSize(tamano_texto);
  tft.setTextColor(obtenerColor(color_texto));
  tft.setCursor(pos_x, pos_y);
}
/*
  =====Función para imprimir texto (const char*) en el LCD=====
*/
void imprimirTexto(const char *texto,
                   int tamano_texto = -1, int rotacion_texto = -1,
                   const char *color_texto = nullptr, const char *color_fondo = nullptr,
                   int pos_x = -1, int pos_y = -1, int txt_refresh = -1, int txt_reset = -1) {

  configurarLCD(tamano_texto, rotacion_texto, color_texto, color_fondo, pos_x, pos_y, txt_refresh, txt_reset);
  if (txt_refresh == 1) {
    tft.setTextColor(obtenerColor(color_texto), obtenerColor(color_fondo), false);
  }
  tft.print(texto);
}
/*
  ===== Imprime los contornos del menu principal =====
*/
void imprimirMenuPrincipal() {
  // ==== Pantalla 320x240 ====
  // Rectángulo 1: título/estado arriba
  tft.drawRoundRect(1, 1, 318, 60, 3, TFT_YELLOW);
  // RECTÁNGULO 1: Encabezado
  imprimirTexto("Transmisor FM CJMCU-4713",
                2, 1, "WHITE", "BLACK",
                15, 5);  // Centrando manualmente aprox.
  imprimirTexto("FREC:",
                2, 1, "YELLOW", "BLACK",
                x_frec, y_frec, -1);
  // Rectángulo 2: debajo del título
  tft.drawRoundRect(1, 63, 318, 60, 3, TFT_YELLOW);
  imprimirTexto("L", 2, 1, "WHITE", "BLACK", 6, 70, -1);
  imprimirTexto("R", 2, 1, "WHITE", "BLACK", 6, 95, -1);
  // Rectángulo 3 y 4: mitad izquierda y derecha, en el centro
  tft.drawRoundRect(1, 125, 158, 40, 3, TFT_YELLOW);
  tft.drawRoundRect(161, 125, 158, 40, 3, TFT_YELLOW);
  // Rectángulos 5–8: fila de botones/estados abajo
  tft.drawRoundRect(1, 170, 78, 30, 3, TFT_YELLOW);
  tft.drawRoundRect(81, 170, 78, 30, 3, TFT_YELLOW);
  tft.drawRoundRect(161, 170, 78, 30, 3, TFT_YELLOW);
  tft.drawRoundRect(241, 170, 78, 30, 3, TFT_YELLOW);
  // Líneas divisorias RDS y PCM (ajustadas a la nueva altura)
  tft.drawLine(230, 63, 230, 123, TFT_YELLOW);
  tft.drawLine(230, 93, 319, 93, TFT_YELLOW);
}
void estadoTransmision() {
  // Estado transmisión (ON-AIR / OFF)
  if (radio_on == 1) {
    imprimirTexto(" ON-AIR ",
                  2, 1, "WHITE", "RED",
                  x_frec + 200, y_frec, 1);
  } else {
    imprimirTexto(" OFF-AIR ",
                  2, 1, "WHITE", "BLACK",
                  x_frec + 200, y_frec, 1);
  }
}
/*
  =====Callback de audio para entrada de datos=====
*/
void audio_callback(const uint8_t *data, uint32_t len) {
  int16_t *samples_data = (int16_t *)data;
  int frames = len / 4;  // 4 bytes per stereo frame (16 bits left + 16 bits right)
  int32_t sumL = 0;
  int32_t sumR = 0;
  for (int i = 0; i < frames; i++) {
    int16_t left = samples_data[i * 2];       // even indexes = left
    int16_t right = samples_data[i * 2 + 1];  // odd indexes = right
    sumL += abs(left);
    sumR += abs(right);
  }
  int avgL = sumL / frames;
  int avgR = sumR / frames;
  actualizarVU(avgL, avgR);
}
void actualizarVU(int volumenL, int volumenR) {
  // Escala
  volumenL *= 0.3;
  volumenR *= 0.3;
  volumenL = constrain(volumenL, 0, VU_WIDTH);
  volumenR = constrain(volumenR, 0, VU_WIDTH);

  // === Suavizado exponencial ===
  float alpha = 0.20;  // cuanto más grande, más rápido responde
  smoothL = alpha * volumenL + (1 - alpha) * smoothL;
  smoothR = alpha * volumenR + (1 - alpha) * smoothR;

  // === Actualizar picos ===
  if ((int)smoothL > peakL) peakL = (int)smoothL;
  if ((int)smoothR > peakR) peakR = (int)smoothR;

  // Caída de picos cada cierto tiempo
  if (millis() - lastPeakUpdate > 20) {
    if (peakL > 0) peakL -= 1;
    if (peakR > 0) peakR -= 1;
    lastPeakUpdate = millis();
  }

  // --- Selección de color dinámico según nivel ---
  uint16_t barColorL = TFT_MAGENTA;
  if (smoothL >= 190) barColorL = TFT_CYAN;
  else if (smoothL >= 160) barColorL = TFT_BLUE;

  uint16_t barColorR = TFT_MAGENTA;
  if (smoothR >= 190) barColorR = TFT_CYAN;
  else if (smoothR >= 160) barColorR = TFT_BLUE;

  // === Dibujado ===
  vumeterSpriteL.fillSprite(VU_COLOR_BG);
  vumeterSpriteR.fillSprite(VU_COLOR_BG);

  // barra principal
  vumeterSpriteL.fillRect(0, 0, (int)smoothL, VU_HEIGHT - 2, barColorL);
  vumeterSpriteR.fillRect(0, 0, (int)smoothR, VU_HEIGHT - 2, barColorR);

  // pico (línea roja)
  vumeterSpriteL.drawFastVLine(peakL, 0, VU_HEIGHT - 2, VU_COLOR_PEAK);
  vumeterSpriteR.drawFastVLine(peakR, 0, VU_HEIGHT - 2, VU_COLOR_PEAK);

  // enviar al display
  vumeterSpriteL.pushSprite(VU_X_L + 1, VU_Y_L + 1);
  vumeterSpriteR.pushSprite(VU_X_R + 1, VU_Y_R + 1);
}
/*
  ===== Escanea y selecciona la mejor frecuencia posible, basandose en la tolerancia (int THRESHOLD) =====
*/
void escanearYSeleccionarFrecuencia() {
  Serial.print("[i] Escaneando mejor frecuencia (tolerancia de ruido: ");
  Serial.print(THRESHOLD);
  Serial.println(")");

  // Warm-up: estabilizar el chip antes de medir
  radio.readTuneMeasure(8750);
  delay(120);
  radio.readTuneStatus();

  mejorFrecuencia = 8750;
  menorRuido = 255;

  for (uint16_t f = 8750; f <= 10800; f += 10) {
    radio.readTuneMeasure(f);
    delay(40);               // dar tiempo para la medida
    radio.readTuneStatus();  // no devuelve valor, solo actualiza propiedades

    uint8_t ruido = radio.currNoiseLevel;
    Serial.print("[i] Frecuencia ");
    Serial.print(f / 100.0);
    Serial.print(" MHz - Ruido: ");
    Serial.println(ruido);

    if (THRESHOLD != 0 && ruido < THRESHOLD) {
      mejorFrecuencia = f;
      menorRuido = ruido;
      Serial.println("[i] Frecuencia adecuada encontrada");
      break;
    }

    if (ruido < menorRuido) {
      mejorFrecuencia = f;
      menorRuido = ruido;
    }
  }

  Serial.print("[i] Mejor frecuencia seleccionada: ");
  Serial.print(mejorFrecuencia / 100.0);
  Serial.print(" MHz con nivel de ruido: ");
  Serial.println(menorRuido);

  FMSTATION = mejorFrecuencia;
}
void actualizarFMStationDisplay() {
  int mhz = FMSTATION / 100;
  int hund = FMSTATION % 100;
  if (hund < 0) hund = 0;
  snprintf(FMSTATION_STR, sizeof(FMSTATION_STR), "%d.%02d", mhz, hund);
}
void setup() {
  Serial.begin(115200);
  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_WHITE);
  /*
    ===== Inicialización del módulo de radio =====
    Fuerza CS en HIGH para habilitar modo I2C y inicia I2C en los pines 
  */
  Serial.println("[i]  CJMCU-4713 init");
  pinMode(RESETPIN, OUTPUT);
  digitalWrite(RESETPIN, LOW);
  delay(100);
  digitalWrite(RESETPIN, HIGH);
  /*
  digitalWrite(CSPIN, LOW);
  delay(100);
  */
  digitalWrite(CSPIN, HIGH);
  Wire.begin(SDAPIN, SCLPIN);
  while (!radio.begin()) {  // Si no se inicia
    Serial.println("[!]  Buscando modulo en address 0x11");
    if (!radio.begin(0x11)) {
      Serial.println("[x]  No se puede encontrar el modulo CJMCU-4713");
    } else {
      break;
    }
    delay(500);
  }
  Serial.print("\n[i]  Configurando TX power (Potencia de transmision de la señal FM)");
  radio.setTXpower(115);  // dBuV, 88-115 max
  Serial.print("\n[i]  Sintonizando en: ");
  Serial.print(FMSTATION / 100);
  Serial.print('.');
  Serial.println(FMSTATION % 100);
  radio.tuneFM(FMSTATION);
  radio.readTuneStatus();
  Serial.print("\t[i]  Frecuencia actual de transmisión FM: ");
  Serial.println(radio.currFreq);
  Serial.print("\t[i]  Potencia actual de salida medida: ");
  Serial.println(radio.currdBuV);
  Serial.print("\t[i]  Capacitancia actual de la antena detectada: ");
  Serial.println(radio.currAntCap);
  /*
    ===== Inicializar RDS =====
  */
  radio.beginRDS();
  radio.setRDSstation("BroadFM");
  radio.setRDSbuffer("broadfm");
  Serial.println("[i]  RDS en línea");
  /*
    ===== Inicializar DAC =====
  */
  i2s.setPins(BCLKPIN, DINPIN, WSELPIN);
  if (!i2s.begin(I2S_MODE_STD, 44100, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
    Serial.println("[x]  Error al inicializar el DAC");
    while (1)
      ;
  }
  // CODIGO ANTIGUO
  /* ==== Setup Audio ====
  auto cfg = i2s.defaultConfig();
  cfg.sample_rate = 44100;
  cfg.bits_per_sample = 16;  // 16-bit
  cfg.channels = 2;
  cfg.i2s_format = I2S_MSB_FORMAT;
  cfg.pin_bck = I2S_SCK;     // BCLK
  cfg.pin_ws = I2S_WS;       // LRCK / WS
  cfg.pin_data = I2S_SDOUT;  // DATA
  // ==== Buffer Size and Count ====
  cfg.buffer_size = 1024;  // Set buffer size to 1024 as you mentioned
  cfg.buffer_count = 4;    // You can adjust buffer count for better stability
  i2s.begin(cfg);
  multi.add(i2s);  // First output: I2S DAC
  //multi.add(myVolumeMeter);  // Second output: our own StereoVolumeMeter
  */
  a2dp_sink.start("Transmisor FM");
  a2dp_sink.set_stream_reader(audio_callback, true);
  // Dibuja el contorno del vúmetro una sola vez en la pantalla principal
  tft.drawRect(VU_X_L, VU_Y_L, VU_WIDTH, VU_HEIGHT, VU_COLOR_OUTLINE);
  tft.drawRect(VU_X_R, VU_Y_R, VU_WIDTH, VU_HEIGHT, VU_COLOR_OUTLINE);
  vumeterSpriteL.createSprite(VU_WIDTH - 2, VU_HEIGHT - 2);
  vumeterSpriteR.createSprite(VU_WIDTH - 2, VU_HEIGHT - 2);
  /*
    ===== Inicializar el Encoder y reiniciar el contador =====
  */
  imprimirMenuPrincipal();
  delay(500);
  encoder.attachFullQuad(CLKPIN, DTPIN);
  encoder.clearCount();
  pinMode(SWPIN, INPUT_PULLUP);
  Serial.println("[i]  Encoder iniciado");
  actualizarFMStationDisplay();
  imprimirTexto(FMSTATION_C, 2, 1, "YELLOW", "BLACK", x_frec + 60, y_frec, 1);
  estadoTransmision();
}
void loop() {
  static int32_t ultimaPos = 0;
  static unsigned long lastTune = 0;
  int32_t nuevaPos = encoder.getCount() / 6;  // sin dividir
  if (nuevaPos != ultimaPos && millis() - lastTune > 200) {
    if (nuevaPos > ultimaPos) {
      FMSTATION += 50;
      actualizarFMStationDisplay();
      imprimirTexto(FMSTATION_C, 2, 1, "YELLOW", "BLACK", x_frec + 60, y_frec, 1);
    } else {
      FMSTATION -= 50;
      actualizarFMStationDisplay();
      imprimirTexto(FMSTATION_C, 2, 1, "YELLOW", "BLACK", x_frec + 60, y_frec, 1);
    }
    if (FMSTATION > 10800) {
      FMSTATION = 8750;
      actualizarFMStationDisplay();
      imprimirTexto(FMSTATION_C, 2, 1, "YELLOW", "BLACK", x_frec + 60, y_frec, 1);
    };
    if (FMSTATION < 8750) {
      FMSTATION = 10800;
      actualizarFMStationDisplay();
      imprimirTexto(FMSTATION_C, 2, 1, "YELLOW", "BLACK", x_frec + 60, y_frec, 1);
    };
    ultimaPos = nuevaPos;
    radio_on = 0;
    estadoTransmision();
    a2dp_sink.stop();
    delay(500);
    radio.tuneFM(FMSTATION);
    radio_on = 1;
    estadoTransmision();
    lastTune = millis();
    a2dp_sink.start("Transmisor FM");
  }
  bool btnNow = digitalRead(SWPIN);
  unsigned long now = millis();
  if (btnPrev == HIGH && btnNow == LOW && (now - btnT) > 200) {
    btnT = now;
    if (radio_on == 1) {
      imprimirTexto("AUTOSCANNING...", 2, 1, "GREEN", "BLACK", x_frec + 50, y_frec, 1, -1);
      radio.setTXpower(0);
      radio_on = 0;
      estadoTransmision();
      escanearYSeleccionarFrecuencia();
      radio.tuneFM(mejorFrecuencia);
      actualizarFMStationDisplay();
      imprimirTexto("          ", 2, 1, "YELLOW", "BLACK", x_frec + 50, y_frec, 1, -1);
      imprimirTexto(FMSTATION_C, 2, 1, "YELLOW", "BLACK", x_frec + 60, y_frec, 1, -1);
    }
    radio.setTXpower(115);
    radio_on = 1;
    estadoTransmision();
  }
  btnPrev = btnNow;
}
