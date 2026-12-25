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
 * SystemApp.cpp
 * NumOS System Application — Full implementation.
 * 
 * All rendering goes directly to _display.tft() because
 * DisplayDriver has _useSprite=false (no full-screen sprite).
 */

#include "SystemApp.h"
#include "ui/Theme.h"
#include "ui/Icons.h"
#include "Config.h"
#include "math/VariableManager.h"
#include "math/AngleModeRuntime.h"
#include "input/KeyboardManager.h"
#include "utils/MemProbe.h"
#include <new>

#if NUMOS_PRODUCTION_DEMO_PROFILE
#include "demo/DemoBootHealth.h"
#include "demo/DemoProfile.h"
#endif

#if NUMOS_BOARD_PROD_WROOM1U_N16R8
#include "input/KeySemanticResolver.h"
#endif

#ifdef ARDUINO
#include <esp_sleep.h>
#include <LittleFS.h>
#endif

// Definido en main.cpp. true = LVGL activo (modo MENU).
// false = app heredada corriendo directamente en TFT.
extern bool g_lvglActive;

// ═════════════════════════════════════════════════
// Constructor
// ═════════════════════════════════════════════════
SystemApp::SystemApp(DisplayDriver &display, Keyboard &keypad)
    : _display(display),
      _keypad(keypad),
      _mainMenu(display),
      _calcApp(nullptr),
      _grapherApp(nullptr),
      _equationsApp(nullptr),
      _calculusApp(nullptr),
      _settingsApp(nullptr),
      _statisticsApp(nullptr),
      _probabilityApp(nullptr),
      _regressionApp(nullptr),
      _matricesApp(nullptr),
      _pythonApp(nullptr),
      _sequencesApp(nullptr),
      _periodicTableApp(nullptr),
      _bridgeDesignerApp(nullptr),
      _circuitCoreApp(nullptr),
      _fluid2DApp(nullptr),
      _particleLabApp(nullptr),
      _neuralLabApp(nullptr),
      _opticsLabApp(nullptr),
      _neoLangApp(nullptr),
      _fractalApp(nullptr),
#if defined(NUMOS_MATH_VISUAL_APP_ENABLED)
      _mathVisualApp(nullptr),
#endif
      _tokenizer(),
      _parser(),
      _evaluator(),
      _vars(),
      _equationSolver(),
      _stepLogger(),
      _shiftActive(false),
      _alphaActive(false),
      _angleMode(AngleMode::DEG),
      _mode(Mode::MENU),
      _hasSteps(false),
      _stepScroll(0),
      _selectedAppIndex(0),
      _menuScrollOffset(0),
      _redraw(true),
      _pendingTeardownMode(Mode::MENU),
      _teardownStartMs(0)
{
}

// ═════════════════════════════════════════════════
// begin() — Boot sequence
// ═════════════════════════════════════════════════
void SystemApp::begin() {
#if NUMOS_PRODUCTION_DEMO_PROFILE
    if (!numos::demo::safeModeActive()) {
        _vars.begin();
    }
#else
    _vars.begin();
#endif
    // Angle mode single source of truth: derive the legacy copy from the
    // runtime (vpam::g_angleMode) instead of a hardcoded DEG that disagreed
    // with the LVGL StatusBar badge.
    _angleMode = numos::legacyAngleMode();
    _evaluator.setAngleMode(_angleMode);
    _equationSolver.setAngleMode(_angleMode);
    // Note: GraphView is now owned by GrapherApp as part of MVC refactor

    // ── Instantiate all apps (lazy-init: begin() deferred to first load()) ──
    // IMPORTANT: Do NOT call ->begin() here. Each app's load() checks
    // `if (!_screen) begin()` so screens are created on first use only.
    // Calling begin() on 10 apps simultaneously at boot exhausts LVGL heap
    // before lv_timer_handler() ever runs, causing a watchdog/abort crash.
#if NUMOS_PRODUCTION_DEMO_PROFILE
    // WHY: hidden applications are not constructed in the event image. This
    // reduces boot heap exposure without deleting code or changing normal
    // production behavior. Safe mode constructs only its two recovery apps.
    _calcApp = new (std::nothrow) CalculationApp();
    _settingsApp = new (std::nothrow) SettingsApp(&_display);
    if (!numos::demo::safeModeActive()) {
        _grapherApp = new (std::nothrow) GrapherApp();
        _equationsApp = new (std::nothrow) EquationsApp();
        _calculusApp = new (std::nothrow) CalculusApp();
    }
#else
    _calcApp       = new CalculationApp();
    _grapherApp    = new GrapherApp();
    _equationsApp  = new EquationsApp();
    _calculusApp   = new CalculusApp();
    _settingsApp   = new SettingsApp(&_display);
    _statisticsApp = new StatisticsApp();
    _probabilityApp = new ProbabilityApp();
    _regressionApp = new RegressionApp();
    _matricesApp   = new MatricesApp();
    _pythonApp     = new PythonApp();
    _sequencesApp  = new SequencesApp();
    _periodicTableApp = new PeriodicTableApp();
    _bridgeDesignerApp = new BridgeDesignerApp();
    _circuitCoreApp = new CircuitCoreApp();
    _fluid2DApp = new Fluid2DApp();
    _particleLabApp = new ParticleLabApp();
    _neuralLabApp = new NeuralLabApp();
    _opticsLabApp = new OpticsLabApp();
    _neoLangApp   = new NeoLanguageApp();
    _fractalApp   = new FractalApp();
#endif
#if defined(NUMOS_MATH_VISUAL_APP_ENABLED)
    _mathVisualApp = new MathRenderVisualTestApp();
#endif

    // ── LVGL Launcher (show menu before LittleFS I/O) ──
    initApps();
    _mode = Mode::MENU;
    _selectedAppIndex = 0;
    _redraw = false;

    _mainMenu.setLaunchCallback([this](int id) { launchApp(id); });
    _mainMenu.create();
    lv_indev_set_group(LvglKeypad::indev(), _mainMenu.group());
    _mainMenu.load();
    g_lvglActive = true;

    // ── LittleFS: cargar variables persistidas ──
    // Done AFTER menu is ready so user sees the UI, not a black screen.
    // WHY: missing/unavailable records are a read failure, never a reason to
    // create or replace user files during startup.
    if (LittleFS.begin(
#if NUMOS_PRODUCTION_DEMO_PROFILE || NUMOS_BOARD_PROD_WROOM1U_N16R8
            // WHY: application-only production updates must never format user
            // storage if mounting fails. Report failure and preserve the bytes.
            false
#else
            true
#endif
        )) {
        _filesystemMounted = true;
#if NUMOS_PRODUCTION_DEMO_PROFILE
        if (!numos::demo::safeModeActive()) {
            auto& variables = vpam::VariableManager::instance();
            const bool variablesLoaded = variables.loadFromFlash();
            const auto variableStatus = variables.lastLoadStatus();
            if (variableStatus ==
                    vpam::VariableManager::PersistentLoadStatus::Corrupt ||
                variableStatus ==
                    vpam::VariableManager::PersistentLoadStatus::
                        UnsupportedVersion) {
                LittleFS.remove("/vars.bad");
                if (LittleFS.rename("/vars.dat", "/vars.bad")) {
                    Serial.println(
                        "[FS] vars=corrupt action=quarantine path=/vars.bad");
                } else {
                    Serial.println(
                        "[FS] vars=corrupt action=preserve-in-place");
                }
                numos::demo::recordFailure(
                    numos::demo::FailureCode::PersistentState);
            } else if (variableStatus ==
                       vpam::VariableManager::PersistentLoadStatus::Partial) {
                Serial.println(
                    "[FS] vars=partial action=per-slot-default evidence=preserved");
            }
            const bool settingsExisted = LittleFS.exists("/settings.dat");
            const bool settingsLoaded = SettingsApp::loadPersistentState();
            if (settingsExisted && !settingsLoaded) {
                LittleFS.remove("/settings.bad");
                if (LittleFS.rename("/settings.dat", "/settings.bad")) {
                    Serial.println(
                        "[FS] settings=corrupt action=quarantine path=/settings.bad");
                } else {
                    Serial.println(
                        "[FS] settings=corrupt action=preserve-in-place");
                }
                numos::demo::recordFailure(
                    numos::demo::FailureCode::PersistentState);
            }
            _display.setBacklightLevel(setting_brightness);
            Serial.printf("[FS] mount=ok vars=%s settings=%s\n",
                          variablesLoaded ? "loaded" : "defaults",
                          settingsLoaded ? "loaded" : "defaults");
        } else {
            Serial.println(
                "[FS] mount=ok safe-mode=1 optional-state=ignored");
        }
#else
        if (vpam::VariableManager::instance().loadFromFlash()) {
            Serial.println("[SYSTEM] LittleFS OK, variables loaded");
        } else {
            Serial.println("[SYSTEM] LittleFS mounted; variables missing, unreadable or invalid");
        }
#if NUMOS_BOARD_PROD_WROOM1U_N16R8
        const bool settingsLoaded = SettingsApp::loadPersistentState();
        _display.setBacklightLevel(setting_brightness);
        Serial.printf("[SYSTEM] Settings %s, brightness=%u/%u\n",
                      settingsLoaded ? "loaded" : "defaults",
                      static_cast<unsigned>(setting_brightness),
                      static_cast<unsigned>(numos::display::kMaximumBacklight));
#endif
#endif
    } else {
        _filesystemMounted = false;
#if NUMOS_PRODUCTION_DEMO_PROFILE
        numos::demo::recordFailure(
            numos::demo::FailureCode::FilesystemMount);
        Serial.println(
            "[FS] mount=fail action=disabled evidence=preserved launcher=usable");
#else
        Serial.println("[SYSTEM] LittleFS FAIL (continuing without persistence)");
#endif
    }
}

