/*
 * Magic: The Gathering — Life / Storm / Mana Counter  (v2)
 * Hardware: ESP32 CYD — tela touch 240x320
 *
 * Para trocar a imagem, utilize um PNG > RGB565, como esse https://longfangsong.github.io/en/image-to-rgb565/
 */

#include <WiFi.h>
#include "esp_bt.h"
#include <SPI.h>
#include <XPT2046_Touchscreen.h>
#include <TFT_eSPI.h>
#include <FS.h>
#include <LittleFS.h>

// ─── PINAGEM CYD ────────────────────────────────────────────────────────────
#define XPT2046_IRQ  36
#define XPT2046_MOSI 32
#define XPT2046_MISO 39
#define XPT2046_CLK  25
#define XPT2046_CS   33
#define TFT_BL       21

SPIClass mySpi = SPIClass(VSPI);
XPT2046_Touchscreen ts(XPT2046_CS, XPT2046_IRQ);
TFT_eSPI tft = TFT_eSPI();

// ─── DISPLAY ─────────────────────────────────────────────────────────────────
#define SCR_W   240
#define SCR_H   320
#define MID_X   120

// Orientação física da placa. 0 = normal (USB/energia embaixo).
// 2 = invertida 180° (USB/energia em cima — útil com powerbank, ver GUIA_TECNICO.md).
// Gira display e touch juntos; SCR_W/SCR_H não mudam (ambas são retrato 240x320).
#define SCREEN_ROTATION 2

// Limites brutos do ADC do touch usados no map() de p.x/p.y pra coordenada de tela.
// A lib XPT2046_Touchscreen espelha as leituras em torno de 4095 quando a rotação
// muda de 0 pra 2 (ver XPT2046_Touchscreen.cpp, função update()), então os limites
// calibrados pra rotação 0 não valem pra rotação 2 — precisam ser espelhados junto
// (novo_limite = 4095 - limite_antigo). Ver seção "Orientação da tela" no GUIA_TECNICO.md.
#if SCREEN_ROTATION == 2
  #define TOUCH_X_MIN 295
  #define TOUCH_X_MAX 3795
  #define TOUCH_Y_MIN 395
  #define TOUCH_Y_MAX 3895
#else
  #define TOUCH_X_MIN 300
  #define TOUCH_X_MAX 3800
  #define TOUCH_Y_MIN 200
  #define TOUCH_Y_MAX 3700
#endif

// ─── ZONAS Y ─────────────────────────────────────────────────────────────────
#define Z2_Y     90   // fim da vida / início swamp+storm
#define Z3_Y    225   // fim dos contadores / início manas
#define Z4_Y    295   // fim das manas / início botões

// ─── BACKGROUND ──────────────────────────────────────────────────────────────
#define BG_FILE       "/bg.bin"
#define BG_LINE_BYTES (SCR_W * 2)

// ─── PARÂMETROS DE INTERAÇÃO ─────────────────────────────────────────────────
#define LONG_PRESS_MS       1000
#define SWAMP_LONG_PRESS_MS  300
#define BTN_HOLD_MS           300  // toque-e-segure nos botões +/- do Deck Genérico (±5)
#define TAP_MAX_MS           600
#define TAP_DEBOUNCE_MS      100
#define NO_MIN             -9999  // sentinela: sem limite inferior

// ─── CORES ───────────────────────────────────────────────────────────────────
#define COL_PROGRESS 0x5ADF
#define COL_OUTLINE  0x0000

