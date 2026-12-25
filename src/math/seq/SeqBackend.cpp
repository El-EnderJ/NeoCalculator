// SPDX-License-Identifier: GPL-3.0-or-later
#include "SeqBackend.h"

#include <cstdlib>

#include "../AngleModeRuntime.h"
#include "../CalculationEngine.h"
#include "../VariableManager.h"
#include "../giac/GiacEngine.h"
#include "../giac/GiacTimeLimit.h"

extern bool setting_complex_enabled;

namespace numos::seq {

namespace {
// "2*i", "i*sqrt(3)": the i that is not part of a name such as sin.
bool imaginary(const std::string& t) {
    auto letter = [&](size_t k) { return k < t.size() && ((t[k] >= 'a' && t[k] <= 'z') || (t[k] >= 'A' && t[k] <= 'Z')); };
    for (size_t k = 0; k < t.size(); ++k) if (t[k] == 'i' && !letter(k + 1) && !(k && letter(k - 1))) return true;
    return false;
}
}  // namespace

bool CalculationBackend::inDegrees() { return angleModeIsDeg(); }
bool CalculationBackend::complexOn() { return setting_complex_enabled; }

bool CalculationBackend::variable(char name, Value& out) {
    // x, y and z are free symbols in Calculation: they have no value to use.
    if (!((name >= 'A' && name <= 'F') || name == vpam::VAR_ANS || name == vpam::VAR_PREANS)) return false;
    auto row = vpam::makeRow();
    static_cast<vpam::NodeRow*>(row.get())->appendChild(vpam::makeVariable(name));
    return evaluate(row.get(), out);
}

bool CalculationBackend::evaluate(const vpam::MathNode* root, Value& out) {
    ++calls;
    CalculationEvaluation r;
    bool late = false;
    {
        const GiacTimeLimit time(limit);
        try { r = CalculationEngine::instance().evaluate(root); } catch (const GiacTimeLimit::Expired&) {}
        late = time.expired();
    }
    if (late) {
        // WHY: Giac does not restore its modes (complex, approximate) when an
        // exception leaves it. Grapher compiles its handles again after a reset.
        GiacEngine::instance().reset();
        out = Value::undefined(Why::TooMuchWork);
        return false;
    }
    if (!r.ok()) {
        // The reasons of GiacIntegers (docs/CALC_INTEGERS_01.md).
        const std::string& d = r.diagnostic;
        out = Value::undefined(d == "integer: too large" || d == "integer: large numbers" ? Why::TooLarge
                               : d == "integer: integers only" ? Why::NotInteger
                               : d == "integer: negative argument" || r.status == MathEngineStatus::Undefined ? Why::Domain : Why::Engine);
        return false;
    }
    Rational q;
    if (Rational::parse(r.exactText, q)) { out = Value::exact(q); return true; }
    if (r.exactValValid && !r.exactVal.approximate && r.exactVal.inner == 1 && !r.exactVal.piMul && !r.exactVal.eMul && r.exactVal.outer == 1) {
        out = Value::exact(Rational(r.exactVal.num, r.exactVal.den));
        return true;
    }
    for (const std::string* text : {&r.approximateText, &r.exactText}) {
        char* end = nullptr;
        const double v = std::strtod(text->c_str(), &end);
        if (!text->empty() && end && !*end && ((*text)[0] == '-' || ((*text)[0] >= '0' && (*text)[0] <= '9') || (*text)[0] == '.')) {
            out = Value::approx(v);
            return out.defined();
        }
    }
    if (r.exactValValid) { out = Value::approx(r.exactVal.toDouble()); return out.defined(); }
    const std::string& t = r.exactText;
    const bool noValue = t.find("undef") != std::string::npos || t.find("infinity") != std::string::npos || t == "nan";
    out = Value::undefined(noValue ? Why::Domain : imaginary(r.approximateText) || imaginary(t) ? Why::NotReal : Why::Engine);
    return false;
}

}  // namespace numos::seq