// ═════════════════════════════════════════════════
// initApps() — Populate the app grid (SINGLE definition)
// ═════════════════════════════════════════════════
void SystemApp::initApps() {
    _apps.clear();
#if NUMOS_PRODUCTION_DEMO_PROFILE
    for (const auto& policy : numos::demo::kEventReadyApps) {
        if (numos::demo::safeModeActive() && !policy.safeModeVisible) continue;
        const uint16_t* icon = icon_Calculation;
        switch (policy.id) {
            case 1: icon = icon_Grapher; break;
            case 2: icon = icon_Equations; break;
            case 3: icon = icon_Elements; break;
            case 10: icon = icon_Settings; break;
            default: break;
        }
        _apps.emplace_back(policy.id, policy.name, icon);
    }
#else
    _apps.emplace_back(0,  "Calculation",  icon_Calculation);
    _apps.emplace_back(1,  "Grapher",      icon_Grapher);
    _apps.emplace_back(2,  "Equations",    icon_Equations);
    _apps.emplace_back(3,  "Calculus",     icon_Elements);
    _apps.emplace_back(4,  "Statistics",   icon_Distributions);
    _apps.emplace_back(5,  "Probability",  icon_Distributions);
    _apps.emplace_back(6,  "Regression",   icon_Regression);
    _apps.emplace_back(7,  "Sequences",    icon_Sequences);
    _apps.emplace_back(8,  "Python",       icon_Python);
    _apps.emplace_back(9,  "Matrices",     icon_Inference);
    _apps.emplace_back(10, "Settings",     icon_Settings);
    // 11-18 are hidden/experimental LVGL apps 
    _apps.emplace_back(19, "Fractals",     icon_Grapher);
#if defined(NUMOS_MATH_VISUAL_APP_ENABLED)
    _apps.emplace_back(20, "Math Visual",  icon_Calculation);
#endif
#endif
}

void SystemApp::teardownModeNow(Mode mode) {
    switch (mode) {
        case Mode::APP_CALCULATION:    if (_calcApp)         _calcApp->end();         break;
        case Mode::APP_EQUATIONS:      if (_equationsApp)    _equationsApp->end();    break;
        case Mode::APP_CALCULUS:       if (_calculusApp)     _calculusApp->end();     break;
        case Mode::APP_GRAPHER:        if (_grapherApp)      _grapherApp->end();      break;
        case Mode::APP_SETTINGS:       if (_settingsApp)     _settingsApp->end();     break;
        case Mode::APP_STATISTICS:     if (_statisticsApp)   _statisticsApp->end();   break;
        case Mode::APP_PROBABILITY:    if (_probabilityApp)  _probabilityApp->end();  break;
        case Mode::APP_REGRESSION:     if (_regressionApp)   _regressionApp->end();   break;
        case Mode::APP_MATRICES:       if (_matricesApp)     _matricesApp->end();     break;
        case Mode::APP_PYTHON:         if (_pythonApp)       _pythonApp->end();       break;
        case Mode::APP_SEQUENCES:      if (_sequencesApp)    _sequencesApp->end();    break;
        case Mode::APP_PERIODIC_TABLE: if (_periodicTableApp) _periodicTableApp->end(); break;
        case Mode::APP_BRIDGE_DESIGNER: if (_bridgeDesignerApp) _bridgeDesignerApp->end(); break;
        case Mode::APP_CIRCUIT_CORE:   if (_circuitCoreApp)  _circuitCoreApp->end();  break;
        case Mode::APP_FLUID_2D:       if (_fluid2DApp)      _fluid2DApp->end();      break;
        case Mode::APP_PARTICLE_LAB:   if (_particleLabApp)  _particleLabApp->end();  break;
        case Mode::APP_NEURAL_LAB:     if (_neuralLabApp)    _neuralLabApp->end();    break;
        case Mode::APP_OPTICS_LAB:     if (_opticsLabApp)    _opticsLabApp->end();    break;
        case Mode::APP_NEO_LANGUAGE:   if (_neoLangApp)      _neoLangApp->end();      break;
        case Mode::APP_FRACTAL:        if (_fractalApp)      _fractalApp->end();      break;
#if defined(NUMOS_MATH_VISUAL_APP_ENABLED)
        case Mode::APP_MATH_VISUAL:     if (_mathVisualApp)   _mathVisualApp->end();   break;
#endif
        default: break;
    }

    // MT-01: app-exit steady state (covers both the deferred-teardown path in
    // update() and flushPendingTeardownNow). Two consecutive exits of the same
    // app must report identical psram free — a growing delta is a leak canary.
#if NUMOS_MEM_PROBE_ENABLE
    char exitTag[24];
    snprintf(exitTag, sizeof(exitTag), "exit mode=%d", (int)mode);
    NUMOS_MEM_PROBE(exitTag);
#endif
}

