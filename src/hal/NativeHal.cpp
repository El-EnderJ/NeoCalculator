#include "ui/Toolbox.h"
/*
 * NeoCalculator - NumOS
 * Copyright (C) 2026 Juan Ramon
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 */

/**
 * NativeHal.cpp — Punto de entrada y HAL para simulación nativa en PC
 *
 * Solo se compila cuando NATIVE_SIM está definido (platform = native).
 *
 * Flujo completo de la aplicación:
 *   1. SplashScreen  (fade-in animado real, ~2 s)
 *   2. MainMenu      (launcher con grid de apps, flechas + ENTER)
 *   3. CalculationApp (teclado directo → handleKey)
 *   4. MODE (Home/m) vuelve al launcher
 *
 * Responsabilidades:
 *   · Crear ventana SDL2 de 320×240 (escalada ×2)
 *   · Inicializar LVGL con flush callback a SDL texture
 *   · Mapear el teclado del PC a KeyCode de la calculadora
 *   · Gestionar el ciclo de vida: Splash → Menú → App → Menú
 *   · Enrutar las teclas según el modo activo:
 *       – MENU  → LvglKeypad (navegación LVGL por grupo/gridnav)
 *       – CALC  → CalculationApp.handleKey() directo
 *
 * Mapeo de teclado:
 *   Enter          → ENTER
 *   Flechas        → UP / DOWN / LEFT / RIGHT
 *   0-9            → NUM_0..NUM_9
 *   ESC            → AC
 *   Backspace      → DEL
 *   + - * /        → ADD SUB MUL DIV
 *   ( )            → LPAREN RPAREN
 *   ^ .            → POW DOT
 *   Tab            → ALPHA
 *   LShift/RShift  → SHIFT
 *   Insert         → STO  (Store)
 *   Home / h       → MODE (volver al launcher)   [Phase 9F: 'h', ya no 'm']
 *   s              → SIN
 *   c              → COS
 *   t              → TAN
 *   l              → LN
 *   g              → GRAPH (abre/conmuta a Graph; abre Grapher desde el launcher)
 *   m              → LOG   [Phase 9F: LOG se movio de 'g' a 'm']
 *   b              → LOG_BASE (log con base, log_n)  [Phase 9F]
 *   r              → SQRT
 *   p              → POW       [Phase 9E: potencia sin SHIFT; '^' sigue siendo POW]
 *   o              → CONST_PI  [Phase 9E: π reubicado de 'p' a 'o']
 *   e              → CONST_E
 *   x              → VAR_X
 *   y              → VAR_Y
 *   a              → ANS  (Phase 9A: recuperar ultimo resultado)
 *   f              → DIV (fracción)  [Phase 9E: '/' sigue siendo equivalente]
 *   F5 / =         → FREE_EQ  (S⇔D)
 *   n              → NEGATE
 *
 * Notas Phase 9A (solo emulador, sin impacto en firmware):
 *   · SDL a → ANS (unico hueco de entrada en vivo sin alternativa).
 *   · Tokens de script nuevos: logbase/log_n → LOG_BASE, zoom → ZOOM (KeyCodes
 *     existentes; cierran huecos de alcanzabilidad). Ver scriptNameToKeyCode y
 *     docs/emulator-sdl2-quickstart.md (tabla de teclas + limitaciones).
 *
 * Notas Phase 3A (solo emulador, sin impacto en firmware):
 *   · SDL_KEYDOWN → PRESS/REPEAT, SDL_KEYUP → RELEASE (antes solo KEYDOWN).
 *   · Coordenadas logicas 320×240 + integer scale (ventana ×N nitida).
 *   · Auto-salida CLI: --frames N | --run-for-ms N | --headless | --scale N.
 *
 * Notas Phase 4A (solo emulador, sin impacto en firmware):
 *   · --script P reproduce un .numos: inyecta teclas por la MISMA ruta de
 *     despacho que SDL (dispatchKey) y captura PPM por frame (scriptStepBegin/
 *     scriptCaptureIfPending). Determinista: 1 comando por frame, usar con
 *     --deterministic --frames N. Ver docs/emulator-sdl2-quickstart.md.
 */

#ifdef NATIVE_SIM

#ifdef __APPLE__
#include <chrono>
#include <malloc/malloc.h>
#endif
#include <SDL2/SDL.h>
#include <lvgl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <string>
#include <vector>
#include <deque>
#include <fstream>
#include <sstream>
#include <filesystem>   // FIX-01: sandbox del filesystem emulado (C++17)
#include <algorithm>
#include "FileSystem.h" // FIX-01: LittleFSClass::setRoot (raíz configurable)

#ifdef __EMSCRIPTEN__
    #include <emscripten.h>
    #include <emscripten/heap.h>
    #include <malloc.h>
    #include <src/display/lv_display_private.h>
#endif

#ifdef _WIN32
    #include <process.h>
    #define NUMOS_GETPID _getpid
#else
    #include <unistd.h>
    #define NUMOS_GETPID getpid
#endif

#include "../input/KeyCodes.h"
#include "../input/LvglKeypad.h"
#include "../input/KeyboardManager.h"
#include "../input/KeySemanticResolver.h"
#include "../math/LongTask.h"
#include "../ui/BusyNotice.h"
#include "../input/PhysicalKeyRoute.h"
#include "../input/generated/ProductionKeypadMap.generated.h"
#include "../apps/CalculationApp.h"
#include "../apps/CalculusApp.h"
#include "../apps/EquationsApp.h"
#include "../apps/SettingsApp.h"          // Phase 5A: emulator-safe LVGL-native app
#include "../apps/StatisticsApp.h"        // Phase 6A: LVGL-only, pure-math (no CAS/HW)
#include "../i18n/Locale.h"               // STATISTICS-REVAMP-01: set_locale
#include "../apps/ProbabilityApp.h"       // Phase 6A: LVGL-only, pure-math (no CAS/HW)
#include "../apps/SequencesApp.h"         // Phase 7A: LVGL-only, pure-math (no CAS/HW)
#include "../apps/RegressionApp.h"        // Phase 7C: LVGL-only, pure-math (no CAS/HW)
#include "../apps/MatricesApp.h"          // MATRICES-APP-REBUILD-01: LVGL-only, static engine
#include "../fonts/StixMathFont.h"         // UI bounds walk: font identification only
#include "../ui/TutorFonts.h"              // UI bounds walk: font identification only
#include "../apps/GrapherApp.h"           // Phase 8G: LVGL-native grapher (RPN pipeline; no Giac/CAS)
#include "../apps/MathRenderVisualTestApp.h" // Candidate-only renderer verification
#if defined(NUMOS_NEO_APP_SMOKE)
#include "../apps/NeoLanguageApp.h"        // GIAC-N01 opt-in lifecycle smoke only
#endif
#include "../math/VariableManager.h"      // Phase 8B: assert_variable lee el singleton de variables
#include "../math/AngleModeRuntime.h"     // AM-01: set/assert_angle_mode (runtime DEG/RAD truth)
#include "../math/giac/GiacEngine.h"      // GIAC-C01: giac_reset script hook (opaque seam)
#include "../math/CalculationEngine.h"    // CORRECTNESS-E2E-01: serializeForGiac (dump_calc)
#include "../math/CalculationFormat.h"    // CORRECTNESS-E2E-01: format labels (dump_calc)
#include <cmath>
#include "../display/DisplayDriver.h"
#include "../ui/SplashScreen.h"
#include "../ui/MainMenu.h"
#include "../ui/StatusBar.h"              // Phase 5A: Math Showcase title bar
#include "../BuildInfo.h"                 // INTEGRATION-01: [BOOT] identity line
#include "../ui/MathRenderer.h"          // Phase 5A: MathCanvas (reuse, no geometry change)
#include "../ui/MathTypography.h"        // Phase 5A: initMathTypography()
#include "../math/MathRenderVisualCases.h" // Phase 5A: curated accepted expressions

// ════════════════════════════════════════════════════════════════════════════
// Global CAS settings (native definitions)
//
// Declarados extern en Config.h y definidos en main.cpp, pero main.cpp es
// #ifdef ARDUINO. En la simulación nativa main.cpp no se compila, así que
// definimos aquí las tres variables con los mismos tipos (Config.h:77-79) y
// los mismos valores por defecto que el firmware (main.cpp:31-33).
// ════════════════════════════════════════════════════════════════════════════
bool setting_complex_enabled  = true;
int  setting_decimal_precision = 10;
bool setting_edu_steps         = false;
uint8_t setting_brightness     = 96;

// ════════════════════════════════════════════════════════════════════════════
// DisplayDriver stubs (MainMenu almacena una referencia pero nunca la usa)
// ════════════════════════════════════════════════════════════════════════════
DisplayDriver::DisplayDriver() {}
DisplayDriver::~DisplayDriver() {}
void DisplayDriver::begin() {}
void DisplayDriver::initLvgl(void*, void*, uint32_t) {}
void DisplayDriver::lvglFlushCb(lv_display_t*, const lv_area_t*, uint8_t*) {}

// ════════════════════════════════════════════════════════════════════════════
// Constantes
//
// SCREEN_W/H son la resolucion LOGICA del dispositivo (ILI9341 320×240). NUNCA
// cambian: la textura LVGL y el "logical size" del renderer se fijan a este
// tamaño para que el emulador presente exactamente el mismo sistema de
// coordenadas que el firmware. El escalado a la ventana del PC lo gestiona SDL
// (logical size + integer scale), NO el codigo de dibujo de formulas.
// ════════════════════════════════════════════════════════════════════════════
static constexpr int SCREEN_W             = 320;  // ancho logico (NO tocar)
static constexpr int SCREEN_H             = 240;  // alto  logico (NO tocar)
#ifdef __EMSCRIPTEN__
static constexpr int DEFAULT_WINDOW_SCALE = 1;    // canvas backing store 320×240
#else
static constexpr int DEFAULT_WINDOW_SCALE = 2;    // factor por defecto (×2)
#endif

// Politica de temporizacion del bucle nativo (ver bucle principal):
//  · El reloj de LVGL es lv_tick_set_cb(SDL_GetTicks) → tiempo de pared real.
//  · El bucle duerme FRAME_DELAY_MS por iteracion para ceder CPU (sin busy-spin).
//  · Con renderer VSYNC, SDL_RenderPresent tambien limita el ritmo.
static constexpr uint32_t FRAME_DELAY_MS = 5;     // ~200 fps techo

// ════════════════════════════════════════════════════════════════════════════
// Opciones de linea de comandos (modo auto-salida para smoke-tests / CI)
//
// SOLO afectan al emulador; no existen en el firmware. El uso interactivo
// normal (sin argumentos) no cambia en absoluto: maxFrames/maxMs < 0 = sin
// limite, por lo que el bucle corre hasta cerrar la ventana, igual que antes.
// ════════════════════════════════════════════════════════════════════════════
struct EmuOptions {
    long maxFrames   = -1;                    // <0 = sin limite de frames
    long maxMs       = -1;                    // <0 = sin limite de tiempo
    int  windowScale = DEFAULT_WINDOW_SCALE;  // factor de escala de ventana
    bool headless    = false;                 // SDL_VIDEODRIVER=dummy
    bool quiet       = false;                 // silenciar logs por-tecla/iter
    // ── Phase 3B (solo emulador) ────────────────────────────────────────────
    bool deterministic       = false;         // tick sintetico de paso fijo
    long stepMs              = 16;            // ms por frame en modo determinista
    const char* screenshotPath = nullptr;     // volcar PPM al salir si != null
    // ── Phase 4A (solo emulador) ────────────────────────────────────────────
    const char* scriptPath     = nullptr;     // reproducir script .numos si != null
    // ── FIX-01/FIX-02 (solo emulador): raíz del filesystem emulado ──────────
    // Flags mutuamente excluyentes; sin flag, los runs con --script o
    // --deterministic usan un sandbox temporal limpio (FIX-02) y el uso
    // interactivo mantiene ./emulator_data (comportamiento histórico).
    const char* fsRoot       = nullptr;       // --fs-root P: usar P tal cual
    const char* fsSandboxDir = nullptr;       // --fs-sandbox-dir P: sandbox compartido
    bool        fsSandbox    = false;         // --fs-sandbox: temp limpio por-ejecución
};
static EmuOptions g_opts;

// ════════════════════════════════════════════════════════════════════════════
// Reloj sintetico para el modo determinista (Phase 3B)
//
// En modo --deterministic, LVGL NO lee el reloj de pared (SDL_GetTicks): lee
// este contador, que el bucle principal avanza un paso fijo (stepMs) por frame.
// Asi el estado de animaciones/timers pasa a ser funcion del INDICE de frame,
// reproducible entre ejecuciones y maquinas (sin jitter de SDL_Delay/VSYNC).
// La firma uint32_t(void) coincide con lv_tick_get_cb_t, igual que SDL_GetTicks,
// por lo que es un sustituto directo en lv_tick_set_cb. Inerte salvo --deterministic.
// ════════════════════════════════════════════════════════════════════════════
static uint32_t g_detTick = 0;                // ms virtuales acumulados
static uint32_t detTickCb() { return g_detTick; }

// ════════════════════════════════════════════════════════════════════════════
// Modos de la aplicación
// ════════════════════════════════════════════════════════════════════════════
enum class AppMode : uint8_t {
    EQUATIONS,      // GIAC-D01 equation solver
    SPLASH,         // Pantalla de carga con animación
    MENU,           // Launcher (grid de apps)
    CALCULATION,    // Calculadora científica
    CALCULUS,       // GIAC-E01 calculus authority surface
    SETTINGS,       // Ajustes (LVGL-native; Phase 5A, emulador)
    MATH_SHOWCASE,  // Vitrina de render matemático (Phase 5A, solo emulador)
    STATISTICS,     // Estadística (LVGL-native; Phase 6A, emulador)
    PROBABILITY,    // Probabilidad (LVGL-native; Phase 6A, emulador)
    SEQUENCES,      // Secuencias (LVGL-native; Phase 7A, emulador)
    REGRESSION,     // Regresion (LVGL-native; Phase 7C, emulador)
    MATRICES,       // Matrices (LVGL-native; launcher id 9)
    GRAPHER,        // Grapher (LVGL-native; Phase 8G, emulador)
    MATH_VISUAL,    // Full MathRenderer verification canvas
#if defined(NUMOS_NEO_APP_SMOKE)
    NEO_LANGUAGE    // Opt-in: excluded from the normal emulator whitelist
#endif
};

// ════════════════════════════════════════════════════════════════════════════
// Estado global
// ════════════════════════════════════════════════════════════════════════════
static SDL_Window*   g_window     = nullptr;
static SDL_Renderer* g_renderer   = nullptr;
static SDL_Texture*  g_texture    = nullptr;
static bool          g_quit       = false;
static AppMode       g_mode       = AppMode::SPLASH;
static bool          g_splashDone = false;   // Flag para transición diferida
static bool          g_initialized = false;
static bool          g_shutdownComplete = false;
static uint32_t      g_loopCount = 0;
static uint32_t      g_startTicks = 0;
static uint32_t      g_launcherReadyTicks = 0;
static uint32_t      g_appLaunchCount = 0;
static uint32_t      g_menuReturnCount = 0;
static double        g_frameTimesMs[512]{};
static uint32_t      g_frameTimeCount = 0;
static uint32_t      g_frameTimeCursor = 0;

// In the browser, SDL mouse/touch coordinates are converted into the immutable
// logical 320x240 coordinate space before LVGL sees them. The pointer indev is
// registered only by the Emscripten build, preserving desktop input semantics.
static lv_indev_t*   g_pointerIndev = nullptr;
static lv_point_t    g_pointerPoint = {0, 0};
static bool          g_pointerPressed = false;
static bool          g_pointerReleasePending = false;
static bool          g_pointerPressObserved = false;
static uint32_t      g_pointerReadCount = 0;
static uint32_t      g_pointerPressReadCount = 0;
static uint32_t      g_pointerDownEventCount = 0;
#ifdef __EMSCRIPTEN__
// Browser diagnostics only. These counters observe delivery/completion and the
// actual SDL presentation boundary; they never force a refresh or an app state.
static uint32_t g_pointerReleaseReadCount = 0;
static uint32_t g_pointerCompletedClickCount = 0;
static bool g_pointerReadWasPressed = false;
static uint32_t g_publishedFrameCount = 0;
static uint32_t g_logicalEventCount = 0;
static uint32_t g_logicalPressCount = 0;
static uint32_t g_logicalEventHash = 2166136261u;
#endif

// ── Teardown diferido al volver al launcher (Phase 9F) ───────────────────────
// El firmware NO destruye la app inmediatamente al volver al menu: arranca la
// animacion de fade-in del launcher y aplaza el end() ~250 ms (CLAUDE.md "Deferred
// teardown"). El emulador hacia lo contrario —end() SINCRONO y DESPUES
// g_menu->load()— y eso colgaba: lv_obj_delete() borra la pantalla de la app que
// AUN es la pantalla activa, dejando disp->act_scr colgando; el FADE_IN siguiente
// anima "desde" esa pantalla liberada y lv_timer_handler entra en bucle sobre
// memoria liberada (se reproduce al salir de CUALQUIER app LVGL-native). Replicamos
// el teardown diferido: cargamos el menu (la pantalla de la app sigue viva como
// origen del fade) y borramos la app cuando el fade ya termino. El retardo se mide
// con el MISMO reloj que la animacion (lv_tick, determinista o de pared) para ser
// correcto en ambos modos.
static bool          g_teardownPending   = false;
static AppMode       g_teardownMode      = AppMode::MENU;
static uint32_t      g_teardownStartTick = 0;
static constexpr uint32_t TEARDOWN_DELAY_MS = 260;  // > 200 ms del fade del launcher

// ── Borrado diferido del splash (MT-03) ─────────────────────────────────────
// Mismo patrón que el teardown Phase 9F de arriba: al pasar Splash→Menú el
// menú carga con FADE_IN (200 ms) DESDE la pantalla del splash, así que el
// splash debe seguir vivo hasta que el fade termine. Cuando expira el mismo
// TEARDOWN_DELAY_MS (mismo reloj lv_tick, determinista en CI), se llama a
// g_splash->destroy() y sus objetos vuelven al heap LVGL. En firmware el
// equivalente está en main.cpp (bombeo de 250 ms tras g_app.begin()).
static bool          g_splashTeardownPending   = false;
static uint32_t      g_splashTeardownStartTick = 0;

// Instancias de aplicación
static DisplayDriver    g_displayStub;        // Stub para MainMenu
static SplashScreen*    g_splash  = nullptr;
static MainMenu*        g_menu    = nullptr;
static CalculationApp*  g_calcApp = nullptr;
static CalculusApp*      g_calculusApp = nullptr;
static EquationsApp*     g_equationsApp = nullptr;
static SettingsApp*     g_settingsApp = nullptr;   // Phase 5A (emulador)
static StatisticsApp*   g_statsApp = nullptr;      // Phase 6A (emulador)
static ProbabilityApp*  g_probApp  = nullptr;      // Phase 6A (emulador)
static SequencesApp*    g_seqApp   = nullptr;      // Phase 7A (emulador)
static RegressionApp*   g_regApp   = nullptr;      // Phase 7C (emulador)
static MatricesApp*     g_matricesApp = nullptr;   // launcher id 9 (emulador)
static GrapherApp*      g_grapherApp = nullptr;    // Phase 8G (emulador)
static MathRenderVisualTestApp* g_mathVisualApp = nullptr;
#if defined(NUMOS_NEO_APP_SMOKE)
static NeoLanguageApp*  g_neoLangApp = nullptr;
static uint32_t         g_neoGiacCountSnapshot = 0;
static uint32_t         g_neoNativeCountSnapshot = 0;
#endif

// ── Math Showcase (Phase 5A, solo emulador) ─────────────────────────────────
// Identificador de app fuera del rango de tarjetas del launcher (0..21) para que
// nunca colisione con una tarjeta real: la vitrina NO es una tarjeta, se abre con
// `open_app MathShowcase`. Su estado se crea perezosamente en showcaseLoad().
static constexpr int     APPID_MATH_SHOWCASE = 100;
static lv_obj_t*         g_showcaseScreen  = nullptr;
static ui::StatusBar*    g_showcaseBar     = nullptr;
static vpam::MathCanvas* g_showcaseCanvas  = nullptr;
static lv_obj_t*         g_showcaseCaption = nullptr;
static vpam::NodePtr     g_showcaseRoot;            // AST de la expresión activa
static int               g_showcaseIndex   = 0;

// Buffer de LVGL (pantalla completa, RGB565)
// 320×240 × 2 bytes = 153 600 bytes → trivial en PC
static uint8_t g_lvBuf[SCREEN_W * SCREEN_H * sizeof(uint16_t)];

// Forward declarations
static void launchApp(int appId);
static void returnToMenu();
static void flushPendingTeardown();   // Phase 9F: teardown diferido del launcher
static void onSplashDone();
// Phase 5A: Math Showcase (definidas tras returnToMenu).
static void showcaseLoad();
static void showcaseShow(int slot);
static void showcaseEnd();

// ════════════════════════════════════════════════════════════════════════════
// sdl_flush_cb — Transfiere pixels LVGL a la SDL texture
//
// ¡IMPORTANTE! Esta función se ejecuta DENTRO de lv_timer_handler().
// NO debe llamar a SDL_RenderPresent() aquí porque bloquea (VSYNC)
// e impide que el bucle principal procese eventos SDL → "No responde".
//
// Solo actualizamos la textura (rápido). La presentación real se hace
// en el bucle principal, DESPUÉS de que lv_timer_handler() retorna.
// ════════════════════════════════════════════════════════════════════════════
static bool g_needsPresent = false;  // Flag: hay pixeles nuevos que mostrar
static uint32_t g_giacSamplesMark = 0;  // giac_samples_mark: numericSamples at the mark

static void sdl_flush_cb(lv_display_t* disp,
                          const lv_area_t* area,
                          uint8_t* px_map)
{
    const int w = lv_area_get_width(area);
    const int h = lv_area_get_height(area);

    SDL_Rect rect;
    rect.x = area->x1;
    rect.y = area->y1;
    rect.w = w;
    rect.h = h;

    // Solo copiar pixels a la textura (no bloquea)
    SDL_UpdateTexture(g_texture, &rect, px_map, w * 2);
    g_needsPresent = true;

    lv_display_flush_ready(disp);
}

static void sdl_pointer_read_cb(lv_indev_t*, lv_indev_data_t* data)
{
    ++g_pointerReadCount;
    if (g_pointerPressed) {
        ++g_pointerPressReadCount;
        g_pointerPressObserved = true;
    }
#ifdef __EMSCRIPTEN__
    else ++g_pointerReleaseReadCount;
    if (g_pointerReadWasPressed && !g_pointerPressed) ++g_pointerCompletedClickCount;
    g_pointerReadWasPressed = g_pointerPressed;
#endif
    data->point = g_pointerPoint;
    data->state = g_pointerPressed ? LV_INDEV_STATE_PRESSED
                                   : LV_INDEV_STATE_RELEASED;
}

static void updateLogicalPointer(int windowX, int windowY, bool pressed)
{
    float logicalX = 0.0f;
    float logicalY = 0.0f;
    if (g_renderer) {
#ifdef __EMSCRIPTEN__
        // SDL's Emscripten backend has already scaled DOM coordinates by the
        // canvas CSS/backing-store ratio before placing them in SDL_Event.
        logicalX = static_cast<float>(windowX);
        logicalY = static_cast<float>(windowY);
#else
        SDL_RenderWindowToLogical(g_renderer, windowX, windowY,
                                  &logicalX, &logicalY);
#endif
        g_pointerPoint.x = static_cast<lv_coord_t>(std::max(
            0.0f, std::min(static_cast<float>(SCREEN_W - 1), logicalX)));
        g_pointerPoint.y = static_cast<lv_coord_t>(std::max(
            0.0f, std::min(static_cast<float>(SCREEN_H - 1), logicalY)));
    }
    g_pointerPressed = pressed;
}

// ════════════════════════════════════════════════════════════════════════════
// mapSdlToKeyCode — Traduce SDL_Keycode a KeyCode de la calculadora
// ════════════════════════════════════════════════════════════════════════════
static KeyCode mapSdlToKeyCode(SDL_Keycode sym)
{
    switch (sym) {
        // Navegación
        case SDLK_RETURN:
        case SDLK_KP_ENTER:     return KeyCode::ENTER;
        case SDLK_UP:           return KeyCode::UP;
        case SDLK_DOWN:         return KeyCode::DOWN;
        case SDLK_LEFT:         return KeyCode::LEFT;
        case SDLK_RIGHT:        return KeyCode::RIGHT;

        // Control
        case SDLK_ESCAPE:       return KeyCode::AC;
        case SDLK_BACKSPACE:
        case SDLK_DELETE:       return KeyCode::DEL;
        // Phase 9F: HOME (volver al launcher) = 'h' o la tecla fisica Home. 'm' ya
        // NO es HOME (paso a ser LOG); QA de Grapher pidio 'h' explicitamente.
        case SDLK_h:
        case SDLK_HOME:         return KeyCode::MODE;

        // Modificadores
        case SDLK_LSHIFT:
        case SDLK_RSHIFT:       return KeyCode::SHIFT;
        case SDLK_TAB:          return KeyCode::ALPHA;
        case SDLK_INSERT:       return KeyCode::STO;    // Store (Phase 3A)

        // Dígitos, operadores, paréntesis, '=', '.', '^', '+', '-' y demás
        // CARACTERES imprimibles ya NO se mapean aquí: los entrega SDL_TEXTINPUT
        // con el símbolo resuelto por la distribución del SO (ver mapTextChar y
        // processSdlEvents). Mapearlos también por keysym duplicaría la inserción
        // (KEYDOWN + TEXTINPUT). KEYDOWN conserva solo navegación, control,
        // modificadores y los atajos de LETRA (s=SIN, p=POW, f=fracción, …).

        // Funciones y constantes (teclas de letras)
        case SDLK_s:            return KeyCode::SIN;
        case SDLK_c:            return KeyCode::COS;
        case SDLK_t:            return KeyCode::TAN;
        case SDLK_l:            return KeyCode::LN;
        // Phase 9F: 'g' = GRAPH (abre/conmuta a la pestana Graph del Grapher, y
        // abre el Grapher desde el launcher; ver dispatchKey MENU). LOG se reubica
        // a 'm' (la tecla que 'h' libera al pasar a ser HOME). Antes 'g'=LOG
        // contaminaba la navegacion del grafico.
        case SDLK_g:            return KeyCode::GRAPH;
        case SDLK_m:            return KeyCode::LOG;
        // Phase 9F: 'b' = LOG con base explicita (log_n / LOG_BASE). 'b' por "base";
        // era una tecla libre. Lo consume GrapherApp::handleExprEdit (insertLogBase)
        // y CalculationApp::insertLogBase, asi que logbase es alcanzable en vivo.
        case SDLK_b:            return KeyCode::LOG_BASE;
        case SDLK_r:            return KeyCode::SQRT;
        // 'p' = POW (Phase 9E). El circunflejo '^' exige SHIFT en teclados US, asi
        // que la potencia tambien se alcanza con 'p' (^ sigue mapeado a POW). Pi se
        // reubica de 'p' a 'o' para liberar la tecla de potencia.
        case SDLK_p:            return KeyCode::POW;
        case SDLK_o:            return KeyCode::CONST_PI;
        case SDLK_e:            return KeyCode::CONST_E;

        // Variables
        case SDLK_x:            return KeyCode::VAR_X;
        case SDLK_y:            return KeyCode::VAR_Y;

        // Ans (Phase 9A). 'a' = Ans (ultimo resultado). En vivo era el unico hueco
        // SIN alternativa: GRAPH/TABLE se alcanzan con las flechas de la barra de
        // pestanas, pero recuperar Ans no tenia tecla SDL (solo el token de script
        // "ans"). SDLK_a estaba sin mapear. KeyCode existente (KeyCodes.h:91); no se
        // anaden valores al enum. PreAns sigue siendo solo-script (ver doc).
        case SDLK_a:            return KeyCode::ANS;

        // 'f' = fraccion (Phase 9E). En NumOS la tecla de division ES la de
        // fraccion (KeyCode::DIV -> insertFraction); antes 'f' no tenia tecla en
        // vivo dedicada (iba a FREE_EQ). '/' sigue siendo equivalente.
        case SDLK_f:            return KeyCode::DIV;

        // S⇔D: F5 sigue siendo FREE_EQ aquí (no es un carácter). El '=' literal lo
        // entrega SDL_TEXTINPUT (mapTextChar) como FREE_EQ, así que SDLK_EQUALS ya
        // no se mapea por keysym (evita doble inserción y respeta la distribución).
        case SDLK_F5:           return KeyCode::FREE_EQ;

        // WHY: rebuilt apps expose Toolbox, Back and Variables as semantic
        // controls; desktop users need direct access, not replay-only names.
        case SDLK_F6:           return KeyCode::TOOLBOX;
        case SDLK_F8:           return KeyCode::BACK;
        case SDLK_v:            return KeyCode::VAR;

        // n = NEGATE
        case SDLK_n:            return KeyCode::NEGATE;

        default: return KeyCode::NONE;
    }
}

// ════════════════════════════════════════════════════════════════════════════
// mapTextChar — Traduce un CARÁCTER imprimible (de SDL_TEXTINPUT) a KeyCode
//
// SDL_TEXTINPUT entrega el carácter YA resuelto por la distribución de teclado
// del SO, con SHIFT/AltGr/dead-keys aplicados. Así no "fingimos" SHIFT: si en el
// teclado del usuario «*» se obtiene con Shift+«+» (típico en teclados ES), SDL
// nos da directamente '*' y aquí lo convertimos en MUL. Lo mismo para ( ) = etc.
//
// Solo se traducen los caracteres que la calculadora entiende (dígitos y los
// símbolos matemáticos); las LETRAS se dejan a mapSdlToKeyCode por keysym (son
// atajos de función: s=SIN, p=POW, …), por eso aquí devuelven KeyCode::NONE y el
// TEXTINPUT correspondiente se ignora sin duplicar nada.
// ════════════════════════════════════════════════════════════════════════════
static KeyCode mapTextChar(char c)
{
    switch (c) {
        case '0': return KeyCode::NUM_0;
        case '1': return KeyCode::NUM_1;
        case '2': return KeyCode::NUM_2;
        case '3': return KeyCode::NUM_3;
        case '4': return KeyCode::NUM_4;
        case '5': return KeyCode::NUM_5;
        case '6': return KeyCode::NUM_6;
        case '7': return KeyCode::NUM_7;
        case '8': return KeyCode::NUM_8;
        case '9': return KeyCode::NUM_9;
        case '+': return KeyCode::ADD;
        case '-': return KeyCode::SUB;
        case '*': return KeyCode::MUL;
        case '/': return KeyCode::DIV;
        case '^': return KeyCode::POW;
        case '=': return KeyCode::FREE_EQ;
        case '(': return KeyCode::LPAREN;
        case ')': return KeyCode::RPAREN;
        case '[': return KeyCode::LBRACKET;
        case ']': return KeyCode::RBRACKET;
        case '.': return KeyCode::DOT;
        // Desigualdades (Grapher). SDL_TEXTINPUT entrega '<'/'>' ya resueltos por
        // la distribución (en US son Shift+, y Shift+.), así que el keysym crudo no
        // se mapea — solo aquí — evitando doble inserción.
        case '<': return KeyCode::LESS;
        case '>': return KeyCode::GREATER;
        default:  return KeyCode::NONE;
    }
}

