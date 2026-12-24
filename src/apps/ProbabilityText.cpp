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

// ProbabilityText.cpp — see ProbabilityText.h. Kinds follow stats::ProbKind.

#include "ProbabilityText.h"
#include "StatisticsUi.h"

namespace numos::probui {

namespace {
struct Text { const char* en; const char* es; };

const Text TEXTS[S_COUNT] = {
    {"Discrete", "Discretas"},
    {"Continuous", "Continuas"},
    {"Calculate", "Calcular"},
    {"Inverse", "Inversa"},
    {"Table", "Tabla"},
    {"Details", "Detalles"},
    {"↑↓←→ Choose   EXE Open   BACK Home", "↑↓←→ Elegir   EXE Abrir   BACK Inicio"},
    {"0–9 Type   ↑↓ Field   EXE Next   BACK Distributions", "0–9 Escribir   ↑↓ Campo   EXE Seguir   BACK Lista"},
    {"0–9 Type   ↑↓ Field   EXE Calculate   BACK Distributions", "0–9 Escribir   ↑↓ Campo   EXE Calcular   BACK Lista"},
    {"EXE Accept   DEL Erase   AC Clear   BACK Stop typing", "EXE Aceptar   DEL Borrar   AC Vaciar   BACK Terminar"},
    {"←→ Switch tab   ↓ Enter   BACK Calculate", "←→ Cambiar   ↓ Entrar   BACK Calcular"},
    {"←→ Question   ↓ Bound   0–9 Type   ↑ Tabs   TOOLS Menu", "←→ Pregunta   ↓ Límite   0–9 Escribir   TOOLS Menú"},
    {"←→ Move   0–9 Type   ↑ Question   TOOLS Menu", "←→ Mover   0–9 Escribir   ↑ Pregunta   TOOLS Menú"},
    {"←→ Move   0–9 Type   EXE Other bound   TOOLS Menu", "←→ Mover   0–9 Escribir   EXE Otro límite   TOOLS Menú"},
    {"←→ Tail   ↓ Probability   0–9 Type   TOOLS Menu", "←→ Cola   ↓ Probabilidad   0–9 Escribir   TOOLS Menú"},
    {"←→ Move   0–9 Type   ↑ Tail   TOOLS Menu", "←→ Mover   0–9 Escribir   ↑ Cola   TOOLS Menú"},
    {"↑↓ Row   ←→ Page   0–9 Go to a value   TOOLS Menu", "↑↓ Fila   ←→ Página   0–9 Ir a un valor   TOOLS Menú"},
    {"↑↓ Numbers / Formula   TOOLS Menu   BACK Calculate", "↑↓ Datos / Fórmula   TOOLS Menú   BACK Calcular"},
    {"↑↓ Choose   EXE Open   BACK Close", "↑↓ Elegir   EXE Abrir   BACK Cerrar"},
    {"0–9 Type   ↑↓ Field   ←→ Question   TOOLS Use it", "0–9 Escribir   ↑↓ Campo   ←→ Pregunta   TOOLS Usar"},
    {"0–9 Type   ↑↓ Field   EXE Next   TOOLS Use it", "0–9 Escribir   ↑↓ Campo   EXE Seguir   TOOLS Usar"},
    {"←→ Method   ↓ Question   BACK Return", "←→ Método   ↓ Pregunta   BACK Volver"},
    {"←→ Question   ↓ Bound   0–9 Type   BACK Return", "←→ Pregunta   ↓ Límite   0–9 Escribir   BACK Volver"},
    {"←→ Question   ↑ Method   ↓ Bound   BACK Return", "←→ Pregunta   ↑ Método   ↓ Límite   BACK Volver"},
    {"←→ Move   0–9 Type   ↑ Question   BACK Return", "←→ Mover   0–9 Escribir   ↑ Pregunta   BACK Volver"},
    {"←→ Move   0–9 Type   EXE Other bound   BACK Return", "←→ Mover   0–9 Escribir   EXE Otro límite   BACK Volver"},
    {"↑↓ Choose   EXE Store   BACK Cancel", "↑↓ Elegir   EXE Guardar   BACK Cancelar"},
    {"↑↓ Choose   ←→ a or b   EXE Store   BACK Cancel", "↑↓ Elegir   ←→ a o b   EXE Guardar   BACK Cancelar"},
    {"Type a value", "Escribe un valor"},
    {"The expression is not finished", "La expresión está sin terminar"},
    {"Not defined (such as a division by 0)", "No está definido (como dividir entre 0)"},
    {"It must be a whole number", "Debe ser un número entero"},
    {"It must be from %s to %s", "Debe estar entre %s y %s"},
    {"It must be greater than 0", "Debe ser mayor que 0"},
    {"With p = 0 the success never comes", "Con p = 0 el éxito no llega nunca"},
    {"K cannot be greater than N", "K no puede ser mayor que N"},
    {"n cannot be greater than N", "n no puede ser mayor que N"},
    {"b must be greater than a", "b debe ser mayor que a"},
    {"Too small next to the other value", "Demasiado pequeño frente al otro valor"},
    {"Too far from 1 to compute with", "Demasiado lejos de 1 para calcular"},
    {"Probability", "Probabilidad"},
    {"Value", "Valor"},
    {"same as %s", "igual que %s"},
    {"A single exact value has probability 0.", "Un único valor exacto tiene probabilidad 0."},
    {"f(%s) = %s   density, not a probability", "f(%s) = %s   densidad, no una probabilidad"},
    {"The first bound is above the second: nothing in between", "El primer límite supera al segundo: no hay nada en medio"},
    {"Finish typing the bound", "Termina de escribir el límite"},
    {"The first to reach %s", "El primero que llega a %s"},
    {"The first not above %s", "El primero que no pasa de %s"},
    {", and the closest", ", y el más cercano"},
    {";  k = %s is closer", ";  k = %s queda más cerca"},
    {"At most %s is left on each side", "Queda como mucho %s a cada lado"},
    {"No finite value: X has no limit on that side", "Ningún valor finito: X no tiene límite por ese lado"},
    {"%s in each tail", "%s en cada cola"},
    {"At most %s in each tail", "Como mucho %s en cada cola"},
    {"On the side marked — no value is that rare", "En el lado con — ningún valor es tan raro"},
    {"Center and spread", "Centro y dispersión"},
    {"Values", "Valores"},
    {"Mean", "Media"},
    {"Variance", "Varianza"},
    {"Standard deviation", "Desviación típica"},
    {"X can be", "X puede ser"},
    {"z of %s", "z de %s"},
    {"undefined: it needs %s", "no definida: necesita %s"},
    {"In general", "En general"},
    {"With these values", "Con estos valores"},
    {"…", "…"},
    {"density", "densidad"},
    {"Options", "Opciones"},
    {"%s  ·  parameters", "%s  ·  parámetros"},
    {"Parameters", "Parámetros"},
    {"Distributions", "Distribuciones"},
    {"Find %s", "Hallar %s"},
    {" or ", " o "},
    {"Approximations", "Aproximaciones"},
    {"Binomial approximation", "Aproximación binomial"},
    {"Add two variables: aX + bY", "Sumar dos variables: aX + bY"},
    {"Store the result", "Guardar el resultado"},
    {"Use %s", "Usar %s"},
    {"Store %s in", "Guardar %s en"},
    {"Stored:   %s → %s", "Guardado:   %s → %s"},
    {"bound", "límite"},
    {"probability", "probabilidad"},
    {"successes wanted", "éxitos buscados"},
    {"with probability", "con probabilidad"},
    {"The probability must be strictly between 0 and 1", "La probabilidad debe ir entre 0 y 1, sin incluirlos"},
    {"That probability needs x below the mean", "Esa probabilidad pide un x menor que la media"},
    {"That probability needs x above the mean", "Esa probabilidad pide un x mayor que la media"},
    {"At x = μ the probability is 0.5 for every σ", "En x = μ la probabilidad es 0.5 con cualquier σ"},
    {"A probability of 0.5 needs x = μ", "Una probabilidad de 0.5 exige x = μ"},
    {"With p = 0 no number of trials is enough", "Con p = 0 ningún número de ensayos basta"},
    {"A probability of exactly 1 is never reached", "Nunca se llega a una probabilidad de 1 exacto"},
    {"More than 1000000 trials would be needed", "Harían falta más de 1000000 de ensayos"},
    {"k must be a whole number, at least 1", "k debe ser un número entero, al menos 1"},
    {"The probability must be above 0 and at most 1", "La probabilidad debe ser mayor que 0 y hasta 1"},
    {"The solution is beyond the values accepted here", "La solución se sale de los valores admitidos"},
    {"n = %s gives %s;   n = %s gives %s", "n = %s da %s;   n = %s da %s"},
    {"No direct formula: found numerically", "Sin fórmula directa: hallado numéricamente"},
    {"Exact", "Exacta"},
    {"np = %s,  n(1 − p) = %s:  both at least 5, reliable", "np = %s,  n(1 − p) = %s:  ambos al menos 5, fiable"},
    {"np = %s,  n(1 − p) = %s:  below 5, not reliable", "np = %s,  n(1 − p) = %s:  menos de 5, no es fiable"},
    {"n at least 20 and p at most 0.05:  reliable", "n de al menos 20 y p de hasta 0.05:  fiable"},
    {"It needs n of at least 20 and p up to 0.05:  not reliable", "Pide n de al menos 20 y p de hasta 0.05:  no es fiable"},
    {"The sample is %s of the population:  up to 5 %%, reliable", "Se extrae el %s de la población:  hasta el 5 %%, fiable"},
    {"The sample is %s of the population:  over 5 %%, not reliable", "Se extrae el %s de la población:  más del 5 %%, no es fiable"},
    {"Without the correction a single value has probability 0", "Sin la corrección, un único valor tiene probabilidad 0"},
    {"With p = 0 or p = 1 there is no normal curve", "Con p = 0 o p = 1 no hay curva normal"},
    {"It does not exist with these parameters", "No existe con estos parámetros"},
    {"X and Y independent", "X e Y independientes"},
    {"times %s", "veces %s"},
    {"%s of Y", "%s de Y"},
    {"With the same p the trials are added", "Con el mismo p se suman los ensayos"},
    {"The means are added", "Se suman las medias"},
    {"Here only X + Y has a known distribution", "Aquí solo X + Y tiene una distribución conocida"},
    {"With another p the sum is not binomial", "Con otro p la suma no es binomial"},
    {"a and b are both 0: nothing is left", "a y b son 0: no queda nada"},
    {"Events", "Sucesos"},
    {"tree, Bayes, counting", "árbol, Bayes, conteo"},
    {"Tree", "Árbol"},
    {"Bayes", "Bayes"},
    {"Counting", "Conteo"},
    {"←→ Question   ↓ Data   0–9 Type   ↑ Tabs   TOOLS Menu", "←→ Pregunta   ↓ Datos   ↑ Pestañas   TOOLS Menú"},
    {"0–9 Type   ↑↓ Field   EXE Next   TOOLS Menu", "0–9 Escribir   ↑↓ Campo   EXE Seguir   TOOLS Menú"},
    {"←→ Other fact   0–9 Type   ↑↓ Field   TOOLS Menu", "←→ Otro dato   0–9 Escribir   ↑↓ Campo   TOOLS Menú"},
    {"0–9 Type   ↑↓←→ Move   EXE Next   TOOLS Branches", "0–9 Escribir   ↑↓←→ Mover   EXE Seguir   TOOLS Ramas"},
    {"←→ Question   ↑ Tabs   TOOLS Menu   BACK Events", "←→ Pregunta   ↑ Pestañas   TOOLS Menú   BACK Sucesos"},
    {"0–9 Type   ↑↓ Move   EXE Next   STO Store", "0–9 Escribir   ↑↓ Mover   EXE Seguir   STO Guardar"},
    {"↑↓ Choose   0–9 Type n   STO Store   BACK Events", "↑↓ Elegir   0–9 Escribir n   STO Guardar   BACK Sucesos"},
    {"←→ Switch tab   ↓ Enter   BACK Events", "←→ Cambiar   ↓ Entrar   BACK Sucesos"},
    {"BACK Return", "BACK Volver"},
    {"What you know", "Lo que sabes"},
    {"independent", "independientes"},
    {"exclusive", "incompatibles"},
    {"Independent", "Independientes"},
    {"Not independent", "No independientes"},
    {"Mutually exclusive", "Incompatibles"},
    {"With these P(A) and P(B) it must be from %s to %s", "Con esas P(A) y P(B) debe ir de %s a %s"},
    {"Not defined: its condition has probability 0", "No definida: su condición tiene probabilidad 0"},
    {"P(A) + P(B) is above 1: they must overlap", "P(A) + P(B) pasa de 1: tienen que solaparse"},
    {"The branches add up to more than 1", "Las ramas suman más de 1"},
    {"The tree has a value to correct", "El árbol tiene un valor por corregir"},
    {"branch", "rama"},
    {"then", "después"},
    {"both", "las dos"},
    {"total", "total"},
    {"%d branches", "%d ramas"},
    {"If B has happened, which branch was it?", "Si ha ocurrido B, ¿de qué rama viene?"},
    {"If B has not happened, which branch was it?", "Si no ha ocurrido B, ¿de qué rama viene?"},
    {"before", "antes"},
    {"after", "después"},
    {"All the probabilities", "Todas las probabilidades"},
    {"Use %d branches", "Usar %d ramas"},
    {"exactly one", "solo uno"},
    {"P(exactly one)", "P(solo uno)"},
    {"Independence", "Independencia"},
    {"elements to choose from", "elementos disponibles"},
    {"elements chosen", "elementos elegidos"},
    {"There are not that many elements", "No hay tantos elementos"},
    {"Combinations  nCr", "Combinaciones  nCr"},
    {"Permutations  nPr", "Variaciones  nPr"},
    {"Combinations with repetition", "Combinaciones con repetición"},
    {"Permutations with repetition", "Variaciones con repetición"},
    {"Factorial  n!", "Permutaciones  n!"},
    {"The order does not matter; nothing repeats", "No importa el orden; no se repiten"},
    {"The order matters; nothing repeats", "Importa el orden; no se repiten"},
    {"The order does not matter; they can repeat", "No importa el orden; se pueden repetir"},
    {"The order matters; they can repeat", "Importa el orden; se pueden repetir"},
    {"Ways to put the n elements in a row", "Formas de poner en fila los n elementos"},
};

const Text NAMES[11] = {
    {"Binomial", "Binomial"}, {"Geometric", "Geométrica"}, {"Hypergeometric", "Hipergeométrica"}, {"Poisson", "Poisson"},
    {"Negative binomial", "Binomial negativa"}, {"Uniform", "Uniforme"}, {"Exponential", "Exponencial"}, {"Normal", "Normal"},
    {"Student t", "t de Student"}, {"Chi-squared", "Ji cuadrado"}, {"Fisher F", "F de Fisher"}};

const Text P_SUCCESS = {"probability of success", "probabilidad de éxito"};
const Text DF = {"degrees of freedom", "grados de libertad"};
const Text MEANINGS[11][3] = {
    {{"number of trials", "número de ensayos"}, P_SUCCESS, {}},
    {P_SUCCESS, {}, {}},
    {{"population size", "tamaño de la población"}, {"successes in it", "éxitos en ella"}, {"number drawn", "número de extraídos"}},
    {{"mean number of events", "media de sucesos"}, {}, {}},
    {{"successes needed", "éxitos necesarios"}, P_SUCCESS, {}},
    {{"lower end", "extremo inferior"}, {"upper end", "extremo superior"}, {}},
    {{"rate (events per unit)", "sucesos por unidad"}, {}, {}},
    {{"mean", "media"}, {"standard deviation", "desviación típica"}, {}},
    {DF, {}, {}},
    {DF, {}, {}},
    {{"numerator df", "gl del numerador"}, {"denominator df", "gl del denominador"}, {}}};

const Text CONVENTIONS[11] = {
    {"X is the number of successes in n independent trials.", "X es el número de éxitos en n ensayos independientes."},
    {"X is the trial of the first success: X ≥ 1.", "X es el ensayo del primer éxito: X ≥ 1."},
    {"X is the number of successes among the n drawn without replacement.",
     "X es el número de éxitos entre los n extraídos sin reposición."},
    {"X is the number of events; λ is its mean.", "X es el número de sucesos; λ es su media."},
    {"X is the trial of the r-th success: X ≥ r.", "X es el ensayo del éxito número r: X ≥ r."},
    {"Every value from a to b is equally likely.", "Todos los valores de a hasta b son igual de probables."},
    {"λ is the rate, not the mean: the mean is 1/λ.", "λ es la tasa, no la media: la media es 1/λ."},
    {"σ is the standard deviation, not the variance.", "σ es la desviación típica, no la varianza."},
    {"Symmetric about 0; close to N(0, 1) for a large ν.", "Simétrica respecto a 0; parecida a N(0, 1) si ν es grande."},
    {"The sum of ν squared N(0, 1) values; X is never negative.", "Suma de ν valores N(0, 1) al cuadrado; X nunca es negativa."},
    {"A ratio of two variances; X is never negative.", "Cociente de dos varianzas; X nunca es negativa."}};

const char* pick(const Text& t) { return numos::statsui::spanish() ? t.es : t.en; }
}  // namespace

const char* tr(Str s) { return pick(TEXTS[s]); }
const char* lawName(int kind) { return pick(NAMES[kind]); }
const char* paramMeaning(int kind, int index) { return pick(MEANINGS[kind][index]); }
const char* lawConvention(int kind) { return pick(CONVENTIONS[kind]); }

const char* const PARAM_SYMBOL[11][3] = {{"n", "p", ""}, {"p", "", ""}, {"N", "K", "n"}, {"λ", "", ""}, {"r", "p", ""},
                                         {"a", "b", ""}, {"λ", "", ""}, {"μ", "σ", ""}, {"ν", "", ""}, {"ν", "", ""},
                                         {"d₁", "d₂", ""}};
const char* const LAW_NOTATION[11] = {"B(n, p)", "G(p)", "H(N, K, n)", "Po(λ)", "NB(r, p)", "U(a, b)", "Exp(λ)", "N(μ, σ)",
                                      "t(ν)", "χ²(ν)", "F(d₁, d₂)"};
const char* const LAW_PREFIX[11] = {"B", "G", "H", "Po", "NB", "U", "Exp", "N", "t", "χ²", "F"};

}  // namespace numos::probui