void SystemApp::flushPendingTeardownNow(const char* reason) {
    if (_pendingTeardownMode == Mode::MENU) {
        return;
    }

    Serial.printf("[RTM] Immediate teardown (%s): destroying mode=%d\n",
                  reason ? reason : "unspecified",
                  (int)_pendingTeardownMode);
    teardownModeNow(_pendingTeardownMode);
    _pendingTeardownMode = Mode::MENU;
    _teardownStartMs = 0;
    Serial.println("[RTM] Immediate teardown complete.");
}


// ═════════════════════════════════════════════════
// update() — Main loop tick (called every frame)
// ═════════════════════════════════════════════════
void SystemApp::update() {
    // ── Deferred teardown (SAFE_HOME_EXIT) ──
    // After returnToMenu(), we wait 250ms before destroying the old app screen.
    // This ensures the 200ms LVGL FADE_IN animation has fully completed and
    // is no longer referencing the outgoing screen's objects.
    if (_pendingTeardownMode != Mode::MENU &&
        millis() - _teardownStartMs > 250) {
        Serial.printf("[RTM] Deferred teardown: destroying mode=%d\n",
                      (int)_pendingTeardownMode);
        teardownModeNow(_pendingTeardownMode);
        _pendingTeardownMode = Mode::MENU;  // mark as done
        Serial.println("[RTM] Deferred teardown complete.");
    }

#if !NUMOS_BOARD_PROD_WROOM1U_N16R8
    _keypad.update();
#endif

    KeyEvent ev;
    while (_keypad.pollEvent(ev)) {
        handleKey(ev);
    }

    // Physical SHIFT/ALPHA are consumed by the resolver before app dispatch.
    // Refresh from the authoritative state; unchanged text does no LVGL work.
    _mainMenu.refreshModifier();
    ui::StatusBar::refreshActiveModifier();

    // CalculationApp es ahora LVGL-native: LVGL maneja su renderizado
    // via lv_timer_handler() en main.cpp. No se llama render().
    if (_mode == Mode::APP_CALCULATION) {
        // LVGL handles CalculationApp rendering
    } else if (_mode == Mode::APP_CALCULUS) {
        // LVGL handles CalculusApp rendering
    } else if (_mode == Mode::APP_EQUATIONS) {
        // EquationsApp uses a cooperative update tick for staged pipelines.
        if (_equationsApp && _equationsApp->isActive()) {
            _equationsApp->update();
        }
    } else if (_mode == Mode::APP_GRAPHER) {
        // LVGL handles GrapherApp rendering
    } else if (_mode == Mode::APP_SETTINGS) {
        // LVGL handles SettingsApp rendering
    } else if (_mode == Mode::APP_STATISTICS) {
        // LVGL handles StatisticsApp rendering
    } else if (_mode == Mode::APP_PROBABILITY) {
        // LVGL handles ProbabilityApp rendering
    } else if (_mode == Mode::APP_PERIODIC_TABLE) {
        // LVGL handles PeriodicTableApp rendering
    } else if (_mode == Mode::APP_CIRCUIT_CORE) {
        // LVGL handles CircuitCoreApp rendering
    } else if (_mode == Mode::APP_FLUID_2D) {
        // LVGL handles Fluid2DApp rendering
    } else if (_mode == Mode::APP_NEURAL_LAB) {
        // LVGL handles NeuralLabApp rendering
    } else if (_mode == Mode::APP_OPTICS_LAB) {
        // LVGL handles OpticsLabApp rendering
    } else if (_mode == Mode::APP_NEO_LANGUAGE) {
        // LVGL handles NeoLanguageApp rendering
    } else if (_mode == Mode::APP_FRACTAL) {
        // FractalApp has a small update state machine (safe transitions + render polling).
        if (_fractalApp) _fractalApp->update();
#if defined(NUMOS_MATH_VISUAL_APP_ENABLED)
    } else if (_mode == Mode::APP_MATH_VISUAL) {
        // LVGL handles MathRenderVisualTestApp rendering.
#endif
    } else if (_mode == Mode::MENU) {
        // LVGL maneja el renderizado del menú via lv_timer_handler() en main.cpp
        _redraw = false;
    } else if (_redraw) {
        render();
        _redraw = false;
    }
}

// ═════════════════════════════════════════════════
// injectKey() — External event injection (SerialBridge)
// ═════════════════════════════════════════════════
void SystemApp::injectKey(const KeyEvent &ev) {
    handleKey(ev);
}

void SystemApp::clearTransitionInput() {
#if NUMOS_PRODUCTION_DEMO_PROFILE
    _keypad.forceReleaseAll();
    LvglKeypad::forceReleaseAll();
    vpam::KeyboardManager::instance().reset();
    _shiftActive = false;
    _alphaActive = false;
#endif
}

bool SystemApp::unwindTopmostDemoState() {
#if NUMOS_PRODUCTION_DEMO_PROFILE
    switch (_mode) {
        case Mode::APP_CALCULATION:
            return _calcApp && _calcApp->navigateBack();
        case Mode::APP_GRAPHER:
            return _grapherApp && _grapherApp->navigateBack();
        case Mode::APP_EQUATIONS:
            return _equationsApp && _equationsApp->navigateBack();
        case Mode::APP_CALCULUS:
            return _calculusApp && _calculusApp->navigateBack();
        case Mode::APP_SETTINGS:
            return _settingsApp && _settingsApp->navigateBack();
        default:
            return false;
    }
#else
    return false;
#endif
}