// ════════════════════════════════════════════════════════════════════════════
// scriptNameToKeyCode — Traduce un NOMBRE de tecla de script a KeyCode (Phase 4A)
//
// Vocabulario propio del replay de scripts. NO inventa KeyCodes: cada nombre se
// asigna a un KeyCode existente (los mismos que produce mapSdlToKeyCode). Nombres
// alfabeticos case-insensitive; los simbolos (+ - * / ^ . ( ) =) y los digitos se
// comparan tal cual. Nota NumOS: la tecla de division ES la de fraccion
// (KeyCode::DIV -> insertFraction, CalculationApp.cpp:344), por eso FRAC == "/".
// Devuelve KeyCode::NONE si el nombre es desconocido.
// ════════════════════════════════════════════════════════════════════════════
static KeyCode scriptNameToKeyCode(const std::string& raw)
{
    // Simbolos directos.
    if (raw == "+") return KeyCode::ADD;
    if (raw == "-") return KeyCode::SUB;
    if (raw == "*") return KeyCode::MUL;
    if (raw == "/") return KeyCode::DIV;
    if (raw == "^") return KeyCode::POW;
    if (raw == ".") return KeyCode::DOT;
    if (raw == "(") return KeyCode::LPAREN;
    if (raw == ")") return KeyCode::RPAREN;
    if (raw == "[") return KeyCode::LBRACKET;
    if (raw == "]") return KeyCode::RBRACKET;
    if (raw == "=") return KeyCode::FREE_EQ;
    // Desigualdades del Grapher (Phase 10D). KeyCode::LESS/GREATER lo consume
    // GrapherApp::handleExprEdit (insertVariable '<'/'>'); GraphModel sombrea la
    // región. Alias alfabéticos lt/less y gt/greater para scripts .numos.
    if (raw == "<") return KeyCode::LESS;
    if (raw == ">") return KeyCode::GREATER;

    // Digitos sueltos. OJO: NUM_0..NUM_9 NO son contiguos en el enum
    // (KeyCodes.h:68-77), asi que NO se puede hacer aritmetica de enum.
    if (raw.size() == 1 && raw[0] >= '0' && raw[0] <= '9') {
        switch (raw[0]) {
            case '0': return KeyCode::NUM_0;
            case '1': return KeyCode::NUM_1;
            case '2': return KeyCode::NUM_2;
            case '3': return KeyCode::NUM_3;
            case '4': return KeyCode::NUM_4;
            case '5': return KeyCode::NUM_5;
            case '6': return KeyCode::NUM_6;
            case '7': return KeyCode::NUM_7;
            case '8': return KeyCode::NUM_8;
            case '9': return KeyCode::NUM_9;
        }
    }

    // Nombres alfabeticos (case-insensitive).
    std::string n = raw;
    for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    if (n == "enter")                         return KeyCode::ENTER;
    if (n == "left")                          return KeyCode::LEFT;
    if (n == "right")                         return KeyCode::RIGHT;
    if (n == "up")                            return KeyCode::UP;
    if (n == "down")                          return KeyCode::DOWN;
    if (n == "backspace" || n == "del" ||
        n == "delete")                        return KeyCode::DEL;
    if (n == "ac" || n == "esc" ||
        n == "escape")                        return KeyCode::AC;
    if (n == "home" || n == "mode")           return KeyCode::MODE;
    if (n == "back")                           return KeyCode::BACK;
    // GRAPH (KeyCodes.h:61): app-specific function key. StatisticsApp uses it to
    // cycle Data->Stats->Graph tabs (StatisticsApp.cpp:532); on the Data tab
    // LEFT/RIGHT are column nav, so GRAPH is the only key that reaches a computed
    // tab. Needed by statistics_data_smoke.numos (Phase 6C). Emulator-only.
    if (n == "format") return KeyCode::FORMAT;
    if (n == "var") return KeyCode::VAR;
    if (n == "square") return KeyCode::SQUARE;
    if (n == "physical_frac") return KeyCode::FRAC;
    if (n == "divide") return KeyCode::DIVIDE;
    if (n == "toolbox" || n == "tools") return KeyCode::TOOLBOX;
    if (n == "steps") return KeyCode::SHOW_STEPS;
    if (n == "graph")                         return KeyCode::GRAPH;
    if (n == "x" || n == "varx")              return KeyCode::VAR_X;
    if (n == "y" || n == "vary")              return KeyCode::VAR_Y;
    if (n == "exp") return KeyCode::EXP;
    if (n == "neg_legacy") return KeyCode::NEG;
    if (n == "pow")                           return KeyCode::POW;
    if (n == "frac" || n == "fraction" ||
        n == "div")                           return KeyCode::DIV;   // DIV == fraccion
    if (n == "dot")                           return KeyCode::DOT;
    if (n == "add")                           return KeyCode::ADD;
    if (n == "sub")                           return KeyCode::SUB;
    if (n == "mul")                           return KeyCode::MUL;
    if (n == "lparen")                        return KeyCode::LPAREN;
    if (n == "rparen")                        return KeyCode::RPAREN;
    if (n == "sqrt")                          return KeyCode::SQRT;
    if (n == "sin")                           return KeyCode::SIN;
    if (n == "cos")                           return KeyCode::COS;
    if (n == "tan")                           return KeyCode::TAN;
    if (n == "ln")                            return KeyCode::LN;
    if (n == "log")                           return KeyCode::LOG;
    if (n == "pi")                            return KeyCode::CONST_PI;
    if (n == "e")                             return KeyCode::CONST_E;
    if (n == "negate" || n == "neg")          return KeyCode::NEGATE;
    if (n == "ans")                           return KeyCode::ANS;
    if (n == "preans")                        return KeyCode::PREANS;  // Phase 8B (KeyCodes.h:92)
    if (n == "shift")                         return KeyCode::SHIFT;
    if (n == "alpha")                         return KeyCode::ALPHA;
    if (n == "sto")                           return KeyCode::STO;
    if (n == "freeeq" || n == "sd")           return KeyCode::FREE_EQ;

    // Phase 8B: alias inofensivos hacia KeyCodes que YA existen en KeyCodes.h. No
    // anaden conducta nueva a ninguna app (CalculationApp no maneja EXE/TABLE/F1..F5,
    // salvo F2); solo permiten nombrarlos desde `.numos` para futuros tests (p.ej.
    // Grapher en 8E). No se anaden ni reordenan valores del enum KeyCode.
    if (n == "exe")                           return KeyCode::EXE;     // KeyCodes.h:81
    if (n == "table")                         return KeyCode::TABLE;   // KeyCodes.h:60
    if (n == "f1")                            return KeyCode::F1;      // KeyCodes.h:42
    if (n == "f2")                            return KeyCode::F2;      // KeyCodes.h:43
    if (n == "f3")                            return KeyCode::F3;      // KeyCodes.h:44
    if (n == "f4")                            return KeyCode::F4;      // KeyCodes.h:45
    if (n == "f5")                            return KeyCode::F5;      // KeyCodes.h:80

    // Phase 9A: aliases hacia KeyCodes que YA existen en KeyCodes.h y que un
    // handler de app SI consume, pero que ningun nombre de script alcanzaba aun.
    // No anaden ni reordenan valores del enum; misma politica que el bloque 8B.
    //   · log_n/logbase: LOG_BASE lo gestiona CalculationApp::insertLogBase
    //     (CalculationApp.cpp:390) pero NO estaba en ningun mapa del emulador
    //     (ni SDL ni script) -> era inalcanzable. Cierra ese hueco de paridad.
    //   · zoom: ZOOM lo gestiona GrapherApp (zoom-in, GrapherApp.cpp:2440); solo
    //     era alcanzable por el caso compartido de ADD ("+") -> ahora tiene token.
    if (n == "logbase" || n == "log_n")       return KeyCode::LOG_BASE; // KeyCodes.h:86
    if (n == "zoom")                          return KeyCode::ZOOM;     // KeyCodes.h:62

    // Phase 10D: operadores de desigualdad para inecuaciones del Grapher.
    if (n == "lt" || n == "less")             return KeyCode::LESS;     // KeyCodes.h LESS
    if (n == "gt" || n == "greater")          return KeyCode::GREATER;  // KeyCodes.h GREATER
    if (n == "equal")                         return KeyCode::EQUAL;

    return KeyCode::NONE;
}

// ════════════════════════════════════════════════════════════════════════════
// dispatchKey — Enruta UNA tecla (ya mapeada) segun el modo activo
//
// Extraido del switch(g_mode) de processSdlEvents para que TANTO la entrada SDL
// en vivo COMO el replay de scripts (Phase 4A) usen exactamente la misma ruta de
// despacho: MENU sintetiza PRESS+RELEASE para gridnav (solo en isDown), CALC
// reenvia a CalculationApp::handleKey con el caso especial MODE -> returnToMenu.
// ════════════════════════════════════════════════════════════════════════════
static void dispatchEvent(const KeyEvent& event, bool isDown)
{
    const KeyCode kc = event.code;
    const KeyAction action = event.action;
    KeyEvent modalEvent = event;
    // Logical (direct) keys only: a physical event was already resolved.
    if(event.row<0 && ui::toolbox::searching() && action!=KeyAction::RELEASE && vpam::KeyboardManager::instance().isAlpha() && kc!=KeyCode::ALPHA && kc!=KeyCode::SHIFT) {
        auto resolved=numos::input::KeySemanticResolver::resolve(kc,numos::input::InputContext::Text,action);
        if(resolved.dispatch){modalEvent.code=resolved.code;modalEvent.semanticId=uint16_t(resolved.semantic);modalEvent.text=resolved.text;}
    }
    if(ui::toolbox::handle(modalEvent))return;

    // Public logical input uses HOME directly; desktop aliases still use MODE.
    // Match the production global HOME boundary before dispatching to an app.
    if (kc == KeyCode::HOME) {
        if (action == KeyAction::PRESS && g_mode != AppMode::SPLASH && g_mode != AppMode::MENU)
            returnToMenu();
        return;
    }
    if (g_mode == AppMode::EQUATIONS && kc == KeyCode::BACK && action != KeyAction::PRESS) return;
    // Emulator parity for the demo recovery contract: BACK first unwinds the
    // app's topmost modal/state, then returns one level to the launcher.
    if (isDown && kc == KeyCode::BACK &&
        g_mode != AppMode::MENU && g_mode != AppMode::SPLASH) {
        bool consumed = false;
        switch (g_mode) {
            case AppMode::CALCULATION:
                consumed = g_calcApp && g_calcApp->navigateBack(); break;
            case AppMode::GRAPHER:
                consumed = g_grapherApp && g_grapherApp->navigateBack(); break;
            case AppMode::EQUATIONS:
                consumed = g_equationsApp && g_equationsApp->navigateBack(); break;
            case AppMode::CALCULUS:
                consumed = g_calculusApp && g_calculusApp->navigateBack(); break;
            case AppMode::SETTINGS:
                consumed = g_settingsApp && g_settingsApp->navigateBack(); break;
            case AppMode::MATRICES:
                consumed = g_matricesApp && g_matricesApp->navigateBack(); break;
            case AppMode::REGRESSION:
                consumed = g_regApp && g_regApp->navigateBack(); break;
            case AppMode::STATISTICS:
                consumed = g_statsApp && g_statsApp->navigateBack(); break;
            case AppMode::PROBABILITY:
                consumed = g_probApp && g_probApp->navigateBack(); break;
            case AppMode::SEQUENCES:
                consumed = g_seqApp && g_seqApp->navigateBack(); break;
            default: break;
        }
        if (!consumed) returnToMenu();
        return;
    }

    // Match the firmware's SystemApp global modifier routing. Calculation,
    // Calculus, and Equations own their modifier handling because their status
    // bars update immediately; every other mode still needs SHIFT/ALPHA to
    // update the shared KeyboardManager instead of silently discarding them.
    const bool appOwnsModifiers =
        g_mode == AppMode::CALCULATION ||
        g_mode == AppMode::CALCULUS ||
        g_mode == AppMode::EQUATIONS;
    if (isDown && !appOwnsModifiers && kc == KeyCode::SHIFT) {
        vpam::KeyboardManager::instance().pressShift();
        return;
    }
    if (isDown && !appOwnsModifiers && kc == KeyCode::ALPHA) {
        vpam::KeyboardManager::instance().pressAlpha();
        return;
    }

    switch (g_mode) {
        case AppMode::SPLASH:
            // Ignorar teclas durante la animación del splash
            break;

        case AppMode::MENU:
            // Solo actuamos en el down-edge (el up-edge de una flecha NO debe
            // mover de nuevo el foco, y para el resto de teclas el par
            // PRESS+RELEASE que dispara CLICKED se sintetiza aqui mismo).
            if (isDown) {
                // ── Phase 9B: paridad de navegacion con el firmware ──────────
                // Las flechas NO van por la navegacion LINEAL de grupo de LVGL;
                // se enrutan al MISMO modelo 2D de rejilla que usa el firmware en
                // SystemApp::handleKeyMenu -> MainMenu::moveFocusByDelta (cols=3,
                // wrap H/V, clamp de ultima fila; src/ui/MainMenu.cpp:151). El
                // mapeo delta es identico al del firmware:
                //   LEFT (-1,0) · RIGHT (+1,0) · UP (0,-1) · DOWN (0,+1)
                // moveFocusByDelta() llama a lv_group_focus_obj(), asi que la
                // tarjeta enfocada queda fijada en el grupo: un ENTER POSTERIOR
                // (que sigue por el camino LVGL de abajo) dispara CLICKED sobre
                // ESA tarjeta y lanza su app — exactamente como en el firmware.
                if (g_menu && (kc == KeyCode::UP   || kc == KeyCode::DOWN ||
                               kc == KeyCode::LEFT || kc == KeyCode::RIGHT)) {
                    switch (kc) {
                        case KeyCode::LEFT:  g_menu->moveFocusByDelta(-1,  0); break;
                        case KeyCode::RIGHT: g_menu->moveFocusByDelta(+1,  0); break;
                        case KeyCode::UP:    g_menu->moveFocusByDelta( 0, -1); break;
                        case KeyCode::DOWN:  g_menu->moveFocusByDelta( 0, +1); break;
                        default: break;   // inalcanzable (filtrado arriba)
                    }
                    break;
                }
                // Phase 9F: 'g' (GRAPH) abre el Grapher directamente desde el
                // launcher (atajo "g = Graph/Grapher"). Sin esto, GRAPH no tiene
                // efecto en el menu (el indev LVGL lo ignora).
                if (kc == KeyCode::GRAPH) {
                    launchApp(1);   // id 1 = Grapher
                    break;
                }
                // El resto de teclas (ENTER/AC/DEL/...) mantienen el camino LVGL:
                // el indev necesita un par PRESS+RELEASE para disparar CLICKED.
                LvglKeypad::pushKey(kc, true);    // PRESS
                LvglKeypad::pushKey(kc, false);   // RELEASE (dispara CLICKED)
            }
            break;

        case AppMode::EQUATIONS:
            if (isDown && kc == KeyCode::MODE) {
                returnToMenu();
                break;
            }
            if (g_equationsApp) {
                KeyEvent ke = event;
                g_equationsApp->handleKey(ke);
            }
            break;

        case AppMode::CALCULATION:
            // MODE → volver al launcher (solo en la pulsacion).
            if (isDown && kc == KeyCode::MODE) {
                returnToMenu();
                break;
            }
            // El resto de teclas → CalculationApp directamente, incluyendo
            // RELEASE. handleKey() lo ignora igual que en el firmware
            // (CalculationApp.cpp filtra todo lo que no sea PRESS/REPEAT).
            {
                KeyEvent ke = event;
                if (!g_opts.quiet) {
                    std::printf("[CALC] handleKey(code=%d action=%d)\n",
                                static_cast<int>(kc),
                                static_cast<int>(action));
                }
                g_calcApp->handleKey(ke);
            }
            break;

        case AppMode::CALCULUS:
            if (isDown && kc == KeyCode::MODE) {
                returnToMenu();
                break;
            }
            if (g_calculusApp) {
                KeyEvent ke = event;
                g_calculusApp->handleKey(ke);
            }
            break;

        case AppMode::SETTINGS:
            // Mismo contrato que CALCULATION: MODE vuelve al launcher; el resto
            // (incluido RELEASE) se reenvia a SettingsApp::handleKey, que filtra
            // todo lo que no sea PRESS/REPEAT igual que en el firmware.
            if (isDown && kc == KeyCode::MODE) {
                returnToMenu();
                break;
            }
            if (g_settingsApp) {
                KeyEvent ke = event;
                g_settingsApp->handleKey(ke);
            }
            break;

        case AppMode::STATISTICS:
            // Phase 6A: mismo contrato que SETTINGS — MODE vuelve al launcher; el
            // resto (incluido RELEASE) se reenvia a StatisticsApp::handleKey.
            if (isDown && kc == KeyCode::MODE) {
                returnToMenu();
                break;
            }
            if (g_statsApp) {
                KeyEvent ke = event;
                g_statsApp->handleKey(ke);
            }
            break;

        case AppMode::PROBABILITY:
            // Phase 6A: mismo contrato que SETTINGS — MODE vuelve al launcher; el
            // resto (incluido RELEASE) se reenvia a ProbabilityApp::handleKey.
            if (isDown && kc == KeyCode::MODE) {
                returnToMenu();
                break;
            }
            if (g_probApp) {
                KeyEvent ke = event;
                g_probApp->handleKey(ke);
            }
            break;

        case AppMode::SEQUENCES:
            // Phase 7A: mismo contrato que SETTINGS — MODE vuelve al launcher; el
            // resto (incluido RELEASE) se reenvia a SequencesApp::handleKey.
            if (isDown && kc == KeyCode::MODE) {
                returnToMenu();
                break;
            }
            if (g_seqApp) {
                KeyEvent ke = event;
                g_seqApp->handleKey(ke);
            }
            break;

        case AppMode::REGRESSION:
            // Phase 7C: mismo contrato que SETTINGS — MODE vuelve al launcher; el
            // resto (incluido RELEASE) se reenvia a RegressionApp::handleKey.
            if (isDown && kc == KeyCode::MODE) {
                returnToMenu();
                break;
            }
            if (g_regApp) {
                KeyEvent ke = event;
                g_regApp->handleKey(ke);
            }
            break;

        case AppMode::MATRICES:
            // Same contract as the firmware dispatcher: MODE returns to the
            // launcher, everything else reaches MatricesApp::handleKey.
            if (isDown && kc == KeyCode::MODE) {
                returnToMenu();
                break;
            }
            if (g_matricesApp) {
                KeyEvent ke = event;
                g_matricesApp->handleKey(ke);
            }
            break;

        case AppMode::GRAPHER:
            // Phase 8G: mismo contrato que SETTINGS — MODE vuelve al launcher; el
            // resto (incluido RELEASE) se reenvia a GrapherApp::handleKey, que
            // gestiona su propia jerarquia de foco (AC retrocede el foco interno).
            if (isDown && kc == KeyCode::MODE) {
                returnToMenu();
                break;
            }
            if (g_grapherApp) {
                KeyEvent ke = event;
                g_grapherApp->handleKey(ke);
            }
            break;

        case AppMode::MATH_VISUAL:
            if (isDown && kc == KeyCode::MODE) {
                returnToMenu();
                break;
            }
            if (g_mathVisualApp) {
                KeyEvent ke = event;
                g_mathVisualApp->handleKey(ke);
            }
            break;

#if defined(NUMOS_NEO_APP_SMOKE)
        case AppMode::NEO_LANGUAGE:
            if (isDown && kc == KeyCode::MODE) {
                returnToMenu();
                break;
            }
            if (g_neoLangApp) {
                KeyEvent ke = event;
                g_neoLangApp->handleKey(ke);
            }
            break;
#endif

        case AppMode::MATH_SHOWCASE:
            // MODE vuelve al launcher; IZQ/ARRIBA y DCHA/ABAJO recorren los casos
            // curados. Solo en el down-edge (una pulsacion = un paso), sin cursor
            // ni timers → captura determinista.
            if (isDown && kc == KeyCode::MODE) {
                returnToMenu();
                break;
            }
            if (isDown) {
                if (kc == KeyCode::LEFT || kc == KeyCode::UP) {
                    showcaseShow(g_showcaseIndex - 1);
                } else if (kc == KeyCode::RIGHT || kc == KeyCode::DOWN ||
                           kc == KeyCode::ENTER) {
                    showcaseShow(g_showcaseIndex + 1);
                }
            }
            break;
    }
}

// Logical (direct-to-app) key: no matrix position, no production resolver.
static void dispatchKey(KeyCode kc, KeyAction action, bool isDown)
{
    KeyEvent event{};
    event.code = kc;
    event.action = action;
    dispatchEvent(event, isDown);
}

// ════════════════════════════════════════════════════════════════════════════
// dispatchPhysical — DEVICE-INPUT-PATH-01: one matrix event, exactly as the
// firmware handles a scanned key (SystemApp::handleKey on the production
// board): RELEASE only reaches the Toolbox; an open Toolbox owns SHIFT/ALPHA;
// everything else goes through KeySemanticResolver (which owns the modifiers)
// and the resolved code, semantic id and text reach the application.
// ════════════════════════════════════════════════════════════════════════════
static KeyCode g_lastPress = KeyCode::NONE;   // to know a repeated EXE (LongTask)

static void dispatchPhysical(int row, int col, KeyAction action)
{
    KeyEvent raw{};
    raw.code = numos::input::physicalKeyCodeAt(row, col);
    raw.action = action;
    raw.row = row;
    raw.col = col;
    if (raw.code == KeyCode::NONE) return;
    if (action == KeyAction::PRESS) g_lastPress = raw.code;
    if (action == KeyAction::RELEASE) { ui::toolbox::handle(raw); return; }
    if (ui::toolbox::active() &&
        (raw.code == KeyCode::SHIFT || raw.code == KeyCode::ALPHA) &&
        ui::toolbox::handle(raw)) return;
    auto context = ui::toolbox::searching() ? numos::input::InputContext::Text
                                            : numos::input::InputContext::Math;
#if defined(NUMOS_NEO_APP_SMOKE)
    if (g_mode == AppMode::NEO_LANGUAGE) context = numos::input::InputContext::Code;
#endif
    const auto resolved = numos::input::KeySemanticResolver::resolve(raw.code, context, action);
    if (!resolved.dispatch) return;
    KeyEvent event = raw;
    event.code = resolved.code;
    event.semanticId = static_cast<uint16_t>(resolved.semantic);
    event.text = resolved.text;
    dispatchEvent(event, action == KeyAction::PRESS);
}

static void tapPhysical(int row, int col)
{
    dispatchPhysical(row, col, KeyAction::PRESS);
    dispatchPhysical(row, col, KeyAction::RELEASE);
}

// Latch the modifier plane a logical key needs (unless already latched).
static void latchPhysicalModifiers(const numos::input::PhysicalKeyRoute& route)
{
    const auto& km = vpam::KeyboardManager::instance();
    if (route.shift && !km.isShift()) {
        const auto shift = numos::input::physicalRouteFor(KeyCode::SHIFT);
        tapPhysical(shift.row, shift.col);
    }
    if (route.alpha && !km.isAlpha()) {
        const auto alpha = numos::input::physicalRouteFor(KeyCode::ALPHA);
        tapPhysical(alpha.row, alpha.col);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Keys while something is being calculated (LongTask). The calculator reads its
// keypad in another task; here the calculation itself looks at the SDL events
// every few milliseconds. In the browser nothing arrives before it ends.
// ════════════════════════════════════════════════════════════════════════════
struct BusyKey { int row, col; };
static std::deque<BusyKey> g_whileBusy;    // while_busy: pressed in the next calculation
static std::deque<BusyKey> g_afterBusy;    // kept, in order, for when it ends

static void whileCalculating()
{
    using numos::LongTask;
    using Fate = LongTask::KeyFate;
    for (; !g_whileBusy.empty(); g_whileBusy.pop_front()) {
        const BusyKey key = g_whileBusy.front();
        const KeyCode code = numos::input::physicalKeyCodeAt(key.row, key.col);
        const Fate fate = LongTask::press(code, LongTask::isExe(g_lastPress));
        g_lastPress = code;
        if (fate == Fate::Deliver || fate == Fate::CancelAndDeliver) g_afterBusy.push_back(key);
    }
    SDL_PumpEvents();
    static SDL_Event events[128];
    const int n = SDL_PeepEvents(events, 128, SDL_GETEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT);
    // What stays is examined again the next time, from the same start.
    KeyCode last = g_lastPress;
    for (int i = 0; i < n; ++i) {
        const SDL_Event& e = events[i];
        if (e.type == SDL_TEXTINPUT) last = KeyCode::NONE;
        const KeyCode code = e.type == SDL_KEYDOWN && !e.key.repeat ? mapSdlToKeyCode(e.key.keysym.sym) : KeyCode::NONE;
        if (code != KeyCode::NONE) {
            const Fate fate = LongTask::press(code, LongTask::isExe(last));
            last = code;
            if (fate == Fate::Cancel || fate == Fate::Ignore) continue;
        }
        SDL_PushEvent(&events[i]);
    }
}

static void deliverKeptKeys()
{
    while (!g_afterBusy.empty()) {
        const BusyKey key = g_afterBusy.front();
        g_afterBusy.pop_front();
        tapPhysical(key.row, key.col);
    }
}

// The notice cannot wait for the end of the frame: that is after the calculation.
static void flushNow(lv_display_t* disp, const lv_area_t* area, uint8_t* pixels)
{
    sdl_flush_cb(disp, area, pixels);
    if (!g_renderer) return;
    SDL_RenderClear(g_renderer);
    SDL_RenderCopy(g_renderer, g_texture, nullptr, nullptr);
    SDL_RenderPresent(g_renderer);
}

// ════════════════════════════════════════════════════════════════════════════
// processSdlEvents — Procesa eventos SDL y los enruta según el modo activo
// ════════════════════════════════════════════════════════════════════════════
static void processSdlEvents()
{
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) {
            g_quit = true;
            return;
        }

#ifdef __EMSCRIPTEN__
        if (ev.type == SDL_MOUSEMOTION) {
            updateLogicalPointer(ev.motion.x, ev.motion.y, g_pointerPressed);
            continue;
        }
        if (ev.type == SDL_MOUSEBUTTONDOWN ||
            ev.type == SDL_MOUSEBUTTONUP) {
            if (ev.button.button == SDL_BUTTON_LEFT) {
                if (ev.type == SDL_MOUSEBUTTONDOWN) {
                    ++g_pointerDownEventCount;
                    g_pointerReleasePending = false;
                    g_pointerPressObserved = false;
                    updateLogicalPointer(ev.button.x, ev.button.y, true);
                } else {
                    // Browser click down/up commonly coalesce before LVGL's
                    // next read. Preserve PRESS for this frame; release after
                    // lv_timer_handler so LVGL observes both edges.
                    updateLogicalPointer(ev.button.x, ev.button.y, true);
                    g_pointerReleasePending = true;
                }
            }
            continue;
        }
#endif

        // ── Entrada de TEXTO (SDL_TEXTINPUT) ────────────────────────────────
        // El SO ya resolvió la distribución de teclado, SHIFT, AltGr y dead-keys:
        // aquí llega el CARÁCTER final. Traducimos dígitos y símbolos matemáticos
        // (+ - * / ^ = ( ) .) a su KeyCode y los despachamos como una pulsación.
        // Así Shift+«tecla» produce el símbolo que el teclado del usuario asocia a
        // esa combinación (p. ej. en un teclado ES, Shift+«+» → «*»), sin que el
        // emulador finja SHIFT. No hay RELEASE de texto, pero las apps lo ignoran
        // para estas teclas; la auto-repetición del SO reemite TEXTINPUT (PRESS),
        // que es justo lo deseado al mantener pulsada una tecla.
        if (ev.type == SDL_TEXTINPUT) {
            if (ui::toolbox::text(ev.text.text)) continue;
            for (const char* p = ev.text.text; *p; ++p) {
                const KeyCode tkc = mapTextChar(*p);
                if (tkc == KeyCode::NONE) continue;  // letras/otros → vía keysym
                if (!g_opts.quiet) {
                    std::printf("[KEY] TEXT='%c' code=%d action=PRESS\n",
                                *p, static_cast<int>(tkc));
                }
                dispatchKey(tkc, KeyAction::PRESS, true);
            }
            continue;
        }

        // Procesar pulsacion (KEYDOWN) Y liberacion (KEYUP). Antes solo KEYDOWN.
        if (ev.type != SDL_KEYDOWN && ev.type != SDL_KEYUP) continue;

        const bool        isDown   = (ev.type == SDL_KEYDOWN);
        const bool        isRepeat = isDown && (ev.key.repeat != 0);
        const SDL_Keycode sym      = ev.key.keysym.sym;

        // WHY: focused text belongs exclusively to SDL_TEXTINPUT. Letter
        // shortcuts (notably h -> HOME) and OS Shift must not leak from a query.
        if (ui::toolbox::active() && ((sym >= 0x20 && sym < 0x7f) ||
            sym == SDLK_LSHIFT || sym == SDLK_RSHIFT)) continue;
        KeyCode kc = mapSdlToKeyCode(sym);
        if (kc == KeyCode::NONE) {
            // Los CARACTERES imprimibles (dígitos/símbolos) ya no se mapean por
            // keysym: los entrega SDL_TEXTINPUT (arriba). Para no llenar el log de
            // "sin-mapear" en cada dígito, solo se reporta si la tecla NO es un
            // carácter imprimible (p. ej. una F-key o tecla multimedia real).
            const bool printable = (sym >= 0x20 && sym < 0x7F);
            if (!g_opts.quiet && !printable) {
                std::printf("[KEY] sin-mapear SDL=%s (%s)\n",
                            SDL_GetKeyName(sym), isDown ? "down" : "up");
            }
            continue;
        }

        // KeyAction fiel al firmware:
        //   KEYDOWN nuevo     → PRESS
        //   KEYDOWN repetido  → REPEAT  (auto-repeticion del SO; INTENCIONADO,
        //                       igual que el driver Keyboard de hardware. No es
        //                       un "doble PRESS": CalculationApp distingue ambos)
        //   KEYUP             → RELEASE
        const KeyAction action = !isDown  ? KeyAction::RELEASE
                               : isRepeat ? KeyAction::REPEAT
                                          : KeyAction::PRESS;

        if (!g_opts.quiet) {
            const char* modeStr = (g_mode == AppMode::SPLASH) ? "SPLASH"
                                : (g_mode == AppMode::MENU)   ? "MENU"
                                                              : "CALC";
            const char* actStr  = (action == KeyAction::PRESS)  ? "PRESS"
                                : (action == KeyAction::REPEAT) ? "REPEAT"
                                                                : "RELEASE";
            std::printf("[KEY] SDL=%s code=%d action=%s mode=%s\n",
                        SDL_GetKeyName(sym), static_cast<int>(kc),
                        actStr, modeStr);
        }

        // Despacho compartido con el replay de scripts (Phase 4A).
        dispatchKey(kc, action, isDown);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Gestión del ciclo de vida de las aplicaciones
// ════════════════════════════════════════════════════════════════════════════

/**
 * Callback del SplashScreen: se ejecuta cuando la animación termina.
 *
 * ¡IMPORTANTE! Este callback se ejecuta DENTRO de lv_timer_handler()
 * (vía lv_anim completed_cb). Crear objetos LVGL pesados aquí corrompe
 * el pipeline de renderizado y congela la ventana.
 *
 * Solución: solo levantamos un flag. El bucle principal hace la
 * transición real FUERA del contexto de LVGL.
 */
static void onSplashDone()
{
    std::printf("[SPLASH] Animacion completada -> flag diferido\n");
    g_splashDone = true;
}

/**
 * Crea las apps y carga el MainMenu.
 * Se llama desde el bucle principal cuando g_splashDone == true.
 */
static void transitionToMenu()
{
    std::printf("[TRANSITION] Creando apps y launcher...\n");

    // Crear la calculadora (pre-crear pantalla para lanzamiento rápido)
    g_calcApp = new CalculationApp();
    g_calcApp->begin();
    g_calculusApp = new CalculusApp();
    // Equations is created lazily so its object-heavy tutor UI does not
    // compete with the launcher until explicitly opened.
    g_equationsApp = new EquationsApp();

    // Phase 5A: SettingsApp (LVGL-native). begin() perezoso: su pantalla se crea
    // en el primer load() (SettingsApp::load llama a begin() si hace falta).
    g_settingsApp = new SettingsApp();

    // Phase 6A: Statistics & Probability (LVGL-native). Mismo patron perezoso que
    // SettingsApp: solo se construye el objeto; su pantalla se crea en el primer
    // load() (cada *App::load() llama a begin() si hace falta).
    g_statsApp = new StatisticsApp();
    g_probApp  = new ProbabilityApp();

    // Phase 7A: SequencesApp (LVGL-native). Mismo patron perezoso: solo se construye
    // el objeto; su pantalla se crea en el primer load() (load() llama a begin()).
    g_seqApp   = new SequencesApp();

    // Phase 7C: RegressionApp (LVGL-native). Mismo patron perezoso: solo se construye
    // el objeto; su pantalla se crea en el primer load() (load() llama a begin()).
    g_regApp   = new RegressionApp();
    g_matricesApp = new MatricesApp();   // lazy: begin() on first load()

    // Phase 8G: GrapherApp (LVGL-native). Mismo patron perezoso: solo se construye
    // el objeto (sin begin(), para no agotar el heap LVGL al arranque); su pantalla
    // se crea en el primer load() (GrapherApp::load() llama a begin() si hace falta).
    g_grapherApp = new GrapherApp();
    g_mathVisualApp = new MathRenderVisualTestApp();
#if defined(NUMOS_NEO_APP_SMOKE)
    // Opt-in only: the full Neo stack still contains native file() routes
    // outside the emulator LittleFS sandbox. This smoke never invokes them.
    g_neoLangApp = new NeoLanguageApp();
#endif

    // Crear y mostrar el MainMenu
    g_menu = new MainMenu(g_displayStub);
    g_menu->create();
    g_menu->setLaunchCallback(launchApp);
    g_menu->load();

    // Conectar el teclado LVGL al grupo del menú
    lv_indev_set_group(LvglKeypad::indev(), g_menu->group());
    g_mode = AppMode::MENU;
    std::printf("[MENU] Launcher cargado — flechas + ENTER para navegar\n");
}

/**
 * Callback del MainMenu: lanza la app seleccionada.
 * @param appId  ID de la app (0 = Calculation, 1 = Grapher, etc.)
 */
static void launchApp(int appId)
{
    std::printf("[APP] Lanzando app %d\n", appId);
    ++g_appLaunchCount;

    // Si volvimos al menu hace poco y aun queda un teardown diferido, resuelvelo
    // antes de lanzar otra app (no dejar la pantalla anterior a medias).
    flushPendingTeardown();

    switch (appId) {
        case 0: // Calculation
            g_calcApp->load();
            g_mode = AppMode::CALCULATION;
            std::printf("[APP] CalculationApp activa — escribe con el teclado\n");
            break;

        case 1: // Grapher (LVGL-native; Phase 8G, mismo id que la tarjeta del launcher)
            if (g_grapherApp) {
                g_grapherApp->load();
                g_mode = AppMode::GRAPHER;
                std::printf("[APP] GrapherApp activa\n");
            }
            break;

        case 2: // Equations
            if (g_equationsApp) {
                g_equationsApp->load();
                g_mode = AppMode::EQUATIONS;
                std::printf("[APP] EquationsApp activa\n");
            }
            break;

        case 3: // Calculus
            if (g_calculusApp) {
                g_calculusApp->load();
                g_mode = AppMode::CALCULUS;
                std::printf("[APP] CalculusApp activa\n");
            }
            break;

        case 4: // Statistics (LVGL-native; Phase 6A, mismo id que la tarjeta del launcher)
            if (g_statsApp) {
                g_statsApp->load();
                g_mode = AppMode::STATISTICS;
                std::printf("[APP] StatisticsApp activa\n");
            }
            break;

        case 5: // Probability (LVGL-native; Phase 6A, mismo id que la tarjeta del launcher)
            if (g_probApp) {
                g_probApp->load();
                g_mode = AppMode::PROBABILITY;
                std::printf("[APP] ProbabilityApp activa\n");
            }
            break;

        case 6: // Regression (LVGL-native; Phase 7C, mismo id que la tarjeta del launcher)
            if (g_regApp) {
                g_regApp->load();
                g_mode = AppMode::REGRESSION;
                std::printf("[APP] RegressionApp activa\n");
            }
            break;

        case 9: // Matrices (LVGL-native; same id as the launcher card)
            if (g_matricesApp) {
                g_matricesApp->load();
                g_mode = AppMode::MATRICES;
                std::printf("[APP] MatricesApp activa\n");
            }
            break;

        case 7: // Sequences (LVGL-native; Phase 7A, mismo id que la tarjeta del launcher)
            if (g_seqApp) {
                g_seqApp->load();
                g_mode = AppMode::SEQUENCES;
                std::printf("[APP] SequencesApp activa\n");
            }
            break;

        case 20: // Full MathRenderer verification app
            if (g_mathVisualApp) {
                g_mathVisualApp->load();
                g_mode = AppMode::MATH_VISUAL;
                std::printf("[APP] Math Visual activa\n");
            }
            break;

        case 10: // Settings (LVGL-native; mismo id que la tarjeta del launcher)
            if (g_settingsApp) {
                g_settingsApp->load();
                g_mode = AppMode::SETTINGS;
                std::printf("[APP] SettingsApp activa\n");
            }
            break;

#if defined(NUMOS_NEO_APP_SMOKE)
        case 18: // NeoLanguage production launcher id
            if (g_neoLangApp) {
                g_neoLangApp->load();
                g_mode = AppMode::NEO_LANGUAGE;
                std::printf("[APP] NeoLanguageApp activa (opt-in smoke)\n");
            }
            break;
#endif

        case APPID_MATH_SHOWCASE: // Math Showcase (solo emulador)
            showcaseLoad();
            g_mode = AppMode::MATH_SHOWCASE;
            std::printf("[APP] Math Showcase activa — IZQ/DCHA cambia de caso\n");
            break;

        default:
            std::printf("[APP] App %d no implementada en simulador\n", appId);
            break;
    }
}

/**
 * Destruye (y, para Calculation, re-crea) la pantalla de la app `m`.
 *
 * Es el "end()" diferido del teardown: se ejecuta FUERA de lv_timer_handler y
 * SOLO cuando la pantalla de la app ya NO es la activa (el fade-in del launcher
 * ya termino), de modo que lv_obj_delete() nunca borra la pantalla activa ni deja
 * disp->act_scr colgando. Idempotente: cada *App::end() guarda con `if (_screen)`.
 */
static void performAppTeardown(AppMode m)
{
    switch (m) {
        case AppMode::EQUATIONS:
            if (g_equationsApp) g_equationsApp->end();
            break;
        case AppMode::CALCULATION:
            if (g_calcApp) {
                g_calcApp->end();
                g_calcApp->begin();   // Pre-crear para la próxima vez
            }
            break;
        case AppMode::CALCULUS:
            if (g_calculusApp) g_calculusApp->end();
            break;
        case AppMode::SETTINGS:
            // SettingsApp::load() vuelve a llamar begin() perezosamente.
            if (g_settingsApp) g_settingsApp->end();
            break;
        case AppMode::STATISTICS:
            // Phase 6A: StatisticsApp::load() vuelve a llamar begin() perezosamente.
            if (g_statsApp) g_statsApp->end();
            break;
        case AppMode::PROBABILITY:
            // Phase 6A: ProbabilityApp::load() vuelve a llamar begin() perezosamente.
            if (g_probApp) g_probApp->end();
            break;
        case AppMode::SEQUENCES:
            // Phase 7A: SequencesApp::load() vuelve a llamar begin() perezosamente.
            if (g_seqApp) g_seqApp->end();
            break;
        case AppMode::REGRESSION:
            // Phase 7C: RegressionApp::load() vuelve a llamar begin() perezosamente.
            if (g_regApp) g_regApp->end();
            break;
        case AppMode::MATRICES:
            if (g_matricesApp) g_matricesApp->end();
            break;
        case AppMode::GRAPHER:
            // Phase 8G: GrapherApp::load() vuelve a llamar begin() perezosamente.
            if (g_grapherApp) g_grapherApp->end();
            break;
        case AppMode::MATH_VISUAL:
            if (g_mathVisualApp) g_mathVisualApp->end();
            break;
#if defined(NUMOS_NEO_APP_SMOKE)
        case AppMode::NEO_LANGUAGE:
            if (g_neoLangApp) g_neoLangApp->end();
            break;
#endif
        case AppMode::MATH_SHOWCASE:
            showcaseEnd();
            break;
        default:
            break;
    }
}

static bool screenTransitionIdle()
{
    lv_display_t* display = lv_display_get_default();
    return !display ||
           (lv_display_get_screen_loading(display) == nullptr &&
            lv_display_get_screen_prev(display) == nullptr);
}

// Si hay un teardown diferido pendiente, ejecutalo YA (la pantalla de la app ya
// no es la activa). Se llama antes de lanzar otra app o al cerrar.
static void flushPendingTeardown()
{
    if (!g_teardownPending || !screenTransitionIdle()) return;
    g_teardownPending = false;
    performAppTeardown(g_teardownMode);
}

/**
 * Vuelve al launcher desde cualquier app.
 *
 * Teardown DIFERIDO (Phase 9F): NO destruye la pantalla de la app aqui. Arranca el
 * fade-in del launcher con la pantalla de la app AUN viva (origen valido del fade)
 * y agenda su end() para cuando el fade termine (ver bucle principal). Asi nunca se
 * borra la pantalla activa bajo la animacion → no hay use-after-free ni cuelgue.
 */
static void returnToMenu()
{
    ++g_menuReturnCount;
    std::printf("[APP] Volviendo al launcher\n");

    // Salvaguarda: si quedara un teardown pendiente de una vuelta anterior,
    // resuelvelo antes de agendar el nuevo (no deberia ocurrir en uso normal).
    flushPendingTeardown();

    // Agenda el teardown de la app activa para despues del fade del launcher.
    if (g_mode != AppMode::MENU && g_mode != AppMode::SPLASH) {
        g_teardownMode      = g_mode;
        g_teardownPending   = true;
        g_teardownStartTick = lv_tick_get();
    }

    // Resetear modificadores de teclado (SHIFT/ALPHA/STO)
    LvglKeypad::forceReleaseAll();
    vpam::KeyboardManager::instance().reset();

    g_menu->load();   // fade-in; la pantalla de la app sigue viva como origen
    lv_indev_set_group(LvglKeypad::indev(), g_menu->group());
    g_mode = AppMode::MENU;
    std::printf("[MENU] Launcher restaurado\n");
}

// ════════════════════════════════════════════════════════════════════════════
// Math Showcase (Phase 5A) — SOLO emulador
//
// Muestra un subconjunto CURADO de los MathRenderVisualCases ACEPTADOS, dibujados
// con el MISMO MathCanvas que usa el firmware, con el cursor APAGADO (sin
// parpadeo → captura determinista), sin overlays de diagnostico y sin logs por
// caso. NO construye geometria nueva: reutiliza tal cual los builders aceptados de
// src/math/MathRenderVisualCases.cpp. Es independiente del MathRenderVisualTestApp
// de validacion (que vuelca metricas por serial y vive tras NUMOS_MATH_VISUAL_VERIFY).
// ════════════════════════════════════════════════════════════════════════════

// Casos curados (en el orden de presentacion pedido). Cada id existe en
// mathRenderVisualCases() (MathRenderVisualCases.cpp:158-178); se resuelven por id
// para reutilizar EXACTAMENTE la geometria aceptada.
static const char* const kShowcaseIds[] = {
    "mixed_row_fraction_power",     // 1 + 2/3 + x^2
    "photo_2_plus_2_over_2",        // 2 + 2/2
    "power_2_squared",              // 2^2
    "power_x_ten",                  // x^10
    "power_fraction_base_squared",  // (2/3)^2
    "power_two_half",               // 2^(1/2)
    "nested_fraction",              // (1 + 1/2) / (x + 3)  (fraccion anidada)
};
static constexpr int kShowcaseCount =
    static_cast<int>(sizeof(kShowcaseIds) / sizeof(kShowcaseIds[0]));

static const vpam::MathRenderVisualCase* showcaseCaseAt(int slot)
{
    const vpam::MathRenderVisualCase* cases = vpam::mathRenderVisualCases();
    const std::size_t n = vpam::mathRenderVisualCaseCount();
    for (std::size_t i = 0; i < n; ++i) {
        if (std::strcmp(cases[i].id, kShowcaseIds[slot]) == 0) return &cases[i];
    }
    return nullptr;
}

static void showcaseShow(int slot)
{
    if (kShowcaseCount <= 0 || !g_showcaseCanvas) return;
    if (slot < 0)               slot = kShowcaseCount - 1;
    if (slot >= kShowcaseCount) slot = 0;
    g_showcaseIndex = slot;

    const vpam::MathRenderVisualCase* vc = showcaseCaseAt(slot);
    if (!vc) return;

    // Orden de llamadas IDENTICO al consumidor probado y aceptado
    // (MathRenderVisualTestApp::showCase, CursorMode::Off): desconectar antes de
    // que el unique_ptr libere el AST anterior, reconstruir, fijar expresion con
    // cursor nullptr (sin parpadeo), estilo y reset de scroll.
    g_showcaseCanvas->setExpression(nullptr, nullptr);
    g_showcaseRoot = vc->build();
    vpam::NodeRow* rootRow = static_cast<vpam::NodeRow*>(g_showcaseRoot.get());

    g_showcaseCanvas->stopCursorBlink();
    g_showcaseCanvas->setExpression(rootRow, nullptr);   // cursor OFF → determinista
    g_showcaseCanvas->setMathStyle(vc->style);
    g_showcaseCanvas->resetScroll();
    g_showcaseCanvas->invalidate();

    if (g_showcaseCaption) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%d/%d   %s",
                      slot + 1, kShowcaseCount, vc->label);
        lv_label_set_text(g_showcaseCaption, buf);
    }
}