// ─── LAYOUT: DECK GENÉRICO (fundo desenhado por código, sem bg.bin) ──────────
#define GEN_FOOTER_H        25                                   // igual à faixa de botões do Cycling Storm
#define GEN_FOOTER_Y        (SCR_H - GEN_FOOTER_H)                // 295
#define GEN_DIVIDER_H         7
#define GEN_HALF_H          ((GEN_FOOTER_Y - GEN_DIVIDER_H) / 2)  // 144 (encolhido dos 160 originais p/ caber o rodapé)
#define GEN_DIVIDER_Y0       GEN_HALF_H                           // 144
#define GEN_DIVIDER_Y1       (GEN_DIVIDER_Y0 + GEN_DIVIDER_H - 1) // 150
#define GEN_TOP_CY           (GEN_HALF_H / 2)                     // 72  — centro vertical do Opponent
#define GEN_BOTTOM_CY        (GEN_DIVIDER_Y1 + 1 + GEN_HALF_H / 2)// 223 — centro vertical do FernandoRF
#define GEN_DIVIDER_CY       ((GEN_DIVIDER_Y0 + GEN_DIVIDER_Y1) / 2) // 147
#define GEN_BOTTOM_SPAN      ((GEN_FOOTER_Y - 1) - (GEN_DIVIDER_Y1 + 1)) // 143 linhas de gradiente
#define GEN_BTN_R            26
#define GEN_BTN_MINUS_X      40
#define GEN_BTN_PLUS_X      200
#define GEN_ICON_R           14
#define GEN_FOOTER_LABEL_Y  (GEN_FOOTER_Y + 10)

#define COL_GEN_OPP              0xE283  // vermelho/laranja sólido — metade Opponent
#define COL_GEN_FERNANDO_TOP     0x3B79  // azul claro — topo do gradiente do FernandoRF
#define COL_GEN_FERNANDO_BOTTOM  0x08A7  // azul escuro — base do gradiente do FernandoRF
#define COL_GEN_FOOTER_BG        TFT_BLACK

// ═══════════════════════════════════════════════════════════════════════════════
// COUNTERS — um struct por elemento de UI numérico
// ═══════════════════════════════════════════════════════════════════════════════

struct Counter {
  int*           value;
  int            minValue;         // NO_MIN = sem piso
  int            resetValue;       // valor no resetAll()
  bool           resetOnEndOfTurn; // zerar no endOfTurn()
  int            cx, cy;           // centro do número na tela
  int            patchW, patchH;   // área de restauração do background
  uint16_t       color;
  const GFXfont* font;             // nullptr → setTextFont(2)
  int            textYOffset;      // deslocamento vertical do drawString
};

int vCycler, vOpponent;
int cSwamp, cStorm;
int mW, mU, mR, mG;

Counter stormCounters[] = {
//  value         min    reset   eot    cx    cy   pW   pH    color       font                  yOff
  { &vCycler,  NO_MIN,   20,  false,   65,  55,  100, 70,  TFT_WHITE, &FreeSans18pt7b,           0 },
  { &vOpponent,NO_MIN,   20,  false,  175,  55,  100, 70,  TFT_WHITE, &FreeSans18pt7b,           0 },
  { &cSwamp,      0,      0,   true,   65, 150,   70, 70,  TFT_WHITE, &FreeSansBold24pt7b,       5 },
  { &cStorm,      0,      0,   true,  175, 150,   70, 70,  TFT_WHITE, &FreeSansBold24pt7b,       5 },
  { &mW,          0,      0,   true,   40, 275,   40, 30,  0xFFFE,    nullptr,                   0 },
  { &mU,          0,      0,   true,   95, 275,   40, 30,  0x5DFF,    nullptr,                   0 },
  { &mR,          0,      0,   true,  145, 275,   40, 30,  0xFB8D,    nullptr,                   0 },
  { &mG,          0,      0,   true,  200, 275,   40, 30,  0x77EC,    nullptr,                   0 },
};
const int STORM_NUM_COUNTERS = sizeof(stormCounters) / sizeof(stormCounters[0]);

// ═══════════════════════════════════════════════════════════════════════════════
// TOUCH REGIONS — mapeamento declarativo de área → ação
// ═══════════════════════════════════════════════════════════════════════════════

struct TouchRegion {
  int           x1, y1, x2, y2;
  int           counterIdx;      // índice em counters[], -1 = ação global
  int           tapDelta;        // aplicado ao soltar antes de holdMs (0 = sem ação de tap)
  int           holdDelta;       // aplicado ao completar holdMs (0 = sem ação de hold)
  unsigned long holdMs;          // 0 = só tap; >0 = tap-se-soltar-antes + hold-se-completar
  int           progressY;
  void          (*globalAction)();
};