// ═════════════════════════════════════════════════
// render() — Dispatch to active mode
// ═════════════════════════════════════════════════
void SystemApp::render() {
    switch (_mode) {
        case Mode::MENU:            /* LVGL maneja el menú — no-op */   break;
        case Mode::APP_CALCULATION: break;  // Handled in update() via _calcApp
        case Mode::APP_CALCULUS:    break;  // LVGL-native — no-op
        case Mode::APP_EQUATIONS:   break;  // LVGL-native — no-op
        case Mode::APP_SETTINGS:    break;  // LVGL-native — no-op
        case Mode::APP_STATISTICS:  break;  // LVGL-native — no-op
        case Mode::APP_PROBABILITY: break;  // LVGL-native — no-op
        case Mode::APP_REGRESSION:  break;  // LVGL-native — no-op
        case Mode::APP_MATRICES:    break;  // LVGL-native — no-op
        case Mode::APP_PYTHON:      break;  // LVGL-native — no-op
        case Mode::APP_PERIODIC_TABLE: break; // LVGL-native — no-op
        case Mode::APP_BRIDGE_DESIGNER: break; // LVGL-native — no-op
        case Mode::APP_CIRCUIT_CORE: break;    // LVGL-native — no-op
        case Mode::APP_SEQUENCES:    break;    // LVGL-native — no-op
        case Mode::APP_PARTICLE_LAB: break;    // LVGL-native — no-op
        case Mode::APP_NEURAL_LAB:   break;    // LVGL-native — no-op
        case Mode::APP_OPTICS_LAB:   break;    // LVGL-native — no-op
        case Mode::APP_NEO_LANGUAGE: break;    // LVGL-native — no-op
        case Mode::APP_FRACTAL:      break;    // LVGL-native — no-op
#if defined(NUMOS_MATH_VISUAL_APP_ENABLED)
        case Mode::APP_MATH_VISUAL:  break;    // LVGL-native — no-op
#endif
        case Mode::APP_GRAPHER:     renderGraphMode();  break;
        case Mode::STEP_VIEW:       renderSteps();      break;
        // APP_TABLE placeholder
        case Mode::APP_TABLE:
            renderAppView();
            break;
    }
}


// ═════════════════════════════════════════════════
// drawStatusBar() — Shared yellow top bar
// ═════════════════════════════════════════════════
void SystemApp::drawStatusBar() {
    drawStatusBar("NumOS");
}

void SystemApp::drawStatusBar(const String &title) {
    TFT_eSPI &tft = _display.tft();

    tft.fillRect(0, 0, 320, 24, COLOR_HEADER_BG);
    tft.setTextColor(COLOR_HEADER_TEXT, COLOR_HEADER_BG);
    tft.setTextSize(2);
    tft.drawString(title, 8, 4);

    // Battery icon
    tft.drawRect(280, 7, 20, 10, COLOR_HEADER_TEXT);
    tft.fillRect(282, 9, 16, 6,  COLOR_HEADER_TEXT);
    tft.fillRect(300, 10, 2, 4,  COLOR_HEADER_TEXT);

    // Angle mode indicator
    tft.setTextSize(1);
    String indicator = numos::angleModeIsDeg() ? "DEG" : "RAD";
    int iw = tft.textWidth(indicator);
    tft.drawString(indicator, 270 - iw, 9);
}

// ═══════════════════════════════════════════════════════
// renderMenu() — Icon grid, draws DIRECTLY to TFT
// ═══════════════════════════════════════════════════════
void SystemApp::renderMenu() {
    TFT_eSPI &tft = _display.tft();

    // 1. White background
    tft.fillScreen(COLOR_BACKGROUND);

    // 2. Status bar
    drawStatusBar();

    // 3. Safety check
    if (_apps.empty()) {
        tft.setTextColor(TFT_RED, COLOR_BACKGROUND);
        tft.setTextSize(2);
        tft.drawString("NO APPS LOADED", 50, 120);
        return;
    }

    // 4. Grid constants
    const int cols   = 3;
    const int iconW  = 64;
    const int iconH  = 64;
    const int gapX   = 25;
    const int labelH = 16;
    const int gapY   = 12;
    const int cellH  = iconH + labelH + gapY;

    int totalW = cols * iconW + (cols - 1) * gapX;
    int startX = (320 - totalW) / 2;
    // baseY is 34 minus scroll offset
    int baseY  = 34 - _menuScrollOffset;


    // 5. Swap bytes for 16-bit bitmaps
    tft.setSwapBytes(true);

    // 6. Draw each app
    for (int i = 0; i < (int)_apps.size(); i++) {
        int col = i % cols;
        int row = i / cols;

        int x = startX + col * (iconW + gapX);
        int y = baseY  + row * cellH;

        // Clipping: only draw if icon/label is visible (status bar is at Y=0-23)
        if (y + iconH + labelH < 24 || y > 240) continue;


        // ── Selection cursor (orange, 2-line thick rounded rect) ──
        if (i == _selectedAppIndex) {
            int pad = 5;
            tft.drawRoundRect(x - pad, y - pad,
                              iconW + pad * 2, iconH + pad * 2,
                              8, COLOR_PRIMARY);
            tft.drawRoundRect(x - pad + 1, y - pad + 1,
                              iconW + (pad - 1) * 2, iconH + (pad - 1) * 2,
                              7, COLOR_PRIMARY);
        }

        // ── Bitmap icon ──
        tft.pushImage(x, y, iconW, iconH, _apps[i].iconData);

        // ── Label (full name, centered) ──
        tft.setTextColor(COLOR_TEXT, COLOR_BACKGROUND);
        tft.setTextSize(1);
        String name = _apps[i].name;   // Full name, no abbreviations
        int tw = tft.textWidth(name);
        tft.drawString(name, x + (iconW - tw) / 2, y + iconH + 4);
    }

    // Ensure status bar stays on top of any partially visible icons
    drawStatusBar();

    tft.setSwapBytes(false);
}