static void showcaseBuild()
{
    if (g_showcaseScreen) return;
    ui::initMathTypography();   // idempotente; CalculationApp ya lo hizo

    g_showcaseScreen = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(g_showcaseScreen, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(g_showcaseScreen, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_remove_flag(g_showcaseScreen, LV_OBJ_FLAG_SCROLLABLE);

    g_showcaseBar = new ui::StatusBar();
    g_showcaseBar->create(g_showcaseScreen);
    g_showcaseBar->setTitle("Math Showcase");
    g_showcaseBar->setBatteryLevel(100);

    const int barH = ui::StatusBar::HEIGHT + 8;

    g_showcaseCanvas = new vpam::MathCanvas();
    g_showcaseCanvas->create(g_showcaseScreen);
    g_showcaseCanvas->setAutoHeightEnabled(false);
    lv_obj_set_pos(g_showcaseCanvas->obj(), 0, barH);
    lv_obj_set_size(g_showcaseCanvas->obj(), SCREEN_W, SCREEN_H - barH - 40);
    lv_obj_set_style_bg_opa(g_showcaseCanvas->obj(), LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(g_showcaseCanvas->obj(), 0, LV_PART_MAIN);

    // Pie de pagina limpio (texto, no overlay) con el caso actual.
    // Phase 7I: leyenda de texto plano → lv_font_montserrat_14. El nombre del caso
    // (vc->label, p.ej. "1 + 2/3 + x^2") lleva espacios, y stix_math_18 no tiene
    // glifo U+0020; con LV_USE_FONT_PLACEHOLDER se pintaba un tofu por cada espacio.
    // La expresion matematica sigue dibujandose con MathCanvas (sin cambios).
    g_showcaseCaption = lv_label_create(g_showcaseScreen);
    lv_obj_set_style_text_font(g_showcaseCaption, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_color(g_showcaseCaption, lv_color_hex(0x808080), LV_PART_MAIN);
    lv_obj_set_width(g_showcaseCaption, SCREEN_W - 24);
    lv_label_set_long_mode(g_showcaseCaption, LV_LABEL_LONG_CLIP);
    lv_obj_set_pos(g_showcaseCaption, 12, SCREEN_H - 30);
}

static void showcaseLoad()
{
    showcaseBuild();
    g_showcaseIndex = 0;
    showcaseShow(0);
    lv_screen_load_anim(g_showcaseScreen, LV_SCREEN_LOAD_ANIM_FADE_IN, 200, 0, false);
}

static void showcaseEnd()
{
    if (g_showcaseCanvas) {
        g_showcaseCanvas->setExpression(nullptr, nullptr);
        g_showcaseCanvas->destroy();
        delete g_showcaseCanvas;
        g_showcaseCanvas = nullptr;
    }
    g_showcaseRoot.reset();
    if (g_showcaseBar) {
        g_showcaseBar->destroy();     // nulifica antes de borrar la pantalla padre
        delete g_showcaseBar;
        g_showcaseBar = nullptr;
    }
    if (g_showcaseScreen) {
        lv_obj_delete(g_showcaseScreen);
        g_showcaseScreen  = nullptr;
        g_showcaseCaption = nullptr;
    }
}

// ════════════════════════════════════════════════════════════════════════════
//   parseArgs / printUsage — opciones de auto-salida (smoke-tests / CI)
// ════════════════════════════════════════════════════════════════════════════
static void printUsage(const char* prog)
{
    std::printf(
        "Uso: %s [opciones]\n"
        "  --frames N       ejecuta N iteraciones del bucle y sale limpiamente\n"
        "  --run-for-ms N   ejecuta ~N ms (reloj real) y sale limpiamente\n"
        "  --scale N        escala de ventana entera 1..8 (def. %d)\n"
        "  --headless       sin ventana (SDL_VIDEODRIVER=dummy), util en CI\n"
        "  --quiet          silencia el log por-tecla/por-iteracion\n"
        "  --deterministic  tick sintetico de paso fijo (reproducible); usar con --frames\n"
        "  --step-ms N      ms virtuales por frame en --deterministic 1..1000 (def. %d)\n"
        "  --screenshot P   vuelca el frame final 320x240 a un PPM (P6) en la ruta P\n"
        "  --dump-frame P   alias de --screenshot\n"
        "  --script P       reproduce un script de entrada determinista (.numos) desde P\n"
        "  --fs-root P      usa P como raiz del filesystem emulado (sin copia)\n"
        "  --fs-sandbox     raiz temporal limpia por ejecucion (borrada al salir con exit 0)\n"
        "  --fs-sandbox-dir P  raiz compartida P (se crea si falta; nunca se borra)\n"
        "                   Sin flag de fs: --script/--deterministic usan sandbox temporal;\n"
        "                   el uso interactivo usa ./emulator_data (persistente local).\n"
        "  --help, -h       muestra esta ayuda y sale\n",
        prog, DEFAULT_WINDOW_SCALE, 16);
}

static bool parseArgs(int argc, char** argv, EmuOptions& opt)
{
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        auto needVal = [&](long& dst) {
            if (i + 1 < argc) dst = std::atol(argv[++i]);
            else std::fprintf(stderr, "[ARGS] %s requiere un valor\n", a);
        };
        auto needStr = [&](const char*& dst) {
            if (i + 1 < argc) dst = argv[++i];
            else std::fprintf(stderr, "[ARGS] %s requiere un valor\n", a);
        };
        if      (std::strcmp(a, "--frames") == 0)     needVal(opt.maxFrames);
        else if (std::strcmp(a, "--run-for-ms") == 0) needVal(opt.maxMs);
        else if (std::strcmp(a, "--scale") == 0) {
            long s = opt.windowScale; needVal(s);
            if (s >= 1 && s <= 8) opt.windowScale = static_cast<int>(s);
            else std::fprintf(stderr, "[ARGS] --scale fuera de rango (1..8)\n");
        }
        else if (std::strcmp(a, "--headless") == 0)   opt.headless = true;
        else if (std::strcmp(a, "--quiet") == 0)      opt.quiet = true;
        else if (std::strcmp(a, "--deterministic") == 0) opt.deterministic = true;
        else if (std::strcmp(a, "--step-ms") == 0) {
            long s = opt.stepMs; needVal(s);
            if (s >= 1 && s <= 1000) opt.stepMs = s;
            else std::fprintf(stderr, "[ARGS] --step-ms fuera de rango (1..1000)\n");
        }
        else if (std::strcmp(a, "--screenshot") == 0 ||
                 std::strcmp(a, "--dump-frame") == 0) needStr(opt.screenshotPath);
        else if (std::strcmp(a, "--script") == 0)     needStr(opt.scriptPath);
        else if (std::strcmp(a, "--fs-root") == 0)    needStr(opt.fsRoot);
        else if (std::strcmp(a, "--fs-sandbox-dir") == 0) needStr(opt.fsSandboxDir);
        else if (std::strcmp(a, "--fs-sandbox") == 0) opt.fsSandbox = true;
        else if (std::strcmp(a, "--help") == 0 ||
                 std::strcmp(a, "-h") == 0) { printUsage(argv[0]); return false; }
        else std::fprintf(stderr, "[ARGS] opcion desconocida: %s\n", a);
    }
    return true;
}

// ════════════════════════════════════════════════════════════════════════════
//   resolveFsRoot — raíz del filesystem emulado (FIX-01/FIX-02, SANDBOX §B.1)
//
// Precedencia: --fs-sandbox-dir (compartido, roundtrip) > --fs-root (directo)
// > --fs-sandbox (temp limpio). Sin flag: los runs con --script o
// --deterministic usan un sandbox temporal limpio por-ejecución (FIX-02:
// ningún test puede leer/ensuciar el estado del repo); el uso interactivo
// mantiene ./emulator_data para conservar variables locales durables.
// El sandbox temporal se borra al salir con exit 0 y se RETIENE (ruta ya
// impresa en el banner [FS]) en salidas con error, para inspección post-mortem.
// Flags en conflicto → exit 2 antes de inicializar SDL (mismo contrato
// fail-fast que la validación de scripts).
// ════════════════════════════════════════════════════════════════════════════
static std::string g_fsRootResolved;             // raíz efectiva del run
static bool        g_fsSandboxEphemeral = false; // borrar al salir con exit 0

static bool resolveFsRoot()
{
    namespace fs = std::filesystem;
#ifdef __EMSCRIPTEN__
    // JavaScript has already created /numos and either hydrated an IDBFS mount
    // or selected a MEMFS fallback before it invokes main(). C++ remains
    // unaware of IndexedDB and only receives the established LittleFS root.
    g_fsRootResolved = "/numos";
    std::error_code webEc;
    fs::create_directories(g_fsRootResolved, webEc);
    if (webEc) {
        std::fprintf(stderr, "[FS] no se pudo crear MEMFS /numos: %s\n",
                     webEc.message().c_str());
        return false;
    }
    LittleFSClass::setRoot(g_fsRootResolved.c_str());
    std::printf("[FS] root=/numos mode=browser-managed\n");
    return true;
#endif
    const int nFlags = (g_opts.fsRoot ? 1 : 0) +
                       (g_opts.fsSandboxDir ? 1 : 0) +
                       (g_opts.fsSandbox ? 1 : 0);
    if (nFlags > 1) {
        std::fprintf(stderr,
            "[FS] --fs-root, --fs-sandbox y --fs-sandbox-dir son mutuamente excluyentes\n");
        return false;
    }

    const char* mode = "direct";
    std::error_code ec;
    if (g_opts.fsSandboxDir) {
        // Sandbox compartido entre procesos (roundtrip): crea si falta, nunca borra.
        mode = "shared";
        g_fsRootResolved = g_opts.fsSandboxDir;
        fs::create_directories(g_fsRootResolved, ec);
        if (ec) {
            std::fprintf(stderr, "[FS] no se pudo crear --fs-sandbox-dir '%s': %s\n",
                         g_opts.fsSandboxDir, ec.message().c_str());
            return false;
        }
    } else if (g_opts.fsRoot) {
        g_fsRootResolved = g_opts.fsRoot;
        fs::create_directories(g_fsRootResolved, ec);   // tolera padres ausentes
    } else if (g_opts.fsSandbox || g_opts.scriptPath || g_opts.deterministic) {
        mode = "sandbox";
        const fs::path base = fs::temp_directory_path(ec);
        if (ec) {
            std::fprintf(stderr, "[FS] no hay directorio temporal del SO: %s\n",
                         ec.message().c_str());
            return false;
        }
        const long pid = static_cast<long>(NUMOS_GETPID());
        for (int n = 0; n < 1000 && g_fsRootResolved.empty(); ++n) {
            fs::path cand = base / ("numos-emu-" + std::to_string(pid) +
                                    "-" + std::to_string(n));
            std::error_code ec2;
            // create_directory devuelve true solo si ESTE proceso lo creó:
            // garantiza un sandbox fresco aunque queden restos de otros runs.
            if (fs::create_directory(cand, ec2) && !ec2) {
                g_fsRootResolved = cand.string();
            }
        }
        if (g_fsRootResolved.empty()) {
            std::fprintf(stderr, "[FS] no se pudo crear un sandbox temporal bajo %s\n",
                         base.string().c_str());
            return false;
        }
        g_fsSandboxEphemeral = true;
    } else {
        // Interactivo sin flags: comportamiento histórico (persistencia local).
        g_fsRootResolved = "./emulator_data";
    }

    LittleFSClass::setRoot(g_fsRootResolved.c_str());

    // Banner de fixtures (AT-DET-5, parte fs): una línea greppeable con el
    // modo resuelto y la ruta absoluta de la raíz de persistencia.
    std::error_code ecAbs;
    const fs::path abs = fs::absolute(g_fsRootResolved, ecAbs);
    std::printf("[FS] root=%s mode=%s\n",
                ecAbs ? g_fsRootResolved.c_str() : abs.string().c_str(), mode);
    return true;
}

// Sandbox temporal: borrado en salida limpia, retenido en error (SANDBOX §B.2).
static void cleanupFsSandbox(int exitCode)
{
    if (!g_fsSandboxEphemeral) return;
    if (exitCode == 0) {
        std::error_code ec;
        std::filesystem::remove_all(g_fsRootResolved, ec);
        if (ec) {
            std::fprintf(stderr, "[FS] aviso: no se pudo borrar el sandbox %s: %s\n",
                         g_fsRootResolved.c_str(), ec.message().c_str());
        }
    } else {
        std::fprintf(stderr, "[FS] sandbox retenido (exit %d): %s\n",
                     exitCode, g_fsRootResolved.c_str());
    }
}

// ════════════════════════════════════════════════════════════════════════════
//   saveScreenshotPPM — vuelca el framebuffer logico (g_lvBuf) a PPM (P6)
//
// Fuente: g_lvBuf, el buffer CPU de pantalla completa que LVGL compone en modo
// LV_DISPLAY_RENDER_MODE_FULL (siempre contiene el frame 320x240 actual). NO se
// lee la textura ni el renderer, por lo que funciona identico en --headless y
// con cualquier --scale (la captura es SIEMPRE la geometria logica 320x240, no
// la ventana escalada). Formato PPM P6: sin dependencias (cabecera ASCII + RGB
// crudo). Conversion RGB565 (little-endian host) -> RGB888 por pixel.
// ════════════════════════════════════════════════════════════════════════════
static void uiBoundsWalk()
{
    // Read-only, opt-in geometry and glyph evidence (any app, unchanged UI too).
    // kind: label/table text, canvas = MathCanvas (draw callback whose user data
    // is the object's owner), obj = plain container. missing = codepoints that
    // the object's font, including its fallback chain, cannot draw.
    lv_obj_update_layout(lv_screen_active());
    auto fontName = [](const lv_font_t* f) -> const char* {
        if (f == &stix_math_18) return "stix_math_18";
        if (f == &stix_math_12) return "stix_math_12";
        if (f == &lv_font_montserrat_10) return "montserrat_10";
        if (f == &lv_font_montserrat_12) return "montserrat_12";
        if (f == &lv_font_montserrat_14) return "montserrat_14";
        if (f == &lv_font_montserrat_20) return "montserrat_20";
        if (f == ui::tutorFont10()) return "ui_montserrat_10";
        if (f == ui::tutorFont12()) return "ui_montserrat_12";
        if (f == ui::tutorFont14()) return "ui_montserrat_14";
        return "other";
    };
    auto missing = [](const lv_font_t* font, const char* text, std::string& list) {
        unsigned count = 0;
        uint32_t i = 0;
        while (text && text[i]) {
            const auto byte = [&](uint32_t k) { return static_cast<uint8_t>(text[k]); };
            uint32_t letter = byte(i), extra = 0;
            if (letter >= 0xF0) { letter &= 0x07; extra = 3; }
            else if (letter >= 0xE0) { letter &= 0x0F; extra = 2; }
            else if (letter >= 0xC0) { letter &= 0x1F; extra = 1; }
            ++i;
            for (; extra && text[i]; --extra, ++i) letter = (letter << 6) | (byte(i) & 0x3F);
            if (letter == '\n' || letter == '\r') continue;
            lv_font_glyph_dsc_t dsc{};
            if (!font || !lv_font_get_glyph_dsc(font, &dsc, letter, 0) ||
                dsc.resolved_font == nullptr) {
                ++count;
                char hex[16]; std::snprintf(hex, sizeof(hex), "U+%04X ", unsigned(letter));
                list += hex;
            }
        }
        return count;
    };
    auto isCanvas = [](lv_obj_t* obj) {
        void* owner = lv_obj_get_user_data(obj);
        if (!owner) return false;
        for (uint32_t i = 0; i < lv_obj_get_event_count(obj); ++i) {
            lv_event_dsc_t* d = lv_obj_get_event_dsc(obj, i);
            if (d && lv_event_dsc_get_user_data(d) == owner) return true;
        }
        return false;
    };
    auto walk = [&](auto&& self, lv_obj_t* obj, unsigned depth) -> void {
        if (depth > 16 || lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return;
        lv_area_t a; lv_obj_get_coords(obj, &a);
        lv_obj_t* parent = lv_obj_get_parent(obj);
        lv_area_t clip = a;
        if (parent) lv_obj_get_coords(parent, &clip);
        const lv_font_t* font = lv_obj_get_style_text_font(obj, LV_PART_MAIN);
        std::string text, absent;
        const char* kind = "obj";
        unsigned miss = 0;
        if (lv_obj_check_type(obj, &lv_label_class)) {
            kind = "label"; text = lv_label_get_text(obj);
            miss = missing(font, text.c_str(), absent);
        } else if (lv_obj_check_type(obj, &lv_table_class)) {
            kind = "table";
            for (uint32_t r = 0; r < lv_table_get_row_count(obj); ++r)
                for (uint32_t c = 0; c < lv_table_get_column_count(obj); ++c) {
                    const char* v = lv_table_get_cell_value(obj, r, c);
                    if (!v) continue;
                    if (!text.empty()) text += " | ";
                    text += v;
                    miss += missing(font, v, absent);
                }
        } else if (isCanvas(obj)) {
            kind = "canvas";
        }
        for (char& ch : text) if (ch == '\n') ch = ' ';
        std::printf("UI_BOUNDS|depth=%u|kind=%s|box=%d,%d,%d,%d|parent=%d,%d,%d,%d|font=%s|missing=%u|absent=%s|text=%s\n",
                    depth, kind, a.x1, a.y1, a.x2, a.y2, clip.x1, clip.y1, clip.x2, clip.y2,
                    fontName(font), miss, absent.c_str(), text.c_str());
        for (uint32_t i = 0; i < lv_obj_get_child_count(obj); ++i)
            self(self, lv_obj_get_child(obj, i), depth + 1);
    };
    walk(walk, lv_screen_active(), 0);
}

static bool saveScreenshotPPM(const char* path)
{
    if (std::getenv("NUMOS_UI_BOUNDS")) uiBoundsWalk();
    // Read-only, opt-in geometry evidence; also usable on the unchanged UI.
    if (std::getenv("NUMOS_EQUATIONS_BOUNDS")) {
        lv_obj_update_layout(lv_screen_active());
        auto walk = [&](auto&& self, lv_obj_t* obj, unsigned depth) -> void {
            if (depth > 16 || lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return;
            lv_area_t a; lv_obj_get_coords(obj, &a);
            const char* label = lv_obj_check_type(obj, &lv_label_class)
                ? lv_label_get_text(obj) : "";
            std::printf("EQ_BOUNDS|depth=%u|box=%d,%d,%d,%d|text=%s\n",
                        depth, a.x1, a.y1, a.x2, a.y2, label);
            for (uint32_t i = 0; i < lv_obj_get_child_count(obj); ++i)
                self(self, lv_obj_get_child(obj, i), depth + 1);
        };
        walk(walk, lv_screen_active(), 0);
    }
    std::FILE* f = std::fopen(path, "wb");
    if (!f) {
        std::fprintf(stderr, "[SHOT] no se pudo abrir '%s' para escribir\n", path);
        return false;
    }
    std::fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
    const uint16_t* px = reinterpret_cast<const uint16_t*>(g_lvBuf);
    for (int i = 0; i < SCREEN_W * SCREEN_H; ++i) {
        const uint16_t p = px[i];
        uint8_t r = static_cast<uint8_t>((p >> 11) & 0x1F);  // 5 bits
        uint8_t g = static_cast<uint8_t>((p >>  5) & 0x3F);  // 6 bits
        uint8_t b = static_cast<uint8_t>( p        & 0x1F);  // 5 bits
        // Expansion a 8 bits replicando los bits altos (no perder rango).
        r = static_cast<uint8_t>((r << 3) | (r >> 2));
        g = static_cast<uint8_t>((g << 2) | (g >> 4));
        b = static_cast<uint8_t>((b << 3) | (b >> 2));
        const uint8_t rgb[3] = { r, g, b };
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
    return true;
}

// ════════════════════════════════════════════════════════════════════════════
//   Replay de scripts de entrada determinista (Phase 4A) — SOLO emulador
//
// Formato linea-a-linea (.numos), trozeado por espacios. Comandos:
//   # comentario        · lineas en blanco se ignoran
//   wait N              · espera N frames del emulador (N >= 0)
//   key NOMBRE          · inyecta PRESS+RELEASE por la MISMA ruta que SDL
//   keydown NOMBRE      · solo PRESS
//   keyup NOMBRE        · solo RELEASE
//   screenshot RUTA     · vuelca un PPM tras el render de ESTE frame
//   log "mensaje"       · imprime un mensaje a stdout
//   open_app NOMBRE     · (Phase 5A) lanza una app por nombre via launchApp()
//                         (Calculation|Settings|MathShowcase) — sin navegar el grid
//   assert_app NOMBRE   · (Phase 4B-C) aserta la app activa
//   assert_result TEXT            · valor calculado (igualdad exacta)
//   assert_result_contains TEXT   · valor calculado (subcadena)
//   assert_no_error     · el resultado evaluado NO es error
//   assert_error [TEXT] · (Phase 8B) el resultado ES error; TEXT subcadena opcional
//   assert_variable N V · (Phase 8B) la variable N (A-F|x|y|z|ans|preans) vale V
//                         (lee el singleton VariableManager, sin OCR ni pixeles)
//   set_angle_mode M          · (AM-01) escribe la verdad runtime DEG/RAD (M = deg|rad)
//   assert_angle_mode M       · (AM-01) aserta la verdad runtime (vpam::g_angleMode)
//   assert_statusbar_angle M  · (AM-01) aserta el texto REAL del badge de la barra activa
//   assert_graph_angle_mode M · (AM-01) aserta el modo del Evaluator del GraphModel
//   assert_graph_engine giac          · (GIAC-C01) motor de muestreo
//   assert_graph_compile_status S ok|error · estado de compilacion Giac del slot S
//   assert_graph_compile_count S N    · pases de compilacion acumulados del slot S
//   assert_graph_eval_valid S T [Y]   · muestra valida via GraphModel (1 coord =
//                                       funcion mono-parametro; 2 = residual G)
//   assert_graph_eval_invalid S T [Y] · muestra invalida (gap de dominio/polo)
//   assert_graph_eval_near S T [Y] V EPS · |muestra - V| <= EPS
//   giac_reset                        · (GIAC-C01) rebuild del contexto Giac
//
// Modelo de planificacion (determinista): UN comando por frame, ejecutado ANTES
// de processSdlEvents() para que la tecla sea visible al avance de tick y a
// lv_timer_handler() de ESE frame; `wait N` consume N frames; `screenshot`
// marca una captura diferida que se realiza DESPUES del render (g_lvBuf ya
// contiene el frame compuesto). El script se valida ENTERO al cargar (fail-fast,
// exit != 0) para no ejecutar a medias y capturar un estado erroneo.
// ════════════════════════════════════════════════════════════════════════════
enum class ScriptCmdType : uint8_t {
    Wait, Key, KeyDown, KeyUp, KeyRepeat, Screenshot, Log,
    WhileBusy,             // while_busy KEY [KEY ...]: pressed during the next calculation
    BusyNotice,            // busy_notice PATH.ppm: the "Calculating..." strip
    SdlText, SdlDown, SdlUp, SdlRepeat, // Replay actual SDL input, not KeyCode shortcuts.
    OpenApp,               // open_app NAME  (Phase 5A: lanza app por nombre)
    // Phase 4B-C: aserciones semanticas (sin OCR, sin pixeles). Comparan el
    // estado de la app activa / el resultado calculado por CalculationApp.
    AssertApp,             // assert_app NAME   (NAME canonico en strArg)
    AssertResult,          // assert_result TEXT          (igualdad exacta)
    AssertResultContains,  // assert_result_contains TEXT (subcadena)
    AssertNoError,         // assert_no_error             (resultado sin error)
    // Phase 8B: aserciones adicionales (NativeHal-only, sin OCR, sin pixeles).
    AssertError,           // assert_error [TEXT]   (resultado con error; TEXT subcadena opcional en strArg)
    AssertVariable,        // assert_variable NAME VALUE  (var como char en waitN; VALUE esperado en strArg)
    // Phase 9B: asercion de foco del launcher (NativeHal-only). Comprueba que la
    // tarjeta enfocada del Main Menu coincide con la esperada, validando la
    // paridad de navegacion 2D con el firmware. El id de tarjeta resuelto se
    // guarda en waitN; strArg conserva el token original para el diagnostico.
    AssertMenuFocus,       // assert_menu_focus NAME|ID
    // Phase 10 GR-14 (append-only): aserciones semanticas del Grapher. Leen los
    // accesores debug* de GrapherApp (NATIVE_SIM-only); fuera del Grapher son
    // FAIL (exit 4), nunca no-op. Tokens de kind congelados por el contrato del
    // clasificador: explicitY, explicitX, implicit, ineqStrict, ineqNonStrict,
    // invalid, empty.
    AssertGraphRelationCount,  // assert_graph_relation_count N        (N en waitN)
    AssertGraphSlotKind,       // assert_graph_slot_kind SLOT KIND     (SLOT waitN, KIND strArg)
    AssertGraphSlotValid,      // assert_graph_slot_valid SLOT
    AssertGraphSlotInvalidReason, // assert_graph_slot_invalid_reason SLOT SUBSTR...
    AssertGraphRelationOp,     // assert_graph_relation_op SLOT eq|lt|gt|le|ge
    AssertGraphTemplates,     // native VPAM preview geometry/ownership
    AssertGraphExprText,       // assert_graph_expr_text SLOT TEXT...  (igualdad exacta)
    AssertGraphTraceState,     // assert_graph_trace_state idle|navigate|trace
    AssertGraphIntersectionCount, // assert_graph_intersection_count N  (POIs Intersection, N en waitN)
    // AM-01: modo angular runtime (fuente única de verdad = vpam::g_angleMode).
    // Valores en minúsculas ("deg"/"rad"); DEG/RAD también se aceptan al parsear.
    SetAngleMode,              // set_angle_mode deg|rad        (escribe la verdad runtime)
    AssertAngleMode,           // assert_angle_mode deg|rad     (lee la verdad runtime)
    AssertStatusbarAngle,      // assert_statusbar_angle deg|rad (texto REAL del badge activo)
    AssertGraphAngleMode,      // assert_graph_angle_mode deg|rad (modo del Evaluator del GraphModel)
    // GIAC-B01: Calculation engine probes (which engine produced the result,
    // presentation tier, typed status, and Giac's exact printed text).
    AssertCalcEngine,          // assert_calc_engine giac
    AssertCalcResultKind,      // assert_calc_result_kind structured|text_fallback|none
    AssertCalcStatus,          // assert_calc_status ok|undefined|parse_error|evaluation_error|unsupported|out_of_memory
    AssertCalcExact,           // assert_calc_exact TEXT (igualdad exacta con exactText)
    AssertModifier,
    ProductionModifier,
    AssertModifierBadge,
    CalculusSemantic,
    AssertEquationsRebuild,
    AssertMatrices,
    TimeKey,
    AssertRegressionModel,
    AssertRegression,
    AssertStatistics,          // assert_statistics <query>   (StatisticsApp::debugCheck)
    AssertProbability,         // assert_probability <query>  (ProbabilityApp::debugCheck)
    AssertSequences,           // assert_sequences <query>    (SequencesApp::debugCheck)
    SetLocale,                 // set_locale en-US|en-GB|es-ES|es-419 (system language, as Settings sets it)
    EquationsPhysical,
    CalculationPhysical,
    AssertCalcInput,
    AssertCalculusState,
    AssertCalculusFocus,
    AssertCalculusLayout,
    AssertCalculusEquivalent,
    CalculusProbe,
    PoolProbe,          // pool_probe TAG: LVGL pool/objects sample, any app
    AssertCalculusClosed,
    AssertCalculusEngine,
    AssertCalculusStatus,
    AssertCalculusResultKind,
    AssertCalculusResultExact,
    AssertCalculusResultNear,
    AssertCalculusTutorStatus,
    AssertCalculusOperation,
    SetCalculusTutorDisagreement,
    SetEquationsComplexPolicy, // set_equations_complex_policy real|complex
    AssertEquationsEngine,
    AssertEquationsStatus,
    AssertEquationsSolutionCount,
    AssertEquationsSolutionNear,
    AssertEquationsSolutionExact,
    AssertEquationsResultKind,
    AssertEquationsTutorStatus,
    // GIAC-C01: Grapher engine probes (retained compiled cache). Los eval
    // hooks pasan por los MISMOS puntos de entrada de GraphModel que usa el
    // renderizado/trace/POIs, asi que no pueden observar otro evaluador.
    //   forma de 1 coordenada: funcion mono-parametro del slot
    //     (y=f(x): parametro x, resultado y; x=f(y): parametro y, resultado x)
    //   forma de 2 coordenadas: residual implicito G(x,y)=lhs-rhs
    AssertGraphEngine,         // assert_graph_engine giac
    AssertGraphCompileStatus,  // assert_graph_compile_status SLOT ok|error
    AssertGraphCompileCount,   // assert_graph_compile_count SLOT N (N en fArgs[0])
    AssertGraphEvalValid,      // assert_graph_eval_valid SLOT T [Y]      (fArgs)
    AssertGraphEvalInvalid,    // assert_graph_eval_invalid SLOT T [Y]    (fArgs)
    AssertGraphEvalNear,       // assert_graph_eval_near SLOT T [Y] EXPECTED EPS
    AssertGiacLiveHandles,     // assert_giac_live_handles N
    GiacSamplesMark,           // giac_samples_mark (start counting numeric samples)
    AssertGiacSamplesMax,      // assert_giac_samples_max N (samples since the mark <= N)
    GiacReset,                 // giac_reset (rebuild del contexto; handles huerfanos)
    // CORRECTNESS-E2E-01: read-only, line-delimited observability for the
    // keystroke-to-answer oracle harness (tests/e2e). Each prints exactly one
    // `@E2E {json}` line; none mutates app state or fails the script.
    DumpCalc,                  // dump_calc TAG [tree]
    DumpGraph,                 // dump_graph TAG SLOT [X ...]
    DumpCalculus,              // dump_calculus TAG
    DumpEquations,             // dump_equations TAG
    GiacEval,                  // giac_eval TAG TEXT...  (third voice: bypasses keys/AST)
#if defined(NUMOS_NEO_APP_SMOKE)
    NeoSource,
    AssertNeoEngine,
    AssertNeoConsoleContains,
    NeoSnapshotCounts,
    AssertNeoCountUnchanged,
    AssertNeoPlotCompileCount,
    AssertNeoPlotActive,
    AssertNeoPlotNear
#endif
};

static int g_whileBusyLine = 0;

struct ScriptCmd {
    ScriptCmdType type;
    KeyCode       key   = KeyCode::NONE;  // Key/KeyDown/KeyUp
    bool          logical = false;        // lkey*: direct-to-app (no matrix/resolver)
    long          waitN = 0;              // Wait (frames) / OpenApp (id resuelto) /
                                          // AssertVariable (nombre de variable como char)
    std::string   strArg;                 // Screenshot (ruta) / Log (mensaje) /
                                          // Assert* (texto esperado / app canonica) /
                                          // OpenApp (nombre canonico, para el log)
    std::vector<double> fArgs;            // GIAC-C01 assert_graph_eval_* /
                                          // assert_graph_compile_count numeros
    std::string   textArg;                // CORRECTNESS-E2E-01 giac_eval texto Giac
    int           line  = 0;              // linea de origen (diagnostico)
};

static std::vector<ScriptCmd> g_script;
static size_t      g_scriptPC      = 0;
static long        g_scriptWait    = 0;      // frames restantes de espera
static bool        g_scriptActive  = false;
static bool        g_scriptDone    = false;
static bool        g_pendingShot   = false;  // hay screenshot diferido este frame
static std::string g_pendingShotPath;
static int         g_exitCode      = 0;      // codigo de salida del proceso

static bool scriptErr(const char* path, int line, const char* msg)
{
    std::fprintf(stderr, "[SCRIPT] %s:%d: %s\n", path, line, msg);
    return false;
}

// Acepta solo enteros decimales >= 0 (rechaza '-', vacio y no-digitos).
static bool parseNonNegLong(const std::string& s, long& out)
{
    if (s.empty()) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    out = std::strtol(s.c_str(), nullptr, 10);
    return out >= 0;
}

// Phase 4B-C: traduce el NOMBRE de app de un `assert_app` a su forma canonica.
// Case-insensitive; acepta alias amigables. Devuelve nullptr si no se reconoce
// (error de parseo -> el script falla al cargar con exit 2).
static const char* canonicalAppName(const std::string& name)
{
    std::string lc = name;
    for (char& c : lc) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (lc == "calculation" || lc == "calc")     return "Calculation";
    if (lc == "equations" || lc == "equation" ||
        lc == "eq")                               return "Equations";
    if (lc == "calculus")                         return "Calculus";
    if (lc == "menu"        || lc == "launcher") return "Menu";
    if (lc == "splash")                           return "Splash";
    if (lc == "settings")                         return "Settings";        // Phase 5A
    if (lc == "mathshowcase" || lc == "math_showcase" ||
        lc == "showcase")                         return "MathShowcase";    // Phase 5A
    if (lc == "mathvisual" || lc == "math_visual" ||
        lc == "visual")                           return "Math Visual";
    if (lc == "statistics" || lc == "stats")      return "Statistics";      // Phase 6A
    if (lc == "probability" || lc == "prob")      return "Probability";     // Phase 6A
    if (lc == "sequences" || lc == "seq")         return "Sequences";       // Phase 7A
    if (lc == "regression" || lc == "reg")        return "Regression";      // Phase 7C
    if (lc == "matrices" || lc == "matrix")       return "Matrices";
    if (lc == "grapher" || lc == "graph")         return "Grapher";         // Phase 8G
#if defined(NUMOS_NEO_APP_SMOKE)
    if (lc == "neolanguage" || lc == "neolang" || lc == "neo")
                                                    return "NeoLanguage";
#endif
    return nullptr;
}

// Phase 5A: traduce el NOMBRE de app de `open_app` a su id de launchApp(). Acepta
// los mismos alias amigables que canonicalAppName(). Devuelve -1 si no se reconoce
// (error de parseo -> el script falla al cargar con exit 2). Solo apps cableadas
// en el emulador son lanzables.
static int scriptAppNameToId(const std::string& name)
{
    std::string lc = name;
    for (char& c : lc) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (lc == "calculation" || lc == "calc")                          return 0;
    if (lc == "equations" || lc == "equation" || lc == "eq")          return 2;
    if (lc == "calculus")                                              return 3;
    if (lc == "statistics" || lc == "stats")                          return 4;   // Phase 6A
    if (lc == "probability" || lc == "prob")                          return 5;   // Phase 6A
    if (lc == "sequences" || lc == "seq")                             return 7;   // Phase 7A
    if (lc == "regression" || lc == "reg")                            return 6;   // Phase 7C
    if (lc == "matrices" || lc == "matrix")                           return 9;
    if (lc == "grapher" || lc == "graph")                             return 1;   // Phase 8G
    if (lc == "settings")                                             return 10;
#if defined(NUMOS_NEO_APP_SMOKE)
    if (lc == "neolanguage" || lc == "neolang" || lc == "neo")         return 18;
#endif
    if (lc == "mathshowcase" || lc == "math_showcase" || lc == "showcase")
                                                                      return APPID_MATH_SHOWCASE;
    if (lc == "mathvisual" || lc == "math_visual" || lc == "visual") return 20;
    return -1;
}

// Phase 8B: traduce el NOMBRE de variable de `assert_variable` a su char interno
// del VariableManager (A-F, x, y, z, '#'=Ans, '$'=PreAns). Acepta un identificador
// de un solo caracter ya valido, o las palabras `ans`/`preans`. Devuelve '\0' si
// no se reconoce (error de parseo -> el script falla al cargar con exit 2).
static char scriptVarNameToChar(const std::string& raw)
{
    if (raw.size() == 1 && vpam::VariableManager::isValidName(raw[0]))
        return raw[0];
    std::string lc = raw;
    for (char& c : lc) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (lc == "ans")    return vpam::VAR_ANS;     // '#'
    if (lc == "preans") return vpam::VAR_PREANS;  // '$'
    return '\0';
}

// Carga y VALIDA el script entero. Devuelve false (sin ejecutar nada) ante el
// primer error, para que main() salga con codigo != 0.
static bool loadScript(const char* path)
{
    std::ifstream in(path);
    if (!in) {
        std::fprintf(stderr, "[SCRIPT] no se pudo abrir el script '%s'\n", path);
        return false;
    }

    std::string line;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        // CRLF (scripts de Windows en runners Linux): quitar el CR final.
        if (!line.empty() && line.back() == '\r') line.pop_back();

        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd))      continue;   // linea en blanco
        if (cmd[0] == '#')      continue;   // comentario

        std::string lc = cmd;
        for (char& c : lc) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

        ScriptCmd sc;
        sc.line = lineNo;

        if (lc == "wait") {
            std::string arg, extra;
            if (!(iss >> arg))  return scriptErr(path, lineNo, "wait requiere un numero de frames");
            if (iss >> extra)   return scriptErr(path, lineNo, "wait: demasiados argumentos");
            long n;
            if (!parseNonNegLong(arg, n)) return scriptErr(path, lineNo, "wait espera un entero >= 0");
            sc.type  = ScriptCmdType::Wait;
            sc.waitN = n;
        }
        else if (lc == "key" || lc == "keydown" || lc == "keyup" || lc == "keyrepeat" ||
                 lc == "lkey" || lc == "lkeydown" || lc == "lkeyup" || lc == "lkeyrepeat") {
            // DEVICE-INPUT-PATH-01: key* injects through the production matrix
            // path (scanner event -> KeySemanticResolver -> app), like a pressed
            // key. lkey* is the explicit direct-to-app logical path.
            const bool logical = lc[0] == 'l';
            const std::string verb = logical ? lc.substr(1) : lc;
            std::string name, extra;
            if (!(iss >> name)) return scriptErr(path, lineNo, "key/keydown/keyup requieren un NOMBRE de tecla");
            if (iss >> extra)   return scriptErr(path, lineNo, "demasiados argumentos para una tecla");
            KeyCode kc = scriptNameToKeyCode(name);
            if (kc == KeyCode::NONE) return scriptErr(path, lineNo, "nombre de tecla desconocido");
            // On the keypad "=" is the equals-sign key; FREE_EQ (approximate)
            // is SHIFT+EXE and keeps its own names (freeeq / sd).
            if (!logical && name == "=") kc = KeyCode::EQUAL;
            if (!logical && !numos::input::physicalRouteFor(kc).found)
                return scriptErr(path, lineNo, "la tecla no existe en el teclado de produccion; usa lkey");
            sc.type = (verb == "key")     ? ScriptCmdType::Key
                    : (verb == "keydown") ? ScriptCmdType::KeyDown
                    : (verb == "keyrepeat") ? ScriptCmdType::KeyRepeat
                                          : ScriptCmdType::KeyUp;
            sc.key  = kc;
            sc.logical = logical;
        }
        else if (lc == "while_busy") {
            std::getline(iss >> std::ws, sc.strArg);
            std::istringstream names(sc.strArg);
            int count = 0;
            for (std::string name; names >> name; ++count)
                if (!numos::input::physicalRouteFor(scriptNameToKeyCode(name)).found)
                    return scriptErr(path, lineNo, "while_busy: not a key of the calculator");
            if (!count) return scriptErr(path, lineNo, "while_busy needs keys");
            sc.type = ScriptCmdType::WhileBusy;
        }
        else if (lc == "busy_notice") {
            if (!(iss >> sc.strArg)) return scriptErr(path, lineNo, "busy_notice needs a path");
            sc.type = ScriptCmdType::BusyNotice;
        }
        else if (lc == "sdl_text" || lc == "sdl_down" || lc == "sdl_up" || lc == "sdl_repeat") {
            std::string value;
            std::getline(iss >> std::ws, value);
            if (value.empty() || (lc == "sdl_text" && value.size() >= SDL_TEXTINPUTEVENT_TEXT_SIZE))
                return scriptErr(path, lineNo, "invalid SDL event payload");
            if (lc != "sdl_text" && SDL_GetKeyFromName(value.c_str()) == SDLK_UNKNOWN)
                return scriptErr(path, lineNo, "unknown SDL key name");
            sc.type = lc == "sdl_text" ? ScriptCmdType::SdlText :
                      lc == "sdl_down" ? ScriptCmdType::SdlDown :
                      lc == "sdl_up" ? ScriptCmdType::SdlUp : ScriptCmdType::SdlRepeat;
            sc.strArg = value;
        }
        else if (lc == "screenshot") {
            std::string p, extra;
            if (!(iss >> p))    return scriptErr(path, lineNo, "screenshot requiere una ruta");
            if (iss >> extra)   return scriptErr(path, lineNo, "screenshot: la ruta no puede contener espacios");
            sc.type   = ScriptCmdType::Screenshot;
            sc.strArg = p;
        }
        else if (lc == "log") {
            // Resto de la linea, recortando espacios y comillas envolventes.
            std::string rest;
            std::getline(iss, rest);
            size_t b = rest.find_first_not_of(" \t");
            rest = (b == std::string::npos) ? std::string() : rest.substr(b);
            if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"')
                rest = rest.substr(1, rest.size() - 2);
            sc.type   = ScriptCmdType::Log;
            sc.strArg = rest;
        }
        else if (lc == "open_app") {
            std::string name, extra;
            if (!(iss >> name)) return scriptErr(path, lineNo, "open_app requiere un NOMBRE de app");
            if (iss >> extra)   return scriptErr(path, lineNo, "open_app: demasiados argumentos");
            int id = scriptAppNameToId(name);
            if (id < 0) return scriptErr(path, lineNo,
                                         "open_app: app no lanzable (Calculation|Grapher|Statistics|Probability|Sequences|Regression|Settings|MathShowcase)");
            sc.type   = ScriptCmdType::OpenApp;
            sc.waitN  = id;
            const char* canon = canonicalAppName(name);
            sc.strArg = canon ? canon : name;
        }
        else if (lc == "assert_app") {
            std::string name, extra;
            if (!(iss >> name)) return scriptErr(path, lineNo, "assert_app requiere un NOMBRE de app");
            if (iss >> extra)   return scriptErr(path, lineNo, "assert_app: demasiados argumentos");
            const char* canon = canonicalAppName(name);
            if (!canon) return scriptErr(path, lineNo,
                                         "assert_app: app desconocida (Calculation|Grapher|Menu|Splash|Statistics|Probability|Sequences|Regression|Settings|MathShowcase)");
            sc.type   = ScriptCmdType::AssertApp;
            sc.strArg = canon;
        }
        else if (lc == "assert_result" || lc == "assert_result_contains") {
            // Resto de la linea (texto esperado): recorta espacios y comillas.
            std::string rest;
            std::getline(iss, rest);
            size_t b = rest.find_first_not_of(" \t");
            rest = (b == std::string::npos) ? std::string() : rest.substr(b);
            size_t e = rest.find_last_not_of(" \t");
            if (e != std::string::npos) rest = rest.substr(0, e + 1);
            if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"')
                rest = rest.substr(1, rest.size() - 2);
            if (rest.empty()) return scriptErr(path, lineNo, "assert_result requiere el texto esperado");
            sc.type   = (lc == "assert_result") ? ScriptCmdType::AssertResult
                                                : ScriptCmdType::AssertResultContains;
            sc.strArg = rest;
        }
        else if (lc == "assert_no_error") {
            std::string extra;
            if (iss >> extra) return scriptErr(path, lineNo, "assert_no_error no acepta argumentos");
            sc.type = ScriptCmdType::AssertNoError;
        }
        else if (lc == "assert_error") {
            // Phase 8B. TEXT opcional (resto de la linea): recorta espacios/comillas.
            std::string rest;
            std::getline(iss, rest);
            size_t b = rest.find_first_not_of(" \t");
            rest = (b == std::string::npos) ? std::string() : rest.substr(b);
            size_t e = rest.find_last_not_of(" \t");
            if (e != std::string::npos) rest = rest.substr(0, e + 1);
            if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"')
                rest = rest.substr(1, rest.size() - 2);
            sc.type   = ScriptCmdType::AssertError;
            sc.strArg = rest;   // vacio => solo exige que EXISTA un error
        }
        else if (lc == "assert_variable") {
            // Phase 8B. NOMBRE (1er token) + VALOR esperado (resto de la linea).
            std::string name;
            if (!(iss >> name)) return scriptErr(path, lineNo, "assert_variable requiere NOMBRE y VALOR");
            std::string rest;
            std::getline(iss, rest);
            size_t b = rest.find_first_not_of(" \t");
            rest = (b == std::string::npos) ? std::string() : rest.substr(b);
            size_t e = rest.find_last_not_of(" \t");
            if (e != std::string::npos) rest = rest.substr(0, e + 1);
            if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"')
                rest = rest.substr(1, rest.size() - 2);
            if (rest.empty()) return scriptErr(path, lineNo, "assert_variable requiere el VALOR esperado");
            char varCh = scriptVarNameToChar(name);
            if (varCh == '\0') return scriptErr(path, lineNo,
                "assert_variable: nombre de variable invalido (A-F|x|y|z|ans|preans)");
            sc.type   = ScriptCmdType::AssertVariable;
            sc.waitN  = static_cast<long>(static_cast<unsigned char>(varCh));
            sc.strArg = rest;
        }
        else if (lc == "assert_menu_focus") {
            // Phase 9B. Un unico token: NOMBRE de tarjeta (sin espacios, case-
            // insensitive) o id decimal. Se resuelve AL PARSEAR contra la tabla
            // real APPS[] del launcher (MainMenu::debugResolveCardToken); un token
            // desconocido / fuera de rango falla la carga con exit 2, igual que
            // un assert_app invalido.
            std::string name, extra;
            if (!(iss >> name)) return scriptErr(path, lineNo, "assert_menu_focus requiere un NOMBRE o id de tarjeta");
            if (iss >> extra)   return scriptErr(path, lineNo, "assert_menu_focus: demasiados argumentos");
            int cardId = MainMenu::debugResolveCardToken(name.c_str());
            if (cardId < 0) return scriptErr(path, lineNo,
                "assert_menu_focus: tarjeta desconocida (usa el NOMBRE de una tarjeta del launcher o su id 0..N-1)");
            sc.type   = ScriptCmdType::AssertMenuFocus;
            sc.waitN  = cardId;     // id resuelto
            sc.strArg = name;       // token original, solo para el diagnostico
        }
        // ── Phase 10 GR-14: aserciones semanticas del Grapher (append-only) ──
        else if (lc == "assert_graph_relation_count") {
            std::string nTok, extra;
            long n = 0;
            if (!(iss >> nTok) || !parseNonNegLong(nTok, n) || n > 6)
                return scriptErr(path, lineNo, "assert_graph_relation_count requiere N entero 0..6");
            if (iss >> extra) return scriptErr(path, lineNo, "assert_graph_relation_count: demasiados argumentos");
            sc.type  = ScriptCmdType::AssertGraphRelationCount;
            sc.waitN = n;
        }
        else if (lc == "assert_graph_slot_kind") {
            std::string slotTok, kind, extra;
            long slot = 0;
            if (!(iss >> slotTok) || !parseNonNegLong(slotTok, slot) || slot > 5)
                return scriptErr(path, lineNo, "assert_graph_slot_kind requiere SLOT 0..5");
            if (!(iss >> kind))
                return scriptErr(path, lineNo, "assert_graph_slot_kind requiere un KIND");
            if (kind != "explicitY" && kind != "explicitX" && kind != "implicit" &&
                kind != "ineqStrict" && kind != "ineqNonStrict" &&
                kind != "invalid" && kind != "empty")
                return scriptErr(path, lineNo, "assert_graph_slot_kind: KIND desconocido (explicitY|explicitX|implicit|ineqStrict|ineqNonStrict|invalid|empty)");
            if (iss >> extra) return scriptErr(path, lineNo, "assert_graph_slot_kind: demasiados argumentos");
            sc.type   = ScriptCmdType::AssertGraphSlotKind;
            sc.waitN  = slot;
            sc.strArg = kind;
        }
        else if (lc == "assert_graph_slot_valid") {
            std::string slotTok, extra;
            long slot = 0;
            if (!(iss >> slotTok) || !parseNonNegLong(slotTok, slot) || slot > 5)
                return scriptErr(path, lineNo, "assert_graph_slot_valid requiere SLOT 0..5");
            if (iss >> extra) return scriptErr(path, lineNo, "assert_graph_slot_valid: demasiados argumentos");
            sc.type  = ScriptCmdType::AssertGraphSlotValid;
            sc.waitN = slot;
        }
        else if (lc == "assert_graph_slot_invalid_reason") {
            std::string slotTok;
            long slot = 0;
            if (!(iss >> slotTok) || !parseNonNegLong(slotTok, slot) || slot > 5)
                return scriptErr(path, lineNo, "assert_graph_slot_invalid_reason requiere SLOT 0..5");
            std::string rest;
            std::getline(iss, rest);
            size_t a = rest.find_first_not_of(" \t");
            if (a == std::string::npos)
                return scriptErr(path, lineNo, "assert_graph_slot_invalid_reason requiere una SUBCADENA de motivo");
            sc.type   = ScriptCmdType::AssertGraphSlotInvalidReason;
            sc.waitN  = slot;
            sc.strArg = rest.substr(a);
        }
        else if (lc == "assert_graph_relation_op") {
            std::string slotTok, op, extra;
            long slot = 0;
            if (!(iss >> slotTok) || !parseNonNegLong(slotTok, slot) || slot > 5)
                return scriptErr(path, lineNo, "assert_graph_relation_op requiere SLOT 0..5");
            if (!(iss >> op) || (op != "eq" && op != "lt" && op != "gt" && op != "le" && op != "ge"))
                return scriptErr(path, lineNo, "assert_graph_relation_op requiere eq|lt|gt|le|ge");
            if (iss >> extra) return scriptErr(path, lineNo, "assert_graph_relation_op: demasiados argumentos");
            sc.type   = ScriptCmdType::AssertGraphRelationOp;
            sc.waitN  = slot;
            sc.strArg = op;
        }
        else if (lc == "assert_graph_templates") {
            std::string value;
            if (!(iss >> value)) return scriptErr(path,lineNo,"template index or closed required");
            if (value == "closed") sc.waitN = -1;
            else if (value.size() == 1 && value[0] >= '0' && value[0] <= '5') sc.waitN = value[0]-'0';
            else return scriptErr(path,lineNo,"template index 0..5 or closed required");
            sc.type = ScriptCmdType::AssertGraphTemplates;
        }
        else if (lc == "assert_graph_expr_text") {
            std::string slotTok;
            long slot = 0;
            if (!(iss >> slotTok) || !parseNonNegLong(slotTok, slot) || slot > 5)
                return scriptErr(path, lineNo, "assert_graph_expr_text requiere SLOT 0..5");
            std::string rest;
            std::getline(iss, rest);
            size_t a = rest.find_first_not_of(" \t");
            if (a == std::string::npos)
                return scriptErr(path, lineNo, "assert_graph_expr_text requiere el TEXTO esperado");
            sc.type   = ScriptCmdType::AssertGraphExprText;
            sc.waitN  = slot;
            sc.strArg = rest.substr(a);
        }
        else if (lc == "assert_graph_trace_state") {
            std::string mode, extra;
            if (!(iss >> mode) || (mode != "idle" && mode != "navigate" && mode != "trace"))
                return scriptErr(path, lineNo, "assert_graph_trace_state requiere idle|navigate|trace");
            if (iss >> extra) return scriptErr(path, lineNo, "assert_graph_trace_state: demasiados argumentos");
            sc.type   = ScriptCmdType::AssertGraphTraceState;
            sc.strArg = mode;
        }
        else if (lc == "assert_graph_intersection_count") {
            // GRBUG-002/005 guard: POIs de tipo Intersection actualmente calculados.
            std::string nTok, extra;
            long n = 0;
            if (!(iss >> nTok) || !parseNonNegLong(nTok, n))
                return scriptErr(path, lineNo, "assert_graph_intersection_count requiere N entero >= 0");
            if (iss >> extra) return scriptErr(path, lineNo, "assert_graph_intersection_count: demasiados argumentos");
            sc.type  = ScriptCmdType::AssertGraphIntersectionCount;
            sc.waitN = n;
        }
        // ── AM-01: modo angular runtime (set + asserts, deg|rad) ─────────
        else if (lc == "set_angle_mode" || lc == "assert_angle_mode" ||
                 lc == "assert_statusbar_angle" || lc == "assert_graph_angle_mode") {
            std::string mode, extra;
            if (!(iss >> mode))
                return scriptErr(path, lineNo, "se requiere deg|rad");
            if (iss >> extra)
                return scriptErr(path, lineNo, "demasiados argumentos (solo deg|rad)");
            for (char& c : mode) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (mode != "deg" && mode != "rad")
                return scriptErr(path, lineNo, "modo angular desconocido (deg|rad)");
            sc.type = (lc == "set_angle_mode")         ? ScriptCmdType::SetAngleMode
                    : (lc == "assert_angle_mode")      ? ScriptCmdType::AssertAngleMode
                    : (lc == "assert_statusbar_angle") ? ScriptCmdType::AssertStatusbarAngle
                                                       : ScriptCmdType::AssertGraphAngleMode;
            sc.strArg = mode;
        }
        // ── GIAC-B01: aserciones del motor de Calculation ────────────────
        else if (lc == "assert_calc_engine") {
            std::string mode, extra;
            if (!(iss >> mode)) return scriptErr(path, lineNo, "assert_calc_engine requiere giac");
            if (iss >> extra)   return scriptErr(path, lineNo, "assert_calc_engine: demasiados argumentos");
            if (mode != "giac")
                return scriptErr(path, lineNo, "assert_calc_engine: valor desconocido (giac)");
            sc.type   = ScriptCmdType::AssertCalcEngine;
            sc.strArg = mode;
        }
        else if (lc == "set_equations_complex_policy") {
            std::string policy, extra;
            if (!(iss >> policy))
                return scriptErr(path, lineNo,
                                 "set_equations_complex_policy requiere real|complex");
            if (iss >> extra)
                return scriptErr(path, lineNo,
                                 "set_equations_complex_policy: demasiados argumentos");
            for (char& c : policy)
                c = static_cast<char>(
                    std::tolower(static_cast<unsigned char>(c)));
            if (policy != "real" && policy != "complex")
                return scriptErr(path, lineNo,
                                 "politica desconocida (real|complex)");
            sc.type = ScriptCmdType::SetEquationsComplexPolicy;
            sc.strArg = policy;
        }
        else if (lc == "assert_calc_result_kind") {
            std::string kind, extra;
            if (!(iss >> kind)) return scriptErr(path, lineNo, "assert_calc_result_kind requiere structured|text_fallback|none");
            if (iss >> extra)   return scriptErr(path, lineNo, "assert_calc_result_kind: demasiados argumentos");
            if (kind != "structured" && kind != "text_fallback" && kind != "none")
                return scriptErr(path, lineNo, "assert_calc_result_kind: valor desconocido (structured|text_fallback|none)");
            sc.type   = ScriptCmdType::AssertCalcResultKind;
            sc.strArg = kind;
        }
        else if (lc == "assert_calc_status") {
            std::string st, extra;
            if (!(iss >> st)) return scriptErr(path, lineNo, "assert_calc_status requiere un estado");
            if (iss >> extra) return scriptErr(path, lineNo, "assert_calc_status: demasiados argumentos");
            if (st != "ok" && st != "undefined" && st != "parse_error" &&
                st != "evaluation_error" && st != "unsupported" && st != "out_of_memory" && st != "units_unavailable" && st != "quantity_error")
                return scriptErr(path, lineNo,
                    "assert_calc_status: valor desconocido (ok|undefined|parse_error|evaluation_error|unsupported|out_of_memory)");
            sc.type   = ScriptCmdType::AssertCalcStatus;
            sc.strArg = st;
        }
        else if (lc == "assert_calc_exact") {
            std::string rest;
            std::getline(iss, rest);
            size_t b = rest.find_first_not_of(" \t");
            rest = (b == std::string::npos) ? std::string() : rest.substr(b);
            size_t e = rest.find_last_not_of(" \t");
            if (e != std::string::npos) rest = rest.substr(0, e + 1);
            if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"')
                rest = rest.substr(1, rest.size() - 2);
            if (rest.empty()) return scriptErr(path, lineNo, "assert_calc_exact requiere el texto esperado");
            sc.type   = ScriptCmdType::AssertCalcExact;
            sc.strArg = rest;
        }
        // ── GIAC-C01: Grapher engine probes (append-only) ────────────────
        else if (lc == "assert_calc_input" || lc == "calc_physical") {
            std::getline(iss >> std::ws, sc.strArg);
            if (sc.strArg.empty()) return scriptErr(path,lineNo,"Calculation argument required");
            sc.type = lc == "assert_calc_input" ? ScriptCmdType::AssertCalcInput : ScriptCmdType::CalculationPhysical;
        }
        else if (lc == "assert_regression_model") {
            if (!(iss >> sc.strArg))
                return scriptErr(path,lineNo,"assert_regression_model requires a model (linear, quadratic, exp, ...)");
            sc.type = ScriptCmdType::AssertRegressionModel;
        }
        else if (lc == "assert_regression") {
            std::getline(iss >> std::ws, sc.strArg);
            if (sc.strArg.empty()) return scriptErr(path,lineNo,"Regression query required");
            sc.type = ScriptCmdType::AssertRegression;
        }
        else if (lc == "assert_sequences") {
            std::getline(iss >> std::ws, sc.strArg);
            if (sc.strArg.empty()) return scriptErr(path,lineNo,"Sequences query required");
            sc.type = ScriptCmdType::AssertSequences;
        }
        else if (lc == "assert_probability") {
            std::getline(iss >> std::ws, sc.strArg);
            if (sc.strArg.empty()) return scriptErr(path,lineNo,"Probability query required");
            sc.type = ScriptCmdType::AssertProbability;
        }
        else if (lc == "assert_statistics") {
            std::getline(iss >> std::ws, sc.strArg);
            if (sc.strArg.empty()) return scriptErr(path,lineNo,"Statistics query required");
            sc.type = ScriptCmdType::AssertStatistics;
        }
        else if (lc == "set_locale") {
            if (!(iss >> sc.strArg) ||
                (sc.strArg != "en-US" && sc.strArg != "en-GB" && sc.strArg != "es-ES" && sc.strArg != "es-419"))
                return scriptErr(path,lineNo,"set_locale requires en-US, en-GB, es-ES or es-419");
            sc.type = ScriptCmdType::SetLocale;
        }
        else if (lc == "assert_equations" || lc == "equations_physical") {
            std::getline(iss >> std::ws, sc.strArg);
            if (sc.strArg.empty()) return scriptErr(path,lineNo,"Equations argument required");
            sc.type = lc == "assert_equations" ? ScriptCmdType::AssertEquationsRebuild : ScriptCmdType::EquationsPhysical;
        }
        else if (lc == "production_modifier" || lc == "assert_modifier_badge") {
            if (!(iss >> sc.strArg)) return scriptErr(path,lineNo,"value required");
            if (lc == "production_modifier" && sc.strArg != "shift" && sc.strArg != "alpha")
                return scriptErr(path,lineNo,"shift or alpha required");
            sc.type = lc == "production_modifier" ? ScriptCmdType::ProductionModifier : ScriptCmdType::AssertModifierBadge;
        }
        else if (lc == "assert_modifier" || lc == "calculus_semantic") {
            if (!(iss >> sc.strArg)) return scriptErr(path,lineNo,"value required");
            sc.type = lc == "assert_modifier" ? ScriptCmdType::AssertModifier : ScriptCmdType::CalculusSemantic;
        }
        else if (lc == "time_key") {
            // Emulator-only timing probe: one physical key press+release, then
            // a forced full LVGL refresh. Prints KEY_TIME|name|handle_us|refresh_us.
            std::string name;
            if (!(iss >> name)) return scriptErr(path, lineNo, "time_key requires a key name");
            const KeyCode kc = scriptNameToKeyCode(name);
            if (kc == KeyCode::NONE || !numos::input::physicalRouteFor(kc).found)
                return scriptErr(path, lineNo, "time_key: key not on the production keypad");
            sc.type = ScriptCmdType::TimeKey;
            sc.key = kc;
            sc.strArg = name;
        }
        else if (lc == "assert_matrices") {
            std::getline(iss >> std::ws, sc.strArg);
            if (sc.strArg.empty()) return scriptErr(path,lineNo,"Matrices query required");
            sc.type = ScriptCmdType::AssertMatrices;
        }
        else if (lc == "pool_probe") {
            std::string tag; iss >> tag;
            sc.type = ScriptCmdType::PoolProbe;
            sc.strArg = tag;
        }
        else if (lc == "assert_calculus_layout" || lc == "calculus_probe" || lc == "assert_calculus_closed") {
            sc.type = lc == "calculus_probe" ? ScriptCmdType::CalculusProbe :
                lc == "assert_calculus_closed" ? ScriptCmdType::AssertCalculusClosed : ScriptCmdType::AssertCalculusLayout;
        }
        else if (lc == "assert_calculus_state" || lc == "assert_calculus_focus" || lc == "assert_calculus_equivalent") {
            std::string value;
            std::getline(iss, value);
            auto begin = value.find_first_not_of(" \t");
            if (begin == std::string::npos) return scriptErr(path, lineNo, "calculus assertion requires a value");
            sc.strArg = value.substr(begin);
            sc.type = lc == "assert_calculus_state" ? ScriptCmdType::AssertCalculusState :
                lc == "assert_calculus_focus" ? ScriptCmdType::AssertCalculusFocus : ScriptCmdType::AssertCalculusEquivalent;
        }
        else if (lc == "assert_calculus_engine" ||
                 lc == "assert_calculus_status" ||
                 lc == "assert_calculus_result_kind" ||
                 lc == "assert_calculus_tutor_status" ||
                 lc == "assert_calculus_operation" ||
                 lc == "set_calculus_tutor_disagreement") {
            std::string value, extra;
            if (!(iss >> value) || (iss >> extra))
                return scriptErr(path, lineNo,
                    "calculus hook requiere exactamente un valor");
            if (lc == "assert_calculus_engine") {
                if (value != "giac")
                    return scriptErr(path, lineNo,
                        "assert_calculus_engine requiere giac");
                sc.type = ScriptCmdType::AssertCalculusEngine;
            } else if (lc == "assert_calculus_status") {
                if (value != "ok" && value != "undefined" &&
                    value != "parse_error" && value != "evaluation_error" &&
                    value != "unsupported" && value != "out_of_memory")
                    return scriptErr(path, lineNo,
                        "assert_calculus_status: estado desconocido");
                sc.type = ScriptCmdType::AssertCalculusStatus;
            } else if (lc == "assert_calculus_result_kind") {
                if (value != "structured" && value != "text_fallback" &&
                    value != "none")
                    return scriptErr(path, lineNo,
                        "assert_calculus_result_kind requiere structured|text_fallback|none");
                sc.type = ScriptCmdType::AssertCalculusResultKind;
            } else if (lc == "assert_calculus_tutor_status") {
                if (value != "agreed" && value != "unavailable" &&
                    value != "disabled")
                    return scriptErr(path, lineNo,
                        "assert_calculus_tutor_status requiere agreed|unavailable|disabled");
                sc.type = ScriptCmdType::AssertCalculusTutorStatus;
            } else if (lc == "assert_calculus_operation") {
                if (value != "differentiate" &&
                    value != "integrate_indefinite")
                    return scriptErr(path, lineNo,
                        "assert_calculus_operation: operacion desconocida");
                sc.type = ScriptCmdType::AssertCalculusOperation;
            } else {
                if (value != "on" && value != "off")
                    return scriptErr(path, lineNo,
                        "set_calculus_tutor_disagreement requiere on|off");
                sc.type = ScriptCmdType::SetCalculusTutorDisagreement;
            }
            sc.strArg = value;
        }
        else if (lc == "assert_calculus_result_exact") {
            std::string rest;
            std::getline(iss, rest);
            size_t b = rest.find_first_not_of(" \t");
            rest = b == std::string::npos ? std::string() : rest.substr(b);
            size_t e = rest.find_last_not_of(" \t");
            if (e != std::string::npos) rest = rest.substr(0, e + 1);
            if (rest.size() >= 2 && rest.front() == '"' &&
                rest.back() == '"')
                rest = rest.substr(1, rest.size() - 2);
            if (rest.empty())
                return scriptErr(path, lineNo,
                    "assert_calculus_result_exact requiere texto");
            sc.type = ScriptCmdType::AssertCalculusResultExact;
            sc.strArg = rest;
        }
        else if (lc == "assert_calculus_result_near") {
            std::string expectedText, epsilonText, extra;
            if (!(iss >> expectedText >> epsilonText) || (iss >> extra))
                return scriptErr(path, lineNo,
                    "assert_calculus_result_near requiere EXPECTED EPSILON");
            char* endExpected = nullptr;
            char* endEpsilon = nullptr;
            const double expected =
                std::strtod(expectedText.c_str(), &endExpected);
            const double epsilon =
                std::strtod(epsilonText.c_str(), &endEpsilon);
            if (!endExpected || *endExpected || !endEpsilon || *endEpsilon ||
                epsilon < 0.0)
                return scriptErr(path, lineNo,
                    "assert_calculus_result_near: numeros invalidos");
            sc.type = ScriptCmdType::AssertCalculusResultNear;
            sc.fArgs = {expected, epsilon};
        }
        else if (lc == "assert_equations_engine" ||
                 lc == "assert_equations_status" ||
                 lc == "assert_equations_result_kind" ||
                 lc == "assert_equations_tutor_status") {
            std::string value, extra;
            if (!(iss >> value) || (iss >> extra))
                return scriptErr(path, lineNo,
                    "assert_equations_* requiere exactamente un valor");
            if (lc == "assert_equations_engine") {
                if (value != "giac")
                    return scriptErr(path, lineNo,
                        "assert_equations_engine requiere giac");
                sc.type = ScriptCmdType::AssertEquationsEngine;
            } else if (lc == "assert_equations_status") {
                if (value != "ok" && value != "no_solution" &&
                    value != "all_values" && value != "parse_error" &&
                    value != "unsupported" && value != "undefined" &&
                    value != "evaluation_error" && value != "no_unknown" &&
                    value != "out_of_memory")
                    return scriptErr(path, lineNo,
                        "assert_equations_status: estado desconocido");
                sc.type = ScriptCmdType::AssertEquationsStatus;
            } else if (lc == "assert_equations_result_kind") {
                if (value != "structured" && value != "text_fallback" &&
                    value != "none")
                    return scriptErr(path, lineNo,
                        "assert_equations_result_kind requiere structured|text_fallback|none");
                sc.type = ScriptCmdType::AssertEquationsResultKind;
            } else {
                if (value != "complete" && value != "unavailable" &&
                    value != "disabled")
                    return scriptErr(path, lineNo,
                        "assert_equations_tutor_status requiere complete|unavailable|disabled");
                sc.type = ScriptCmdType::AssertEquationsTutorStatus;
            }
            sc.strArg = value;
        }
        else if (lc == "assert_equations_solution_count") {
            std::string countToken, extra;
            long count = 0;
            if (!(iss >> countToken) ||
                !parseNonNegLong(countToken, count) || (iss >> extra))
                return scriptErr(path, lineNo,
                    "assert_equations_solution_count requiere N >= 0");
            sc.type = ScriptCmdType::AssertEquationsSolutionCount;
            sc.waitN = count;
        }
        else if (lc == "assert_equations_solution_near") {
            std::string variable, indexToken, expectedToken, epsilonToken, extra;
            long index = 0;
            if (!(iss >> variable >> indexToken >> expectedToken >>
                  epsilonToken) ||
                !parseNonNegLong(indexToken, index) || (iss >> extra))
                return scriptErr(path, lineNo,
                    "assert_equations_solution_near requiere VARIABLE INDEX EXPECTED EPSILON");
            char* expectedEnd = nullptr;
            char* epsilonEnd = nullptr;
            const double expected =
                std::strtod(expectedToken.c_str(), &expectedEnd);
            const double epsilon =
                std::strtod(epsilonToken.c_str(), &epsilonEnd);
            if (!expectedEnd || *expectedEnd != '\0' || !epsilonEnd ||
                *epsilonEnd != '\0' || epsilon < 0.0)
                return scriptErr(path, lineNo,
                    "assert_equations_solution_near: numeros invalidos");
            sc.type = ScriptCmdType::AssertEquationsSolutionNear;
            sc.waitN = index;
            sc.strArg = variable;
            sc.fArgs = {expected, epsilon};
        }
        else if (lc == "assert_equations_solution_exact") {
            std::string variable, indexToken;
            long index = 0;
            if (!(iss >> variable >> indexToken) ||
                !parseNonNegLong(indexToken, index))
                return scriptErr(path, lineNo,
                    "assert_equations_solution_exact requiere VARIABLE INDEX TEXTO");
            std::string expected;
            std::getline(iss, expected);
            const size_t begin = expected.find_first_not_of(" \t");
            expected = begin == std::string::npos
                ? std::string() : expected.substr(begin);
            if (expected.size() >= 2 && expected.front() == '"' &&
                expected.back() == '"')
                expected = expected.substr(1, expected.size() - 2);
            if (expected.empty())
                return scriptErr(path, lineNo,
                    "assert_equations_solution_exact requiere TEXTO");
            sc.type = ScriptCmdType::AssertEquationsSolutionExact;
            sc.waitN = index;
            sc.strArg = variable;
            sc.strArg.push_back('\x1f');
            sc.strArg += expected;
        }
        else if (lc == "assert_graph_engine") {
            std::string mode, extra;
            if (!(iss >> mode)) return scriptErr(path, lineNo, "assert_graph_engine requiere giac");
            if (iss >> extra)   return scriptErr(path, lineNo, "assert_graph_engine: demasiados argumentos");
            if (mode != "giac")
                return scriptErr(path, lineNo, "assert_graph_engine: valor desconocido (giac)");
            sc.type   = ScriptCmdType::AssertGraphEngine;
            sc.strArg = mode;
        }
        else if (lc == "assert_graph_compile_status") {
            std::string sTok, st, extra;
            long slot = 0;
            if (!(iss >> sTok) || !parseNonNegLong(sTok, slot) || slot > 5)
                return scriptErr(path, lineNo, "assert_graph_compile_status requiere SLOT 0..5");
            if (!(iss >> st) || (st != "ok" && st != "error"))
                return scriptErr(path, lineNo, "assert_graph_compile_status requiere ok|error");
            if (iss >> extra) return scriptErr(path, lineNo, "assert_graph_compile_status: demasiados argumentos");
            sc.type   = ScriptCmdType::AssertGraphCompileStatus;
            sc.waitN  = slot;
            sc.strArg = st;
        }
        else if (lc == "assert_graph_compile_count") {
            std::string sTok, nTok, extra;
            long slot = 0, n = 0;
            if (!(iss >> sTok) || !parseNonNegLong(sTok, slot) || slot > 5)
                return scriptErr(path, lineNo, "assert_graph_compile_count requiere SLOT 0..5");
            if (!(iss >> nTok) || !parseNonNegLong(nTok, n))
                return scriptErr(path, lineNo, "assert_graph_compile_count requiere N entero >= 0");
            if (iss >> extra) return scriptErr(path, lineNo, "assert_graph_compile_count: demasiados argumentos");
            sc.type  = ScriptCmdType::AssertGraphCompileCount;
            sc.waitN = slot;
            sc.fArgs.push_back(static_cast<double>(n));
        }
        else if (lc == "assert_graph_eval_valid" || lc == "assert_graph_eval_invalid" ||
                 lc == "assert_graph_eval_near") {
            // assert_graph_eval_valid   SLOT T [Y]
            // assert_graph_eval_invalid SLOT T [Y]
            // assert_graph_eval_near    SLOT T [Y] EXPECTED EPS
            // 1 coordenada = funcion mono-parametro del slot; 2 = residual G(x,y).
            std::string sTok;
            long slot = 0;
            if (!(iss >> sTok) || !parseNonNegLong(sTok, slot) || slot > 5)
                return scriptErr(path, lineNo, "assert_graph_eval_*: requiere SLOT 0..5");
            std::string tok;
            std::vector<double> nums;
            while (iss >> tok) {
                char* end = nullptr;
                double v = std::strtod(tok.c_str(), &end);
                if (!end || *end != '\0')
                    return scriptErr(path, lineNo, "assert_graph_eval_*: argumento no numerico");
                nums.push_back(v);
            }
            const bool isNear = (lc == "assert_graph_eval_near");
            if (isNear ? (nums.size() != 3 && nums.size() != 4)
                       : (nums.size() != 1 && nums.size() != 2))
                return scriptErr(path, lineNo, isNear
                    ? "assert_graph_eval_near requiere SLOT T [Y] EXPECTED EPS"
                    : "assert_graph_eval_valid/_invalid requiere SLOT T [Y]");
            sc.type  = isNear ? ScriptCmdType::AssertGraphEvalNear
                     : (lc == "assert_graph_eval_valid")
                         ? ScriptCmdType::AssertGraphEvalValid
                         : ScriptCmdType::AssertGraphEvalInvalid;
            sc.waitN = slot;
            sc.fArgs = std::move(nums);
        }
        else if (lc == "giac_reset") {
            std::string extra;
            if (iss >> extra) return scriptErr(path, lineNo, "giac_reset no acepta argumentos");
            sc.type = ScriptCmdType::GiacReset;
        }
        else if (lc == "giac_samples_mark") {
            std::string extra;
            if (iss >> extra) return scriptErr(path, lineNo, "giac_samples_mark no acepta argumentos");
            sc.type = ScriptCmdType::GiacSamplesMark;
        }
        else if (lc == "assert_giac_samples_max") {
            std::string countToken, extra;
            long count = 0;
            if (!(iss >> countToken) || !parseNonNegLong(countToken, count))
                return scriptErr(path, lineNo, "assert_giac_samples_max requiere N entero >= 0");
            if (iss >> extra)
                return scriptErr(path, lineNo, "assert_giac_samples_max: demasiados argumentos");
            sc.type = ScriptCmdType::AssertGiacSamplesMax;
            sc.waitN = count;
        }
        else if (lc == "assert_giac_live_handles") {
            std::string countToken, extra;
            long count = 0;
            if (!(iss >> countToken) ||
                !parseNonNegLong(countToken, count))
                return scriptErr(path, lineNo,
                    "assert_giac_live_handles requiere N entero >= 0");
            if (iss >> extra)
                return scriptErr(path, lineNo,
                    "assert_giac_live_handles: demasiados argumentos");
            sc.type = ScriptCmdType::AssertGiacLiveHandles;
            sc.waitN = count;
        }
        // CORRECTNESS-E2E-01 dump hooks (read-only; see e2eDump* below).
        else if (lc == "dump_calc" || lc == "dump_calculus" || lc == "dump_equations") {
            std::string tag, opt, extra;
            if (!(iss >> tag)) return scriptErr(path, lineNo, "dump_* requiere TAG");
            if (iss >> opt) {
                if (lc != "dump_calc" || opt != "tree" || (iss >> extra))
                    return scriptErr(path, lineNo, "dump_*: argumento invalido (dump_calc TAG [tree])");
                sc.waitN = 1;
            }
            sc.type = lc == "dump_calc" ? ScriptCmdType::DumpCalc
                    : lc == "dump_calculus" ? ScriptCmdType::DumpCalculus
                    : ScriptCmdType::DumpEquations;
            sc.strArg = tag;
        }
        else if (lc == "dump_graph") {
            std::string tag, slotToken, tok;
            long slot = 0;
            if (!(iss >> tag >> slotToken) || !parseNonNegLong(slotToken, slot) || slot > 5)
                return scriptErr(path, lineNo, "dump_graph requiere TAG SLOT(0..5) [X ...]");
            while (iss >> tok) {
                char* end = nullptr;
                const double v = std::strtod(tok.c_str(), &end);
                if (!end || *end) return scriptErr(path, lineNo, "dump_graph: X no numerico");
                sc.fArgs.push_back(v);
            }
            sc.type = ScriptCmdType::DumpGraph;
            sc.strArg = tag;
            sc.waitN = slot;
        }
        else if (lc == "giac_eval") {
            std::string tag, rest;
            if (!(iss >> tag)) return scriptErr(path, lineNo, "giac_eval requiere TAG TEXTO");
            std::getline(iss, rest);
            const size_t b = rest.find_first_not_of(" \t");
            rest = b == std::string::npos ? std::string() : rest.substr(b);
            if (rest.empty()) return scriptErr(path, lineNo, "giac_eval requiere TEXTO");
            sc.type = ScriptCmdType::GiacEval;
            sc.strArg = tag;
            sc.textArg = rest;
        }
#if defined(NUMOS_NEO_APP_SMOKE)
        else if (lc == "neo_source" ||
                 lc == "assert_neo_console_contains") {
            std::string rest;
            std::getline(iss, rest);
            const size_t begin = rest.find_first_not_of(" \t");
            rest = begin == std::string::npos
                ? std::string() : rest.substr(begin);
            if (lc == "assert_neo_console_contains" &&
                rest.size() >= 2 && rest.front() == '"' &&
                rest.back() == '"') {
                rest = rest.substr(1, rest.size() - 2);
            }
            if (rest.empty())
                return scriptErr(path, lineNo,
                    "neo_source/assert_neo_console_contains requiere texto");
            sc.type = lc == "neo_source"
                ? ScriptCmdType::NeoSource
                : ScriptCmdType::AssertNeoConsoleContains;
            sc.strArg = std::move(rest);
        }
        else if (lc == "assert_neo_engine") {
            std::string engine, extra;
            if (!(iss >> engine) ||
                (engine != "giac" && engine != "native") ||
                (iss >> extra))
                return scriptErr(path, lineNo,
                    "assert_neo_engine requiere giac|native");
            sc.type = ScriptCmdType::AssertNeoEngine;
            sc.strArg = engine;
        }
        else if (lc == "neo_snapshot_counts") {
            std::string extra;
            if (iss >> extra)
                return scriptErr(path, lineNo,
                    "neo_snapshot_counts no acepta argumentos");
            sc.type = ScriptCmdType::NeoSnapshotCounts;
        }
        else if (lc == "assert_neo_count_unchanged") {
            std::string engine, extra;
            if (!(iss >> engine) ||
                (engine != "giac" && engine != "native") ||
                (iss >> extra))
                return scriptErr(path, lineNo,
                    "assert_neo_count_unchanged requiere giac|native");
            sc.type = ScriptCmdType::AssertNeoCountUnchanged;
            sc.strArg = engine;
        }
        else if (lc == "assert_neo_plot_compile_count") {
            std::string countToken, extra;
            long count = 0;
            if (!(iss >> countToken) ||
                !parseNonNegLong(countToken, count) || (iss >> extra))
                return scriptErr(path, lineNo,
                    "assert_neo_plot_compile_count requiere N >= 0");
            sc.type = ScriptCmdType::AssertNeoPlotCompileCount;
            sc.waitN = count;
        }
        else if (lc == "assert_neo_plot_active") {
            std::string extra;
            if (iss >> extra)
                return scriptErr(path, lineNo,
                    "assert_neo_plot_active no acepta argumentos");
            sc.type = ScriptCmdType::AssertNeoPlotActive;
        }
        else if (lc == "assert_neo_plot_near") {
            std::string xToken, expectedToken, epsilonToken, extra;
            if (!(iss >> xToken >> expectedToken >> epsilonToken) ||
                (iss >> extra))
                return scriptErr(path, lineNo,
                    "assert_neo_plot_near requiere X EXPECTED EPSILON");
            char* xEnd = nullptr;
            char* expectedEnd = nullptr;
            char* epsilonEnd = nullptr;
            const double x = std::strtod(xToken.c_str(), &xEnd);
            const double expected =
                std::strtod(expectedToken.c_str(), &expectedEnd);
            const double epsilon =
                std::strtod(epsilonToken.c_str(), &epsilonEnd);
            if (!xEnd || *xEnd || !expectedEnd || *expectedEnd ||
                !epsilonEnd || *epsilonEnd || epsilon < 0.0)
                return scriptErr(path, lineNo,
                    "assert_neo_plot_near: numeros invalidos");
            sc.type = ScriptCmdType::AssertNeoPlotNear;
            sc.fArgs = {x, expected, epsilon};
        }
#endif
        else {
            return scriptErr(path, lineNo, "comando desconocido");
        }

        g_script.push_back(std::move(sc));
    }

    g_scriptActive = !g_script.empty();
    std::printf("[SCRIPT] cargado '%s': %zu comandos\n", path, g_script.size());
    return true;
}

// ════════════════════════════════════════════════════════════════════════════
// Phase 4B-C: aserciones semanticas (sin OCR, sin pixeles).
// ════════════════════════════════════════════════════════════════════════════

// Forma textual canonica del resultado de CalculationApp. Lee el ExactVal ya
// calculado (no toca el render) y lo formatea. Es EXACTA para los casos que
// asertamos —entero y fraccion pura, p.ej. "3" y "5/6"— y best-effort (forma
// lineal determinista) para radicales/π/e, cuya asercion queda fuera del
// alcance de esta fase.
static std::string formatExactVal(const vpam::ExactVal& v)
{
    if (!v.ok)         return v.error.empty() ? std::string("ERROR") : v.error;
    if (v.approximate) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.10g", v.approxVal);
        return std::string(buf);
    }

    auto frac = [](long long n, long long d) -> std::string {
        char buf[48];
        if (d == 1) std::snprintf(buf, sizeof(buf), "%lld", n);
        else        std::snprintf(buf, sizeof(buf), "%lld/%lld", n, d);
        return std::string(buf);
    };

    // Entero o fraccion pura (den>0): el caso comun y el unico que asertamos.
    if (v.inner == 1 && v.piMul == 0 && v.eMul == 0)
        return frac(static_cast<long long>(v.num), static_cast<long long>(v.den));

    // Radicales / π / e: forma lineal best-effort.
    std::string s = frac(static_cast<long long>(v.num), static_cast<long long>(v.den));
    if (v.inner > 1) {
        s += "*";
        if (v.outer != 1) { s += std::to_string(static_cast<long long>(v.outer)); s += "*"; }
        s += "sqrt(" + std::to_string(static_cast<long long>(v.inner)) + ")";
    }
    if (v.piMul != 0) { s += "*pi"; if (v.piMul != 1) s += "^" + std::to_string(static_cast<int>(v.piMul)); }
    if (v.eMul  != 0) { s += "*e";  if (v.eMul  != 1) s += "^" + std::to_string(static_cast<int>(v.eMul));  }
    return s;
}

// Nombre canonico de la app activa (coherente con canonicalAppName()).
static const char* activeAppName()
{
    return (g_mode == AppMode::SPLASH)        ? "Splash"
         : (g_mode == AppMode::MENU)          ? "Menu"
         : (g_mode == AppMode::SETTINGS)      ? "Settings"
         : (g_mode == AppMode::MATH_SHOWCASE) ? "MathShowcase"
         : (g_mode == AppMode::STATISTICS)    ? "Statistics"
         : (g_mode == AppMode::PROBABILITY)   ? "Probability"
         : (g_mode == AppMode::SEQUENCES)     ? "Sequences"
         : (g_mode == AppMode::REGRESSION)    ? "Regression"
         : (g_mode == AppMode::MATRICES)      ? "Matrices"
         : (g_mode == AppMode::GRAPHER)       ? "Grapher"
         : (g_mode == AppMode::MATH_VISUAL)   ? "Math Visual"
         : (g_mode == AppMode::EQUATIONS)     ? "Equations"
         : (g_mode == AppMode::CALCULUS)      ? "Calculus"
#if defined(NUMOS_NEO_APP_SMOKE)
         : (g_mode == AppMode::NEO_LANGUAGE)  ? "NeoLanguage"
#endif
                                              : "Calculation";
}

// Diagnostico de asercion: SIEMPRE se imprime (independiente de --quiet, que
// solo silencia ruido por-frame). Un FAIL marca exit 4 y detiene el replay.
static void assertFail(int line, const std::string& msg)
{
    std::fprintf(stderr, "[ASSERT] %s:%d: FAIL - %s\n",
                 g_opts.scriptPath ? g_opts.scriptPath : "<script>", line, msg.c_str());
    g_exitCode = 4;
    g_quit     = true;
}
static void assertPass(int line, const std::string& msg)
{
    std::printf("[ASSERT] %s:%d: PASS - %s\n",
                g_opts.scriptPath ? g_opts.scriptPath : "<script>", line, msg.c_str());
}

// ════════════════════════════════════════════════════════════════════════════
// CORRECTNESS-E2E-01 — read-only observability for the e2e oracle harness.
//
// The harness (tests/e2e) needs, per case, machine-readable ground truth of
// what NumOS did: the authored input AST, the exact text handed to Giac, the
// engine status/texts and the result AST actually given to the result canvas.
// Several of those live in private members of the apps. Rather than touching
// shared (firmware) headers, this emulator-only TU reads them through the
// standard explicit-instantiation access rule ([temp.spec.general]: access is
// not checked for names in an explicit instantiation). Nothing here writes app
// state, allocates in product paths, or runs unless a script asks for it.
// Each command prints exactly ONE line: `@E2E {json}`.
// ════════════════════════════════════════════════════════════════════════════
namespace e2e {
template <typename Tag, typename Tag::type Member>
struct Rob { friend typename Tag::type get(Tag) { return Member; } };
#define NUMOS_E2E_ROB(NAME, TYPE, MEMBER)                                   \
    struct NAME { using type = TYPE; friend type get(NAME); };             \
    template struct Rob<NAME, MEMBER>;

NUMOS_E2E_ROB(CalcRootRow,   vpam::NodeRow* CalculationApp::*,  &CalculationApp::_rootRow)
NUMOS_E2E_ROB(CalcResultRow, vpam::NodeRow* CalculationApp::*,  &CalculationApp::_resultRow)
NUMOS_E2E_ROB(CalcMode,      numos::CalculationFormat CalculationApp::*, &CalculationApp::_resultMode)
NUMOS_E2E_ROB(CalcFixed,     uint8_t CalculationApp::*,         &CalculationApp::_fixedPlaces)
NUMOS_E2E_ROB(CalcEngShift,  int CalculationApp::*,             &CalculationApp::_engineeringShift)
NUMOS_E2E_ROB(CalcApprox,    std::string CalculationApp::*,     &CalculationApp::_approxText)
NUMOS_E2E_ROB(CalcExact,     std::string CalculationApp::*,     &CalculationApp::_exactText)
NUMOS_E2E_ROB(CalcLabel,     lv_obj_t* CalculationApp::*,       &CalculationApp::_resultTextLabel)
NUMOS_E2E_ROB(CalcFmtMenu,   lv_obj_t* CalculationApp::*,       &CalculationApp::_formatMenu)
NUMOS_E2E_ROB(CalcHistIdx,   int CalculationApp::*,             &CalculationApp::_historyIndex)
NUMOS_E2E_ROB(CalcCursor,    vpam::CursorController CalculationApp::*, &CalculationApp::_cursor)
NUMOS_E2E_ROB(CalcChoices,   numos::CalculationFormat (CalculationApp::*)[static_cast<int>(numos::CalculationFormat::Count)], &CalculationApp::_formatChoices)
NUMOS_E2E_ROB(CalcChoiceN,   uint8_t CalculationApp::*,         &CalculationApp::_formatChoiceCount)
NUMOS_E2E_ROB(CalcChoice,    uint8_t CalculationApp::*,         &CalculationApp::_formatChoice)
NUMOS_E2E_ROB(GrExprRow,     vpam::NodeRow* (GrapherApp::*)[6], &GrapherApp::_exprASTRow)
NUMOS_E2E_ROB(GrFuncs,       grapher::CartesianFunction (GrapherApp::*)[6], &GrapherApp::_funcs)
NUMOS_E2E_ROB(GrNumFuncs,    int GrapherApp::*,                 &GrapherApp::_numFuncs)
NUMOS_E2E_ROB(GrRpnToGiac,   bool (*)(const std::vector<Token>&, std::string&), &grapher::GraphModel::rpnToGiacText)
NUMOS_E2E_ROB(CuInputRow,    vpam::NodeRow* CalculusApp::*,     &CalculusApp::_inputRow)
NUMOS_E2E_ROB(CuResultRow,   vpam::NodeRow* CalculusApp::*,     &CalculusApp::_resultRow)
NUMOS_E2E_ROB(CuSerialized,  std::string CalculusApp::*,        &CalculusApp::_serializedInput)
NUMOS_E2E_ROB(CuGiac,        numos::StructuredCalculusResult CalculusApp::*, &CalculusApp::_giacResult)
NUMOS_E2E_ROB(CuVariable,    char CalculusApp::*,               &CalculusApp::_variable)
NUMOS_E2E_ROB(EqRows,        vpam::NodeRow* (EquationsApp::*)[3], &EquationsApp::_eqRowData)
NUMOS_E2E_ROB(EqCount,       int EquationsApp::*,               &EquationsApp::_numEquations)
NUMOS_E2E_ROB(EqEditRow,     vpam::NodeRow* EquationsApp::*,    &EquationsApp::_editRow)
NUMOS_E2E_ROB(EqGiac,        numos::StructuredSolveResult EquationsApp::*, &EquationsApp::_giacResult)
#undef NUMOS_E2E_ROB

static void jsonEscape(const std::string& s, std::string& out) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) { char b[8]; std::snprintf(b, sizeof(b), "\\u%04x", c); out += b; }
                else out += static_cast<char>(c);
        }
    }
    out += '"';
}
static std::string js(const std::string& s) { std::string o; jsonEscape(s, o); return o; }