// Declarações antecipadas para uso nos ponteiros de função abaixo
void endOfTurn();
void resetAll();

TouchRegion stormRegions[] = {
//   x1    y1                         x2             y2                 cIdx  tapDelta  holdDelta  holdMs              pY          action
  // ── Zona 1: Vida ──────────────────────────────────────────────────────────────────────────────────────────────
  {    0,   0,                         60,            89,                 0,   -1,       0,          0,                   0,          nullptr   },  // vCycler  −1
  {   61,   0,                        119,            89,                 0,   +1,       0,          0,                   0,          nullptr   },  // vCycler  +1
  {  120,   0,                        180,            89,                 1,   -1,       0,          0,                   0,          nullptr   },  // vOpponent −1
  {  181,   0,                        239,            89,                 1,   +1,       0,          0,                   0,          nullptr   },  // vOpponent +1
  // ── Zona 2: Swamp +10 — long press, 1/3 superior (sem ação em toque rápido) ────────────────────────────────
  {    0,   Z2_Y,                     119,  Z2_Y+(Z3_Y-Z2_Y)/3-1,        2,    0,     +10,  SWAMP_LONG_PRESS_MS,  Z2_Y-1,    nullptr   },  // swamp +10
  // ── Zona 2: Swamp ±1 — 2/3 inferiores ────────────────────────────────────────────────────────────────────────
  {    0,   Z2_Y+(Z3_Y-Z2_Y)/3,       60,  Z3_Y-1,                       2,   -1,       0,          0,                   0,          nullptr   },  // swamp −1
  {   61,   Z2_Y+(Z3_Y-Z2_Y)/3,      119,  Z3_Y-1,                       2,   +1,       0,          0,                   0,          nullptr   },  // swamp +1
  // ── Zona 2: Storm ±1 ──────────────────────────────────────────────────────────────────────────────────────────
  {  120,   Z2_Y,                     180,  Z3_Y-1,                       3,   -1,       0,          0,                   0,          nullptr   },  // storm −1
  {  181,   Z2_Y,                     239,  Z3_Y-1,                       3,   +1,       0,          0,                   0,          nullptr   },  // storm +1
  // ── Zona 3: Manas — linha superior +1, inferior −1 ───────────────────────────────────────────────────────────
  {    0,   Z3_Y,                      59,  Z3_Y+24,                      4,   +1,       0,          0,                   0,          nullptr   },  // mW +1
  {    0,   Z3_Y+25,                   59,  Z4_Y-1,                       4,   -1,       0,          0,                   0,          nullptr   },  // mW −1
  {   60,   Z3_Y,                     119,  Z3_Y+24,                      5,   +1,       0,          0,                   0,          nullptr   },  // mU +1
  {   60,   Z3_Y+25,                  119,  Z4_Y-1,                       5,   -1,       0,          0,                   0,          nullptr   },  // mU −1
  {  120,   Z3_Y,                     179,  Z3_Y+24,                      6,   +1,       0,          0,                   0,          nullptr   },  // mR +1
  {  120,   Z3_Y+25,                  179,  Z4_Y-1,                       6,   -1,       0,          0,                   0,          nullptr   },  // mR −1
  {  180,   Z3_Y,                     239,  Z3_Y+24,                      7,   +1,       0,          0,                   0,          nullptr   },  // mG +1
  {  180,   Z3_Y+25,                  239,  Z4_Y-1,                       7,   -1,       0,          0,                   0,          nullptr   },  // mG −1
  // ── Zona 4: Botões — long press ───────────────────────────────────────────────────────────────────────────────
  {    0,   Z4_Y,                     119,  SCR_H-1,                     -1,    0,       0,          LONG_PRESS_MS,         SCR_H-5,   endOfTurn },  // end of turn
  {  120,   Z4_Y,                     239,  SCR_H-1,                     -1,    0,       0,          LONG_PRESS_MS,         SCR_H-5,   resetAll  },  // reset all
};
const int STORM_NUM_REGIONS = sizeof(stormRegions) / sizeof(stormRegions[0]);

// ═══════════════════════════════════════════════════════════════════════════════
// LAYOUT — agrupa um modo inteiro (contadores, regiões de toque, fundo)
// ═══════════════════════════════════════════════════════════════════════════════