// ═════════════════════════════════════════════════
// handleKey() — Global input dispatcher
// ═════════════════════════════════════════════════
void SystemApp::handleKey(const KeyEvent &rawEvent) {
    if (rawEvent.action == KeyAction::RELEASE && ui::toolbox::handle(rawEvent)) return;
    // Only act on PRESS and REPEAT (no duplicate processing)
    if (rawEvent.action != KeyAction::PRESS &&
        rawEvent.action != KeyAction::REPEAT) {
        return;
    }

    KeyEvent ev = rawEvent;

    // WHY: the open modal owns modifier keys. ALPHA also opens its search;
    // the global resolver would consume it before Toolbox saw that action.
    if (ui::toolbox::active() &&
        (ev.code == KeyCode::SHIFT || ev.code == KeyCode::ALPHA) &&
        ui::toolbox::handle(ev)) return;

#if NUMOS_BOARD_PROD_WROOM1U_N16R8
    // WHY: electrical scanning only emits the stable physical KeyCode. Plane
    // and context resolution stays here at the shared application seam, so
    // editor-specific strings never enter the GPIO scanner.
    if (ev.row >= 0) {
        numos::input::InputContext context =
            ui::toolbox::searching() ? numos::input::InputContext::Text : numos::input::InputContext::Math;
        if (_mode == Mode::APP_PYTHON ||
            _mode == Mode::APP_NEO_LANGUAGE ||
            _mode == Mode::APP_CIRCUIT_CORE) {
            context = numos::input::InputContext::Code;
        }
        const auto resolved = numos::input::KeySemanticResolver::resolve(
            ev.code, context, ev.action);
        auto& modifierStatus = vpam::KeyboardManager::instance();
        _shiftActive = modifierStatus.isShift();
        _alphaActive = modifierStatus.isAlpha();
        if (!resolved.dispatch) return;
        ev.code = resolved.code;
        ev.semanticId = static_cast<uint16_t>(resolved.semantic);
        ev.text = resolved.text;
    }
#endif

    if (ui::toolbox::handle(ev)) return;

    // Debug: log key events de teclado físico (row>=0) para detectar ghosts.
    // Eventos de SerialBridge (row=-1) ya se logean en SerialBridge.cpp.
    if (ev.row >= 0) {
        Serial.printf("[KEY-HW] code=%d action=%d row=%d col=%d\n",
                      (int)ev.code, (int)ev.action, ev.row, ev.col);
    }

    auto& km = vpam::KeyboardManager::instance();

    // Production HOME is a hard navigation boundary: nothing held goes on
    // repeating and the modifiers are cleared before changing the active
    // application. What was pressed after HOME stays in the queue.
    if (ev.code == KeyCode::HOME) {
        _keypad.stopRepeats();
        LvglKeypad::forceReleaseAll();
        km.reset();
        _shiftActive = false;
        _alphaActive = false;
        if (_mode != Mode::MENU) returnToMenu();
        return;
    }
    if (ev.code == KeyCode::BACK) {
        // WHY: Calculation owns its FORMAT dialog and step viewer on the PCB
        // too. Dismiss that layer before returning to HOME.
        if (_mode == Mode::APP_CALCULATION) {
            if (ev.action == KeyAction::PRESS &&
                !(_calcApp && _calcApp->navigateBack())) returnToMenu();
            return;
        }
        // Equations owns transactional drafts in every firmware profile.
        if (_mode == Mode::APP_EQUATIONS) {
            if (ev.action == KeyAction::PRESS &&
                !(_equationsApp && _equationsApp->navigateBack())) returnToMenu();
            return;
        }
        // Matrices: BACK goes one step back (typing, panels, guided flow)
        // and leaves the app only from its Home view.
        if (_mode == Mode::APP_MATRICES) {
            if (ev.action == KeyAction::PRESS &&
                !(_matricesApp && _matricesApp->navigateBack())) returnToMenu();
            return;
        }
        // Regression: BACK cancels typing, stops a trace, returns to the Data
        // tab, and leaves the app only from the Data table.
        if (_mode == Mode::APP_REGRESSION) {
            if (ev.action == KeyAction::PRESS &&
                !(_regressionApp && _regressionApp->navigateBack())) returnToMenu();
            return;
        }
        // Statistics: BACK closes a menu, cancels typing, returns to the Data
        // tab, and leaves the app only from the Data table.
        if (_mode == Mode::APP_STATISTICS) {
            if (ev.action == KeyAction::PRESS &&
                !(_statisticsApp && _statisticsApp->navigateBack())) returnToMenu();
            return;
        }
        // Probability: BACK closes the menu, stops typing, then goes tab →
        // Calculate → Parameters → Distributions, and leaves from there.
        if (_mode == Mode::APP_PROBABILITY) {
            if (ev.action == KeyAction::PRESS &&
                !(_probabilityApp && _probabilityApp->navigateBack())) returnToMenu();
            return;
        }
        // Sequences: BACK closes a menu or a number being typed, then goes
        // back to Define, and leaves the app from there.
        if (_mode == Mode::APP_SEQUENCES) {
            if (ev.action == KeyAction::PRESS &&
                !(_sequencesApp && _sequencesApp->navigateBack())) returnToMenu();
            return;
        }
        if (_mode != Mode::MENU) {
#if NUMOS_PRODUCTION_DEMO_PROFILE
            if (!unwindTopmostDemoState()) returnToMenu();
#else
            returnToMenu();
#endif
        }
        return;
    }

    // ── SHIFT + AC → Apagado del sistema (DESACTIVADO mientras USB conectado) ──
    // Deep sleep deshabilitado temporalmente: con cable USB conectado
    // el sistema debe permanecer encendido al 100%.
    if (km.isShift() && ev.code == KeyCode::AC) {
        Serial.println("[SYSTEM] SHIFT+AC detected — deep sleep DISABLED (USB mode)");
        km.reset();
        _shiftActive = false;
        // powerOff();  // ← deshabilitado
        return;
    }

    // ── SHIFT/ALPHA gestión global (CalculationApp y CalculusApp tienen su propia) ──
    if (ev.code == KeyCode::SHIFT && _mode != Mode::APP_CALCULATION && _mode != Mode::APP_CALCULUS) {
        _shiftActive = !_shiftActive;
        km.pressShift();
        return;
    }
    if (ev.code == KeyCode::ALPHA && _mode != Mode::APP_CALCULATION && _mode != Mode::APP_CALCULUS) {
        _alphaActive = !_alphaActive;
        km.pressAlpha();
        return;
    }

    switch (_mode) {
        case Mode::MENU:
            handleKeyMenu(ev);
            break;
        case Mode::APP_CALCULATION:
            // MODE key returns to menu, everything else goes to CalculationApp
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_calcApp) {
                _calcApp->handleKey(ev);
            }
            break;
        case Mode::APP_GRAPHER:
            handleKeyGraph(ev);
            break;
        case Mode::STEP_VIEW:
            handleKeySteps(ev);
            break;
        case Mode::APP_EQUATIONS:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_equationsApp && _equationsApp->isActive()) {
                _equationsApp->handleKey(ev);
            }
            break;
        case Mode::APP_CALCULUS:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_calculusApp) {
                _calculusApp->handleKey(ev);
            }
            break;
        case Mode::APP_SETTINGS:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_settingsApp) {
                _settingsApp->handleKey(ev);
            }
            break;
        case Mode::APP_STATISTICS:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_statisticsApp) {
                _statisticsApp->handleKey(ev);
            }
            break;
        case Mode::APP_PROBABILITY:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_probabilityApp) {
                _probabilityApp->handleKey(ev);
            }
            break;
        case Mode::APP_REGRESSION:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_regressionApp) {
                _regressionApp->handleKey(ev);
            }
            break;
        case Mode::APP_MATRICES:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_matricesApp) {
                _matricesApp->handleKey(ev);
            }
            break;
        // SequencesApp is LVGL-native
        case Mode::APP_SEQUENCES:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_sequencesApp) {
                _sequencesApp->handleKey(ev);
            }
            break;
        // PythonApp is LVGL-native
        case Mode::APP_PYTHON:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_pythonApp) {
                _pythonApp->handleKey(ev);
            }
            break;
        // PeriodicTableApp is LVGL-native
        case Mode::APP_PERIODIC_TABLE:
            if (ev.code == KeyCode::MODE || ev.code == KeyCode::AC) {
                returnToMenu();
            } else if (_periodicTableApp) {
                _periodicTableApp->handleKey(ev);
            }
            break;
        // BridgeDesignerApp is LVGL-native
        case Mode::APP_BRIDGE_DESIGNER:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_bridgeDesignerApp) {
                _bridgeDesignerApp->handleKey(ev);
            }
            break;
        // CircuitCoreApp is LVGL-native
        case Mode::APP_CIRCUIT_CORE:
            if (ev.code == KeyCode::MODE) {
                if (_circuitCoreApp) _circuitCoreApp->autoSave();
                returnToMenu();
            } else if (ev.code == KeyCode::AC && _circuitCoreApp &&
                       _circuitCoreApp->isToolbarFocused()) {
                _circuitCoreApp->autoSave();
                returnToMenu();
            } else if (_circuitCoreApp) {
                _circuitCoreApp->handleKey(ev);
            }
            break;
        // Fluid2DApp is LVGL-native
        case Mode::APP_FLUID_2D:
            if (ev.code == KeyCode::MODE) {
                if (_fluid2DApp) _fluid2DApp->autoSave();
                returnToMenu();
            } else if (_fluid2DApp) {
                _fluid2DApp->handleKey(ev);
            }
            break;
        // ParticleLabApp is LVGL-native
        case Mode::APP_PARTICLE_LAB:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_particleLabApp) {
                _particleLabApp->handleKey(ev);
            }
            break;
        // NeuralLabApp is LVGL-native
        case Mode::APP_NEURAL_LAB:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_neuralLabApp) {
                _neuralLabApp->handleKey(ev);
            }
            break;
        // OpticsLabApp is LVGL-native
        case Mode::APP_OPTICS_LAB:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_opticsLabApp) {
                _opticsLabApp->handleKey(ev);
            }
            break;
        // NeoLanguageApp is LVGL-native
        case Mode::APP_NEO_LANGUAGE:
            if (ev.code == KeyCode::MODE) {
                returnToMenu();
            } else if (_neoLangApp) {
                _neoLangApp->handleKey(ev);
            }
            break;
        // FractalApp is LVGL-native
        case Mode::APP_FRACTAL:
            if (ev.code == KeyCode::AC) {
                returnToMenu();
            } else if (_fractalApp) {
                _fractalApp->handleKey(ev);
                if (_fractalApp->consumeExitRequest()) {
                    returnToMenu();
                }
            }
            break;