static const char* opName(vpam::OpKind k) {
    static const char* n[] = {"Add","Sub","Mul","Div","PlusMinus","Eq","Lt","Gt","Le","Ge","Ne",
                              "UnitProduct","UnitAttach","UnitAttachTight"};
    const unsigned i = static_cast<unsigned>(k);
    return i < sizeof(n)/sizeof(n[0]) ? n[i] : "Op?";
}
static const char* funcName(vpam::FuncKind k) {
    static const char* n[] = {"sin","cos","tan","asin","acos","atan","ln","log","fact"};
    const unsigned i = static_cast<unsigned>(k);
    return i < sizeof(n)/sizeof(n[0]) ? n[i] : "fn?";
}
static const char* delimName(vpam::DelimKind k) {
    switch (k) {
        case vpam::DelimKind::Paren: return "paren";
        case vpam::DelimKind::Bracket: return "bracket";
        case vpam::DelimKind::Brace: return "brace";
        case vpam::DelimKind::Bar: return "bar";
    }
    return "delim?";
}

// Compact, single-line structural S-expression of a MathAST (no layout
// metrics). Grammar (parsed by tests/e2e/common/sexpr.py):
//   row := "[" node* "]"     node := row | "(" HEAD arg* ")"
static void sexpr(const vpam::MathNode* n, std::string& out, int depth = 0) {
    using namespace vpam;
    if (!n) { out += "null"; return; }
    if (depth > 200) { out += "(depth-limit)"; return; }
    auto kids = [&](int from = 0) {
        for (int i = from; i < n->childCount(); ++i) { out += ' '; sexpr(n->child(i), out, depth + 1); }
    };
    switch (n->type()) {
        case NodeType::Row:
            out += '[';
            for (int i = 0; i < n->childCount(); ++i) { if (i) out += ' '; sexpr(n->child(i), out, depth + 1); }
            out += ']';
            return;
        case NodeType::Number:
            out += "(num "; jsonEscape(static_cast<const NodeNumber*>(n)->value(), out); out += ')'; return;
        case NodeType::Operator:
            out += "(op "; out += opName(static_cast<const NodeOperator*>(n)->op()); out += ')'; return;
        case NodeType::Empty: out += "(empty)"; return;
        case NodeType::Fraction: out += "(frac"; kids(); out += ')'; return;
        case NodeType::Power: out += "(pow"; kids(); out += ')'; return;
        case NodeType::Root:
            out += static_cast<const NodeRoot*>(n)->hasDegree() ? "(root" : "(sqrt"; kids(); out += ')'; return;
        case NodeType::Paren:
            out += "(paren "; out += delimName(static_cast<const NodeParen*>(n)->delimKind()); kids(); out += ')'; return;
        case NodeType::Function:
            out += "(fn "; out += funcName(static_cast<const NodeFunction*>(n)->funcKind()); kids(); out += ')'; return;
        case NodeType::LogBase: out += "(logb"; kids(); out += ')'; return;
        case NodeType::Constant: {
            const auto k = static_cast<const NodeConstant*>(n)->constKind();
            out += k == ConstKind::Pi ? "(const pi)" : k == ConstKind::E ? "(const e)" : "(const i)"; return;
        }
        case NodeType::Variable: {
            const char c = static_cast<const NodeVariable*>(n)->name();
            out += "(var ";
            jsonEscape(c == VAR_ANS ? std::string("Ans") : c == VAR_PREANS ? std::string("PreAns") : std::string(1, c), out);
            out += ')'; return;
        }
        case NodeType::PeriodicDecimal: {
            const auto* p = static_cast<const NodePeriodicDecimal*>(n);
            out += p->isNegative() ? "(periodic - " : "(periodic + ";
            jsonEscape(p->intPart(), out); out += ' '; jsonEscape(p->nonRepeat(), out); out += ' ';
            jsonEscape(p->repeat(), out); out += ')'; return;
        }
        case NodeType::Symbol:
            out += "(sym "; jsonEscape(static_cast<const NodeSymbol*>(n)->name(), out); out += ')'; return;
        case NodeType::SpecialValue:
            out += "(special "; jsonEscape(static_cast<const NodeSpecialValue*>(n)->label(), out); out += ')'; return;
        case NodeType::Call:
            out += "(call "; jsonEscape(static_cast<const NodeCall*>(n)->name(), out); kids(); out += ')'; return;
        default: {
            out += "(node"; out += std::to_string(static_cast<int>(n->type())); kids(); out += ')'; return;
        }
    }
}
static std::string sx(const vpam::MathNode* n) { std::string o; sexpr(n, o); return o; }