struct Layout {
  Counter*     counters;
  int          numCounters;
  TouchRegion* regions;
  int          numRegions;
  void         (*drawBg)();
  void         (*patchBg)(int x, int y, int w, int h);
};

Layout* activeLayout = nullptr;

// ═══════════════════════════════════════════════════════════════════════════════
// MODO: DECK GENÉRICO — só vida do Opponent e do FernandoRF
// ═══════════════════════════════════════════════════════════════════════════════

int vOppGeneric, vFernando;

Counter genericCounters[] = {
//  value            min    reset  eot    cx    cy            pW  pH  color      font                  yOff
  { &vOppGeneric,  NO_MIN,   20,  false,  120,  GEN_TOP_CY,     90, 60, TFT_WHITE, &FreeSansBold24pt7b,   8 },  // Opponent
  { &vFernando,    NO_MIN,   20,  false,  120,  GEN_BOTTOM_CY,  90, 60, TFT_WHITE, &FreeSansBold24pt7b,   8 },  // FernandoRF
};
const int GEN_NUM_COUNTERS = sizeof(genericCounters) / sizeof(genericCounters[0]);

TouchRegion genericRegions[] = {
//   x1              y1              x2               y2              cIdx  tapDelta  holdDelta  holdMs          pY               action
  {  GEN_BTN_MINUS_X - GEN_BTN_R, GEN_TOP_CY    - GEN_BTN_R, GEN_BTN_MINUS_X + GEN_BTN_R, GEN_TOP_CY    + GEN_BTN_R, 0, -1, -5, BTN_HOLD_MS, GEN_TOP_CY    + GEN_BTN_R + 2, nullptr },  // Opponent −1/−5
  {  GEN_BTN_PLUS_X  - GEN_BTN_R, GEN_TOP_CY    - GEN_BTN_R, GEN_BTN_PLUS_X  + GEN_BTN_R, GEN_TOP_CY    + GEN_BTN_R, 0, +1, +5, BTN_HOLD_MS, GEN_TOP_CY    + GEN_BTN_R + 2, nullptr },  // Opponent +1/+5
  {  GEN_BTN_MINUS_X - GEN_BTN_R, GEN_BOTTOM_CY - GEN_BTN_R, GEN_BTN_MINUS_X + GEN_BTN_R, GEN_BOTTOM_CY + GEN_BTN_R, 1, -1, -5, BTN_HOLD_MS, GEN_BOTTOM_CY + GEN_BTN_R + 2, nullptr },  // FernandoRF −1/−5
  {  GEN_BTN_PLUS_X  - GEN_BTN_R, GEN_BOTTOM_CY - GEN_BTN_R, GEN_BTN_PLUS_X  + GEN_BTN_R, GEN_BOTTOM_CY + GEN_BTN_R, 1, +1, +5, BTN_HOLD_MS, GEN_BOTTOM_CY + GEN_BTN_R + 2, nullptr },  // FernandoRF +1/+5
  // ── Rodapé: Reset — long press, mesmo padrão do Cycling Storm ───────────────────────────────────────────────
  {  0, GEN_FOOTER_Y, SCR_W - 1, SCR_H - 1, -1, 0, 0, LONG_PRESS_MS, SCR_H - 5, resetAll },  // reset
};
const int GEN_NUM_REGIONS = sizeof(genericRegions) / sizeof(genericRegions[0]);

// ─── ESTADO DO TOQUE ─────────────────────────────────────────────────────────
bool          touching         = false;
unsigned long touchStartTime   = 0;
unsigned long lastTapTime      = 0;
int           touchX = 0, touchY = 0;
bool          longPressHandled = false;

// ═══════════════════════════════════════════════════════════════════════════════
// BACKGROUND
// ═══════════════════════════════════════════════════════════════════════════════