#if defined(NUMOS_MATH_VISUAL_APP_ENABLED)
        case Mode::APP_MATH_VISUAL:
            if (ev.code == KeyCode::MODE || ev.code == KeyCode::AC) {
                returnToMenu();
            } else if (_mathVisualApp) {
                _mathVisualApp->handleKey(ev);
            }
            break;
#endif
        case Mode::APP_TABLE:
            handleKeyApp(ev);
            break;
    }
}

// ═════════════════════════════════════════════════
// handleKeyMenu() — Reenvía las teclas en modo MENU al indev de LVGL.
// LVGL + gridnav manejan la navegación 2D del grid internamente.
// Al pulsar ENTER, la card enfocada emite LV_EVENT_CLICKED → launchApp().
// ═════════════════════════════════════════════════
void SystemApp::handleKeyMenu(const KeyEvent &ev) {
    // Mantener siempre el grupo de foco conectado al indev en modo menú.
    if (LvglKeypad::indev() && _mainMenu.group()) {
        lv_indev_set_group(LvglKeypad::indev(), _mainMenu.group());
    }
    g_lvglActive = true;

    // Navegación 2D explícita del launcher (sin gridnav).
    switch (ev.code) {
        case KeyCode::UP:
            if (_mainMenu.moveFocusByDelta(0, -1)) {
                Serial.printf("[GUI] Focus move: UP\n");
            }
            break;
        case KeyCode::DOWN:
            if (_mainMenu.moveFocusByDelta(0, 1)) {
                Serial.printf("[GUI] Focus move: DOWN\n");
            }
            break;
        case KeyCode::LEFT:
            if (_mainMenu.moveFocusByDelta(-1, 0)) {
                Serial.printf("[GUI] Focus move: LEFT\n");
            }
            break;
        case KeyCode::RIGHT:
            if (_mainMenu.moveFocusByDelta(1, 0)) {
                Serial.printf("[GUI] Focus move: RIGHT\n");
            }
            break;
        case KeyCode::ENTER:
        case KeyCode::AC:
        case KeyCode::DEL:
        case KeyCode::F1:
        case KeyCode::F2:
            Serial.printf("[GUI] Evento enviado a LVGL: Code %d (mode=MENU)\n", (int)ev.code);
            LvglKeypad::pushKey(ev.code, true);
            LvglKeypad::pushKey(ev.code, false);
            break;
        default:
            // Ignorar en launcher teclas no navegacionales.
            break;
    }
}


// ═════════════════════════════════════════════════
// launchApp() — Lanza una app por ID desde el launcher LVGL
// ═════════════════════════════════════════════════
void SystemApp::launchApp(int id) {
#if NUMOS_PRODUCTION_DEMO_PROFILE
    const bool allowed = numos::demo::safeModeActive()
        ? numos::demo::isSafeModeApp(id)
        : numos::demo::isEventReadyApp(id);
    if (!allowed) {
        Serial.printf("[APP] refused id=%d reason=demo-allowlist\n", id);
        return;
    }
    clearTransitionInput();
#endif
    // Ensure LVGL layout is finalized before switching screens.
    // Prevents crashes when launching from a card that was scrolled off-screen.
    lv_obj_update_layout(lv_scr_act());

    // ADR/I2: any pending deferred teardown must be fully resolved before
    // entering a new app lifecycle. This avoids stale delayed end() calls
    // invalidating a freshly relaunched app.
    flushPendingTeardownNow("launchApp");

    // MT-01: app-entry marker, taken before the app's load()/begin() allocates.
#if NUMOS_MEM_PROBE_ENABLE
    char enterTag[24];
    snprintf(enterTag, sizeof(enterTag), "enter id=%d", id);
    NUMOS_MEM_PROBE(enterTag);
#endif

    if (id == 0) {
        // CalculationApp es LVGL-native: LVGL sigue activo
        g_lvglActive = true;
        switchApp(id);
        if (_calcApp) _calcApp->load();
    } else if (id == 1) {
        // GrapherApp es LVGL-native 2.0
        g_lvglActive = true;
        switchApp(id);
        if (_grapherApp) _grapherApp->load();
    } else if (id == 2) {
        // EquationsApp es LVGL-native: ecuaciones y sistemas
        g_lvglActive = true;
        switchApp(id);
        if (_equationsApp) _equationsApp->load();
    } else if (id == 3) {
        // CalculusApp es LVGL-native: derivadas + integrales
        g_lvglActive = true;
        switchApp(id);
        if (_calculusApp) _calculusApp->load();
    } else if (id == 4) {
        // StatisticsApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_statisticsApp) _statisticsApp->load();
    } else if (id == 5) {
        // ProbabilityApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_probabilityApp) _probabilityApp->load();
    } else if (id == 6) {
        // RegressionApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_regressionApp) _regressionApp->load();
    } else if (id == 7) {
        // SequencesApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_sequencesApp) _sequencesApp->load();
    } else if (id == 8) {
        // PythonApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_pythonApp) _pythonApp->load();
    } else if (id == 9) {
        // MatricesApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_matricesApp) _matricesApp->load();
    } else if (id == 10) {
        // Settings es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_settingsApp) _settingsApp->load();
    } else if (id == 11) {
        // PeriodicTableApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_periodicTableApp) _periodicTableApp->load();
    } else if (id == 12) {
        // BridgeDesignerApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_bridgeDesignerApp) _bridgeDesignerApp->load();
    } else if (id == 13) {
        // CircuitCoreApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_circuitCoreApp) _circuitCoreApp->load();
    } else if (id == 14) {
        // Fluid2DApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_fluid2DApp) _fluid2DApp->load();
    } else if (id == 15) {
        // ParticleLabApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_particleLabApp) _particleLabApp->load();
    } else if (id == 16) {
        // NeuralLabApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_neuralLabApp) _neuralLabApp->load();
    } else if (id == 17) {
        // OpticsLabApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_opticsLabApp) _opticsLabApp->load();
    } else if (id == 18) {
        // NeoLanguageApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_neoLangApp) _neoLangApp->load();
    } else if (id == 19) {
        // FractalApp es LVGL-native
        g_lvglActive = true;
        switchApp(id);
        if (_fractalApp) _fractalApp->load();
#if defined(NUMOS_MATH_VISUAL_APP_ENABLED)
    } else if (id == 20) {
        // Math renderer visual verification is LVGL-native and debug-only.
        g_lvglActive = true;
        switchApp(id);
        if (_mathVisualApp) _mathVisualApp->load();
#endif
    } else {
        g_lvglActive = false;   // Pausa LVGL: la app escribe directo al TFT
        switchApp(id);           // Actualiza _mode y fuerza _redraw
    }

#if NUMOS_PRODUCTION_DEMO_PROFILE
    bool active = false;
    switch (id) {
        case 0: active = _calcApp && _calcApp->isActive(); break;
        case 1: active = _grapherApp && _grapherApp->isActive(); break;
        case 2: active = _equationsApp && _equationsApp->isActive(); break;
        case 3: active = _calculusApp && _calculusApp->isActive(); break;
        case 10: active = _settingsApp && _settingsApp->isActive(); break;
        default: break;
    }
    if (!active) {
        numos::demo::recordFailure(
            numos::demo::FailureCode::AppInitialization);
        Serial.printf("[APP] begin-fail id=%d fallback=launcher\n", id);
        returnToMenu();
    }
#endif
}