static void emit(const std::string& body) {
    std::printf("@E2E {%s}\n", body.c_str());
    std::fflush(stdout);
}
static std::string kv(const char* k, const std::string& jsonValue) {
    return std::string(",\"") + k + "\":" + jsonValue;
}
static std::string num(double v) {
    if (!std::isfinite(v)) return "null";
    char b[40]; std::snprintf(b, sizeof(b), "%.17g", v); return b;
}
static const char* angle() { return vpam::g_angleMode == vpam::AngleMode::DEG ? "deg" : "rad"; }
static const char* statusName(numos::MathEngineStatus s) {
    switch (s) {
        case numos::MathEngineStatus::Ok: return "ok";
        case numos::MathEngineStatus::Undefined: return "undefined";
        case numos::MathEngineStatus::ParseError: return "parse_error";
        case numos::MathEngineStatus::EvaluationError: return "evaluation_error";
        case numos::MathEngineStatus::Unsupported: return "unsupported";
        case numos::MathEngineStatus::OutOfMemory: return "out_of_memory";
        case numos::MathEngineStatus::UnitsUnavailable: return "units_unavailable";
        case numos::MathEngineStatus::QuantityError: return "quantity_error";
    }
    return "?";
}

static void dumpCalc(const std::string& tag, bool tree) {
    std::string b = "\"tag\":" + js(tag) + kv("surface", "\"calculation\"") +
                    kv("app", js(activeAppName())) + kv("angle", js(angle()));
    if (g_mode != AppMode::CALCULATION || !g_calcApp || !g_calcApp->isActive()) {
        emit(b + kv("ok", "false")); return;
    }
    CalculationApp& app = *g_calcApp;
    const vpam::NodeRow* root = app.*get(CalcRootRow{});
    std::string ser, diag;
    const bool complete = root && numos::CalculationEngine::serializeForGiac(root, ser, diag, true);
    const auto& cur = (app.*get(CalcCursor{})).cursor();
    lv_obj_t* label = app.*get(CalcLabel{});
    const bool labelVisible = label && !lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN);
    const auto mode = app.*get(CalcMode{});
    b += kv("ok", "true");
    b += kv("input", js(sx(root)));
    b += kv("giac_in", js(ser)) + kv("giac_complete", complete ? "true" : "false") + kv("giac_diag", js(diag));
    b += kv("cursor_root", cur.row == root ? "true" : "false") + kv("cursor_index", std::to_string(cur.index));
    b += kv("has_result", app.debugHasResult() ? "true" : "false");
    b += kv("status", js(app.debugCalcStatus())) + kv("kind", js(app.debugCalcResultKind()));
    b += kv("exact", js(app.*get(CalcExact{}))) + kv("approx", js(app.*get(CalcApprox{})));
    b += kv("display", app.debugHasResult() && !labelVisible ? js(sx(app.*get(CalcResultRow{}))) : "null");
    b += kv("display_label", labelVisible ? js(lv_label_get_text(label)) : "null");
    b += kv("format", std::to_string(static_cast<unsigned>(mode)));
    b += kv("format_name", js(numos::calculationFormatLabel(mode, false)));
    b += kv("fixed_places", std::to_string(static_cast<unsigned>(app.*get(CalcFixed{}))));
    b += kv("eng_shift", std::to_string(app.*get(CalcEngShift{})));
    b += kv("history_index", std::to_string(app.*get(CalcHistIdx{})));
    b += kv("format_menu", app.*get(CalcFmtMenu{}) ? "true" : "false");
    if (app.*get(CalcFmtMenu{})) {
        // Choice list of the open FORMAT menu (top level) or digit picker.
        std::string c = "[";
        const unsigned n = app.*get(CalcChoiceN{});
        for (unsigned i = 0; i < n && i < static_cast<unsigned>(numos::CalculationFormat::Count); ++i) {
            if (i) c += ',';
            c += std::to_string(static_cast<unsigned>((app.*get(CalcChoices{}))[i]));
        }
        b += kv("menu_choices", c + "]") + kv("menu_choice", std::to_string(static_cast<unsigned>(app.*get(CalcChoice{}))));
    }
    b += kv("toolbox", ui::toolbox::active() ? "true" : "false");
    b += kv("decimal_precision", std::to_string(setting_decimal_precision));
    if (tree) b += kv("tree", js(root ? vpam::dumpTree(root) : std::string("(null)")));
    emit(b);
}