void stormPatchBg(int x, int y, int w, int h) {
  fs::File file = LittleFS.open(BG_FILE, "r");
  if (!file) return;
  x = constrain(x, 0, SCR_W - w);
  y = constrain(y, 0, SCR_H - h);
  for (int16_t row = y; row < y + h; row++) {
    uint32_t pos = (row * (uint32_t)BG_LINE_BYTES) + (x * 2);
    file.seek(pos);
    uint16_t lineBuffer[w];
    file.read((uint8_t*)lineBuffer, w * 2);
    tft.pushImage(x, row, w, 1, lineBuffer);
  }
  file.close();
}

void stormDrawBg() {
  fs::File file = LittleFS.open(BG_FILE, "r");
  if (!file) { Serial.println("Erro: bg.bin nao encontrado!"); return; }
  for (int16_t row = 0; row < SCR_H; row++) {
    uint16_t lineBuffer[SCR_W];
    file.read((uint8_t*)lineBuffer, BG_LINE_BYTES);
    tft.pushImage(0, row, SCR_W, 1, lineBuffer);
  }
  file.close();
}

// ─── FUNDO DO DECK GENÉRICO — desenhado por código, sem arquivo de imagem ────

uint16_t lerp565(uint16_t c0, uint16_t c1, int t, int tMax) {
  int r0 = (c0 >> 11) & 0x1F, g0 = (c0 >> 5) & 0x3F, b0 = c0 & 0x1F;
  int r1 = (c1 >> 11) & 0x1F, g1 = (c1 >> 5) & 0x3F, b1 = c1 & 0x1F;
  int r = r0 + (r1 - r0) * t / tMax;
  int g = g0 + (g1 - g0) * t / tMax;
  int b = b0 + (b1 - b0) * t / tMax;
  return (r << 11) | (g << 5) | b;
}

// Cor "de fundo" de uma linha do modo Deck Genérico — usada tanto pro desenho
// completo quanto pra remendar (patch) qualquer retângulo depois de um toque.
uint16_t genericColorForRow(int row) {
  if (row < GEN_DIVIDER_Y0)  return COL_GEN_OPP;
  if (row <= GEN_DIVIDER_Y1) return COL_OUTLINE;
  if (row < GEN_FOOTER_Y) {
    int pos = row - (GEN_DIVIDER_Y1 + 1);
    return lerp565(COL_GEN_FERNANDO_TOP, COL_GEN_FERNANDO_BOTTOM, pos, GEN_BOTTOM_SPAN);
  }
  return COL_GEN_FOOTER_BG;
}

void drawCircleButton(int cx, int cy, int r, const char* label) {
  tft.fillCircle(cx, cy, r, TFT_WHITE);
  tft.fillCircle(cx, cy, r - 3, TFT_BLACK);
  tft.setTextFont(4);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE);
  tft.drawString(label, cx, cy);
}

void drawGenericButtons() {
  drawCircleButton(GEN_BTN_MINUS_X, GEN_TOP_CY,    GEN_BTN_R, "-");
  drawCircleButton(GEN_BTN_PLUS_X,  GEN_TOP_CY,    GEN_BTN_R, "+");
  drawCircleButton(GEN_BTN_MINUS_X, GEN_BOTTOM_CY, GEN_BTN_R, "-");
  drawCircleButton(GEN_BTN_PLUS_X,  GEN_BOTTOM_CY, GEN_BTN_R, "+");
}

void genericDrawBg() {
  tft.fillRect(0, 0, SCR_W, GEN_DIVIDER_Y0, COL_GEN_OPP);
  tft.fillRect(0, GEN_DIVIDER_Y0, SCR_W, GEN_DIVIDER_H, COL_OUTLINE);
  for (int16_t row = GEN_DIVIDER_Y1 + 1; row < GEN_FOOTER_Y; row++) {
    tft.drawFastHLine(0, row, SCR_W, genericColorForRow(row));
  }
  tft.fillRect(0, GEN_FOOTER_Y, SCR_W, GEN_FOOTER_H, COL_GEN_FOOTER_BG);

  // ícone placeholder centralizado na barra divisória
  tft.fillCircle(MID_X, GEN_DIVIDER_CY, GEN_ICON_R, TFT_WHITE);
  tft.fillCircle(MID_X, GEN_DIVIDER_CY, GEN_ICON_R - 4, COL_PROGRESS);

  drawGenericButtons();

  tft.setTextFont(2);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE);
  tft.drawString("Reset (segure)", MID_X, GEN_FOOTER_LABEL_Y);
}