// ═════════════════════════════════════════════════
// returnToMenu() — Safe exit protocol (SAFE_HOME_EXIT)
// ═════════════════════════════════════════════════
void SystemApp::returnToMenu() {
    Serial.printf("[RTM] Entering returnToMenu — mode=%d\n", (int)_mode);

    clearTransitionInput();

    // Commit a pending Settings brightness before the launcher is made active.
    // end() repeats this idempotently after the fade as fallback.
    if (_mode == Mode::APP_SETTINGS && _settingsApp) {
        _settingsApp->prepareToLeave();
    }

    // ── Step 1: Switch the active LVGL screen to the menu FIRST.
    //    This starts a 200ms FADE_IN animation. The old app screen
    //    remains in memory — it is still referenced by the animation.
    _mainMenu.load();
    Serial.println("[RTM] Menu screen loaded.");

    // ── Step 2: Record which app needs to be torn down, but do NOT
    //    call end() yet.  The deferred teardown in update() will call
    //    end() after 250ms, once the fade animation has fully completed.
    //    This prevents the use-after-free that caused the freeze.
    _pendingTeardownMode = _mode;     // remember what to destroy
    _teardownStartMs     = millis();

    // ── Step 3: Transition mode to MENU immediately so key routing
    //    and rendering are correct from the very next update() tick.
    _mode        = Mode::MENU;
    _redraw      = false;
    g_lvglActive = true;
#if NUMOS_PRODUCTION_DEMO_PROFILE
    numos::demo::recordAppMode(static_cast<uint8_t>(_mode));
#endif

    Serial.println("[RTM] returnToMenu complete — teardown deferred 250ms.");
}

#if NUMOS_PRODUCTION_DEMO_PROFILE
void SystemApp::demoReturnToLauncher() {
    if (_mode != Mode::MENU) returnToMenu();
}

uint8_t SystemApp::demoRetainedExpressionCount() const {
    return _grapherApp ? _grapherApp->retainedExpressionCount() : 0;
}
#endif

#if NUMOS_BOARD_PROD_WROOM1U_N16R8 && defined(NUMOS_PRODUCTION_BRINGUP)
void SystemApp::returnToLauncherAfterDiagnostic() {
    returnToMenu();
}
#endif

void SystemApp::switchApp(int id) {
    switch (id) {
        case 0:  _mode = Mode::APP_CALCULATION; break;
        case 1:  _mode = Mode::APP_GRAPHER;     break;
        case 2:  _mode = Mode::APP_EQUATIONS;   break;
        case 3:  _mode = Mode::APP_CALCULUS;    break;
        case 4:  _mode = Mode::APP_STATISTICS;  break;
        case 5:  _mode = Mode::APP_PROBABILITY; break;
        case 6:  _mode = Mode::APP_REGRESSION;  break;
        case 7:  _mode = Mode::APP_SEQUENCES;   break;
        case 8:  _mode = Mode::APP_PYTHON;      break;
        case 9:  _mode = Mode::APP_MATRICES;    break;
        case 10: _mode = Mode::APP_SETTINGS;    break;
        case 11: _mode = Mode::APP_PERIODIC_TABLE; break;
        case 12: _mode = Mode::APP_BRIDGE_DESIGNER; break;
        case 13: _mode = Mode::APP_CIRCUIT_CORE; break;
        case 14: _mode = Mode::APP_FLUID_2D;    break;
        case 15: _mode = Mode::APP_PARTICLE_LAB; break;
        case 16: _mode = Mode::APP_NEURAL_LAB; break;
        case 17: _mode = Mode::APP_OPTICS_LAB; break;
        case 18: _mode = Mode::APP_NEO_LANGUAGE; break;
        case 19: _mode = Mode::APP_FRACTAL;    break;
#if defined(NUMOS_MATH_VISUAL_APP_ENABLED)
        case 20: _mode = Mode::APP_MATH_VISUAL; break;
#endif
        default: _mode = Mode::MENU;            break;
    }
#if NUMOS_PRODUCTION_DEMO_PROFILE
    numos::demo::recordAppMode(static_cast<uint8_t>(_mode));
#endif
    _redraw = true;
}