static void dumpGraph(const std::string& tag, int slot, const std::vector<double>& xs) {
    std::string b = "\"tag\":" + js(tag) + kv("surface", "\"grapher\"") +
                    kv("app", js(activeAppName())) + kv("angle", js(angle())) + kv("slot", std::to_string(slot));
    if (g_mode != AppMode::GRAPHER || !g_grapherApp) { emit(b + kv("ok", "false")); return; }
    GrapherApp& app = *g_grapherApp;
    const int count = app.*get(GrNumFuncs{});
    const vpam::NodeRow* row = (app.*get(GrExprRow{}))[slot];
    b += kv("ok", "true") + kv("count", std::to_string(count)) + kv("input", js(sx(row)));
    if (slot < count) {
        const grapher::CartesianFunction& f = (app.*get(GrFuncs{}))[slot];
        auto giac = [&](const std::vector<Token>& rpn, bool valid) {
            std::string t;
            if (!valid || rpn.empty() || !get(GrRpnToGiac{})(rpn, t)) return std::string("null");
            return js(t);
        };
        b += kv("text", js(f.text)) + kv("valid", f.valid ? "true" : "false");
        b += kv("kind", js(app.debugSlotKind(slot))) + kv("reason", js(app.debugSlotInvalidReason(slot)));
        b += kv("giac_rpn", giac(f.rpn, f.rpnValid)) + kv("giac_rpn_l", giac(f.rpnL, f.rpnLValid));
        b += kv("giac_rpn_y", giac(f.rpnY, f.rpnYValid));
        b += kv("compile_ok", app.debugSlotCompileOk(slot) ? "true" : "false");
        std::string vals = "[";
        for (size_t i = 0; i < xs.size(); ++i) {
            if (i) vals += ',';
            vals += "[" + num(xs[i]) + "," + num(app.debugSlotEvalParam(slot, static_cast<float>(xs[i]))) + "]";
        }
        b += kv("values", vals + "]");
    }
    emit(b);
}

static void dumpCalculus(const std::string& tag) {
    std::string b = "\"tag\":" + js(tag) + kv("surface", "\"calculus\"") +
                    kv("app", js(activeAppName())) + kv("angle", js(angle()));
    if (g_mode != AppMode::CALCULUS || !g_calculusApp) { emit(b + kv("ok", "false")); return; }
    CalculusApp& app = *g_calculusApp;
    const auto& r = app.*get(CuGiac{});
    b += kv("ok", "true") + kv("state", js(app.debugStateName())) + kv("focus", js(app.debugFocusName()));
    b += kv("variable", js(std::string(1, app.*get(CuVariable{}))));
    b += kv("input", js(sx(app.*get(CuInputRow{})))) + kv("giac_in", js(app.*get(CuSerialized{})));
    b += kv("status", js(statusName(r.status))) + kv("unevaluated", r.unevaluated ? "true" : "false");
    b += kv("exact", js(r.exactText)) + kv("approx", js(r.approximateText)) + kv("diag", js(r.diagnostic));
    b += kv("display", js(sx(app.*get(CuResultRow{}))));
    emit(b);
}

static void dumpEquations(const std::string& tag) {
    std::string b = "\"tag\":" + js(tag) + kv("surface", "\"equations\"") +
                    kv("app", js(activeAppName())) + kv("angle", js(angle()));
    if (g_mode != AppMode::EQUATIONS || !g_equationsApp) { emit(b + kv("ok", "false")); return; }
    EquationsApp& app = *g_equationsApp;
    const int n = app.*get(EqCount{});
    const auto& r = app.*get(EqGiac{});
    std::string eqs = "[";
    for (int i = 0; i < n && i < 3; ++i) { if (i) eqs += ','; eqs += js(sx((app.*get(EqRows{}))[i])); }
    b += kv("ok", "true") + kv("equations", eqs + "]") + kv("edit", js(sx(app.*get(EqEditRow{}))));
    b += kv("status", js(statusName(r.status))) + kv("set_kind", std::to_string(static_cast<unsigned>(r.setKind)));
    b += kv("raw_exact", js(r.rawExactText)) + kv("diag", js(r.diagnostic));
    std::string groups = "[";
    for (size_t g = 0; g < r.groups.size(); ++g) {
        if (g) groups += ',';
        groups += '[';
        for (size_t i = 0; i < r.groups[g].values.size(); ++i) {
            const auto& s = r.groups[g].values[i];
            if (i) groups += ',';
            groups += "{\"var\":" + js(s.variable) + ",\"exact\":" + js(s.exactText) +
                      ",\"approx\":" + js(s.approximateText) + ",\"real\":" +
                      (s.hasApproximateReal ? num(s.approximateReal) : std::string("null")) + "}";
        }
        groups += ']';
    }
    b += kv("groups", groups + "]");
    emit(b);
}

static void giacEval(const std::string& tag, const std::string& text) {
    auto r = numos::GiacEngine::instance().evaluateStructured(text.c_str(), true);
    std::string b = "\"tag\":" + js(tag) + kv("surface", "\"giac\"") + kv("angle", js(angle()));
    b += kv("ok", "true") + kv("giac_in", js(text)) + kv("status", js(statusName(r.base.status)));
    b += kv("exact", js(r.base.exactText)) + kv("approx", js(r.base.approximateText));
    b += kv("diag", js(r.base.diagnostic));
    emit(b);
}
} // namespace e2e