void genericPatchBg(int x, int y, int w, int h) {
  x = constrain(x, 0, SCR_W - w);
  y = constrain(y, 0, SCR_H - h);
  for (int16_t row = y; row < y + h; row++) {
    tft.drawFastHLine(x, row, w, genericColorForRow(row));
  }
}

// ═══════════════════════════════════════════════════════════════════════════════
// DISPLAY DE COUNTER
// ═══════════════════════════════════════════════════════════════════════════════

void updateCounterDisplay(int idx) {
  const Counter& c = activeLayout->counters[idx];
  activeLayout->patchBg(c.cx - c.patchW / 2, c.cy - c.patchH / 2, c.patchW, c.patchH);
  if (c.font) tft.setFreeFont(c.font);
  else        tft.setTextFont(2);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(c.color);
  tft.drawString(String(*c.value), c.cx, c.cy + c.textYOffset);
}

void drawUI() {
  activeLayout->drawBg();
  for (int i = 0; i < activeLayout->numCounters; i++) updateCounterDisplay(i);
}

// ═══════════════════════════════════════════════════════════════════════════════
// DISPATCH DE TOQUE
// ═══════════════════════════════════════════════════════════════════════════════

void applyDelta(int idx, int delta) {
  Counter& c = activeLayout->counters[idx];
  int next = *c.value + delta;
  if (c.minValue != NO_MIN) next = max(next, c.minValue);
  *c.value = next;
}

const TouchRegion* findRegion(int x, int y) {
  for (int i = 0; i < activeLayout->numRegions; i++) {
    const TouchRegion& r = activeLayout->regions[i];
    if (x >= r.x1 && x <= r.x2 && y >= r.y1 && y <= r.y2) return &r;
  }
  return nullptr;
}

void fireAction(const TouchRegion& r, bool isHold) {
  if (r.counterIdx >= 0) {
    int delta = isHold ? r.holdDelta : r.tapDelta;
    if (delta != 0) {
      applyDelta(r.counterIdx, delta);
      updateCounterDisplay(r.counterIdx);
    }
  } else if (r.globalAction) {
    r.globalAction();
  }
}

// ═══════════════════════════════════════════════════════════════════════════════
// BARRA DE PROGRESSO
// ═══════════════════════════════════════════════════════════════════════════════

void drawProgress(const TouchRegion& r, unsigned long elapsed) {
  int totalW = r.x2 - r.x1 + 1;
  int barW   = map(constrain(elapsed, 0, r.holdMs), 0, r.holdMs, 0, totalW);
  tft.fillRect(r.x1, r.progressY, totalW, 3, 0x2104);
  tft.fillRect(r.x1, r.progressY, barW,   3, COL_PROGRESS);
}

void clearProgress(const TouchRegion& r) {
  activeLayout->patchBg(r.x1, r.progressY - 1, r.x2 - r.x1 + 1, 5);
}

// ═══════════════════════════════════════════════════════════════════════════════
// AÇÕES GLOBAIS
// ═══════════════════════════════════════════════════════════════════════════════

void endOfTurn() {
  for (int i = 0; i < activeLayout->numCounters; i++) {
    if (activeLayout->counters[i].resetOnEndOfTurn) {
      *activeLayout->counters[i].value = 0;
      updateCounterDisplay(i);
    }
  }
}

void resetAll() {
  for (int i = 0; i < activeLayout->numCounters; i++) {
    *activeLayout->counters[i].value = activeLayout->counters[i].resetValue;
    updateCounterDisplay(i);
  }
}

// ═══════════════════════════════════════════════════════════════════════════════
// SELEÇÃO DE MODO — tela inicial, escolhida a cada boot (sem persistência)
// ═══════════════════════════════════════════════════════════════════════════════

Layout cyclingStormLayout = { stormCounters,   STORM_NUM_COUNTERS, stormRegions,   STORM_NUM_REGIONS, stormDrawBg,   stormPatchBg   };
Layout genericLayout      = { genericCounters, GEN_NUM_COUNTERS,   genericRegions, GEN_NUM_REGIONS,   genericDrawBg, genericPatchBg };

