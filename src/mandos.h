// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// mandos.h (H3): de los datos de cada mando a los botones de Chiral. Solo cuentas, sin hilos ni Windows: se prueba entero fuera del juego.
// Probado en el juego con Cuadrado, X, L1, R1, L3, R3 y R2. Lo demas de cada informe es nuevo.
//   DualSense (054C:0CE6 y 0DF2) y DualShock 4 (054C:05C4, 09CC y el adaptador 0BA0): informe HID.
//   Mando de Xbox, de verdad o emulado (DS4Windows, Steam Input): estado de XInput.
#pragma once
#include <stdint.h>
#include <math.h>
#include "chiral.h"

namespace mandos {

struct Raw { uint32_t b; float lx, ly, rx, ry, l2, r2; };   // sticks de -1 a 1, derecha y arriba en positivo; gatillos de 0 a 1
struct XiPad { uint16_t b; uint8_t l2, r2; int16_t lx, ly, rx, ry; }; struct XiState { uint32_t pk; XiPad p; };   // XINPUT_STATE

static const uint32_t kHat[8] = { CHIRAL_BTN_DPAD_UP, CHIRAL_BTN_DPAD_UP | CHIRAL_BTN_DPAD_RIGHT, CHIRAL_BTN_DPAD_RIGHT, CHIRAL_BTN_DPAD_RIGHT | CHIRAL_BTN_DPAD_DOWN,
    CHIRAL_BTN_DPAD_DOWN, CHIRAL_BTN_DPAD_DOWN | CHIRAL_BTN_DPAD_LEFT, CHIRAL_BTN_DPAD_LEFT, CHIRAL_BTN_DPAD_LEFT | CHIRAL_BTN_DPAD_UP };   // cruceta: 0 = arriba, y en el sentido del reloj; 8 = suelta
// Gatillo como boton: entra por encima de 110 y sale en 40 o menos, para que un solo apreton cuente una vez.
static uint32_t Trig(uint8_t v, uint32_t was, uint32_t bit) { return v > (was & bit ? 40 : 110) ? bit : 0; }
static float Axis8(uint8_t v) { float f = ((int)v - 128) / 127.0f; return f < -1 ? -1 : f; }
static float Axis16(int16_t v) { float f = v / 32767.0f; return f < -1 ? -1 : f; }

// Informe HID de Sony. false = no es un informe de botones. st = primer stick, tr = L2, bt = primer byte de botones.
static bool Sony(const uint8_t* b, uint32_t n, bool ds4, uint32_t was, Raw& r) {
    uint32_t st = 1, tr = 8, bt = 5; uint8_t extra = 3;   // el sencillo: DS4 por cable o Bluetooth, y DualSense por Bluetooth (este viene con relleno hasta 78)
    if (n < 10) return false;
    if (ds4) { if (b[0] == 0x11) { st = 3; tr = 10; bt = 7; } else if (b[0] != 0x01) return false; }
    else if (b[0] == 0x31) { st = 2; tr = 6; bt = 9; extra = 7; } else if (b[0] == 0x01) { if (n == 64) { tr = 5; bt = 8; extra = 7; } } else return false;
    if (bt + 2 >= n || tr + 1 >= n) return false;
    uint8_t x = b[bt], y = b[bt + 1], z = b[bt + 2] & extra; uint32_t o = (x & 15) < 8 ? kHat[x & 15] : 0;   // los bits altos del tercero son un contador en los informes sencillos
    if (x & 0x10) o |= CHIRAL_BTN_SQUARE; if (x & 0x20) o |= CHIRAL_BTN_CROSS; if (x & 0x40) o |= CHIRAL_BTN_CIRCLE; if (x & 0x80) o |= CHIRAL_BTN_TRIANGLE;
    if (y & 0x01) o |= CHIRAL_BTN_L1; if (y & 0x02) o |= CHIRAL_BTN_R1; if (y & 0x10) o |= CHIRAL_BTN_CREATE; if (y & 0x20) o |= CHIRAL_BTN_OPTIONS; if (y & 0x40) o |= CHIRAL_BTN_L3; if (y & 0x80) o |= CHIRAL_BTN_R3;
    if (z & 1) o |= CHIRAL_BTN_PS; if (z & 2) o |= CHIRAL_BTN_TOUCHPAD; if (z & 4) o |= CHIRAL_BTN_MUTE;
    r.b = o | Trig(b[tr], was, CHIRAL_BTN_L2) | Trig(b[tr + 1], was, CHIRAL_BTN_R2);
    r.lx = Axis8(b[st]); r.ly = 0 - Axis8(b[st + 1]); r.rx = Axis8(b[st + 2]); r.ry = 0 - Axis8(b[st + 3]); r.l2 = b[tr] / 255.0f; r.r2 = b[tr + 1] / 255.0f; return true;
}
static void Xbox(const XiPad& p, uint32_t was, Raw& r) {
    static const struct { uint16_t x; uint32_t c; } k[] = { {1, CHIRAL_BTN_DPAD_UP}, {2, CHIRAL_BTN_DPAD_DOWN}, {4, CHIRAL_BTN_DPAD_LEFT}, {8, CHIRAL_BTN_DPAD_RIGHT}, {0x10, CHIRAL_BTN_OPTIONS}, {0x20, CHIRAL_BTN_CREATE},
        {0x40, CHIRAL_BTN_L3}, {0x80, CHIRAL_BTN_R3}, {0x100, CHIRAL_BTN_L1}, {0x200, CHIRAL_BTN_R1}, {0x400, CHIRAL_BTN_PS}, {0x1000, CHIRAL_BTN_CROSS}, {0x2000, CHIRAL_BTN_CIRCLE}, {0x4000, CHIRAL_BTN_SQUARE}, {0x8000, CHIRAL_BTN_TRIANGLE} };
    r.b = Trig(p.l2, was, CHIRAL_BTN_L2) | Trig(p.r2, was, CHIRAL_BTN_R2); for (auto& e : k) if (p.b & e.x) r.b |= e.c;
    r.lx = Axis16(p.lx); r.ly = Axis16(p.ly); r.rx = Axis16(p.rx); r.ry = Axis16(p.ry); r.l2 = p.l2 / 255.0f; r.r2 = p.r2 / 255.0f;
}

static const char* const kBtn[19] = { "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Cross/A", "Circle/B", "Square/X", "Triangle/Y", "L1/LB", "R1/RB", "L2/LT", "R2/RT", "L3", "R3", "Options/Menu", "Create/View", "Touchpad", "PS/Guide", "Mute" };
static const char* const kDev[6] = { "none", "keyboard", "mouse", "DualSense", "DualShock 4", "Xbox pad" };

} // namespace mandos
