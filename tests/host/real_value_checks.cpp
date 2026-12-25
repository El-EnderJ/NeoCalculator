// SPDX-License-Identifier: GPL-3.0-or-later
// Calculation with real numbers: 1/0, tan(90°) and ln(0) have no value, and the
// diagnostic says why. Limits, improper integrals and an infinity that the user
// wrote stay as they were.
#include <cstdio>
#include <string>

#include "math/AngleModeRuntime.h"
#include "math/EngineMessages.h"
#include "math/giac/GiacEngine.h"

using namespace numos;

struct Case { const char* text; bool degrees; const char* expected; };    // a diagnostic, or the exact text
static const Case CASES[] = {
    {"1/0", false, "undefined: division by zero"},
    {"-1/0", false, "undefined: division by zero"},
    {"0/0", false, "undefined: division by zero"},
    {"(1)/((0))", false, "undefined: division by zero"},
    {"1/(1/0)", false, "undefined: division by zero"},
    {"2/(1/0)+7", false, "undefined: division by zero"},
    {"0^(-1)", false, "undefined: division by zero"},
    {"5/(3-3)", false, "undefined: division by zero"},
    {"1/0.0", false, "undefined: division by zero"},
    {"1/(sin(pi/3)-sqrt(3)/2)", false, "undefined: division by zero"},
    {"1/((1+sqrt(2))^2-3-2*sqrt(2))", false, "undefined: division by zero"},
    {"cos(1/(2-2))", false, "undefined: division by zero"},
    {"tan(90)", true, "undefined: tangent"},
    {"tan(-90)", true, "undefined: tangent"},
    {"tan(270)", true, "undefined: tangent"},
    {"9/tan(90)", true, "undefined: tangent"},
    {"tan(pi/2)", false, "undefined: tangent"},
    {"ln(0)", false, "undefined: logarithm of zero"},
    {"ln(1-1)", false, "undefined: logarithm of zero"},
    {"log10(0)", false, "undefined: logarithm of zero"},
    {"ln(0)/ln(2)", false, "undefined: logarithm of zero"},
    {"51/ln(0)", false, "undefined: logarithm of zero"},
    {"2^(-ln(0))", false, "undefined: logarithm of zero"},
    {"atanh(1)", false, "undefined: no real value"},
    // Too large for a double, which is not the same.
    {"10.0^400", false, "integer: too large"},
    {"exp(1000.0)", false, "integer: too large"},
    // They have a value.
    {"1/3", false, "1/3"},
    {"0/5", false, "0"},
    {"0^0", false, "undefined"},
    {"tan(45)", true, "1"},
    {"tan(89)", true, nullptr},
    {"ln(1)", false, "0"},
    {"ln(-1)", false, "i*pi"},
    {"1/(1+1e-300)", false, "1.0"},
    {"1/1e-300", false, nullptr},
    {"1/(1-0.9999999)", false, nullptr},
    {"2^(-3)", false, "1/8"},
    {"1/x", false, "1/x"},
    // Limits, improper integrals, a written infinity.
    {"limit(1/x,x,0,1)", false, "+infinity"},
    {"limit(1/x,x,0,-1)", false, "-infinity"},
    {"limit(ln(x),x,0,1)", false, "-infinity"},
    {"limit(x^2,x,infinity)", false, "+infinity"},
    {"integrate(1/x,x,1,infinity)", false, "+infinity"},
    {"integrate(1/x,x,0,1)", false, "+infinity"},
    {"-integrate(1/x,x,0,1)", false, "-infinity"},
    {"integrate(1/x^2,x,1,infinity)", false, "1"},
    {"infinity", false, "+infinity"},
    {"-infinity", false, "-infinity"},
    {"(-infinity)^2", false, "+infinity"},
    {"1/infinity", false, "0"},
    {"[-infinity,infinity]", false, "[-infinity, +infinity]"},
    {"sum(1/k,k,1,infinity)", false, "+infinity"},
};

int main() {
    int bad = 0;
    auto& engine = GiacEngine::instance();
    for (const Case& c : CASES) {
        setAngleMode(c.degrees ? vpam::AngleMode::DEG : vpam::AngleMode::RAD);
        const auto r = engine.evaluateStructured(c.text, true, GiacEngine::EvaluationAngle::Current, true).base;
        const bool undefined = c.expected && std::string(c.expected).rfind("undefined: ", 0) == 0;
        const bool ok = !c.expected ? r.ok() && r.exactText.find("inf") == std::string::npos
            : undefined || std::string(c.expected).rfind("integer: ", 0) == 0
                ? r.status == (undefined ? MathEngineStatus::Undefined : MathEngineStatus::EvaluationError) && r.diagnostic == c.expected && engineMessage(r.diagnostic, true)
            : std::string(c.expected) == "undefined" ? r.status == MathEngineStatus::Undefined && r.diagnostic.empty()
                        : r.ok() && r.exactText == c.expected;
        bad += !ok;
        std::printf("%s %-36s -> %s | %s\n", ok ? "PASS" : "FAIL", c.text, r.exactText.c_str(), r.diagnostic.c_str());
        // Without the rule, as the other applications ask.
        if (undefined && std::string(c.text) == "1/0") bad += !engine.evaluateStructured(c.text, true).base.ok();
    }
    std::printf("%d bad\n", bad);
    return bad != 0;
}