void drawModeMenu() {
  tft.fillScreen(TFT_BLACK);
  tft.fillRect(0, 0,        SCR_W, SCR_H / 2, 0x2965);  // metade superior — Cycling Storm
  tft.fillRect(0, SCR_H / 2, SCR_W, SCR_H / 2, 0x39C7); // metade inferior — Deck Genérico
  tft.setTextFont(4);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE);
  tft.drawString("Cycling Storm", MID_X, SCR_H / 4);
  tft.drawString("Deck Generico", MID_X, SCR_H * 3 / 4);
}

// Bloqueia até detectar um toque e retorna o Layout correspondente à metade tocada.
Layout* selectMode() {
  drawModeMenu();
  while (true) {
    if (ts.touched()) {
      TS_Point p  = ts.getPoint();
      int      py = constrain(map(p.y, TOUCH_Y_MIN, TOUCH_Y_MAX, 0, SCR_H), 0, SCR_H - 1);
      Layout*  chosen = (py < SCR_H / 2) ? &cyclingStormLayout : &genericLayout;
      while (ts.touched()) delay(10);  // espera soltar, pra não repassar o mesmo toque pro modo escolhido
      return chosen;
    }
    delay(10);
  }
}

// ═══════════════════════════════════════════════════════════════════════════════
// SETUP
// ═══════════════════════════════════════════════════════════════════════════════

void setup() {
  Serial.begin(115200);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
  WiFi.mode(WIFI_OFF);
  esp_bt_controller_disable();
  esp_bt_controller_deinit();
  if (!LittleFS.begin()) Serial.println("Erro ao montar LittleFS");
  mySpi.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  ts.begin(mySpi);
  tft.init();
  tft.setRotation(SCREEN_ROTATION);
  ts.setRotation(SCREEN_ROTATION);
  tft.setSwapBytes(true);

  activeLayout = selectMode();
  for (int i = 0; i < activeLayout->numCounters; i++)
    *activeLayout->counters[i].value = activeLayout->counters[i].resetValue;
  drawUI();
}

// ═══════════════════════════════════════════════════════════════════════════════
// LOOP
// ═══════════════════════════════════════════════════════════════════════════════

void loop() {
  bool nowTouching = ts.touched();

  if (nowTouching) {
    TS_Point p = ts.getPoint();
    int px = constrain(map(p.x, TOUCH_X_MIN, TOUCH_X_MAX, 0, SCR_W), 0, SCR_W - 1);
    int py = constrain(map(p.y, TOUCH_Y_MIN, TOUCH_Y_MAX, 0, SCR_H), 0, SCR_H - 1);

    if (!touching) {
      touchStartTime   = millis();
      touchX           = px;
      touchY           = py;
      longPressHandled = false;
    } else if (!longPressHandled) {
      unsigned long      elapsed = millis() - touchStartTime;
      const TouchRegion* r       = findRegion(touchX, touchY);

      if (r && r->holdMs > 0) {
        if (elapsed >= r->holdMs) {
          clearProgress(*r);
          fireAction(*r, true);
          longPressHandled = true;
        } else {
          drawProgress(*r, elapsed);
        }
      }
    }
  } else {
    if (touching && !longPressHandled) {
      const TouchRegion* r = findRegion(touchX, touchY);
      if (r) {
        bool debounceOk = (millis() - lastTapTime) >= TAP_DEBOUNCE_MS;
        if (r->holdMs == 0 && (millis() - touchStartTime) < TAP_MAX_MS && debounceOk) {
          fireAction(*r, false);
          lastTapTime = millis();
        }
        else if (r->holdMs > 0) {
          clearProgress(*r);
          // soltou antes de completar o hold: se a região tem ação de tap, dispara como tap normal
          if (r->counterIdx >= 0 && r->tapDelta != 0 && debounceOk) {
            fireAction(*r, false);
            lastTapTime = millis();
          }
        }
      }
    }
  }

  touching = nowTouching;
  delay(10);
}