// Procesa el comando de script de ESTE frame. Se llama AL INICIO del bucle,
// antes de processSdlEvents(), avance de tick y lv_timer_handler().
static void scriptStepBegin()
{
    if (!g_scriptActive || g_scriptDone)   return;
    if (g_scriptWait > 0) { --g_scriptWait; return; }
    if (!g_whileBusy.empty() && (g_scriptPC >= g_script.size() || g_script[g_scriptPC].type == ScriptCmdType::WhileBusy)) {
        assertFail(g_whileBusyLine, "while_busy: no calculation took long enough to press the keys");
        g_whileBusy.clear();
    }
    if (g_scriptPC >= g_script.size()) { g_scriptDone = true; return; }

    const ScriptCmd& sc = g_script[g_scriptPC++];
    switch (sc.type) {
        case ScriptCmdType::Wait:
            g_scriptWait = sc.waitN;     // 0 => el siguiente comando corre el proximo frame
            break;
        case ScriptCmdType::Key:
        case ScriptCmdType::KeyDown:
        case ScriptCmdType::KeyRepeat:
        case ScriptCmdType::KeyUp: {
            const KeyAction action = sc.type == ScriptCmdType::KeyUp ? KeyAction::RELEASE
                : sc.type == ScriptCmdType::KeyRepeat ? KeyAction::REPEAT : KeyAction::PRESS;
            if (sc.logical) {
                dispatchKey(sc.key, action, action != KeyAction::RELEASE);
                if (sc.type == ScriptCmdType::Key) dispatchKey(sc.key, KeyAction::RELEASE, false);
                break;
            }
            const auto route = numos::input::physicalRouteFor(sc.key);
            if (sc.type == ScriptCmdType::Key || sc.type == ScriptCmdType::KeyDown)
                latchPhysicalModifiers(route);
            dispatchPhysical(route.row, route.col, action);
            if (sc.type == ScriptCmdType::Key) dispatchPhysical(route.row, route.col, KeyAction::RELEASE);
            break;
        }
        case ScriptCmdType::SdlText:
        case ScriptCmdType::SdlDown:
        case ScriptCmdType::SdlUp:
        case ScriptCmdType::SdlRepeat: {
            SDL_Event event{};
            if (sc.type == ScriptCmdType::SdlText) {
                event.type = SDL_TEXTINPUT;
                std::memcpy(event.text.text, sc.strArg.c_str(), sc.strArg.size() + 1);
            } else {
                event.type = sc.type == ScriptCmdType::SdlUp ? SDL_KEYUP : SDL_KEYDOWN;
                event.key.keysym.sym = SDL_GetKeyFromName(sc.strArg.c_str());
                event.key.repeat = sc.type == ScriptCmdType::SdlRepeat;
            }
            if (SDL_PushEvent(&event) != 1) assertFail(sc.line, "SDL replay queue failure");
            // processSdlEvents consumes this before the next assertion/frame.
            break;
        }
        case ScriptCmdType::WhileBusy: {
            g_whileBusyLine = sc.line;
            std::istringstream names(sc.strArg);
            for (std::string name; names >> name;) {
                const auto route = numos::input::physicalRouteFor(scriptNameToKeyCode(name));
                g_whileBusy.push_back({route.row, route.col});
            }
            break;
        }
        case ScriptCmdType::BusyNotice: {
            std::vector<uint16_t> pixels(SCREEN_W * ui::busynotice::HEIGHT);
            std::ofstream out(sc.strArg, std::ios::binary);
            if (!ui::busynotice::compose(pixels.data()) || !out) { assertFail(sc.line, "busy_notice"); break; }
            out << "P6\n" << SCREEN_W << " " << ui::busynotice::HEIGHT << "\n255\n";
            for (const uint16_t p : pixels) out << char((p >> 11) * 255 / 31) << char((p >> 5 & 63) * 255 / 63) << char((p & 31) * 255 / 31);
            break;
        }
        case ScriptCmdType::Screenshot:
            g_pendingShot     = true;
            g_pendingShotPath = sc.strArg;   // captura tras el render de este frame
            break;
        case ScriptCmdType::Log:
            std::printf("[SCRIPT] %s\n", sc.strArg.c_str());
            break;

        // ── Phase 5A: lanzar app por nombre (misma ruta que el launcher) ──
        case ScriptCmdType::OpenApp:
            launchApp(static_cast<int>(sc.waitN));
            break;

        // ── Phase 4B-C: aserciones semanticas ───────────────────────────
        case ScriptCmdType::AssertApp: {
            const char* cur = activeAppName();
            if (sc.strArg == cur)
                assertPass(sc.line, "assert_app " + sc.strArg);
            else
                assertFail(sc.line, "assert_app esperaba '" + sc.strArg +
                                    "' pero la app activa es '" + cur + "'");
            break;
        }
#if defined(NUMOS_NEO_APP_SMOKE)
        case ScriptCmdType::NeoSource:
            if (g_mode != AppMode::NEO_LANGUAGE || !g_neoLangApp) {
                assertFail(sc.line,
                    "neo_source requiere NeoLanguage activa");
                break;
            }
            g_neoLangApp->debugSetSource(sc.strArg.c_str());
            std::printf("[SCRIPT] neo_source %s\n", sc.strArg.c_str());
            break;
        case ScriptCmdType::AssertNeoEngine: {
            if (g_mode != AppMode::NEO_LANGUAGE || !g_neoLangApp) {
                assertFail(sc.line,
                    "assert_neo_engine requiere NeoLanguage activa");
                break;
            }
            const char* actual = g_neoLangApp->debugMathEngine();
            if (sc.strArg == actual)
                assertPass(sc.line, "assert_neo_engine " + sc.strArg);
            else
                assertFail(sc.line, "assert_neo_engine esperaba '" +
                    sc.strArg + "' pero es '" + actual + "'");
            break;
        }
        case ScriptCmdType::AssertNeoConsoleContains: {
            if (g_mode != AppMode::NEO_LANGUAGE || !g_neoLangApp) {
                assertFail(sc.line,
                    "assert_neo_console_contains requiere NeoLanguage activa");
                break;
            }
            const std::string actual = g_neoLangApp->debugConsoleText();
            if (actual.find(sc.strArg) != std::string::npos)
                assertPass(sc.line, "assert_neo_console_contains '" +
                    sc.strArg + "'");
            else
                assertFail(sc.line,
                    "consola Neo no contiene '" + sc.strArg +
                    "' (actual='" + actual + "')");
            break;
        }
        case ScriptCmdType::NeoSnapshotCounts:
            if (g_mode != AppMode::NEO_LANGUAGE || !g_neoLangApp) {
                assertFail(sc.line,
                    "neo_snapshot_counts requiere NeoLanguage activa");
                break;
            }
            g_neoGiacCountSnapshot =
                g_neoLangApp->debugMathOperationTotal(
                    NeoMathEngine::Giac);
            g_neoNativeCountSnapshot =
                g_neoLangApp->debugMathOperationTotal(
                    NeoMathEngine::Native);
            std::printf(
                "[SCRIPT] neo_snapshot_counts giac=%u native=%u\n",
                g_neoGiacCountSnapshot, g_neoNativeCountSnapshot);
            break;
        case ScriptCmdType::AssertNeoCountUnchanged: {
            if (g_mode != AppMode::NEO_LANGUAGE || !g_neoLangApp) {
                assertFail(sc.line,
                    "assert_neo_count_unchanged requiere NeoLanguage activa");
                break;
            }
            const NeoMathEngine engine = sc.strArg == "giac"
                ? NeoMathEngine::Giac : NeoMathEngine::Native;
            const uint32_t expected = engine == NeoMathEngine::Giac
                ? g_neoGiacCountSnapshot : g_neoNativeCountSnapshot;
            const uint32_t actual =
                g_neoLangApp->debugMathOperationTotal(engine);
            if (actual == expected)
                assertPass(sc.line,
                    "assert_neo_count_unchanged " + sc.strArg);
            else
                assertFail(sc.line,
                    "contador " + sc.strArg + " cambio de " +
                    std::to_string(expected) + " a " +
                    std::to_string(actual));
            break;
        }
        case ScriptCmdType::AssertNeoPlotCompileCount: {
            if (g_mode != AppMode::NEO_LANGUAGE || !g_neoLangApp) {
                assertFail(sc.line,
                    "assert_neo_plot_compile_count requiere NeoLanguage activa");
                break;
            }
            const uint32_t actual =
                g_neoLangApp->debugPlotCompileCount();
            if (actual == static_cast<uint32_t>(sc.waitN))
                assertPass(sc.line,
                    "assert_neo_plot_compile_count " +
                    std::to_string(sc.waitN));
            else
                assertFail(sc.line,
                    "compile count Neo esperaba " +
                    std::to_string(sc.waitN) + " pero es " +
                    std::to_string(actual));
            break;
        }
        case ScriptCmdType::AssertNeoPlotActive:
            if (g_mode == AppMode::NEO_LANGUAGE && g_neoLangApp &&
                g_neoLangApp->debugPlotActive())
                assertPass(sc.line, "assert_neo_plot_active");
            else
                assertFail(sc.line, "Neo no tiene plot retenido activo");
            break;
        case ScriptCmdType::AssertNeoPlotNear: {
            if (g_mode != AppMode::NEO_LANGUAGE || !g_neoLangApp) {
                assertFail(sc.line,
                    "assert_neo_plot_near requiere NeoLanguage activa");
                break;
            }
            double actual = 0.0;
            const bool valid = g_neoLangApp->debugPlotSample(
                sc.fArgs[0], actual);
            if (valid &&
                std::fabs(actual - sc.fArgs[1]) <= sc.fArgs[2])
                assertPass(sc.line, "assert_neo_plot_near");
            else
                assertFail(sc.line,
                    "muestra Neo invalida o fuera de tolerancia");
            break;
        }
#endif
        case ScriptCmdType::AssertResult:
        case ScriptCmdType::AssertResultContains: {
            if (g_mode != AppMode::CALCULATION || !g_calcApp) {
                assertFail(sc.line, "assert_result requiere CalculationApp activa (app actual: '" +
                                    std::string(activeAppName()) + "')");
                break;
            }
            if (!g_calcApp->debugHasResult()) {
                assertFail(sc.line, "assert_result: no hay resultado evaluado "
                                    "(pulsa ENTER y deja asentar con `wait` antes de asertar)");
                break;
            }
            const std::string actual = formatExactVal(g_calcApp->debugLastResult());
            const bool ok = (sc.type == ScriptCmdType::AssertResult)
                          ? (actual == sc.strArg)
                          : (actual.find(sc.strArg) != std::string::npos);
            const char* verb = (sc.type == ScriptCmdType::AssertResult) ? "==" : "contiene";
            if (ok)
                assertPass(sc.line, "assert_result " + std::string(verb) + " '" +
                                    sc.strArg + "' (actual='" + actual + "')");
            else
                assertFail(sc.line, "assert_result esperaba (" + std::string(verb) + ") '" +
                                    sc.strArg + "' pero actual='" + actual + "'");
            break;
        }
        case ScriptCmdType::AssertNoError: {
            // WHY: read the status and the presentation the user gets, not
            // debugLastResult(). That scalar mirror is only storage: an
            // infinity or a free symbol does not fit in it, and it carries a
            // "Math ERROR" placeholder under a correct result.
            if (g_mode == AppMode::CALCULATION && g_calcApp && g_calcApp->debugHasResult() &&
                (std::string(g_calcApp->debugCalcStatus()) != "ok" ||
                 std::string(g_calcApp->debugCalcResultKind()) == "none")) {
                assertFail(sc.line, std::string("assert_no_error: el resultado tiene error, estado '") +
                                    g_calcApp->debugCalcStatus() + "', presentacion '" +
                                    g_calcApp->debugCalcResultKind() + "'");
            } else {
                assertPass(sc.line, "assert_no_error");
            }
            break;
        }

        // ── Phase 8B: aserciones adicionales (NativeHal-only) ────────────
        case ScriptCmdType::AssertError: {
            if (g_mode != AppMode::CALCULATION || !g_calcApp) {
                assertFail(sc.line, "assert_error requiere CalculationApp activa (app actual: '" +
                                    std::string(activeAppName()) + "')");
                break;
            }
            if (!g_calcApp->debugHasResult()) {
                assertFail(sc.line, "assert_error: no hay resultado evaluado "
                                    "(pulsa ENTER y deja asentar con `wait` antes de asertar)");
                break;
            }
            // Same rule as assert_no_error: the status decides. The text is the
            // one on the screen: the structured result if there is one ("undef",
            // drawn as "undefined"), otherwise the message.
            if (std::string(g_calcApp->debugCalcStatus()) == "ok") {
                assertFail(sc.line, "assert_error esperaba un error pero el resultado es valido (actual='" +
                                    g_calcApp->debugCalcExactText() + "')");
                break;
            }
            const std::string shown = std::string(g_calcApp->debugCalcResultKind()) == "structured"
                ? g_calcApp->debugCalcExactText() : g_calcApp->debugLastResult().error;
            if (!sc.strArg.empty() && shown.find(sc.strArg) == std::string::npos) {
                assertFail(sc.line, "assert_error: el texto de error '" + shown +
                                    "' no contiene '" + sc.strArg + "'");
                break;
            }
            assertPass(sc.line, "assert_error" +
                                (sc.strArg.empty() ? std::string() : (" contiene '" + sc.strArg + "'")) +
                                " (error='" + shown + "')");
            break;
        }
        case ScriptCmdType::AssertVariable: {
            // Lee el singleton VariableManager (independiente de la app activa).
            // Nota: una variable nunca asignada devuelve 0 (getVariable, no hay
            // estado "unset" distinguible), por eso el NOMBRE se valida al parsear.
            const char varName = static_cast<char>(static_cast<unsigned char>(sc.waitN));
            const vpam::ExactVal v = vpam::VariableManager::instance().getVariable(varName);
            const std::string actual = formatExactVal(v);
            const char* label = vpam::VariableManager::variableLabel(varName);
            if (actual == sc.strArg)
                assertPass(sc.line, "assert_variable " + std::string(label) + " == '" +
                                    sc.strArg + "' (actual='" + actual + "')");
            else
                assertFail(sc.line, "assert_variable " + std::string(label) + " esperaba '" +
                                    sc.strArg + "' pero actual='" + actual + "'");
            break;
        }

        // ── Phase 9B: foco del launcher (NativeHal-only) ─────────────────
        case ScriptCmdType::AssertMenuFocus: {
            // Solo tiene sentido en el launcher (MENU). Fuera de el — o sin
            // instancia de menu — es un fallo de asercion (exit 4), no un no-op.
            if (g_mode != AppMode::MENU || !g_menu) {
                assertFail(sc.line, "assert_menu_focus requiere el launcher (Menu) activo "
                                    "(app actual: '" + std::string(activeAppName()) + "')");
                break;
            }
            const int expectId = static_cast<int>(sc.waitN);
            const int actualId = g_menu->debugFocusedCardId();
            // Nombres canonicos para el diagnostico (nunca punteros internos).
            const char* expectName = MainMenu::debugCardNameById(expectId);
            const char* actualName = MainMenu::debugCardNameById(actualId);
            if (actualId == expectId) {
                assertPass(sc.line, "assert_menu_focus " + sc.strArg + " (id " +
                                    std::to_string(expectId) + " '" +
                                    (expectName ? expectName : "?") + "')");
            } else {
                assertFail(sc.line, "assert_menu_focus esperaba '" + sc.strArg + "' (id " +
                                    std::to_string(expectId) + " '" +
                                    (expectName ? expectName : "?") + "') pero el foco esta en id " +
                                    std::to_string(actualId) + " '" +
                                    (actualName ? actualName : "(ninguno)") + "'");
            }
            break;
        }

        // ── Phase 10 GR-14: aserciones semanticas del Grapher ────────────
        // Todas exigen el Grapher activo; fuera de el son FAIL, nunca no-op.
        case ScriptCmdType::AssertGraphRelationCount:
        case ScriptCmdType::AssertGraphSlotKind:
        case ScriptCmdType::AssertGraphSlotValid:
        case ScriptCmdType::AssertGraphSlotInvalidReason:
        case ScriptCmdType::AssertGraphRelationOp:
        case ScriptCmdType::AssertGraphExprText:
        case ScriptCmdType::AssertGraphTraceState:
        case ScriptCmdType::AssertGraphIntersectionCount:
        case ScriptCmdType::AssertGraphEngine:
        case ScriptCmdType::AssertGraphCompileStatus:
        case ScriptCmdType::AssertGraphCompileCount:
        case ScriptCmdType::AssertGraphEvalValid:
        case ScriptCmdType::AssertGraphEvalInvalid:
        case ScriptCmdType::AssertGraphEvalNear: {
            if (g_mode != AppMode::GRAPHER || !g_grapherApp) {
                assertFail(sc.line, "assert_graph_* requiere Grapher activo (app actual: '" +
                                    std::string(activeAppName()) + "')");
                break;
            }
            const int slot = static_cast<int>(sc.waitN);
            switch (sc.type) {
                case ScriptCmdType::AssertGraphRelationCount: {
                    const int actual = g_grapherApp->debugRelationCount();
                    if (actual == slot)
                        assertPass(sc.line, "assert_graph_relation_count " + std::to_string(slot));
                    else
                        assertFail(sc.line, "assert_graph_relation_count esperaba " +
                                            std::to_string(slot) + " pero hay " + std::to_string(actual));
                    break;
                }
                case ScriptCmdType::AssertGraphSlotKind: {
                    const char* actual = g_grapherApp->debugSlotKind(slot);
                    if (sc.strArg == actual)
                        assertPass(sc.line, "assert_graph_slot_kind " + std::to_string(slot) + " " + sc.strArg);
                    else
                        assertFail(sc.line, "assert_graph_slot_kind slot " + std::to_string(slot) +
                                            " esperaba '" + sc.strArg + "' pero es '" + actual + "'");
                    break;
                }
                case ScriptCmdType::AssertGraphSlotValid: {
                    if (g_grapherApp->debugSlotValid(slot))
                        assertPass(sc.line, "assert_graph_slot_valid " + std::to_string(slot));
                    else
                        assertFail(sc.line, "assert_graph_slot_valid slot " + std::to_string(slot) +
                                            " no es valido (kind='" +
                                            g_grapherApp->debugSlotKind(slot) + "', reason='" +
                                            g_grapherApp->debugSlotInvalidReason(slot) + "')");
                    break;
                }
                case ScriptCmdType::AssertGraphSlotInvalidReason: {
                    if (g_grapherApp->debugSlotValid(slot)) {
                        assertFail(sc.line, "assert_graph_slot_invalid_reason slot " +
                                            std::to_string(slot) + " es VALIDO (se esperaba invalido con '" +
                                            sc.strArg + "')");
                        break;
                    }
                    const std::string actual = g_grapherApp->debugSlotInvalidReason(slot);
                    if (actual.find(sc.strArg) != std::string::npos)
                        assertPass(sc.line, "assert_graph_slot_invalid_reason " + std::to_string(slot) +
                                            " '" + sc.strArg + "' (actual: '" + actual + "')");
                    else
                        assertFail(sc.line, "assert_graph_slot_invalid_reason slot " + std::to_string(slot) +
                                            " esperaba subcadena '" + sc.strArg + "' pero el motivo es '" +
                                            actual + "'");
                    break;
                }
                case ScriptCmdType::AssertGraphRelationOp: {
                    const char* actual = g_grapherApp->debugSlotRelationOp(slot);
                    if (sc.strArg == actual)
                        assertPass(sc.line, "assert_graph_relation_op " + std::to_string(slot) + " " + sc.strArg);
                    else
                        assertFail(sc.line, "assert_graph_relation_op slot " + std::to_string(slot) +
                                            " esperaba '" + sc.strArg + "' pero es '" + actual + "'");
                    break;
                }
                case ScriptCmdType::AssertGraphExprText: {
                    const char* actual = g_grapherApp->debugSlotExprText(slot);
                    if (sc.strArg == actual)
                        assertPass(sc.line, "assert_graph_expr_text " + std::to_string(slot) + " '" + sc.strArg + "'");
                    else
                        assertFail(sc.line, "assert_graph_expr_text slot " + std::to_string(slot) +
                                            " esperaba '" + sc.strArg + "' pero es '" + actual + "'");
                    break;
                }
                case ScriptCmdType::AssertGraphTraceState: {
                    const char* actual = g_grapherApp->debugTraceMode();
                    if (sc.strArg == actual)
                        assertPass(sc.line, "assert_graph_trace_state " + sc.strArg);
                    else
                        assertFail(sc.line, "assert_graph_trace_state esperaba '" + sc.strArg +
                                            "' pero es '" + actual + "'");
                    break;
                }
                case ScriptCmdType::AssertGraphIntersectionCount: {
                    const int actual = g_grapherApp->debugIntersectionCount();
                    if (actual == slot)
                        assertPass(sc.line, "assert_graph_intersection_count " + std::to_string(slot));
                    else
                        assertFail(sc.line, "assert_graph_intersection_count esperaba " +
                                            std::to_string(slot) + " pero hay " + std::to_string(actual));
                    break;
                }
                // ── GIAC-C01 engine probes ──────────────────────────────
                case ScriptCmdType::AssertGraphEngine: {
                    const char* actual = g_grapherApp->debugGraphEngine();
                    if (sc.strArg == actual)
                        assertPass(sc.line, "assert_graph_engine " + sc.strArg);
                    else
                        assertFail(sc.line, "assert_graph_engine esperaba '" + sc.strArg +
                                            "' pero el motor es '" + actual + "'");
                    break;
                }
                case ScriptCmdType::AssertGraphCompileStatus: {
                    const bool ok = g_grapherApp->debugSlotCompileOk(slot);
                    const bool wantOk = (sc.strArg == "ok");
                    if (ok == wantOk)
                        assertPass(sc.line, "assert_graph_compile_status " +
                                            std::to_string(slot) + " " + sc.strArg);
                    else
                        assertFail(sc.line, "assert_graph_compile_status slot " +
                                            std::to_string(slot) + " esperaba '" + sc.strArg +
                                            "' pero es '" + (ok ? "ok" : "error") +
                                            "' (kind='" + g_grapherApp->debugSlotKind(slot) +
                                            "', reason='" +
                                            g_grapherApp->debugSlotInvalidReason(slot) + "')");
                    break;
                }
                case ScriptCmdType::AssertGraphCompileCount: {
                    const int expect = static_cast<int>(sc.fArgs[0]);
                    const int actual = g_grapherApp->debugSlotCompileCount(slot);
                    if (actual == expect)
                        assertPass(sc.line, "assert_graph_compile_count " +
                                            std::to_string(slot) + " " + std::to_string(expect));
                    else
                        assertFail(sc.line, "assert_graph_compile_count slot " +
                                            std::to_string(slot) + " esperaba " +
                                            std::to_string(expect) + " pero lleva " +
                                            std::to_string(actual));
                    break;
                }
                case ScriptCmdType::AssertGraphEvalValid:
                case ScriptCmdType::AssertGraphEvalInvalid:
                case ScriptCmdType::AssertGraphEvalNear: {
                    const bool isNear = (sc.type == ScriptCmdType::AssertGraphEvalNear);
                    const bool twoCoords = isNear ? (sc.fArgs.size() == 4)
                                                  : (sc.fArgs.size() == 2);
                    const float v = twoCoords
                        ? g_grapherApp->debugSlotEvalResidual(
                              slot, (float)sc.fArgs[0], (float)sc.fArgs[1])
                        : g_grapherApp->debugSlotEvalParam(slot, (float)sc.fArgs[0]);
                    char at[64];
                    if (twoCoords)
                        snprintf(at, sizeof(at), "(%g, %g)", sc.fArgs[0], sc.fArgs[1]);
                    else
                        snprintf(at, sizeof(at), "(%g)", sc.fArgs[0]);
                    if (sc.type == ScriptCmdType::AssertGraphEvalValid) {
                        if (!std::isnan(v))
                            assertPass(sc.line, "assert_graph_eval_valid " +
                                                std::to_string(slot) + " " + at +
                                                " = " + std::to_string(v));
                        else
                            assertFail(sc.line, "assert_graph_eval_valid slot " +
                                                std::to_string(slot) + " en " + at +
                                                " es INVALIDO (gap)");
                    } else if (sc.type == ScriptCmdType::AssertGraphEvalInvalid) {
                        if (std::isnan(v))
                            assertPass(sc.line, "assert_graph_eval_invalid " +
                                                std::to_string(slot) + " " + at);
                        else
                            assertFail(sc.line, "assert_graph_eval_invalid slot " +
                                                std::to_string(slot) + " en " + at +
                                                " es VALIDO (= " + std::to_string(v) + ")");
                    } else {
                        const double expect = sc.fArgs[sc.fArgs.size() - 2];
                        const double eps    = sc.fArgs[sc.fArgs.size() - 1];
                        if (!std::isnan(v) && std::fabs((double)v - expect) <= eps)
                            assertPass(sc.line, "assert_graph_eval_near " +
                                                std::to_string(slot) + " " + at +
                                                " = " + std::to_string(v));
                        else
                            assertFail(sc.line, "assert_graph_eval_near slot " +
                                                std::to_string(slot) + " en " + at +
                                                " esperaba " + std::to_string(expect) +
                                                " +/- " + std::to_string(eps) +
                                                " pero es " +
                                                (std::isnan(v) ? "INVALIDO"
                                                               : std::to_string(v)));
                    }
                    break;
                }
                default: break;
            }
            break;
        }

        // ── AM-01: modo angular runtime ──────────────────────────────────
        case ScriptCmdType::SetAngleMode: {
            numos::setAngleMode(sc.strArg == "deg" ? vpam::AngleMode::DEG
                                                   : vpam::AngleMode::RAD);
            std::printf("[SCRIPT] set_angle_mode %s\n", sc.strArg.c_str());
            break;
        }

        // GIAC-C01: destruye y reconstruye el contexto Giac. Todos los
        // CompiledExpression previos quedan huerfanos (generation stamp); la
        // siguiente evaluacion del Grapher debe recompilar exactamente una
        // vez — es lo que asertan los scripts grapher_giac_reset_*.
        case ScriptCmdType::GiacReset: {
            numos::GiacEngine::instance().reset();
            std::printf("[SCRIPT] giac_reset: contexto reconstruido (handles huerfanos)\n");
            break;
        }
        // CORRECTNESS-E2E-01: read-only dumps (never fail the script).
        case ScriptCmdType::DumpCalc:      e2e::dumpCalc(sc.strArg, sc.waitN != 0); break;
        case ScriptCmdType::DumpGraph:     e2e::dumpGraph(sc.strArg, static_cast<int>(sc.waitN), sc.fArgs); break;
        case ScriptCmdType::DumpCalculus:  e2e::dumpCalculus(sc.strArg); break;
        case ScriptCmdType::DumpEquations: e2e::dumpEquations(sc.strArg); break;
        case ScriptCmdType::GiacEval:      e2e::giacEval(sc.strArg, sc.textArg); break;
        case ScriptCmdType::GiacSamplesMark:
            g_giacSamplesMark = numos::GiacEngine::instance().runtimeDiagnostics().numericSamples;
            break;
        case ScriptCmdType::AssertGiacSamplesMax: {
            const uint32_t used =
                numos::GiacEngine::instance().runtimeDiagnostics().numericSamples - g_giacSamplesMark;
            std::printf("[SCRIPT] giac samples since mark: %u\n", (unsigned)used);
            if (used <= static_cast<uint32_t>(sc.waitN))
                assertPass(sc.line, "assert_giac_samples_max " + std::to_string(sc.waitN) +
                                    " (" + std::to_string(used) + ")");
            else
                assertFail(sc.line, "assert_giac_samples_max esperaba <= " +
                                    std::to_string(sc.waitN) + " pero hubo " + std::to_string(used));
            break;
        }
        case ScriptCmdType::AssertGiacLiveHandles: {
            const uint32_t actual =
                numos::GiacEngine::instance().runtimeDiagnostics()
                    .liveRetainedHandles;
            if (actual == static_cast<uint32_t>(sc.waitN))
                assertPass(sc.line, "assert_giac_live_handles " +
                                    std::to_string(sc.waitN));
            else
                assertFail(sc.line, "assert_giac_live_handles esperaba " +
                                    std::to_string(sc.waitN) + " pero hay " +
                                    std::to_string(actual));
            break;
        }
        case ScriptCmdType::AssertAngleMode: {
            const char* actual = numos::angleModeName();
            if (sc.strArg == actual)
                assertPass(sc.line, "assert_angle_mode " + sc.strArg);
            else
                assertFail(sc.line, "assert_angle_mode esperaba '" + sc.strArg +
                                    "' pero el modo runtime es '" + actual + "'");
            break;
        }
        case ScriptCmdType::AssertStatusbarAngle: {
            // Texto REAL del badge de la barra activa (no recalculado): prueba
            // que el badge y el evaluador comparten la misma fuente de verdad.
            std::string actual = ui::StatusBar::debugActiveAngleText();
            for (char& c : actual) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (actual.empty()) {
                assertFail(sc.line, "assert_statusbar_angle: no hay StatusBar activa "
                                    "(la app actual no tiene barra o aun no se creo)");
                break;
            }
            if (sc.strArg == actual)
                assertPass(sc.line, "assert_statusbar_angle " + sc.strArg);
            else
                assertFail(sc.line, "assert_statusbar_angle esperaba '" + sc.strArg +
                                    "' pero el badge muestra '" + actual + "'");
            break;
        }
        // ── GIAC-B01: aserciones del motor de Calculation ────────────────
        case ScriptCmdType::AssertCalcEngine:
        case ScriptCmdType::AssertCalcResultKind:
        case ScriptCmdType::AssertCalcStatus:
        case ScriptCmdType::AssertCalcExact: {
            if (g_mode != AppMode::CALCULATION || !g_calcApp) {
                assertFail(sc.line, "assert_calc_* requiere CalculationApp activa (app actual: '" +
                                    std::string(activeAppName()) + "')");
                break;
            }
            if (sc.type == ScriptCmdType::AssertCalcEngine) {
                const char* actual = g_calcApp->debugCalcEngine();
                if (sc.strArg == actual)
                    assertPass(sc.line, "assert_calc_engine " + sc.strArg);
                else
                    assertFail(sc.line, "assert_calc_engine esperaba '" + sc.strArg +
                                        "' pero el motor es '" + actual + "'");
                break;
            }
            if (!g_calcApp->debugHasResult()) {
                assertFail(sc.line, "assert_calc_*: no hay resultado evaluado "
                                    "(pulsa ENTER y deja asentar con `wait` antes de asertar)");
                break;
            }
            if (sc.type == ScriptCmdType::AssertCalcResultKind) {
                const char* actual = g_calcApp->debugCalcResultKind();
                if (sc.strArg == actual)
                    assertPass(sc.line, "assert_calc_result_kind " + sc.strArg);
                else
                    assertFail(sc.line, "assert_calc_result_kind esperaba '" + sc.strArg +
                                        "' pero es '" + actual + "'");
            } else if (sc.type == ScriptCmdType::AssertCalcStatus) {
                const char* actual = g_calcApp->debugCalcStatus();
                if (sc.strArg == actual)
                    assertPass(sc.line, "assert_calc_status " + sc.strArg);
                else
                    assertFail(sc.line, "assert_calc_status esperaba '" + sc.strArg +
                                        "' pero es '" + actual + "'");
            } else {
                const std::string& actual = g_calcApp->debugCalcExactText();
                if (sc.strArg == actual)
                    assertPass(sc.line, "assert_calc_exact '" + sc.strArg + "'");
                else
                    assertFail(sc.line, "assert_calc_exact esperaba '" + sc.strArg +
                                        "' pero exactText es '" + actual + "'");
            }
            break;
        }

        case ScriptCmdType::SetCalculusTutorDisagreement: {
            if (!g_calculusApp) {
                assertFail(sc.line, "CalculusApp no esta disponible");
                break;
            }
            g_calculusApp->debugForceTutorDisagreement(sc.strArg == "on");
            std::printf("[SCRIPT] set_calculus_tutor_disagreement %s\n",
                        sc.strArg.c_str());
            break;
        }

        case ScriptCmdType::ProductionModifier: {
            // Real production resolver consumes these events before app input.
            const auto result = numos::input::KeySemanticResolver::resolve(
                sc.strArg == "shift" ? KeyCode::SHIFT : KeyCode::ALPHA,
                numos::input::InputContext::Math, KeyAction::PRESS);
            if (result.dispatch) assertFail(sc.line,"modifier unexpectedly dispatched");
            break;
        }
        case ScriptCmdType::AssertModifierBadge: {
            const char* text = g_mode == AppMode::MENU && g_menu
                ? g_menu->debugModifierText() : ui::StatusBar::debugActiveModifierText();
            const std::string expected = sc.strArg == "none" ? "" :
                sc.strArg == "S_A" ? "S A" : sc.strArg;
            const bool fits = g_mode == AppMode::MENU && g_menu
                ? g_menu->debugModifierHeaderFits() : ui::StatusBar::debugActiveModifierHeaderFits();
            if (expected == text && fits) assertPass(sc.line,"visible modifier badge " + sc.strArg);
            else assertFail(sc.line,"modifier badge mismatch: " + std::string(text));
            break;
        }
        case ScriptCmdType::AssertModifier: {
            const auto& km = vpam::KeyboardManager::instance();
            const std::string actual = km.isShift() ? "shift" : km.isAlpha() ? "alpha" : "none";
            if (actual == sc.strArg) assertPass(sc.line,"modifier " + actual);
            else assertFail(sc.line,"modifier " + actual + " expected " + sc.strArg);
            break;
        }
        case ScriptCmdType::AssertRegressionModel: {
            std::string actual = "none";
            const bool ok = g_mode == AppMode::REGRESSION && g_regApp &&
                            g_regApp->debugCheck("model " + sc.strArg, actual);
            if (ok) assertPass(sc.line, "regression model " + sc.strArg);
            else assertFail(sc.line, "regression model expected " + sc.strArg + ", actual " + actual);
            break;
        }
        case ScriptCmdType::AssertRegression: {
            std::string detail;
            if (g_mode == AppMode::REGRESSION && g_regApp && g_regApp->debugCheck(sc.strArg, detail))
                assertPass(sc.line, "Regression " + sc.strArg);
            else assertFail(sc.line, "Regression mismatch: " + sc.strArg + " (actual " + detail + ")");
            break;
        }
        case ScriptCmdType::AssertSequences: {
            std::string detail = "app not active";
            if (g_mode == AppMode::SEQUENCES && g_seqApp && g_seqApp->debugCheck(sc.strArg, detail))
                assertPass(sc.line, "Sequences " + sc.strArg);
            else assertFail(sc.line, "Sequences mismatch: " + sc.strArg + " (actual " + detail + ")");
            break;
        }
        case ScriptCmdType::AssertProbability: {
            std::string detail = "app not active";
            if (g_mode == AppMode::PROBABILITY && g_probApp && g_probApp->debugCheck(sc.strArg, detail))
                assertPass(sc.line, "Probability " + sc.strArg);
            else assertFail(sc.line, "Probability mismatch: " + sc.strArg + " (actual " + detail + ")");
            break;
        }
        case ScriptCmdType::AssertStatistics: {
            std::string detail;
            if (g_mode == AppMode::STATISTICS && g_statsApp && g_statsApp->debugCheck(sc.strArg, detail))
                assertPass(sc.line, "Statistics " + sc.strArg);
            else assertFail(sc.line, "Statistics mismatch: " + sc.strArg + " (actual " + detail + ")");
            break;
        }
        case ScriptCmdType::SetLocale: {
            // Only the runtime preference, like choosing a language in Settings;
            // apps read it when they build their screen.
            using numos::i18n::Locale;
            numos::i18n::productLocale = sc.strArg == "en-GB" ? Locale::EnglishUK
                                       : sc.strArg == "es-ES" ? Locale::SpanishSpain
                                       : sc.strArg == "es-419" ? Locale::SpanishLatinAmerica : Locale::EnglishUS;
            std::printf("[SCRIPT] locale %s\n", sc.strArg.c_str());
            break;
        }
        case ScriptCmdType::AssertEquationsRebuild:
            if (g_equationsApp && g_equationsApp->debugAssert(sc.strArg)) assertPass(sc.line,"Equations " + sc.strArg);
            else assertFail(sc.line,"Equations mismatch: " + sc.strArg);
            break;
        case ScriptCmdType::TimeKey: {
            using Clock = std::chrono::steady_clock;
            const auto route = numos::input::physicalRouteFor(sc.key);
            const auto t0 = Clock::now();
            latchPhysicalModifiers(route);
            dispatchPhysical(route.row, route.col, KeyAction::PRESS);
            dispatchPhysical(route.row, route.col, KeyAction::RELEASE);
            const auto t1 = Clock::now();
            lv_refr_now(nullptr);
            const auto t2 = Clock::now();
            std::printf("KEY_TIME|%s|%s|handle_us=%lld|refresh_us=%lld\n", sc.strArg.c_str(), activeAppName(),
                static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count()),
                static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(t2 - t1).count()));
            break;
        }
        case ScriptCmdType::AssertMatrices: {
            std::string detail;
            if (g_mode == AppMode::MATRICES && g_matricesApp && g_matricesApp->debugCheck(sc.strArg, detail))
                assertPass(sc.line,"Matrices " + sc.strArg);
            else assertFail(sc.line,"Matrices mismatch: " + sc.strArg + " (actual " + detail + ")");
            break;
        }
        case ScriptCmdType::AssertCalcInput:
            if (g_mode == AppMode::CALCULATION && g_calcApp && g_calcApp->debugInput(sc.strArg))
                assertPass(sc.line,"Calculation input " + sc.strArg);
            else assertFail(sc.line,"Calculation input " + sc.strArg);
            break;
        case ScriptCmdType::CalculationPhysical:
        case ScriptCmdType::EquationsPhysical: {
            const bool calculation = sc.type == ScriptCmdType::CalculationPhysical;
            if (g_mode != (calculation ? AppMode::CALCULATION : AppMode::EQUATIONS)) { assertFail(sc.line,"Equations required"); break; }
            std::istringstream input(sc.strArg); int row=-1,col=-1; std::string repeat;
            input >> row >> col >> repeat;
            const auto action = repeat == "repeat" ? KeyAction::REPEAT : KeyAction::PRESS;
            bool found=false;
            for (const auto& key : numos::input::kProductionKeypadMap) {
                if (key.electricalRow != row || key.electricalColumn != col) continue;
                found=true;
                // Match SystemApp's modal ownership before global resolution.
                if (ui::toolbox::active() && (key.keyCode==KeyCode::SHIFT || key.keyCode==KeyCode::ALPHA)) {
                    KeyEvent modifier{};modifier.code=key.keyCode;modifier.action=action;
                    modifier.row=row;modifier.col=col;ui::toolbox::handle(modifier);break;
                }
                auto resolved=numos::input::KeySemanticResolver::resolve(key.keyCode,ui::toolbox::searching()?numos::input::InputContext::Text:numos::input::InputContext::Math,action);
                if (!resolved.dispatch) break;
                if (resolved.code == KeyCode::HOME) { returnToMenu(); break; }
                if (resolved.code == KeyCode::BACK) { dispatchKey(KeyCode::BACK,action,true); break; }
                KeyEvent event{}; event.code=resolved.code; event.action=action;
                event.row=row; event.col=col; event.semanticId=static_cast<uint16_t>(resolved.semantic); event.text=resolved.text;
                if (calculation) {
                    std::printf("[CALC-PHYSICAL] row=%d col=%d code=%d semantic=%u modifier=%d/%d\n",
                                row,col,int(event.code),unsigned(event.semanticId),
                                vpam::KeyboardManager::instance().isShift(),vpam::KeyboardManager::instance().isAlpha());
                    g_calcApp->handleKey(event);
                    if (std::getenv("NUMOS_CALC_INPUT_TRACE")) g_calcApp->debugInput("dump");
                } else g_equationsApp->handleKey(event);
                break;
            }
            if (!found) assertFail(sc.line,"Unknown physical matrix position");
            break;
        }
        case ScriptCmdType::CalculusSemantic: {
            using numos::input::SemanticId;
            if (g_mode != AppMode::CALCULUS) { assertFail(sc.line,"Calculus required"); break; }
            SemanticId id = sc.strArg == "asin" ? SemanticId::asin :
                sc.strArg == "acos" ? SemanticId::acos :
                sc.strArg == "atan" ? SemanticId::atan :
                sc.strArg == "pow_e" ? SemanticId::pow_e :
                sc.strArg == "alpha_A" ? SemanticId::alpha_A : SemanticId::none;
            if (id == SemanticId::none) { assertFail(sc.line,"unknown Calculus semantic"); break; }
            // Production resolver consumes one-shot modifiers before dispatch.
            vpam::KeyboardManager::instance().consumeModifier();
            KeyEvent event{}; event.code=KeyCode::NONE; event.action=KeyAction::PRESS;
            event.semanticId=static_cast<uint16_t>(id);
            g_calculusApp->handleKey(event);
            break;
        }
        case ScriptCmdType::AssertGraphTemplates:
            if (g_grapherApp && g_grapherApp->debugTemplatePreviewLayout(sc.waitN))
                assertPass(sc.line,"Grapher VPAM template geometry/ownership");
            else assertFail(sc.line,"Grapher template state/geometry mismatch");
            break;
        case ScriptCmdType::PoolProbe: {
            // Read-only. With the BUILTIN allocator, max_used is the pool
            // high-water mark since boot; CLIB builds report zeros.
            auto countObjects = [](auto&& self, lv_obj_t* obj) -> unsigned {
                if (!obj) return 0;
                unsigned n = 1;
                for (uint32_t i=0;i<lv_obj_get_child_count(obj);++i) n += self(self,lv_obj_get_child(obj,i));
                return n;
            };
            lv_obj_update_layout(lv_screen_active());
            lv_mem_monitor_t memory{}; lv_mem_monitor(&memory);
            unsigned timers=0;
            for (auto* t=lv_timer_get_next(nullptr); t; t=lv_timer_get_next(t)) ++timers;
            std::printf("POOL_PROBE|tag=%s|app=%s|objects=%u|timers=%u|pool_total=%zu|pool_free=%zu|pool_used=%zu|max_used=%zu|biggest=%zu\n",
                sc.strArg.c_str(), activeAppName(), countObjects(countObjects,lv_screen_active()), timers,
                memory.total_size, memory.free_size, memory.total_size - memory.free_size,
                memory.max_used, memory.free_biggest_size);
            break;
        }
        case ScriptCmdType::CalculusProbe: {
            auto countObjects = [](auto&& self, lv_obj_t* obj) -> unsigned {
                if (!obj) return 0;
                unsigned n = 1;
                for (uint32_t i=0;i<lv_obj_get_child_count(obj);++i) n += self(self,lv_obj_get_child(obj,i));
                return n;
            };
            unsigned timers=0;
            for (auto* t=lv_timer_get_next(nullptr); t; t=lv_timer_get_next(t)) ++timers;
            lv_mem_monitor_t memory{}; lv_mem_monitor(&memory);
            size_t heap=0;
#ifdef __APPLE__
            malloc_statistics_t stats{}; malloc_zone_statistics(nullptr,&stats); heap=stats.size_in_use;
#endif
            auto giac = numos::GiacEngine::instance().runtimeDiagnostics();
            std::printf("CALCULUS_PROBE|app=%s|objects=%u|timers=%u|pool_total=%zu|pool_free=%zu|heap=%zu|handles=%u\n",
                activeAppName(), countObjects(countObjects,lv_screen_active()), timers,
                memory.total_size, memory.free_size, heap, giac.liveRetainedHandles);
            break;
        }
        case ScriptCmdType::AssertCalculusClosed:
            if (g_calculusApp && !g_calculusApp->isActive()) assertPass(sc.line,"Calculus closed");
            else assertFail(sc.line,"Calculus retained after HOME");
            break;
        case ScriptCmdType::AssertCalculusState:
        case ScriptCmdType::AssertCalculusFocus:
        case ScriptCmdType::AssertCalculusLayout:
        case ScriptCmdType::AssertCalculusEquivalent:
        case ScriptCmdType::AssertCalculusEngine:
        case ScriptCmdType::AssertCalculusStatus:
        case ScriptCmdType::AssertCalculusResultKind:
        case ScriptCmdType::AssertCalculusResultExact:
        case ScriptCmdType::AssertCalculusResultNear:
        case ScriptCmdType::AssertCalculusTutorStatus:
        case ScriptCmdType::AssertCalculusOperation: {
            if (g_mode != AppMode::CALCULUS || !g_calculusApp) {
                assertFail(sc.line,
                    "assert_calculus_* requiere Calculus activa (app actual: '" +
                    std::string(activeAppName()) + "')");
                break;
            }
            const char* actual = nullptr;
            if (sc.type == ScriptCmdType::AssertCalculusState)
                actual = g_calculusApp->debugStateName();
            else if (sc.type == ScriptCmdType::AssertCalculusFocus)
                actual = g_calculusApp->debugFocusName();
            else if (sc.type == ScriptCmdType::AssertCalculusEngine)
                actual = g_calculusApp->debugEngineName();
            else if (sc.type == ScriptCmdType::AssertCalculusStatus)
                actual = g_calculusApp->debugStatusName();
            else if (sc.type == ScriptCmdType::AssertCalculusResultKind)
                actual = g_calculusApp->debugResultKindName();
            else if (sc.type == ScriptCmdType::AssertCalculusTutorStatus)
                actual = g_calculusApp->debugTutorStatusName();
            else if (sc.type == ScriptCmdType::AssertCalculusOperation)
                actual = g_calculusApp->debugOperationName();

            if (sc.type == ScriptCmdType::AssertCalculusLayout) {
                if (g_calculusApp->debugLayoutFits()) assertPass(sc.line,"Calculus layout fits");
                else assertFail(sc.line,"Calculus layout outside parent bounds");
            } else if (sc.type == ScriptCmdType::AssertCalculusEquivalent) {
                if (g_calculusApp->debugResultEquivalent(sc.strArg)) assertPass(sc.line,"Calculus equivalent " + sc.strArg);
                else assertFail(sc.line,"Calculus not equivalent: " + g_calculusApp->debugExactText());
            } else if (sc.type == ScriptCmdType::AssertCalculusResultExact) {
                const std::string& exact = g_calculusApp->debugExactText();
                if (sc.strArg == exact)
                    assertPass(sc.line,
                        "assert_calculus_result_exact '" + sc.strArg + "'");
                else
                    assertFail(sc.line,
                        "assert_calculus_result_exact esperaba '" + sc.strArg +
                        "' pero es '" + exact + "'");
            } else if (sc.type == ScriptCmdType::AssertCalculusResultNear) {
                if (g_calculusApp->debugResultNear(
                        sc.fArgs[0], sc.fArgs[1]))
                    assertPass(sc.line, "assert_calculus_result_near");
                else
                    assertFail(sc.line,
                        "assert_calculus_result_near no coincide");
            } else if (actual && sc.strArg == actual) {
                assertPass(sc.line, "assert_calculus_* " + sc.strArg);
            } else {
                assertFail(sc.line,
                    "assert_calculus_* esperaba '" + sc.strArg +
                    "' pero es '" + (actual ? actual : "") + "'");
            }
            break;
        }

        case ScriptCmdType::SetEquationsComplexPolicy:
            setting_complex_enabled = (sc.strArg == "complex");
            std::printf("[SCRIPT] set_equations_complex_policy %s\n",
                        sc.strArg.c_str());
            break;

        case ScriptCmdType::AssertEquationsEngine:
        case ScriptCmdType::AssertEquationsStatus:
        case ScriptCmdType::AssertEquationsSolutionCount:
        case ScriptCmdType::AssertEquationsSolutionNear:
        case ScriptCmdType::AssertEquationsSolutionExact:
        case ScriptCmdType::AssertEquationsResultKind:
        case ScriptCmdType::AssertEquationsTutorStatus: {
            if (g_mode != AppMode::EQUATIONS || !g_equationsApp) {
                assertFail(sc.line,
                    "assert_equations_* requiere Equations activa (app actual: '" +
                    std::string(activeAppName()) + "')");
                break;
            }

            if (sc.type == ScriptCmdType::AssertEquationsSolutionCount) {
                const int actual = g_equationsApp->debugSolutionCount();
                if (actual == sc.waitN)
                    assertPass(sc.line,
                        "assert_equations_solution_count " +
                        std::to_string(sc.waitN));
                else
                    assertFail(sc.line,
                        "assert_equations_solution_count esperaba " +
                        std::to_string(sc.waitN) + " pero hay " +
                        std::to_string(actual));
                break;
            }
            if (sc.type == ScriptCmdType::AssertEquationsSolutionNear) {
                const bool ok = g_equationsApp->debugSolutionNear(
                    sc.strArg, static_cast<int>(sc.waitN),
                    sc.fArgs[0], sc.fArgs[1]);
                if (ok)
                    assertPass(sc.line, "assert_equations_solution_near");
                else
                    assertFail(sc.line,
                        "assert_equations_solution_near no coincide");
                break;
            }
            if (sc.type == ScriptCmdType::AssertEquationsSolutionExact) {
                const size_t separator = sc.strArg.find('\x1f');
                const std::string variable = sc.strArg.substr(0, separator);
                const std::string expected =
                    separator == std::string::npos
                        ? std::string() : sc.strArg.substr(separator + 1);
                const bool ok = g_equationsApp->debugSolutionExact(
                    variable, static_cast<int>(sc.waitN), expected);
                if (ok)
                    assertPass(sc.line,
                               "assert_equations_solution_exact " + expected);
                else
                    assertFail(sc.line,
                        "assert_equations_solution_exact esperaba '" +
                        expected + "' pero es '" +
                        g_equationsApp->debugSolutionExactText(
                            variable, static_cast<int>(sc.waitN)) + "'");
                break;
            }

            // The steps are calculated when they are opened.
            if (sc.type == ScriptCmdType::AssertEquationsTutorStatus)
                g_equationsApp->debugPrepareSteps();
            const char* actual =
                sc.type == ScriptCmdType::AssertEquationsEngine
                    ? g_equationsApp->debugEngineName()
                : sc.type == ScriptCmdType::AssertEquationsStatus
                    ? g_equationsApp->debugStatusName()
                : sc.type == ScriptCmdType::AssertEquationsResultKind
                    ? g_equationsApp->debugResultKindName()
                    : g_equationsApp->debugTutorStatusName();
            if (sc.strArg == actual)
                assertPass(sc.line, "assert_equations_* " + sc.strArg);
            else
                assertFail(sc.line, "assert_equations_* esperaba '" +
                    sc.strArg + "' pero es '" + actual + "'");
            break;
        }

        case ScriptCmdType::AssertGraphAngleMode: {
            if (g_mode != AppMode::GRAPHER || !g_grapherApp) {
                assertFail(sc.line, "assert_graph_angle_mode requiere Grapher activo (app actual: '" +
                                    std::string(activeAppName()) + "')");
                break;
            }
            const char* actual = g_grapherApp->debugAngleMode();
            if (sc.strArg == actual)
                assertPass(sc.line, "assert_graph_angle_mode " + sc.strArg);
            else
                assertFail(sc.line, "assert_graph_angle_mode esperaba '" + sc.strArg +
                                    "' pero el Evaluator del GraphModel esta en '" + actual + "'");
            break;
        }
    }
}

// Realiza la captura diferida por `screenshot`. Se llama DESPUES del render.
// Un fallo de escritura es fatal (exit != 0): un screenshot perdido invalida
// el proposito del replay determinista.
static void scriptCaptureIfPending()
{
    if (!g_pendingShot) return;
    g_pendingShot = false;

    if (!saveScreenshotPPM(g_pendingShotPath.c_str())) {
        std::fprintf(stderr, "[SCRIPT] fallo al escribir screenshot '%s'\n",
                     g_pendingShotPath.c_str());
        g_exitCode = 3;
        g_quit     = true;
        return;
    }
    if (!g_opts.quiet) {
        std::printf("[SHOT] PPM %dx%d escrito (script): %s\n",
                    SCREEN_W, SCREEN_H, g_pendingShotPath.c_str());
    }
}