// ═════════════════════════════════════════════════
// renderAppView() — Placeholder screen for unfinished apps
// ═════════════════════════════════════════════════
void SystemApp::renderAppView() {
    TFT_eSPI &tft = _display.tft();

    // White screen
    tft.fillScreen(COLOR_BACKGROUND);

    // Status bar with app name
    String appName = "App";
    for (int i = 0; i < (int)_apps.size(); i++) {
        // Find the matching app to get its name
        if ((_mode == Mode::APP_STATISTICS  && _apps[i].id == 4) ||
            (_mode == Mode::APP_PROBABILITY && _apps[i].id == 5) ||
            (_mode == Mode::APP_MATRICES    && _apps[i].id == 9) ||
            (_mode == Mode::APP_REGRESSION  && _apps[i].id == 6) ||
            (_mode == Mode::APP_SEQUENCES   && _apps[i].id == 7) ||
            (_mode == Mode::APP_SETTINGS    && _apps[i].id == 10)) {
            appName = _apps[i].name;
            break;
        }
    }

    drawStatusBar(appName);

    // Placeholder content
    tft.setTextColor(COLOR_TEXT, COLOR_BACKGROUND);
    tft.setTextSize(2);
    String msg = "App: " + appName;
    int mw = tft.textWidth(msg);
    tft.drawString(msg, (320 - mw) / 2, 90);

    tft.setTextSize(1);
    tft.setTextColor(COLOR_TEXT_LIGHT, COLOR_BACKGROUND);
    String sub = "Coming Soon";
    int sw = tft.textWidth(sub);
    tft.drawString(sub, (320 - sw) / 2, 120);

    // Hint at bottom
    tft.setTextColor(COLOR_PRIMARY, COLOR_BACKGROUND);
    String hint = "Press MODE to go back";
    int hw = tft.textWidth(hint);
    tft.drawString(hint, (320 - hw) / 2, 220);
}

// ═════════════════════════════════════════════════
// handleKeyApp() — Generic handler for placeholder apps
// Pressing MODE returns to MENU
// ═════════════════════════════════════════════════
void SystemApp::handleKeyApp(const KeyEvent &ev) {
    if (ev.code == KeyCode::MODE || ev.code == KeyCode::AC) {
        returnToMenu();
    }
}

// ═════════════════════════════════════════════════
// handleKeySteps()
// ═════════════════════════════════════════════════
void SystemApp::handleKeySteps(const KeyEvent &ev) {
    if (ev.code == KeyCode::AC || ev.code == KeyCode::ENTER || ev.code == KeyCode::MODE) {
        _mode = Mode::APP_CALCULATION;
        _redraw = false;
        g_lvglActive = true;
        if (_calcApp) _calcApp->load();
    } else if (ev.code == KeyCode::DOWN) {
        _stepScroll++;
    } else if (ev.code == KeyCode::UP) {
        if (_stepScroll > 0) _stepScroll--;
    }
}

// ═════════════════════════════════════════════════
// renderSteps()
// ═════════════════════════════════════════════════
void SystemApp::renderSteps() {
    TFT_eSPI &tft = _display.tft();

    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setTextSize(2);
    tft.drawString("Steps", 8, 4);

    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(1);
    int y = 28;
    for (size_t i = (size_t)_stepScroll; i < _stepLogger.size() && y < 220; i++) {
        String line = String(i + 1) + ": " + _stepLogger.get(i).description;
        tft.drawString(line, 5, y);
        y += 14;
    }

    // Scroll hints
    tft.setTextColor(COLOR_TEXT_LIGHT, TFT_BLACK);
    if (_stepScroll > 0)
        tft.drawString("^ UP", 280, 28);
    if ((size_t)_stepScroll + 13 < _stepLogger.size())
        tft.drawString("v DOWN", 270, 228);
}

// ═════════════════════════════════════════════════
// handleKeyGraph()
// ═════════════════════════════════════════════════
void SystemApp::handleKeyGraph(const KeyEvent &ev) {
    if (ev.code == KeyCode::MODE) {
        returnToMenu();
        return;
    }
    if (_grapherApp) {
        // AC at tab level on Expressions tab = return to Home
        if (ev.code == KeyCode::AC && _grapherApp->atTabLevel()
            && _grapherApp->isOnExpressions()) {
            returnToMenu();
            return;
        }
        _grapherApp->handleKey(ev);
    }
}

// ═════════════════════════════════════════════════
// renderGraphMode()
// ═════════════════════════════════════════════════
void SystemApp::renderGraphMode() {
    // GrapherApp 2.0 is LVGL-native — no manual rendering needed
}

// ═════════════════════════════════════════════════
// powerOff() — Apagado con fade-out LVGL + deep sleep
//
// Secuencia:
//   1. Crea un screen negro con opacity 0
//   2. Fade-in del negro (= fade-out visual) en 500 ms
//   3. Apaga backlight vía PWM
//   4. Configura ext0 wakeup en PIN_KEY_R1 (tecla ON, GPIO 2)
//   5. Entra en deep sleep
// ═════════════════════════════════════════════════
void SystemApp::powerOff() {
#if NUMOS_BOARD_PROD_WROOM1U_N16R8
    // Production OFF semantics are deliberately deferred until the physical
    // keypad/wake audit. Restore the matrix idle state and release all logical
    // input before the only currently safe action: a dark display.
    _keypad.setEnabled(false);
    _display.forceBacklightOff();
    Serial.println("[SYSTEM] Production OFF deferred: backlight off; no wake source selected");
    return;
#else
    // ── Deep sleep completamente DESACTIVADO en modo USB/Debug ──
    // Mientras el cable USB esté conectado, el sistema debe permanecer 100% operativo.
    // Para reactivar: descomentar el bloque de abajo.
    Serial.println("[SYSTEM] powerOff() called — IGNORED (USB mode active)");
    return;

    /*  // === DEEP SLEEP ORIGINAL (desactivado) ===

    // Asegurar que LVGL está activo para renderizar el fade
    g_lvglActive = true;

    // ── Screen negro para fade-out ──
    lv_obj_t* scrOff = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scrOff, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scrOff, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scrOff, LV_OBJ_FLAG_SCROLLABLE);

    // Label "Apagando..." sutil, centrado
    lv_obj_t* lblBye = lv_label_create(scrOff);
    lv_label_set_text(lblBye, LV_SYMBOL_POWER " Apagando...");
    lv_obj_set_style_text_font(lblBye, &stix_math_18, 0);
    lv_obj_set_style_text_color(lblBye, lv_color_make(0x80, 0x80, 0x80), 0);
    lv_obj_set_style_text_align(lblBye, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(lblBye, LV_ALIGN_CENTER, 0, 0);

    // Transición: fade desde pantalla actual → negro en 500 ms
    lv_screen_load_anim(scrOff, LV_SCREEN_LOAD_ANIM_FADE_IN, 500, 0, true);

    // Bombear LVGL hasta que el fade complete (500 ms + margen)
    uint32_t t0 = millis();
    while (millis() - t0 < 650) {
        lv_timer_handler();
        delay(5);
    }

    // ── Apagar backlight via PWM ──
    analogWrite(PIN_TFT_BL, 0);

    Serial.println("[SYSTEM] Deep sleep...");
    Serial.flush();

    // ── Configurar wakeup ──
    // PIN_KEY_R1 = GPIO 2 (fila de la tecla ON = R1C0).
    // La fila tiene INPUT_PULLUP, al presionar ON la columna C0 tira a LOW.
    // ext0 despierta al detectar nivel bajo.
    esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_KEY_R1, 0);

    // ── Entrar en deep sleep ──
    esp_deep_sleep_start();

    // No se ejecuta nada después de aquí
    */   // === FIN DEEP SLEEP ORIGINAL ===
#endif
}

