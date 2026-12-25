// SPDX-License-Identifier: GPL-3.0-or-later
// EngineMessages.h — what the user reads for the problems that the engine can
// name: the integer rules and the size limits (giac/GiacIntegers.h). The same
// words in every application.
#pragma once

#include <string>

namespace numos {

// nullptr when the diagnostic does not name one of them.
inline const char* engineMessage(const std::string& diagnostic, bool spanish) {
    static constexpr const char* KNOWN[][3] = {
        {"integer: too large", "Result too large", "Resultado demasiado grande"},
        {"integer: too small", "Result too small", "Resultado demasiado pequeño"},
        {"integer: large numbers", "Numbers too large", "Números demasiado grandes"},
        {"integer: negative argument", "Not defined for negative numbers", "No definido para números negativos"},
        {"integer: factorial of a negative integer", "Not defined for negative numbers", "No definido para números negativos"},
        {"integer: integers only", "Integers only", "Solo números enteros"},
        {"undefined: division by zero", "Not defined: division by zero", "No definido: división por cero"},
        {"undefined: logarithm of zero", "Not defined: logarithm of zero", "No definido: logaritmo de cero"},
        {"undefined: tangent", "Not defined: tan has no value here", "No definido: tan no tiene valor aquí"},
        {"undefined: no real value", "Not defined: no value here", "No definido: no tiene valor aquí"}};
    for (const auto& k : KNOWN)
        if (diagnostic.find(k[0]) != std::string::npos) return k[spanish ? 2 : 1];
    return nullptr;
}

}  // namespace numos