// ════════════════════════════════════════════════════════════════════════════
//   main() — Punto de entrada para la simulación nativa en PC
// ════════════════════════════════════════════════════════════════════════════
static int emulatorInitialize(int argc, char** argv)
{
    if (!parseArgs(argc, argv, g_opts)) return -1;  // --help → salida limpia
    // INTEGRATION-01: same identity line as the firmware boot (also in --quiet).
    std::printf("%s\n", numos::build::bootLine());
    std::fflush(stdout);

    // Phase 4A: cargar y validar el script de entrada ANTES de inicializar SDL.
    // Un script malformado falla rapido (exit 2) sin tocar SDL/LVGL.
    if (g_opts.scriptPath) {
        if (!loadScript(g_opts.scriptPath)) return 2;
    }

    // FIX-01/FIX-02: resolver la raíz del filesystem emulado ANTES de SDL/LVGL
    // (y después de validar el script, para no crear sandboxes en fallos de
    // parseo). Flags en conflicto o fallo de creación → exit 2, fail-fast.
    if (!resolveFsRoot()) return 2;

    // Headless: fijar el driver "dummy" ANTES de SDL_Init para que el video y
    // la ventana funcionen sin display (CI/Linux sin X/Wayland). El usuario
    // tambien puede exportar SDL_VIDEODRIVER=dummy; SDL lo respeta de serie.
    if (g_opts.headless) {
        SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
        std::printf("[SIM] headless: SDL_VIDEODRIVER=dummy\n");
    }

    std::printf("╔═══════════════════════════════════════╗\n");
    std::printf("║   NumOS Simulator  (PC / SDL2)        ║\n");
    std::printf("║   320×240  RGB565  —  LVGL 9.x        ║\n");
    std::printf("╚═══════════════════════════════════════╝\n\n");

    // ── 1. Inicializar SDL2 ─────────────────────────────────────────────
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) < 0) {
        std::fprintf(stderr, "[ERROR] SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    // Calidad de escalado: 0 = nearest-neighbor (pixeles nitidos al escalar ×N).
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
#ifdef __EMSCRIPTEN__
    // SDL's Emscripten backend otherwise attaches keyboard callbacks to
    // `window`. The web component supplies its canvas as private
    // `Module.canvas`; the link-time event-target compatibility setting maps
    // SDL's `#canvas` selector to that object even inside Shadow DOM.
    SDL_SetHint(SDL_HINT_EMSCRIPTEN_KEYBOARD_ELEMENT, "#canvas");
#endif

    g_window = SDL_CreateWindow(
        "NumOS Simulator",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        SCREEN_W * g_opts.windowScale, SCREEN_H * g_opts.windowScale,
        SDL_WINDOW_SHOWN
    );
    if (!g_window) {
        std::fprintf(stderr, "[ERROR] SDL_CreateWindow: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    // Activa la entrada de TEXTO de SDL: además de SDL_KEYDOWN (keysyms físicos)
    // recibimos SDL_TEXTINPUT con el CARÁCTER ya resuelto por la distribución de
    // teclado del SO. Así los símbolos de la fila numérica (* ( ) = + - / ^)
    // llegan tal y como los teclea el usuario en SU distribución (p. ej. en un
    // teclado español Shift+«+» da «*»), sin que el emulador "finja" SHIFT.
    SDL_StartTextInput();

    uint32_t rendererFlags = SDL_RENDERER_SOFTWARE;
#ifndef __EMSCRIPTEN__
    // Desktop keeps its existing accelerated/vsync semantics. The browser uses
    // SDL's software canvas path because EGL tries to configure Emscripten's
    // timing before the asynchronous main loop has been installed.
    rendererFlags = SDL_RENDERER_ACCELERATED;
    rendererFlags |= SDL_RENDERER_PRESENTVSYNC;
#endif
    g_renderer = SDL_CreateRenderer(g_window, -1, rendererFlags);
    if (!g_renderer) {
        // Fallback a software renderer
        g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!g_renderer) {
        std::fprintf(stderr, "[ERROR] SDL_CreateRenderer: %s\n", SDL_GetError());
        SDL_DestroyWindow(g_window);
        SDL_Quit();
        return 1;
    }

    // Texture RGB565 para el framebuffer de LVGL
    g_texture = SDL_CreateTexture(
        g_renderer,
        SDL_PIXELFORMAT_RGB565,
        SDL_TEXTUREACCESS_STREAMING,
        SCREEN_W, SCREEN_H
    );
    if (!g_texture) {
        std::fprintf(stderr, "[ERROR] SDL_CreateTexture: %s\n", SDL_GetError());
        SDL_DestroyRenderer(g_renderer);
        SDL_DestroyWindow(g_window);
        SDL_Quit();
        return 1;
    }

    // ── Coordenadas logicas 320×240 + escalado entero nitido ────────────────
    // logical size fija el sistema de coordenadas del renderer a 320×240
    // (identico al firmware); SDL escala a la ventana. integer scale evita
    // medias muestras → pixeles nitidos en ×2/×3/×4. Esto es puro escalado de
    // SALIDA: la geometria del renderizador de formulas NO se toca.
    SDL_RenderSetLogicalSize(g_renderer, SCREEN_W, SCREEN_H);
    SDL_RenderSetIntegerScale(g_renderer, SDL_TRUE);

    std::printf("[SDL2] Ventana %dx%d (escala x%d) creada OK\n",
                SCREEN_W, SCREEN_H, g_opts.windowScale);

    // ── Log determinista de geometria / escala / backend (diagnostico) ──────
    {
        int   winW = 0, winH = 0, outW = 0, outH = 0, logW = 0, logH = 0;
        float sx = 1.0f, sy = 1.0f;
        SDL_GetWindowSize(g_window, &winW, &winH);
        SDL_GetRendererOutputSize(g_renderer, &outW, &outH);
        SDL_RenderGetLogicalSize(g_renderer, &logW, &logH);
        SDL_RenderGetScale(g_renderer, &sx, &sy);
        SDL_RendererInfo info;
        const bool haveInfo = (SDL_GetRendererInfo(g_renderer, &info) == 0);
        std::printf("[SCALE] logical=%dx%d window=%dx%d output=%dx%d "
                    "scale=%.2fx%.2f integer=%s backend=%s(%s)\n",
                    logW, logH, winW, winH, outW, outH, sx, sy,
                    SDL_RenderGetIntegerScale(g_renderer) ? "on" : "off",
                    haveInfo ? info.name : "?",
                    (haveInfo && (info.flags & SDL_RENDERER_ACCELERATED))
                        ? "accel" : "software");
    }

    // ── 2. Inicializar LVGL ─────────────────────────────────────────────
    lv_init();

    // UNICA fuente de reloj de LVGL en el build nativo: SDL_GetTicks (ms de
    // pared). En LVGL 9.x el tick se fija EXCLUSIVAMENTE por lv_tick_set_cb;
    // el `LV_TICK_CUSTOM` de lv_conf.h es un mecanismo de LVGL 8.x y queda
    // INERTE en 9.x (verificado: no aparece en el core lv_tick.c instalado),
    // por lo que NO hay doble-tick. NO eliminar esta llamada: sin ella las
    // animaciones/timers se congelan. (lv_conf.h es compartido con el firmware
    // y no se toca; el macro muerto es inofensivo.)
    // Phase 3B: en --deterministic el tick es un contador sintetico de paso fijo
    // (detTickCb) que el bucle avanza por frame; por defecto sigue siendo el
    // reloj de pared (SDL_GetTicks), de modo que el uso interactivo no cambia.
    lv_tick_set_cb(g_opts.deterministic ? detTickCb : SDL_GetTicks);
    std::printf("[LVGL] lv_init() OK — tick = %s\n",
                g_opts.deterministic
                    ? "determinista (paso fijo por frame)"
                    : "SDL_GetTicks() (reloj de pared)");
    if (g_opts.deterministic) {
        std::printf("[LVGL] modo determinista: %ld ms virtuales por frame\n",
                    g_opts.stepMs);
        // INTEGRATION-01: the status-bar clock read the wall clock, so no two
        // runs (and no golden) could match byte-for-byte. Freeze it at 12:00.
        ui::StatusBar::setFixedClock(12 * 60);
    }

    // Crear el display LVGL con flush a SDL
    lv_display_t* disp = lv_display_create(SCREEN_W, SCREEN_H);
    lv_display_set_buffers(disp, g_lvBuf, nullptr, sizeof(g_lvBuf),
                           LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(disp, sdl_flush_cb);
    ui::busynotice::install(flushNow);
    numos::LongTask::whileRunning = whileCalculating;
    std::printf("[LVGL] Display driver registrado (%dx%d)\n", SCREEN_W, SCREEN_H);

    // ── 3. Driver de teclado LVGL ───────────────────────────────────────
    LvglKeypad::init();
    std::printf("[LVGL] Keypad indev registrado\n");

#ifdef __EMSCRIPTEN__
    g_pointerIndev = lv_indev_create();
    lv_indev_set_type(g_pointerIndev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(g_pointerIndev, sdl_pointer_read_cb);
    std::printf("[LVGL] Pointer indev registrado (logical 320x240)\n");
#endif

    // ── 4. Inicializar filesystem emulado ───────────────────────────────
    {
        extern bool nativeFS_init();
        nativeFS_init();
    }

    // ── 5. SplashScreen (animación fade-in real) ────────────────────────
    g_splash = new SplashScreen();
    g_splash->create();
    g_splash->show(onSplashDone);
    g_mode = AppMode::SPLASH;
    std::printf("[SPLASH] Animacion iniciada (~2 s)\n");

    std::printf("\n[SIM] Simulador corriendo. Cierra la ventana o Ctrl+C para salir.\n");
    std::printf("[SIM] Teclado: 0-9, +-*/, Enter, ESC=AC, Backspace=DEL, Flechas\n");
    std::printf("[SIM]          s=SIN c=COS t=TAN l=LN m=LOG r=SQRT o=PI e=E\n");
    std::printf("[SIM]          g=GRAPH (abre Grapher)  Tab=ALPHA  Shift=SHIFT  Insert=STO\n");
    std::printf("[SIM]          h/Home = volver al launcher  ·  --help para flags\n\n");

    // ── 6. Bucle principal ──────────────────────────────────────────────
    // Politica de temporizacion: UNA sola fuente de tick (SDL_GetTicks via
    // lv_tick_set_cb), UN solo punto de sleep (FRAME_DELAY_MS) y presentacion
    // diferida tras lv_timer_handler(). Sin busy-spin. El modo auto-salida
    // (--frames/--run-for-ms) solo añade una comprobacion de fin al final.
    g_loopCount = 0;
    g_startTicks = SDL_GetTicks();
    g_launcherReadyTicks = 0;
    g_appLaunchCount = 0;
    g_menuReturnCount = 0;
    g_pointerPoint = {0, 0};
    g_pointerPressed = false;
    g_pointerReleasePending = false;
    g_pointerPressObserved = false;
    g_pointerReadCount = 0;
    g_pointerPressReadCount = 0;
    g_pointerDownEventCount = 0;
#ifdef __EMSCRIPTEN__
    g_pointerReleaseReadCount = g_publishedFrameCount = 0;
    g_pointerCompletedClickCount = 0;
    g_pointerReadWasPressed = false;
    g_logicalEventCount = g_logicalPressCount = 0;
    g_logicalEventHash = 2166136261u;
#endif
    g_frameTimeCount = 0;
    g_frameTimeCursor = 0;
    g_initialized = true;
    g_shutdownComplete = false;
    return 0;
}

static void emulatorRunFrame()
{
    if (!g_initialized || g_shutdownComplete || g_quit) return;
    const uint64_t frameStart = SDL_GetPerformanceCounter();
        // Phase 4A: inyecta el comando de script de este frame ANTES de la
        // entrada SDL, para que la tecla sea visible al tick y a
        // lv_timer_handler() de ESTE mismo frame. Inerte sin --script.
        deliverKeptKeys();
        scriptStepBegin();

        processSdlEvents();

        // Transición diferida Splash → Menú (fuera del contexto LVGL)
        if (g_splashDone && g_mode == AppMode::SPLASH) {
            g_splashDone = false;
            transitionToMenu();
            // MT-03: programar el borrado del splash para cuando el fade-in
            // del menú (arrancado dentro de transitionToMenu) haya terminado.
            g_splashTeardownPending   = true;
            g_splashTeardownStartTick = lv_tick_get();
        }

        // Phase 3B: en modo determinista avanzamos el reloj sintetico un paso
        // fijo ANTES de lv_timer_handler(), de modo que animaciones/timers son
        // funcion del indice de frame (reproducible). Inerte en modo normal.
        if (g_opts.deterministic) {
            g_detTick += static_cast<uint32_t>(g_opts.stepMs);
        }

        if (g_mode == AppMode::EQUATIONS && g_equationsApp) {
            g_equationsApp->update();
        }
        if (g_mode == AppMode::MATRICES && g_matricesApp) {
            g_matricesApp->update();
        }
        if (g_menu) g_menu->refreshModifier();
        ui::StatusBar::refreshActiveModifier();
        lv_timer_handler();
        if (g_pointerReleasePending && g_pointerPressObserved) {
            g_pointerReleasePending = false;
            g_pointerPressed = false;
        }

        // Presentar el frame en pantalla (fuera de lv_timer_handler)
        if (g_needsPresent) {
            g_needsPresent = false;
            SDL_RenderClear(g_renderer);
            SDL_RenderCopy(g_renderer, g_texture, nullptr, nullptr);
            SDL_RenderPresent(g_renderer);
#ifdef __EMSCRIPTEN__
            ++g_publishedFrameCount;
#endif
        }

        // Phase 4A: captura diferida pedida por el script, DESPUES del render
        // (g_lvBuf ya contiene el frame compuesto por lv_timer_handler).
        scriptCaptureIfPending();

        // Phase 9F: teardown diferido de la app que dejamos al volver al launcher.
        // Se hace FUERA de lv_timer_handler y solo cuando el fade-in del menu ya
        // termino (medido con lv_tick, igual que la animacion), de modo que la
        // pantalla de la app ya no es la activa cuando se borra.
        if (g_teardownPending &&
            lv_tick_elaps(g_teardownStartTick) >= TEARDOWN_DELAY_MS &&
            screenTransitionIdle()) {
            g_teardownPending = false;
            performAppTeardown(g_teardownMode);
        }

        // MT-03: borrado diferido del splash (ver comentario junto a
        // g_splashTeardownPending). Fuera de lv_timer_handler y solo cuando
        // el fade del menu ya termino — el splash ya no es la pantalla activa.
        if (g_splashTeardownPending &&
            lv_tick_elaps(g_splashTeardownStartTick) >= TEARDOWN_DELAY_MS) {
            g_splashTeardownPending = false;
            if (g_splash) g_splash->destroy();
            if (g_launcherReadyTicks == 0) {
                g_launcherReadyTicks = SDL_GetTicks() - g_startTicks;
            }
        }

        ++g_loopCount;

        // Heartbeat de depuracion (silenciable con --quiet).
        if (!g_opts.quiet && g_loopCount % 200 == 0) {
            const char* modeStr = (g_mode == AppMode::SPLASH) ? "SPLASH"
                                : (g_mode == AppMode::MENU)   ? "MENU"
                                                              : "CALC";
            std::printf("[LOOP] iter=%u mode=%s\n", g_loopCount, modeStr);
        }

        // ── Auto-salida (smoke-tests / CI) — inerte en uso interactivo ──────
        if (g_opts.maxFrames >= 0 && static_cast<long>(g_loopCount) >= g_opts.maxFrames) {
            std::printf("[SIM] auto-exit: %ld frames alcanzados\n", g_opts.maxFrames);
            g_quit = true;
        }
        if (g_opts.maxMs >= 0 &&
            static_cast<long>(SDL_GetTicks() - g_startTicks) >= g_opts.maxMs) {
            std::printf("[SIM] auto-exit: %ld ms alcanzados\n", g_opts.maxMs);
            g_quit = true;
        }
    const uint64_t frameEnd = SDL_GetPerformanceCounter();
    const uint64_t frequency = SDL_GetPerformanceFrequency();
    const double elapsedMs = frequency
        ? (1000.0 * static_cast<double>(frameEnd - frameStart) /
           static_cast<double>(frequency))
        : 0.0;
    g_frameTimesMs[g_frameTimeCursor] = elapsedMs;
    g_frameTimeCursor = (g_frameTimeCursor + 1) % 512;
    if (g_frameTimeCount < 512) ++g_frameTimeCount;
}

static void emulatorRequestShutdown()
{
    g_quit = true;
}

static int emulatorShutdown()
{
    if (g_shutdownComplete) return g_exitCode;
    g_shutdownComplete = true;

    // ── Screenshot opcional (Phase 3B) ──────────────────────────────────
    // Tras el ultimo frame y ANTES del teardown: g_lvBuf aun contiene la imagen
    // logica 320x240 final. Solo se activa con --screenshot/--dump-frame.
    if (g_opts.screenshotPath) {
        if (saveScreenshotPPM(g_opts.screenshotPath)) {
            std::printf("[SHOT] PPM %dx%d escrito: %s\n",
                        SCREEN_W, SCREEN_H, g_opts.screenshotPath);
        }
    }

    // ── 7. Cleanup ──────────────────────────────────────────────────────
    std::printf("\n[SIM] Cerrando...\n");
    // Never delete the active LVGL screen out from under the display. This is
    // normally avoided by returnToMenu(), but browser shutdown is valid from
    // any app (including NeoLanguage). Move synchronously to the retained
    // launcher before app teardown; no animation or extra frame is required.
    if (g_menu && g_menu->screen() &&
        lv_screen_active() != g_menu->screen()) {
        lv_screen_load(g_menu->screen());
    }
    g_teardownPending = false;
    if (g_calcApp) {
        g_calcApp->end();
        delete g_calcApp;
        g_calcApp = nullptr;
    }
    if (g_calculusApp) {
        g_calculusApp->end();
        delete g_calculusApp;
        g_calculusApp = nullptr;
    }
    if (g_equationsApp) {
        g_equationsApp->end();
        delete g_equationsApp;
        g_equationsApp = nullptr;
    }
    if (g_settingsApp) {
        g_settingsApp->end();
        delete g_settingsApp;
        g_settingsApp = nullptr;
    }
    if (g_statsApp) {
        g_statsApp->end();
        delete g_statsApp;
        g_statsApp = nullptr;
    }
    if (g_probApp) {
        g_probApp->end();
        delete g_probApp;
        g_probApp = nullptr;
    }
    if (g_seqApp) {
        g_seqApp->end();
        delete g_seqApp;
        g_seqApp = nullptr;
    }
    if (g_regApp) {
        g_regApp->end();
        delete g_regApp;
        g_regApp = nullptr;
    }
    if (g_matricesApp) {
        g_matricesApp->end();
        delete g_matricesApp;
        g_matricesApp = nullptr;
    }
    if (g_grapherApp) {
        g_grapherApp->end();
        delete g_grapherApp;
        g_grapherApp = nullptr;
    }
    if (g_mathVisualApp) {
        g_mathVisualApp->end();
        delete g_mathVisualApp;
        g_mathVisualApp = nullptr;
    }
#if defined(NUMOS_NEO_APP_SMOKE)
    if (g_neoLangApp) {
        g_neoLangApp->end();
        delete g_neoLangApp;
        g_neoLangApp = nullptr;
    }
#endif
    showcaseEnd();                                                      // Phase 5A (no-op si inactiva)
    delete g_menu;
    g_menu = nullptr;
    delete g_splash;
    g_splash = nullptr;

    // All retained expressions are gone now, so the singleton context can be
    // destroyed without orphaning a live handle. EXIT_RUNTIME remains off in
    // the browser; relying on a static destructor would therefore leak the
    // active context for the lifetime of the page.
    numos::GiacEngine::instance().shutdown();

    // Liberar LVGL por completo (objetos, displays, indev). Importante para
    // ejecuciones headless repetidas (CI) y para no dejar fugas al salir.
    lv_deinit();

    SDL_DestroyTexture(g_texture);
    g_texture = nullptr;
    SDL_DestroyRenderer(g_renderer);
    g_renderer = nullptr;
    SDL_DestroyWindow(g_window);
    g_window = nullptr;
    SDL_Quit();

    // FIX-01: sandbox temporal borrado en salida limpia, retenido si hubo error.
    cleanupFsSandbox(g_exitCode);

    g_initialized = false;
    g_pointerIndev = nullptr;
    std::printf("[SIM] Bye!\n");
    return g_exitCode;
}

#ifdef __EMSCRIPTEN__
static std::string jsonEscaped(const std::string& value)
{
    std::string escaped;
    escaped.reserve(value.size() + 8);
    for (unsigned char c : value) {
        switch (c) {
            case '\\': escaped += "\\\\"; break;
            case '"': escaped += "\\\""; break;
            case '\n': escaped += "\\n"; break;
            case '\r': escaped += "\\r"; break;
            case '\t': escaped += "\\t"; break;
            default:
                if (c >= 0x20) escaped += static_cast<char>(c);
                break;
        }
    }
    return escaped;
}

extern "C" EMSCRIPTEN_KEEPALIVE int numos_is_ready()
{
    return g_initialized && g_launcherReadyTicks != 0 &&
           !g_shutdownComplete;
}

extern "C" EMSCRIPTEN_KEEPALIVE void numos_request_shutdown()
{
    emulatorRequestShutdown();
}

extern "C" EMSCRIPTEN_KEEPALIVE int numos_send_logical_key(int keyCode,
                                                             int actionCode)
{
    if (!g_initialized || g_shutdownComplete || keyCode <= 0 ||
        // The public catalog includes the append-only semantic keys after
        // GREATER (HOME/BACK/TOOLBOX and VPAM templates). Accept the full enum.
        keyCode > static_cast<int>(KeyCode::FORMAT_MENU) ||
        actionCode < static_cast<int>(KeyAction::PRESS) ||
        actionCode > static_cast<int>(KeyAction::REPEAT)) {
        return 0;
    }
    const KeyAction action = static_cast<KeyAction>(actionCode);
    struct CompletedInput {
        int key, action;
        ~CompletedInput() {
            ++g_logicalEventCount;
            if (action == static_cast<int>(KeyAction::PRESS)) ++g_logicalPressCount;
            g_logicalEventHash = (g_logicalEventHash ^ static_cast<uint32_t>(key)) * 16777619u;
            g_logicalEventHash = (g_logicalEventHash ^ static_cast<uint32_t>(action)) * 16777619u;
        }
    } completed{keyCode, actionCode};
    // Equations' physical SHIFT + SQRT/LN produces absolute value / Euler power.
    // The browser's logical bridge otherwise drops that semantic identity and
    // inserts an ordinary root/logarithm. Reuse the production resolver for this
    // modified key; global keys and the legacy script aliases are unchanged.
    if(g_mode==AppMode::EQUATIONS && g_equationsApp &&
       (keyCode==static_cast<int>(KeyCode::SQRT) || keyCode==static_cast<int>(KeyCode::LN)) &&
       action!=KeyAction::RELEASE &&
       vpam::KeyboardManager::instance().isShift()) {
        const auto resolved=numos::input::KeySemanticResolver::resolve(
            static_cast<KeyCode>(keyCode),numos::input::InputContext::Math,action);
        if(resolved.dispatch) {
            KeyEvent event{};event.code=resolved.code;event.action=action;
            event.row=-1;event.col=-1;event.semanticId=static_cast<uint16_t>(resolved.semantic);event.text=resolved.text;
            g_equationsApp->handleKey(event);
        }
        return 1;
    }
    dispatchKey(static_cast<KeyCode>(keyCode), action,
                action != KeyAction::RELEASE);
    return 1;
}

extern "C" EMSCRIPTEN_KEEPALIVE const char* numos_diagnostic_state()
{
    static std::string json;
    const numos::GiacRuntimeDiagnostics giac =
        numos::GiacEngine::instance().runtimeDiagnostics();

    std::vector<double> frameTimes(g_frameTimesMs,
                                   g_frameTimesMs + g_frameTimeCount);
    std::sort(frameTimes.begin(), frameTimes.end());
    const auto percentile = [&frameTimes](double fraction) {
        if (frameTimes.empty()) return 0.0;
        const std::size_t index = static_cast<std::size_t>(
            fraction * static_cast<double>(frameTimes.size() - 1));
        return frameTimes[index];
    };

    const std::size_t heapBytes = emscripten_get_heap_size();
    const struct mallinfo memory = mallinfo();
    int menuFocusX = -1;
    int menuFocusY = -1;
    if (g_mode == AppMode::MENU && g_menu) {
        g_menu->debugFocusedCardCenter(menuFocusX, menuFocusY);
    }
    std::ostringstream out;
    const auto* display = lv_display_get_default();
    // WHY: a completed key/click is not a published frame. Read LVGL's pinned
    // 9.5 invalidation state; never call its refresh handler from diagnostics.
    const bool drawPending = g_needsPresent || (display &&
        (display->inv_p != 0 || display->rendering_in_progress));
    const auto toolbox=ui::toolbox::snapshot();
    out << "{\"ready\":" << (numos_is_ready() ? "true" : "false")
        << ",\"toolbox\":{\"open\":" << (toolbox.open?"true":"false")
        << ",\"queryFocus\":" << (toolbox.queryFocus?"true":"false")
        << ",\"group\":" << toolbox.group << ",\"selection\":" << toolbox.selection
        << ",\"id\":" << toolbox.id << ",\"variant\":" << toolbox.variant
        << ",\"count\":" << toolbox.count << ",\"queryBytes\":" << toolbox.queryBytes
        << ",\"favorites\":" << toolbox.favorites << ",\"recent\":" << toolbox.recent << "}"
        << ",\"running\":" << (!g_quit ? "true" : "false")
        << ",\"shutdown\":" << (g_shutdownComplete ? "true" : "false")
        << ",\"app\":\"" << activeAppName() << "\""
        << ",\"modifier\":\""
        << vpam::KeyboardManager::instance().indicatorText() << "\""
        << ",\"logicalWidth\":" << SCREEN_W
        << ",\"logicalHeight\":" << SCREEN_H
        << ",\"frameCount\":" << g_loopCount
        << ",\"render\":{\"published\":" << g_publishedFrameCount
        << ",\"pending\":" << (drawPending ? "true" : "false")
        << ",\"transitionIdle\":" << (screenTransitionIdle() ? "true" : "false") << "}"
        << ",\"input\":{\"events\":" << g_logicalEventCount
        << ",\"presses\":" << g_logicalPressCount
        << ",\"hash\":" << g_logicalEventHash << "}"
        << ",\"presentation\":{\"formatMenu\":"
        << (g_calcApp && g_calcApp->debugFormatMenuOpen() ? "true" : "false")
        << ",\"format\":" << (g_calcApp ? g_calcApp->debugFormatMode() : 0)
        << ",\"choice\":" << (g_calcApp ? g_calcApp->debugFormatChoice() : 0) << "}"
        << ",\"uncertainty\":{\"present\":" << (g_calcApp && g_calcApp->debugMeasured()?"true":"false")
        << ",\"standard\":" << (g_calcApp?g_calcApp->debugStandardUncertainty():0)
        << ",\"display\":" << (g_calcApp?g_calcApp->debugDisplayUncertainty():0)
        << ",\"sources\":" << (g_calcApp?g_calcApp->debugSourceCount():0) << "}"
        << ",\"launcherMs\":" << g_launcherReadyTicks
        << ",\"appLaunches\":" << g_appLaunchCount
        << ",\"menuReturns\":" << g_menuReturnCount
        << ",\"menuFocus\":"
        << ((g_mode == AppMode::MENU && g_menu)
                ? g_menu->debugFocusedCardId() : -1)
        << ",\"menuFocusPoint\":{\"x\":" << menuFocusX
        << ",\"y\":" << menuFocusY << "}"
        << ",\"storage\":{\"angleMode\":\"" << numos::angleModeName()
        << "\",\"complexEnabled\":"
        << (setting_complex_enabled ? "true" : "false")
        << ",\"decimalPrecision\":" << setting_decimal_precision
        << ",\"eduSteps\":" << (setting_edu_steps ? "true" : "false")
        << ",\"variableX\":\""
        << jsonEscaped(formatExactVal(
               vpam::VariableManager::instance().getVariable('x'))) << "\""
#if defined(NUMOS_NEO_APP_SMOKE)
        << ",\"neoSource\":\""
        << jsonEscaped(g_neoLangApp
                           ? std::string(g_neoLangApp->debugSourceText())
                           : std::string()) << "\""
#endif
        << "}"
        << ",\"pointer\":{\"x\":" << g_pointerPoint.x
        << ",\"y\":" << g_pointerPoint.y
        << ",\"pressed\":" << (g_pointerPressed ? "true" : "false")
        << ",\"reads\":" << g_pointerReadCount
        << ",\"pressReads\":" << g_pointerPressReadCount
        << ",\"downEvents\":" << g_pointerDownEventCount
        << ",\"releaseReads\":" << g_pointerReleaseReadCount
        << ",\"completedClicks\":" << g_pointerCompletedClickCount
        << ",\"releasePending\":" << (g_pointerReleasePending ? "true" : "false") << "}"
        << ",\"heapBytes\":" << heapBytes
        << ",\"usedHeapBytes\":" << memory.uordblks
        << ",\"frameMs\":{\"samples\":" << g_frameTimeCount
        << ",\"p50\":" << percentile(0.50)
        << ",\"p95\":" << percentile(0.95)
        << ",\"max\":" << percentile(1.0) << "}"
        << ",\"giac\":{\"activeContexts\":" << giac.activeContexts
        << ",\"contextsCreated\":" << giac.contextsCreated
        << ",\"contextsDestroyed\":" << giac.contextsDestroyed
        << ",\"generation\":" << giac.generation
        << ",\"structuredEvaluations\":" << giac.structuredEvaluations
        << ",\"structuredSolves\":" << giac.structuredSolves
        << ",\"retainedCompiles\":" << giac.retainedCompiles
        << ",\"numericSamples\":" << giac.numericSamples
        << ",\"liveRetainedHandles\":" << giac.liveRetainedHandles << "}"
        << ",\"calculation\":{\"engine\":\""
        << (g_calcApp ? g_calcApp->debugCalcEngine() : "")
        << "\",\"status\":\""
        << (g_calcApp ? g_calcApp->debugCalcStatus() : "")
        << "\",\"resultKind\":\""
        << (g_calcApp ? g_calcApp->debugCalcResultKind() : "")
        << "\",\"exact\":\""
        << jsonEscaped(g_calcApp ? g_calcApp->debugCalcExactText()
                                 : std::string()) << "\"}"
        << ",\"grapher\":{\"engine\":\""
        << (g_grapherApp ? g_grapherApp->debugGraphEngine() : "")
        << "\",\"relations\":"
        << (g_grapherApp ? g_grapherApp->debugRelationCount() : 0)
        << ",\"slot0CompileOk\":"
        << (g_grapherApp && g_grapherApp->debugSlotCompileOk(0)
                ? "true" : "false")
        << ",\"slot0CompileCount\":"
        << (g_grapherApp ? g_grapherApp->debugSlotCompileCount(0) : 0) << "}"
        << ",\"equations\":{\"engine\":\""
        << (g_equationsApp ? g_equationsApp->debugEngineName() : "")
        << "\",\"status\":\""
        << (g_equationsApp ? g_equationsApp->debugStatusName() : "")
        << "\",\"resultKind\":\""
        << (g_equationsApp ? g_equationsApp->debugResultKindName() : "")
        << "\",\"solutionCount\":"
        << (g_equationsApp ? g_equationsApp->debugSolutionCount() : 0)
        << ",\"tutorStatus\":\"" << (g_equationsApp ? g_equationsApp->debugTutorStatusName() : "") << "\""
        << ",\"teachingPages\":" << (g_equationsApp ? g_equationsApp->debugTeachingPages() : 0)
        << ",\"periodicFamilies\":" << (g_equationsApp ? g_equationsApp->debugPeriodicFamilies() : 0)
        << ",\"answerCoverage\":" << (g_equationsApp ? g_equationsApp->debugAnswerCoverage() : 0)
        << ",\"answerOrigin\":" << (g_equationsApp ? g_equationsApp->debugAnswerOrigin() : 0)
        << ",\"reconciliation\":" << (g_equationsApp ? g_equationsApp->debugReconciliation() : 0)
        << ",\"teachingPage\":" << (g_equationsApp ? g_equationsApp->debugTeachingPage() : 0)
        << ",\"teachingFormulas\":" << (g_equationsApp ? g_equationsApp->debugTeachingFormulas() : 0)
        << ",\"tutorBuilds\":" << (g_equationsApp ? g_equationsApp->debugTutorBuilds() : 0)
        << ",\"x0Exact\":\""
        << jsonEscaped(g_equationsApp
                           ? g_equationsApp->debugSolutionExactText("x", 0)
                           : std::string()) << "\"}}";
    json = out.str();
    return json.c_str();
}

static void browserMainLoop()
{
    emulatorRunFrame();
    if (g_quit) {
        emscripten_cancel_main_loop();
        emulatorShutdown();
    }
}

int main(int argc, char** argv)
{
    const int initStatus = emulatorInitialize(argc, argv);
    if (initStatus != 0) return initStatus < 0 ? 0 : initStatus;
    emscripten_set_main_loop(browserMainLoop, 0, false);
    return 0;
}
#else
int main(int argc, char** argv)
{
    const int initStatus = emulatorInitialize(argc, argv);
    if (initStatus != 0) return initStatus < 0 ? 0 : initStatus;
    while (!g_quit) {
        emulatorRunFrame();
        if (!g_opts.deterministic && !g_quit) {
            SDL_Delay(FRAME_DELAY_MS);
        }
    }
    return emulatorShutdown();
}
#endif

// ── Helper para FileSystem init (llamado arriba) ────────────────────────────
#include "FileSystem.h"
#include "../math/VariableManager.h"

bool nativeFS_init() {
    if (LittleFS.begin(true)) {
        vpam::VariableManager::instance().loadFromFlash();
        SettingsApp::loadPersistentState();
        std::printf("[FS] %s OK, variables cargadas\n", LittleFSClass::root());
        return true;
    }
    std::printf("[FS] %s FAIL\n", LittleFSClass::root());
    return false;
}

#endif // NATIVE_SIM
