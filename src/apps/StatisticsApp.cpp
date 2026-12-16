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

// StatisticsApp.cpp — see StatisticsApp.h and docs/specs/NUMOS_STATISTICS_REVAMP_01.md.

#include "StatisticsApp.h"
#include "StatisticsUi.h"
#include "../ui/TutorFonts.h"
#include "../fonts/StixMathFont.h"
#include "../data/ListStore.h"
#include "../data/ListStoreFile.h"
#include "../i18n/Locale.h"
#include "../math/AngleModeRuntime.h"
#include "../input/generated/ProductionKeypadMap.generated.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <vector>

using numos::data::ListKind;
using numos::data::ListStore;
namespace st = numos::stats;
using namespace numos::statsui;

namespace {


// ════════════════════════════════════════════════════════════════════════════
// Strings (English, Spanish). One row per text; '%d' / '%s' where noted.
// ════════════════════════════════════════════════════════════════════════════

enum Str : int {
    S_TITLE, S_TAB_DATA, S_TAB_STATS,
    S_HINT_DATA, S_HINT_TYPING, S_HINT_TABS, S_HINT_STATS, S_HINT_MENU, S_HINT_CONFIRM, S_HINT_DATASET,
    S_MENU_TITLE, S_MENU_EXCLUDE, S_MENU_INCLUDE, S_MENU_INSERT, S_MENU_DELETE, S_MENU_CLEAR_LIST, S_MENU_CLEAR_ALL,
    S_CONFIRM_TITLE, S_CONFIRM_BODY, S_CONFIRM_KEEP,
    S_DATASET_TITLE, S_DATASET_VALUES, S_DATASET_FREQ, S_NONE,
    S_COUNT_ONE, S_COUNT_MANY, S_EXCLUDED_ONE, S_EXCLUDED_MANY, S_EXCLUDED_TAG, S_FREQ_TAG,
    S_MEAN, S_MEDIAN, S_MODE, S_TRIMMED, S_SD, S_SIGMA, S_VAR, S_VARPOP, S_SE,
    S_MIN, S_Q1, S_Q3, S_MAX, S_IQR, S_RANGE, S_SUM, S_SUMSQ, S_SKEW, S_KURT,
    S_NO_MODE, S_SKIPPED_ONE, S_SKIPPED_MANY, S_LEFT_OUT_ONE, S_LEFT_OUT_MANY, S_EMPTY, S_BAD_FREQ,
    S_GROUP_CENTRE, S_GROUP_SPREAD, S_GROUP_POSITION, S_GROUP_SHAPE,
    S_HINT_HEADER, S_HINT_TEXT, S_HINT_RENAME, S_HINT_FORMULA,
    S_MENU_LIST_OPTIONS, S_LIST_MENU_TITLE, S_MENU_RENAME, S_MENU_FORMULA, S_MENU_SORT_UP, S_MENU_SORT_DOWN,
    S_MENU_MAKE_TEXT, S_MENU_MAKE_NUMBERS,
    S_RENAME_TITLE, S_RENAME_RULE, S_ERR_NAME_EMPTY, S_ERR_NAME_TAKEN,
    S_FORMULA_TITLE, S_FORMULA_LISTS, S_FORMULA_EXAMPLE, S_FORMULA_ONCE,
    S_ERR_FORMULA_EMPTY, S_ERR_FORMULA_SYNTAX, S_ERR_FORMULA_PARENS, S_ERR_FORMULA_NOLIST, S_ERR_FORMULA_LONG,
    S_ERR_FORMULA_UNKNOWN, S_ERR_FORMULA_TEXT,
    S_NOTE_FILLED, S_NOTE_UNDEFINED_ONE, S_NOTE_UNDEFINED_MANY, S_NOTE_NUMBERS_ONLY, S_NOTE_LABELS_FULL,
    S_KIND_NUMBERS, S_KIND_TEXT, S_LABELS_ONE, S_LABELS_MANY, S_GROUP_COUNTS,
    S_HINT_STATS_GROUP, S_HINT_STATS_FIXED, S_HINT_DATASET_NUMBER,
    S_FIELD_MODE, S_MODE_VALUES, S_MODE_CLASSES, S_MODE_SUMMARY, S_FIELD_GROUPS, S_FIELD_FROM, S_FIELD_TO,
    S_FIELD_MEAN, S_FIELD_SD, S_FIELD_N,
    S_EXPLAIN_VALUES, S_EXPLAIN_CLASSES, S_EXPLAIN_SUMMARY, S_NOTE_CLASSES, S_NOTE_SUMMARY, S_MODAL_CLASS,
    S_BAD_CLASS, S_OVERLAP, S_NEED_LISTS, S_NEED_GIVEN, S_ALL_GROUPS, S_GROUP_TAG, S_GROUP_SUMS,
    S_TAB_GRAPH, S_GRAPH_HIST, S_GRAPH_BOX, S_GRAPH_DOT, S_GRAPH_BAR,
    S_DESC_HIST, S_DESC_BOX, S_DESC_DOT, S_DESC_BAR, S_NEEDS_NUMBERS, S_NEEDS_TEXT, S_NEEDS_VALUES,
    S_GRAPH_TYPES_TITLE, S_GRAPH_OPTIONS_TITLE, S_OPT_WIDTH, S_OPT_START, S_OPT_HEIGHTS, S_OPT_COUNT, S_OPT_PERCENT,
    S_OPT_POLYGON, S_OPT_OUTLIERS, S_OPT_RULE, S_OPT_MINMAX, S_OPT_ON, S_OPT_OFF, S_OPT_AUTO, S_OPT_DATASET,
    S_OPT_NONE_HERE, S_HINT_GRAPH, S_HINT_GRAPH_TRACE, S_HINT_GRAPH_TYPES, S_HINT_OPTIONS, S_HINT_OPTIONS_NUMBER,
    S_INFO_BINS, S_INFO_BELOW, S_INFO_CLASSES, S_INFO_DENSITY, S_INFO_BOX_RULE, S_INFO_BOX_MINMAX, S_INFO_BOX_CLASSES,
    S_INFO_GROUPS_MORE, S_INFO_DOTS, S_INFO_DOT_UNIT, S_PART_MIN, S_PART_MAX, S_PART_LOW, S_PART_HIGH, S_PART_OUTLIER,
    S_GRAPH_SUMMARY_ONLY, S_GRAPH_TOO_MANY, S_GRAPH_ALL_BELOW,
    S_GRAPH_STEM, S_GRAPH_OGIVE, S_GRAPH_QQ, S_GRAPH_PIE, S_DESC_STEM, S_DESC_OGIVE, S_DESC_QQ, S_DESC_PIE,
    S_OPT_LEAF, S_INFO_STEM, S_INFO_OGIVE_COUNT, S_INFO_OGIVE_PCT, S_INFO_QQ, S_INFO_QQ_FLAT, S_INFO_SAME_SCALE,
    S_STEM_TRACE, S_NONE_HERE, S_GRAPH_TOO_MANY_LINES, S_GRAPH_TOO_MANY_VALUES,
    S_GROUP_NORMALITY, S_GROUP_HOMOG, S_SHAPIRO, S_LILLIEFORS, S_LEVENE, S_BARTLETT, S_P_VALUE, S_NORMAL_OK,
    S_NORMAL_NO, S_NORMAL_NEED, S_SPREAD_OK, S_SPREAD_NO, S_BARTLETT_NOTE,
    S_FIELD_PAIRED, S_GROUP_TWO, S_PAIRS, S_PEARSON, S_R2, S_SPEARMAN, S_COV, S_COV_POP, S_CORR_NEED,
    S_PAIR_NOTE, S_GRAPH_SCATTER, S_DESC_SCATTER, S_GRAPH_NO_PAIRS, S_TAB_TESTS,
    S_MENU_RANDOM, S_MODE_RV, S_FIELD_RV_X, S_FIELD_RV_P, S_EXPLAIN_RV, S_RV_OUTCOMES, S_RV_SUMP, S_RV_EV,
    S_RV_MOST, S_RV_EX2, S_RV_SCALED, S_RV_NEGATIVE, S_RV_ABOVE, S_RV_SUM, S_RV_NEED, S_GRAPH_PROB, S_DESC_PROB,
    S_COUNT_STR
};

struct Text { const char* en; const char* es; };
const Text TEXTS[S_COUNT_STR] = {
    {"Statistics", "Estad\xC3\xADstica"},
    {"Data", "Datos"},
    {"Stats", "Resumen"},
    {"0\xE2\x80\x93" "9 Type   AC Blank   FORMAT Exclude   TOOLS Menu",
     "0\xE2\x80\x93" "9 Escribir   AC Vaciar   FORMAT Excluir   TOOLS Men\xC3\xBA"},
    {"EXE Confirm   DEL Erase   (\xE2\x88\x92) Sign   BACK Cancel",
     "EXE Aceptar   DEL Borrar   (\xE2\x88\x92) Signo   BACK Cancelar"},
    {"\xE2\x86\x90\xE2\x86\x92 Switch tab   \xE2\x86\x93 Enter   BACK Data",
     "\xE2\x86\x90\xE2\x86\x92 Cambiar   \xE2\x86\x93 Entrar   BACK Datos"},
    {"\xE2\x86\x91\xE2\x86\x93 Scroll   \xE2\x86\x90\xE2\x86\x92 List   EXE Dataset",
     "\xE2\x86\x91\xE2\x86\x93 Desplazar   \xE2\x86\x90\xE2\x86\x92 Lista   EXE Datos"},
    {"\xE2\x86\x91\xE2\x86\x93 Choose   EXE Do it   BACK Close",
     "\xE2\x86\x91\xE2\x86\x93 Elegir   EXE Aplicar   BACK Cerrar"},
    {"EXE Clear all   BACK Keep", "EXE Vaciar todo   BACK Conservar"},
    {"\xE2\x86\x91\xE2\x86\x93 Field   \xE2\x86\x90\xE2\x86\x92 Change   EXE Done",
     "\xE2\x86\x91\xE2\x86\x93 Campo   \xE2\x86\x90\xE2\x86\x92 Cambiar   EXE Listo"},
    {"Data", "Datos"},
    {"Exclude this value", "Excluir este valor"},
    {"Include this value again", "Volver a incluir este valor"},
    {"Insert a blank row here", "Insertar una fila vac\xC3\xAD" "a aqu\xC3\xAD"},
    {"Delete this row of %s", "Eliminar esta fila de %s"},
    {"Clear %s", "Vaciar %s"},
    {"Clear all lists", "Vaciar todas las listas"},
    {"Clear all lists?", "\xC2\xBFVaciar todas las listas?"},
    {"Every value in L1\xE2\x80\xA6L20 is erased.", "Se borran todos los valores de L1\xE2\x80\xA6L20."},
    {"Names and list kinds stay.", "Los nombres y tipos de lista se conservan."},
    {"Dataset", "Datos analizados"},
    {"Values", "Valores"},
    {"Frequencies", "Frecuencias"},
    {"none", "ninguna"},
    {"1 value", "1 valor"},
    {"%d values", "%d valores"},
    {"1 excluded", "1 excluido"},
    {"%d excluded", "%d excluidos"},
    {"excluded", "excluido"},
    {"frequencies %s", "frecuencias %s"},
    {"Mean", "Media"},
    {"Median", "Mediana"},
    {"Mode", "Moda"},
    {"Trimmed mean %d%%", "Media recortada %d%%"},
    {"Standard deviation", "Desviaci\xC3\xB3n t\xC3\xADpica"},
    {"Population SD", "Desv. t\xC3\xADpica poblacional"},
    {"Variance", "Varianza"},
    {"Population variance", "Varianza poblacional"},
    {"Standard error", "Error est\xC3\xA1ndar"},
    {"Minimum", "M\xC3\xADnimo"},
    {"First quartile", "Primer cuartil"},
    {"Third quartile", "Tercer cuartil"},
    {"Maximum", "M\xC3\xA1ximo"},
    {"Interquartile range", "Rango intercuart\xC3\xADlico"},
    {"Range", "Rango"},
    {"Sum", "Suma"},
    {"Sum of squares", "Suma de cuadrados"},
    {"Skewness", "Asimetr\xC3\xAD" "a"},
    {"Excess kurtosis", "Curtosis (exceso)"},
    {"none", "ninguna"},
    {"1 row with a blank skipped", "1 fila con un hueco omitida"},
    {"%d rows with a blank skipped", "%d filas con huecos omitidas"},
    {"1 excluded value left out", "1 valor excluido no se usa"},
    {"%d excluded values left out", "%d valores excluidos no se usan"},
    {"%s has no values yet", "%s a\xC3\xBAn no tiene valores"},
    {"Frequencies must be whole numbers \xE2\x89\xA5 0 (row %d)",
     "Las frecuencias deben ser enteros \xE2\x89\xA5 0 (fila %d)"},
    {"Centre", "Centro"},
    {"Spread", "Dispersi\xC3\xB3n"},
    {"Position", "Posici\xC3\xB3n"},
    {"Shape", "Forma"},
    {"EXE List menu   \xE2\x86\x90\xE2\x86\x92 List   \xE2\x86\x93 Values",
     "EXE Men\xC3\xBA de lista   \xE2\x86\x90\xE2\x86\x92 Lista   \xE2\x86\x93 Valores"},
    {"ALPHA Letters   EXE Confirm   DEL Erase   BACK Cancel",
     "ALPHA Letras   EXE Aceptar   DEL Borrar   BACK Cancelar"},
    {"ALPHA Letters   0\xE2\x80\x93" "9 Digits   EXE Rename   BACK Cancel",
     "ALPHA Letras   0\xE2\x80\x93" "9 Cifras   EXE Renombrar   BACK Cancelar"},
    {"ALPHA L, 1 = list L1   EXE Fill   DEL Erase   BACK Cancel",
     "ALPHA L, 1 = lista L1   EXE Rellenar   DEL Borrar   BACK Cancelar"},
    {"%s options\xE2\x80\xA6", "Opciones de %s\xE2\x80\xA6"},
    {"List", "Lista"},
    {"Rename %s", "Renombrar %s"},
    {"Fill with a formula", "Rellenar con una f\xC3\xB3rmula"},
    {"Sort ascending", "Ordenar de menor a mayor"},
    {"Sort descending", "Ordenar de mayor a menor"},
    {"Make it a text list", "Convertir en lista de texto"},
    {"Make it a number list", "Convertir en lista num\xC3\xA9rica"},
    {"Rename %s", "Renombrar %s"},
    {"Up to 8 letters and digits, starting with a letter.", "Hasta 8 letras y cifras; empieza por una letra."},
    {"Type a name.", "Escribe un nombre."},
    {"%s is already a list name.", "%s ya es el nombre de una lista."},
    {"Fill %s with a formula", "Rellenar %s con una f\xC3\xB3rmula"},
    {"Lists: %s", "Listas: %s"},
    {"e.g.  ln(L1)    L1\xC3\x97" "1.8+32    (L1\xE2\x88\x92L2)\xC2\xB2",
     "p. ej.  ln(L1)    L1\xC3\x97" "1.8+32    (L1\xE2\x88\x92L2)\xC2\xB2"},
    {"Computed once: later changes to those lists do not update it.",
     "Se calcula una vez: no cambia si luego editas esas listas."},
    {"Type a formula.", "Escribe una f\xC3\xB3rmula."},
    {"An operator or a value is missing.", "Falta un operador o un valor."},
    {"The parentheses do not pair up.", "Los par\xC3\xA9ntesis no cuadran."},
    {"Use at least one list, e.g. L1.", "Usa al menos una lista, p. ej. L1."},
    {"The formula is too long.", "La f\xC3\xB3rmula es demasiado larga."},
    {"There is no list called %s.", "No hay ninguna lista llamada %s."},
    {"%s holds text, not numbers.", "%s contiene texto, no n\xC3\xBAmeros."},
    {"%s: %d values from the formula", "%s: %d valores de la f\xC3\xB3rmula"},
    {"1 left blank (not defined there)", "1 queda vac\xC3\xAD" "a (no est\xC3\xA1 definida)"},
    {"%d left blank (not defined there)", "%d quedan vac\xC3\xAD" "as (no est\xC3\xA1 definida)"},
    {"%s holds numbers: type text in an empty list.", "%s contiene n\xC3\xBAmeros: escribe texto en una lista vac\xC3\xAD" "a."},
    {"%s already has 15 different labels.", "%s ya tiene 15 etiquetas distintas."},
    {"numbers", "n\xC3\xBAmeros"},
    {"text", "texto"},
    {"1 label", "1 etiqueta"},
    {"%d labels", "%d etiquetas"},
    {"Counts", "Recuentos"},
    {"\xE2\x86\x91\xE2\x86\x93 Scroll   \xE2\x86\x90\xE2\x86\x92 Group   EXE Dataset",
     "\xE2\x86\x91\xE2\x86\x93 Desplazar   \xE2\x86\x90\xE2\x86\x92 Grupo   EXE Datos"},
    {"\xE2\x86\x91\xE2\x86\x93 Scroll   EXE Dataset", "\xE2\x86\x91\xE2\x86\x93 Desplazar   EXE Datos"},
    {"0\xE2\x80\x93" "9 Type   \xE2\x86\x91\xE2\x86\x93 Field   EXE Done",
     "0\xE2\x80\x93" "9 Escribir   \xE2\x86\x91\xE2\x86\x93 Campo   EXE Listo"},
    {"Data given as", "Datos dados como"},
    {"Values", "Valores"},
    {"Classes", "Clases"},
    {"Mean, s and n", "Media, s y n"},
    {"Split by", "Separar por"},
    {"From (\xE2\x89\xA5)", "Desde (\xE2\x89\xA5)"},
    {"To (<)", "Hasta (<)"},
    {"Mean", "Media"},
    {"Standard deviation s", "Desviaci\xC3\xB3n t\xC3\xADpica s"},
    {"Sample size n", "Tama\xC3\xB1o n"},
    {"One value per row. Frequencies, groups (a text list) and a paired list are optional.",
     "Un valor por fila. Frecuencias, grupos (lista de texto) y lista emparejada son opcionales."},
    {"One class per row: From \xE2\x89\xA4 x < To, with its frequency.",
     "Una clase por fila: Desde \xE2\x89\xA4 x < Hasta, con su frecuencia."},
    {"For problems that give only the mean, s and n.", "Para problemas que solo dan la media, s y n."},
    {"Mean and deviations use the class marks; median, quartiles and mode are interpolated.",
     "La media y las desviaciones usan las marcas de clase; mediana, cuartiles y moda se interpolan."},
    {"Only what the mean, s and n determine is shown.", "Solo se muestra lo que determinan la media, s y n."},
    {"Modal class", "Clase modal"},
    {"Row %d: From must be below To", "Fila %d: Desde debe ser menor que Hasta"},
    {"Row %d: this class overlaps another", "Fila %d: esta clase se solapa con otra"},
    {"Choose three different number lists for From, To and the frequencies.",
     "Elige tres listas num\xC3\xA9ricas distintas para Desde, Hasta y las frecuencias."},
    {"Type the mean, s \xE2\x89\xA5 0 and a whole n \xE2\x89\xA5 2 in the dataset (EXE).",
     "Escribe la media, s \xE2\x89\xA5 0 y un n entero \xE2\x89\xA5 2 en los datos (EXE)."},
    {"all groups", "todos los grupos"},
    {"group %s", "grupo %s"},
    {"Sums", "Sumas"},
    {"Graph", "Gr\xC3\xA1" "fica"},
    {"Histogram", "Histograma"},
    {"Box plot", "Diagrama de caja"},
    {"Dot plot", "Diagrama de puntos"},
    {"Bar chart", "Diagrama de barras"},
    {"counts in equal bins", "recuentos en clases iguales"},
    {"quartiles and outliers", "cuartiles y at\xC3\xADpicos"},
    {"every value as a dot", "cada valor, un punto"},
    {"how often each label", "cu\xC3\xA1ntas veces cada etiqueta"},
    {"needs numbers", "necesita n\xC3\xBAmeros"},
    {"needs a text list", "necesita una lista de texto"},
    {"needs single values", "necesita valores sueltos"},
    {"Graph", "Gr\xC3\xA1" "fica"},
    {"%s options", "Opciones: %s"},
    {"Bin width", "Ancho de clase"},
    {"Start", "Inicio"},
    {"Heights", "Alturas"},
    {"Count", "Recuento"},
    {"Percent", "Porcentaje"},
    {"Frequency polygon", "Pol\xC3\xADgono de frecuencias"},
    {"Outliers", "At\xC3\xADpicos"},
    {"1.5 \xC3\x97 IQR rule", "Regla 1,5 \xC3\x97 RIC"},
    {"None: min to max", "No: de m\xC3\xADn. a m\xC3\xA1x."},
    {"On", "S\xC3\xAD"},
    {"Off", "No"},
    {"Auto", "Auto"},
    {"Dataset\xE2\x80\xA6", "Datos analizados\xE2\x80\xA6"},
    {"This graph has no other options.", "Esta gr\xC3\xA1" "fica no tiene m\xC3\xA1s opciones."},
    {"\xE2\x86\x90\xE2\x86\x92 Trace   EXE Graphs   TOOLS Options",
     "\xE2\x86\x90\xE2\x86\x92 Recorrer   EXE Gr\xC3\xA1" "ficas   TOOLS Opciones"},
    {"\xE2\x86\x90\xE2\x86\x92 Trace   BACK Stop   EXE Graphs",
     "\xE2\x86\x90\xE2\x86\x92 Recorrer   BACK Parar   EXE Gr\xC3\xA1" "ficas"},
    {"\xE2\x86\x91\xE2\x86\x93 Choose   EXE Show   BACK Close",
     "\xE2\x86\x91\xE2\x86\x93 Elegir   EXE Mostrar   BACK Cerrar"},
    {"\xE2\x86\x91\xE2\x86\x93 Option   \xE2\x86\x90\xE2\x86\x92 Change   EXE Done",
     "\xE2\x86\x91\xE2\x86\x93 Opci\xC3\xB3n   \xE2\x86\x90\xE2\x86\x92 Cambiar   EXE Listo"},
    {"0\xE2\x80\x93" "9 Type   AC Auto   \xE2\x86\x91\xE2\x86\x93 Option   EXE Done",
     "0\xE2\x80\x93" "9 Escribir   AC Auto   \xE2\x86\x91\xE2\x86\x93 Opci\xC3\xB3n   EXE Listo"},
    {"%d bins of %s from %s", "%d clases de %s desde %s"},
    {"%s below the start", "%s bajo el inicio"},
    {"%d classes", "%d clases"},
    {"heights = frequency / width", "alturas = frecuencia / ancho"},
    {"Outliers: beyond 1.5 \xC3\x97 IQR from the box", "At\xC3\xADpicos: a m\xC3\xA1s de 1,5 \xC3\x97 RIC de la caja"},
    {"Whiskers to the minimum and maximum", "Bigotes hasta el m\xC3\xADnimo y el m\xC3\xA1ximo"},
    {"Quartiles interpolated in the classes", "Cuartiles interpolados en las clases"},
    {"First 4 of %d groups", "Primeros 4 de %d grupos"},
    {"%d different values", "%d valores distintos"},
    {"each dot = %d values", "cada punto = %d valores"},
    {"Minimum", "M\xC3\xADnimo"},
    {"Maximum", "M\xC3\xA1ximo"},
    {"Lower whisker", "Bigote inferior"},
    {"Upper whisker", "Bigote superior"},
    {"Outlier", "At\xC3\xADpico"},
    {"Graphs need the data itself, not only the mean, s and n.",
     "Las gr\xC3\xA1" "ficas necesitan los datos, no solo la media, s y n."},
    {"Over 100 bins: choose a wider bin (TOOLS).", "M\xC3\xA1s de 100 clases: elige un ancho mayor (TOOLS)."},
    {"Every value is below the start (TOOLS).", "Todos los valores est\xC3\xA1n bajo el inicio (TOOLS)."},
    {"Stem-and-leaf", "Tallo y hojas"},
    {"Ogive", "Ojiva"},
    {"Normal Q-Q", "Q-Q normal"},
    {"Pie chart", "Diagrama de sectores"},
    {"every value, digit by digit", "cada valor, d\xC3\xADgito a d\xC3\xADgito"},
    {"cumulative frequency", "frecuencia acumulada"},
    {"check for normality", "\xC2\xBFson normales?"},
    {"share of each label", "parte de cada etiqueta"},
    {"Leaf unit", "Unidad de hoja"},
    {"Leaf unit %s", "Unidad de hoja %s"},
    {"Cumulative frequency  \xC2\xB7  n = %s", "Frecuencia acumulada  \xC2\xB7  n = %s"},
    {"Cumulative percent  \xC2\xB7  n = %s", "Porcentaje acumulado  \xC2\xB7  n = %s"},
    {"r = %s  \xC2\xB7  line: mean + s\xC2\xB7z", "r = %s  \xC2\xB7  recta: media + s\xC2\xB7z"},
    {"Every value is the same", "Todos los valores son iguales"},
    {"%d groups on one scale", "%d grupos en la misma escala"},
    {"Stem %s", "Tallo %s"},
    {"none", "ninguno"},
    {"Over 40 stems: choose a larger leaf unit (TOOLS).",
     "M\xC3\xA1s de 40 tallos: elige una unidad de hoja mayor (TOOLS)."},
    {"Too many values for this graph (at most %d).", "Demasiados valores para esta gr\xC3\xA1" "fica (m\xC3\xA1ximo %d)."},
    {"Normality", "Normalidad"},
    {"Spread across groups", "Dispersi\xC3\xB3n entre grupos"},
    {"Shapiro\xE2\x80\x93Wilk", "Shapiro\xE2\x80\x93Wilk"},
    {"Lilliefors (K\xE2\x80\x93S)", "Lilliefors (K\xE2\x80\x93S)"},
    {"Levene (median)", "Levene (mediana)"},
    {"Bartlett", "Bartlett"},
    {"p-value", "valor p"},
    {"At 5 %: nothing against a normal shape", "Al 5 %: nada indica que no sea normal"},
    {"At 5 %: unlikely to be normal", "Al 5 %: es poco probable que sea normal"},
    {"Needs 3 values or more, not all equal.", "Necesita 3 valores o m\xC3\xA1s, no todos iguales."},
    {"At 5 % (Levene): spreads look alike", "Al 5 % (Levene): dispersiones parecidas"},
    {"At 5 % (Levene): spreads differ", "Al 5 % (Levene): las dispersiones difieren"},
    {"Bartlett assumes normal data.", "Bartlett supone datos normales."},
    {"Paired with", "Emparejada con"},
    {"Two variables", "Dos variables"},
    {"Pairs", "Pares"},
    {"Pearson", "Pearson"},
    {"Determination", "Determinaci\xC3\xB3n"},
    {"Spearman", "Spearman"},
    {"Covariance", "Covarianza"},
    {"Population covariance", "Covarianza poblacional"},
    {"No r: too few pairs, or a list does not vary.", "Sin r: faltan pares o una lista no var\xC3\xAD" "a."},
    {"Regression fits models to the same lists.", "Regression ajusta modelos a las mismas listas."},
    {"Scatter plot", "Dispersi\xC3\xB3n"},
    {"the pairs as points", "los pares como puntos"},
    {"No row has a value in both lists.", "Ninguna fila tiene valor en ambas listas."},
    {"Tests", "Pruebas"},
    {"Fill with random values", "Llenar con valores aleatorios"},
    {"Random variable", "Variable aleatoria"},
    {"Outcomes X", "Valores X"},
    {"Probabilities P(X)", "Probabilidades P(X)"},
    {"Each row: an outcome and its probability. Together they add up to 1.",
     "Cada fila: un valor y su probabilidad. Juntas suman 1."},
    {"Outcomes", "Valores"},
    {"Sum of probabilities", "Suma de probabilidades"},
    {"Expected value", "Valor esperado"},
    {"Most likely", "M\xC3\xA1s probable"},
    {"Mean of X\xC2\xB2", "Media de X\xC2\xB2"},
    {"\xCE\xA3P = %s: each P is divided by \xCE\xA3P.", "\xCE\xA3P = %s: cada P se divide entre \xCE\xA3P."},
    {"P(X) in row %d is below 0.", "P(X) de la fila %d es menor que 0."},
    {"P(X) in row %d is above 1.", "P(X) de la fila %d es mayor que 1."},
    {"P(X) adds up to %s, not 1.", "P(X) suma %s, no 1."},
    {"X and P(X) must be two different lists of numbers.", "X y P(X) deben ser dos listas de n\xC3\xBAmeros distintas."},
    {"Distribution", "Distribuci\xC3\xB3n"},
    {"P(X) of each outcome", "P(X) de cada valor"},
};

const char* tr(Str s) { return spanish() ? TEXTS[s].es : TEXTS[s].en; }

std::string trf(Str s, int n) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), tr(s), n);
    return buf;
}

std::string trf(Str s, const char* a) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), tr(s), a);
    return buf;
}

std::string trf(Str s, const char* a, int n) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), tr(s), a, n);
    return buf;
}

std::string trf(Str s, int n, const char* a, const char* b) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), tr(s), n, a, b);
    return buf;
}

std::string countText(int n, Str one, Str many) { return n == 1 ? std::string(tr(one)) : trf(many, n); }

// The letter of an ALPHA key ('A'…'Z', ' ' for ALPHA+0), or 0.
char letterOf(const KeyEvent& ev) {
    using numos::input::SemanticId;
    const auto id = static_cast<SemanticId>(ev.semanticId);
    if (id >= SemanticId::alpha_A && id <= SemanticId::alpha_Z)
        return static_cast<char>('A' + static_cast<int>(id) - static_cast<int>(SemanticId::alpha_A));
    if (id == SemanticId::alpha_space) return ' ';
    return 0;
}


#define DRAW_CB(fn, method) \
    void fn(lv_event_t* e) { \
        if (auto* app = static_cast<StatisticsApp*>(lv_event_get_user_data(e))) app->method(e); \
    }
DRAW_CB(tabsDrawCb, drawTabs)
DRAW_CB(tableDrawCb, drawTable)
DRAW_CB(statsDrawCb, drawStats)
DRAW_CB(overlayDrawCb, drawOverlay)
DRAW_CB(graphDrawCb, drawGraph)
DRAW_CB(testsDrawCb, drawTests)
#undef DRAW_CB

constexpr uint32_t SAVE_IDLE_MS = 2000;
constexpr int NUM_CELL_MENU = 4;   // exclude, insert, delete | list options
constexpr int NUM_LIST_MENU = 8;   // rename, formula, random, sort up, sort down, kind, clear | clear all
constexpr int MAX_FORMULA_ITEMS = 40;
constexpr int LABEL_LEN = 12;       // ListStore::kLabelLen

// Graph option rows
enum GraphOption : int { OPT_WIDTH, OPT_START, OPT_HEIGHTS, OPT_POLYGON, OPT_OUTLIERS, OPT_LEAF, OPT_DATASET };
// By GraphType.
const Str GRAPH_NAMES[] = {S_GRAPH_HIST, S_GRAPH_BOX, S_GRAPH_DOT,     S_GRAPH_STEM, S_GRAPH_OGIVE,
                           S_GRAPH_QQ,   S_GRAPH_SCATTER, S_GRAPH_BAR, S_GRAPH_PIE};
const Str GRAPH_DESCS[] = {S_DESC_HIST, S_DESC_BOX, S_DESC_DOT,     S_DESC_STEM, S_DESC_OGIVE,
                           S_DESC_QQ,   S_DESC_SCATTER, S_DESC_BAR, S_DESC_PIE};
constexpr uint32_t PIE_COLORS[] = {0xFB8C00, 0x1565C0, 0x2E7D32, 0x8E24AA, 0x00838F,
                                   0xF9A825, 0xC62828, 0x6D4C41, 0x5E35B1, 0x7CB342};
constexpr uint32_t LINE_BLUE = 0x1565C0;

// "3", or "\u22120" for a negative line (its values are below zero).
std::string stemLabel(const numos::stats::StemLine& l) {
    return (l.negative ? std::string(MINUS) : std::string()) + std::to_string(l.stem);
}
constexpr int MAX_GRAPH_OPTIONS = 6;
enum BoxPart : int { PART_LOW, PART_Q1, PART_MEDIAN, PART_Q3, PART_HIGH, PART_OUTLIER };

double storeLookup(void* ctx, int list, int row) {
    const auto* s = static_cast<const ListStore*>(ctx);
    return s->has(list, row) ? s->value(list, row) : NAN;
}
}  // namespace

// One item of the formula editor: what one key press added. Numbers and list
// names grow character by character; a function key adds "f(" in one item.
struct StatisticsApp::FormulaItem {
    enum Type : uint8_t { NUMBER, NAME, OP, FUNC, OPEN, CLOSE, CONSTANT, SQUARE };
    Type type = NUMBER;
    std::string text;                       // NUMBER ("1.8", "2e-3") and NAME ("L1")
    st::FormulaKind op = st::FormulaKind::Add;
    st::FormulaFunc func = st::FormulaFunc::Sqrt;
    double value = 0.0;                     // CONSTANT
};

// ════════════════════════════════════════════════════════════════════════════
// Lifecycle
// ════════════════════════════════════════════════════════════════════════════

StatisticsApp::StatisticsApp() = default;
StatisticsApp::~StatisticsApp() { end(); }

void StatisticsApp::begin() {
    if (_screen) return;
    numos::data::loadListStoreOnce();
    _screen = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(_screen, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(_screen, LV_OPA_COVER, 0);
    lv_obj_remove_flag(_screen, LV_OBJ_FLAG_SCROLLABLE);
    _statusBar.create(_screen);
    _statusBar.setTitle(tr(S_TITLE));
    _statusBar.setBatteryLevel(100);

    _tabStrip = drawnObject(_screen, 0, TAB_Y, SCREEN_W, TAB_H + 2, tabsDrawCb, this);
    _table = drawnObject(_screen, 0, CONTENT_Y, SCREEN_W, CONTENT_H, tableDrawCb, this);
    _stats = drawnObject(_screen, 0, CONTENT_Y, SCREEN_W, CONTENT_H, statsDrawCb, this);
    _graph = drawnObject(_screen, 0, CONTENT_Y, SCREEN_W, CONTENT_H, graphDrawCb, this);
    _tests = drawnObject(_screen, 0, CONTENT_Y, SCREEN_W, CONTENT_H, testsDrawCb, this);
    _overlay = drawnObject(_screen, 0, CONTENT_Y, SCREEN_W, CONTENT_H, overlayDrawCb, this);
    setHidden(_overlay, true);

    _footer = lv_label_create(_screen);
    lv_obj_set_style_text_font(_footer, prose(10), 0);
    lv_obj_set_style_text_color(_footer, lv_color_hex(MUTED), 0);
    lv_obj_set_pos(_footer, 6, FOOTER_Y);
    lv_obj_set_size(_footer, 308, lv_font_get_line_height(prose(10)));
    lv_label_set_long_mode(_footer, LV_LABEL_LONG_MODE_DOTS);

    // WHY: a write per keystroke would wear the flash, and a write only on
    // exit loses data when the calculator is switched off inside the app.
    // Save once the keypad has been idle for SAVE_IDLE_MS after a change.
    _saveTimer = lv_timer_create(saveTimerCb, SAVE_IDLE_MS, this);
    lv_timer_pause(_saveTimer);

    showTab(Tab::DATA);
}

void StatisticsApp::end() {
    if (!_screen) return;
    numos::data::saveListStoreIfChanged();
    if (_saveTimer) { lv_timer_delete(_saveTimer); _saveTimer = nullptr; }
    _statusBar.destroy();
    lv_obj_delete(_screen);
    _screen = _tabStrip = _table = _stats = _graph = _tests = _overlay = _footer = nullptr;
    _cursor = -1;
    _typing = _typingText = _tabsFocused = _onHeader = false;
    _note.clear();
    _overlayKind = Overlay::NONE;
    _tab = Tab::DATA;
}

void StatisticsApp::load() {
    if (!_screen) begin();
    _typing = _typingText = _tabsFocused = _onHeader = false;
    _note.clear();
    _overlayKind = Overlay::NONE;
    setHidden(_overlay, true);
    showTab(Tab::DATA);
    _statusBar.update();
    lv_screen_load_anim(_screen, LV_SCREEN_LOAD_ANIM_FADE_IN, 200, 0, false);
}

void StatisticsApp::saveTimerCb(lv_timer_t* t) {
    lv_timer_pause(t);
    numos::data::saveListStoreIfChanged();
}

void StatisticsApp::dataChanged() {
    if (!_saveTimer) return;
    lv_timer_reset(_saveTimer);
    lv_timer_resume(_saveTimer);
}

// A message for the detail line; the next key press clears it.
void StatisticsApp::setNote(const std::string& text, bool warn) {
    _note = text;
    _noteWarn = warn;
    if (_table) lv_obj_invalidate(_table);
}

// ════════════════════════════════════════════════════════════════════════════
// Tabs and footer
// ════════════════════════════════════════════════════════════════════════════

void StatisticsApp::showTab(Tab t) {
    if (t != _tab) { _statsTop = 0; _cursor = -1; _resultsTop = 0; }
    _tab = t;
    const bool overlay = _overlayKind != Overlay::NONE;
    setHidden(_table, t != Tab::DATA || overlay);
    setHidden(_stats, t != Tab::STATS || overlay);
    setHidden(_graph, t != Tab::GRAPH || overlay);
    setHidden(_tests, t != Tab::TESTS || overlay);
    if (t == Tab::DATA) scrollIntoView();
    else if (t == Tab::GRAPH) ensureGraph();
    else if (t == Tab::TESTS) ensureTests();
    else ensureSummary();
    invalidateAll();
    refreshFooter();
}

void StatisticsApp::invalidateAll() {
    if (_tabStrip) lv_obj_invalidate(_tabStrip);
    if (_table) lv_obj_invalidate(_table);
    if (_stats) lv_obj_invalidate(_stats);
    if (_graph) lv_obj_invalidate(_graph);
    if (_tests) lv_obj_invalidate(_tests);
    if (_overlay) lv_obj_invalidate(_overlay);
}

void StatisticsApp::drawTabs(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_tabStrip) return;
    lv_area_t a;
    lv_obj_get_coords(_tabStrip, &a);
    const Str names[NUM_TABS] = {S_TAB_DATA, S_TAB_STATS, S_TAB_GRAPH, S_TAB_TESTS};
    for (int i = 0; i < NUM_TABS; ++i) {
        const bool active = i == static_cast<int>(_tab);
        const int x1 = a.x1 + 2 + i * TAB_W, x2 = x1 + TAB_W - 5;
        if (active && _tabsFocused) drawBox(layer, x1, a.y1, x2, a.y1 + TAB_H - 1, FOCUS_FILL, 4, 2, ACCENT);
        drawText(layer, tr(names[i]), prose(14), active ? ACCENT : MUTED, LV_TEXT_ALIGN_CENTER, x1, a.y1 + 2, x2,
                 a.y1 + TAB_H - 3);
        if (active && !_tabsFocused) drawBox(layer, x1 + 14, a.y1 + TAB_H - 2, x2 - 14, a.y1 + TAB_H - 1, ACCENT, 1);
    }
    drawHLine(layer, a.x1, a.x2, a.y1 + TAB_H + 1, RULE);
}

void StatisticsApp::refreshFooter() {
    if (!_footer) return;
    if (_overlayKind == Overlay::RANDOM) {
        lv_label_set_text(_footer, randomHint());
        return;
    }
    if (_overlayKind == Overlay::TEST_LIST || _overlayKind == Overlay::TEST_INPUTS ||
        (_overlayKind == Overlay::NONE && !_tabsFocused && _tab == Tab::TESTS)) {
        lv_label_set_text(_footer, testsHint());
        return;
    }
    Str hint = S_HINT_DATA;
    switch (_overlayKind) {
        case Overlay::MENU: case Overlay::LIST_MENU: hint = S_HINT_MENU; break;
        case Overlay::CONFIRM_CLEAR_ALL: hint = S_HINT_CONFIRM; break;
        case Overlay::DATASET:
            hint = _mode == Mode::SUMMARY && _datasetFocus > 0 ? S_HINT_DATASET_NUMBER : S_HINT_DATASET;
            break;
        case Overlay::RENAME: hint = S_HINT_RENAME; break;
        case Overlay::FORMULA: hint = S_HINT_FORMULA; break;
        case Overlay::GRAPH_TYPES: hint = S_HINT_GRAPH_TYPES; break;
        case Overlay::GRAPH_OPTIONS: {
            int opts[MAX_GRAPH_OPTIONS];
            const int n = graphOptions(opts);
            const int o = _optionFocus < n ? opts[_optionFocus] : OPT_DATASET;
            hint = o == OPT_WIDTH || o == OPT_START ? S_HINT_OPTIONS_NUMBER : S_HINT_OPTIONS;
            break;
        }
        case Overlay::TEST_LIST: case Overlay::TEST_INPUTS: case Overlay::RANDOM: break;   // above
        case Overlay::NONE:
            if (_tabsFocused) hint = S_HINT_TABS;
            else if (_tab == Tab::GRAPH) hint = _cursor >= 0 ? S_HINT_GRAPH_TRACE : S_HINT_GRAPH;
            else if (_tab == Tab::STATS)
                hint = _mode != Mode::VALUES ? S_HINT_STATS_FIXED : groupList() >= 0 ? S_HINT_STATS_GROUP : S_HINT_STATS;
            else if (_typing) hint = _typingText ? S_HINT_TEXT : S_HINT_TYPING;
            else hint = _onHeader ? S_HINT_HEADER : S_HINT_DATA;
            break;
    }
    lv_label_set_text(_footer, tr(hint));
}

// ════════════════════════════════════════════════════════════════════════════
// Data tab
// ════════════════════════════════════════════════════════════════════════════

int StatisticsApp::shownRows() const {
    const ListStore& s = ListStore::instance();
    int n = _row + 1;
    for (int c = 0; c < VISIBLE_COLS; ++c) n = std::max(n, s.rows(_left + c) + 1);
    return std::min(n, ListStore::kMaxRows);
}

void StatisticsApp::scrollIntoView() {
    if (_list < _left) _left = _list;
    if (_list >= _left + VISIBLE_COLS) _left = _list - VISIBLE_COLS + 1;
    _left = std::max(0, std::min(_left, ListStore::kMaxLists - VISIBLE_COLS));
    if (_row < _top) _top = _row;
    if (_row >= _top + VISIBLE_ROWS) _top = _row - VISIBLE_ROWS + 1;
    _top = std::max(0, std::min(_top, std::max(0, shownRows() - VISIBLE_ROWS)));
    if (_table) lv_obj_invalidate(_table);
}

void StatisticsApp::drawTable(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_table) return;
    const ListStore& s = ListStore::instance();
    lv_area_t a;
    lv_obj_get_coords(_table, &a);
    const int X = a.x1, Y = a.y1;
    const int R = X + COL_X0 + VISIBLE_COLS * COL_W;   // the last column line
    const lv_font_t* cellFont = prose(14);
    const lv_font_t* small = prose(12);
    const int cellLh = lv_font_get_line_height(cellFont), smallLh = lv_font_get_line_height(small);
    const bool focusOn = !_tabsFocused && _overlayKind == Overlay::NONE;
    const int shown = shownRows();

    // 1. Row backgrounds (zebra). Only the rows in the window are touched:
    //    a 1000-row list costs the same as a 7-row one.
    for (int i = 0; i < VISIBLE_ROWS; ++i) {
        const int r = _top + i;
        if (r >= shown) break;
        const int y = Y + ROW_Y0 + i * ROW_H;
        if (r % 2 == 1) drawBox(layer, X, y, R - 1, y + ROW_H - 2, ZEBRA, 0);
    }

    // 2. Grid: column lines, header rule, row lines.
    for (int c = 0; c <= VISIBLE_COLS; ++c) drawVLine(layer, X + COL_X0 + c * COL_W, Y, Y + TABLE_BOTTOM - 1, RULE);
    drawHLine(layer, X, R, Y + HEAD_H - 1, RULE);
    for (int i = 0; i < VISIBLE_ROWS; ++i) drawHLine(layer, X, R - 1, Y + ROW_Y0 + i * ROW_H + ROW_H - 1, GRID);

    // 3. Header: list names (frozen); arrows when more lists lie left / right.
    for (int c = 0; c < VISIBLE_COLS; ++c) {
        const int l = _left + c;
        const int x1 = X + COL_X0 + c * COL_W + 1, x2 = x1 + COL_W - 2;
        const bool headFocus = focusOn && _onHeader && l == _list;
        if (headFocus) drawBox(layer, x1, Y, x2, Y + HEAD_H - 2, FOCUS_FILL, 3, 2, ACCENT);
        const uint32_t color = headFocus ? ACCENT_DARK : l == _list && focusOn ? ACCENT : s.rows(l) > 0 ? TEXT : MUTED;
        drawText(layer, s.name(l), small, color, LV_TEXT_ALIGN_CENTER, x1, Y + (HEAD_H - 1 - smallLh) / 2, x2, Y + HEAD_H - 2);
    }
    if (_left > 0) drawTriangle(layer, X + 18, Y + 8, X + 24, Y + 4, X + 24, Y + 12, MUTED);
    if (_left + VISIBLE_COLS < ListStore::kMaxLists)
        drawTriangle(layer, X + SCREEN_W - 2, Y + 8, X + SCREEN_W - 7, Y + 4, X + SCREEN_W - 7, Y + 12, MUTED);

    // 4. Cells of the window.
    for (int i = 0; i < VISIBLE_ROWS; ++i) {
        const int r = _top + i;
        if (r >= shown) break;
        const int y1 = Y + ROW_Y0 + i * ROW_H, y2 = y1 + ROW_H - 2;
        const int ty = y1 + (ROW_H - 1 - cellLh) / 2;
        char idx[8];
        std::snprintf(idx, sizeof(idx), "%d", r + 1);
        drawText(layer, idx, small, r == _row && focusOn ? ACCENT : MUTED, LV_TEXT_ALIGN_RIGHT, X,
                 y1 + (ROW_H - 1 - smallLh) / 2, X + IDX_W - 6, y2);
        for (int c = 0; c < VISIBLE_COLS; ++c) {
            const int l = _left + c;
            const int x1 = X + COL_X0 + c * COL_W + 1, x2 = x1 + COL_W - 2;
            const bool focus = focusOn && !_onHeader && l == _list && r == _row;
            const bool typing = focus && _typing;
            // Numbers are right-aligned, text labels left-aligned (as in a spreadsheet).
            const bool text = typing ? _typingText : s.kind(l) == ListKind::Categorical;
            if (focus) drawBox(layer, x1, y1, x2, y2, typing ? TYPING_FILL : FOCUS_FILL, 3, 2, ACCENT);
            const int left = x1 + 5;
            const int right = x2 - (typing && !text ? 13 : 5);
            const int maxW = right - left - (typing && text ? 8 : 0);
            std::string shown;
            uint32_t color = focus ? ACCENT_DARK : TEXT;
            const bool excluded = !typing && s.muted(l, r);
            if (typing) shown = fitTail(text ? std::string(_buf, _len) : entryText(_buf, _len), cellFont, maxW);
            else if (s.has(l, r)) {
                shown = text ? fitHead(s.label(l, static_cast<int>(s.value(l, r))), cellFont, maxW)
                             : fitNumber(s.value(l, r), 10, cellFont, maxW);
                if (excluded) color = FAINT;
            }
            const int w = shown.empty() ? 0 : std::min(textWidth(shown.c_str(), cellFont), maxW);
            if (!shown.empty()) {
                drawText(layer, shown.c_str(), cellFont, color, text ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_RIGHT, left, ty,
                         text ? left + maxW : right, ty + cellLh);
                if (excluded) {   // struck through: still visible, not used
                    const int sx = text ? left - 1 : right - w - 1;
                    drawHLine(layer, sx, sx + w + 1, ty + cellLh / 2 + 1, MUTED);
                }
            }
            // Caret: an underline after the entry, which no digit resembles.
            if (typing) {
                const int cx = text ? left + w + 1 : x2 - 11;
                drawBox(layer, cx, ty + cellLh - 3, cx + 6, ty + cellLh - 2, ACCENT, 0);
            }
        }
    }

    // 5. Vertical position.
    if (shown > VISIBLE_ROWS) {
        const int track = VISIBLE_ROWS * ROW_H - 2;
        const int h = std::max(10, track * VISIBLE_ROWS / shown);
        const int y = Y + ROW_Y0 + (track - h) * _top / std::max(1, shown - VISIBLE_ROWS);
        drawBox(layer, X + SCROLL_X, y, X + SCROLL_X + 2, y + h - 1, FAINT, 1);
    }

    // 6. Detail line: the focused value in full (or the list's kind on its
    //    name), the list's size; a note from the last key replaces the left.
    const int dy = Y + TABLE_BOTTOM;
    drawHLine(layer, X, X + SCREEN_W - 1, dy, RULE);
    const bool textList = s.kind(_list) == ListKind::Categorical;
    int values = 0;
    for (int r = 0; r < s.rows(_list); ++r) values += s.has(_list, r) ? 1 : 0;
    std::string right = countText(values, S_COUNT_ONE, S_COUNT_MANY);
    if (_onHeader && textList) right += " \xC2\xB7 " + countText(s.labelCount(_list), S_LABELS_ONE, S_LABELS_MANY);
    const int excludedCount = s.mutedCount(_list);
    if (excludedCount > 0) right += " \xC2\xB7 " + countText(excludedCount, S_EXCLUDED_ONE, S_EXCLUDED_MANY);
    std::string left;
    uint32_t leftColor = _typing ? ACCENT_DARK : TEXT;
    if (!_note.empty()) {
        left = _note;
        leftColor = _noteWarn ? WARN_TEXT : TEXT;
        right.clear();
    } else if (_onHeader) {
        left = std::string(s.name(_list)) + "  \xC2\xB7  " + tr(textList ? S_KIND_TEXT : S_KIND_NUMBERS);
    } else {
        left = std::string(s.name(_list)) + "(" + std::to_string(_row + 1) + ") = ";
        if (_typing) left += _typingText ? std::string(_buf, _len) : entryText(_buf, _len);
        else if (s.has(_list, _row)) {
            left += textList ? std::string(s.label(_list, static_cast<int>(s.value(_list, _row))))
                             : fmt(s.value(_list, _row), 12);
            if (s.muted(_list, _row)) left += std::string("  \xC2\xB7 ") + tr(S_EXCLUDED_TAG);
        }
    }
    const int rw = right.empty() ? 0 : textWidth(right.c_str(), small);
    if (rw) drawText(layer, right.c_str(), small, MUTED, LV_TEXT_ALIGN_RIGHT, X + SCREEN_W - 6 - rw, dy + 2,
                     X + SCREEN_W - 6, dy + 16);
    const int leftMax = SCREEN_W - 12 - (rw ? rw + 12 : 0);
    left = _note.empty() ? fitTail(left, small, leftMax) : fitHead(left, small, leftMax);
    drawText(layer, left.c_str(), small, leftColor, LV_TEXT_ALIGN_LEFT, X + 6, dy + 2, X + 6 + leftMax, dy + 16);
}

void StatisticsApp::startTyping(const char* initial) {
    _typing = true;
    _typingText = false;
    std::snprintf(_buf, sizeof(_buf), "%s", initial);
    _len = static_cast<int>(std::strlen(_buf));
}

void StatisticsApp::startTextTyping(char first) {
    _typing = true;
    _typingText = true;
    _buf[0] = first;
    _buf[1] = '\0';
    _len = 1;
}

// Digits, '.', ×10ⁿ, sign and DEL on the entry buffer. True when the key was used.
bool StatisticsApp::editBuffer(const KeyEvent& ev) {
    const int digit = keyCodeDigitValue(ev.code);
    char* e = std::strchr(_buf, 'e');
    if (digit >= 0) {
        if (_len < BUF_LEN) { _buf[_len++] = static_cast<char>('0' + digit); _buf[_len] = '\0'; }
        return true;
    }
    switch (ev.code) {
        case KeyCode::DOT:
            if (!e && !std::strchr(_buf, '.') && _len < BUF_LEN - 1) {
                if (_len == 0 || (_len == 1 && _buf[0] == '-')) _buf[_len++] = '0';
                _buf[_len++] = '.';
                _buf[_len] = '\0';
            }
            return true;
        case KeyCode::EXP: {
            bool digits = false;
            for (int k = 0; k < _len; ++k) digits = digits || (_buf[k] >= '0' && _buf[k] <= '9');
            if (!e && digits && _len < BUF_LEN) { _buf[_len++] = 'e'; _buf[_len] = '\0'; }
            return true;
        }
        case KeyCode::NEGATE: case KeyCode::SUB: {
            if (ev.action != KeyAction::PRESS) return true;
            const int at = e ? static_cast<int>(e - _buf) + 1 : 0;   // after ×10ⁿ the sign is the exponent's
            if (_buf[at] == '-') { std::memmove(_buf + at, _buf + at + 1, _len - at); --_len; }
            else if (_len < BUF_LEN) { std::memmove(_buf + at + 1, _buf + at, _len - at + 1); _buf[at] = '-'; ++_len; }
            return true;
        }
        case KeyCode::DEL:
            if (_len > 0) _buf[--_len] = '\0';
            return true;
        default:
            return false;
    }
}

void StatisticsApp::commitTyping() {
    if (!_typing) return;
    _typing = false;
    if (_typingText) {
        _typingText = false;
        std::string label(_buf, _len);
        while (!label.empty() && label.back() == ' ') label.pop_back();
        while (!label.empty() && label.front() == ' ') label.erase(0, 1);
        ListStore& s = ListStore::instance();
        if (label.empty()) {
            if (s.has(_list, _row)) { s.clearCell(_list, _row); dataChanged(); }
            return;
        }
        // The first label typed into an empty list makes it a text list.
        if (s.kind(_list) == ListKind::Numeric && !s.setKind(_list, ListKind::Categorical)) {
            setNote(trf(S_NOTE_NUMBERS_ONLY, s.name(_list)), true);
            return;
        }
        const int index = s.addLabel(_list, label.c_str());
        if (index < 0) { setNote(trf(S_NOTE_LABELS_FULL, s.name(_list)), true); return; }
        s.setCategory(_list, _row, index);
        dataChanged();
        return;
    }
    double value = 0.0;
    bool empty = false;
    if (!parseEntry(_buf, value, empty)) return;   // unparsable: the old value stays
    ListStore& s = ListStore::instance();
    if (empty) {
        if (s.has(_list, _row)) s.clearCell(_list, _row);
    } else {
        s.setValue(_list, _row, value);
    }
    dataChanged();
}

void StatisticsApp::cancelTyping() {
    _typing = false;
    _typingText = false;
    _len = 0;
    _buf[0] = '\0';
}

void StatisticsApp::moveFocus(int dRow, int dList) {
    const ListStore& s = ListStore::instance();
    _list = std::max(0, std::min(ListStore::kMaxLists - 1, _list + dList));
    const int last = std::min(s.rows(_list), ListStore::kMaxRows - 1);   // the waiting row
    _row = std::max(0, std::min(last, _row + dRow));
    scrollIntoView();
}

void StatisticsApp::keyData(const KeyEvent& ev) {
    // Only arrows and DEL repeat while held; every other key acts once.
    const bool repeats = ev.code == KeyCode::UP || ev.code == KeyCode::DOWN || ev.code == KeyCode::LEFT ||
                         ev.code == KeyCode::RIGHT || ev.code == KeyCode::DEL;
    if (ev.action != KeyAction::PRESS && !repeats) return;
    ListStore& s = ListStore::instance();
    const bool numeric = s.kind(_list) == ListKind::Numeric;
    const char letter = letterOf(ev);
    const int digit = keyCodeDigitValue(ev.code);

    // A text label: letters (ALPHA), digits, spaces and '.', up to 12 characters.
    if (_typing && _typingText) {
        char ch = letter;
        if (!ch && digit >= 0) ch = static_cast<char>('0' + digit);
        if (!ch && ev.code == KeyCode::DOT) ch = '.';
        if (ch || ev.code == KeyCode::DEL) {
            if (ch && ev.action == KeyAction::PRESS && _len < LABEL_LEN) { _buf[_len++] = ch; _buf[_len] = '\0'; }
            if (!ch && _len > 0) _buf[--_len] = '\0';
            scrollIntoView();
            refreshFooter();
            return;
        }
    } else if (letter) {
        if (ev.action != KeyAction::PRESS || letter == ' ' || _typing) return;
        if (numeric && s.rows(_list) > 0) { setNote(trf(S_NOTE_NUMBERS_ONLY, s.name(_list)), true); return; }
        startTextTyping(letter);
        scrollIntoView();
        refreshFooter();
        return;
    }

    const bool entryKey = digit >= 0 || ev.code == KeyCode::DOT || ev.code == KeyCode::EXP;
    if (entryKey) {
        if (_typingText) return;   // ×10ⁿ has no meaning in a label
        if (!numeric) {   // digits in a text list start a label
            if (_typing || ev.code == KeyCode::EXP || ev.action != KeyAction::PRESS) return;
            startTextTyping(digit >= 0 ? static_cast<char>('0' + digit) : '.');
            scrollIntoView();
            refreshFooter();
            return;
        }
        if (!_typing) {
            if (ev.code == KeyCode::EXP) return;   // ×10ⁿ needs a mantissa first
            startTyping("");
        }
        editBuffer(ev);
        scrollIntoView();
        refreshFooter();
        return;
    }
    const bool hasValue = s.has(_list, _row);
    switch (ev.code) {
        case KeyCode::NEGATE: case KeyCode::SUB:
            if (ev.action != KeyAction::PRESS || !numeric || _typingText) return;
            if (_typing) editBuffer(ev);
            else if (hasValue) {
                const double v = s.value(_list, _row);
                s.setValue(_list, _row, v == 0.0 ? 0.0 : -v);
                dataChanged();
            } else startTyping("-");
            break;
        case KeyCode::DEL:
            if (_typing) editBuffer(ev);
            else if (hasValue && numeric) {
                char value[40];
                std::snprintf(value, sizeof(value), "%.12g", s.value(_list, _row));
                startTyping(value);
                if (_len > 0) _buf[--_len] = '\0';
            } else if (hasValue) {
                startTextTyping(' ');
                std::snprintf(_buf, sizeof(_buf), "%s", s.label(_list, static_cast<int>(s.value(_list, _row))));
                _len = static_cast<int>(std::strlen(_buf));
                if (_len > 0) _buf[--_len] = '\0';
            }
            break;
        case KeyCode::AC:
            if (ev.action != KeyAction::PRESS) return;
            if (_typing) {
                if (_len > 0) { _len = 0; _buf[0] = '\0'; }
                else cancelTyping();
            } else if (hasValue) {
                s.clearCell(_list, _row);
                dataChanged();
            }
            break;
        case KeyCode::FORMAT:
            if (ev.action != KeyAction::PRESS || _typing || !hasValue) return;
            s.setMuted(_list, _row, !s.muted(_list, _row));
            dataChanged();
            break;
        case KeyCode::ENTER: case KeyCode::EXE:
            commitTyping();
            moveFocus(1, 0);
            break;
        case KeyCode::UP:
            commitTyping();
            if (_row > 0) moveFocus(-1, 0);
            else if (ev.action == KeyAction::PRESS) { _onHeader = true; invalidateAll(); }
            break;
        case KeyCode::DOWN:  commitTyping(); moveFocus(1, 0); break;
        case KeyCode::LEFT:  commitTyping(); moveFocus(0, -1); break;
        case KeyCode::RIGHT: commitTyping(); moveFocus(0, 1); break;
        default: return;
    }
    scrollIntoView();
    refreshFooter();
}

// On a list's name: ←→ change list, ↓ back to the values, EXE the list menu,
// ↑ the tab strip.
void StatisticsApp::keyHeader(const KeyEvent& ev) {
    switch (ev.code) {
        case KeyCode::LEFT:  moveFocus(0, -1); break;
        case KeyCode::RIGHT: moveFocus(0, 1); break;
        case KeyCode::DOWN:
            _onHeader = false;
            _row = 0;
            scrollIntoView();
            break;
        case KeyCode::UP:
            if (ev.action != KeyAction::PRESS) return;
            _tabsFocused = true;
            invalidateAll();
            break;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action == KeyAction::PRESS) openListMenu();
            return;
        default: return;
    }
    if (_table) lv_obj_invalidate(_table);
    refreshFooter();
}

// ════════════════════════════════════════════════════════════════════════════
// Stats tab
// ════════════════════════════════════════════════════════════════════════════

int StatisticsApp::groupList() const {
    const ListStore& s = ListStore::instance();
    return _groupList >= 0 && _groupList != _valuesList && s.kind(_groupList) == ListKind::Categorical ? _groupList
                                                                                                         : -1;
}

int StatisticsApp::pairList() const {
    const ListStore& s = ListStore::instance();
    return _mode == Mode::VALUES && _pairList >= 0 && _pairList != _valuesList &&
                   s.kind(_pairList) == ListKind::Numeric && s.kind(_valuesList) == ListKind::Numeric
               ? _pairList
               : -1;
}

void StatisticsApp::ensureSummary() {
    const ListStore& s = ListStore::instance();
    if (!_sumDirty && _sumRevision == s.revision()) return;
    _sumDirty = false;
    _sumRevision = s.revision();
    ++_sumGeneration;
    _data.clear();
    _classes.clear();
    _skipped = _excluded = 0;
    _badRow = -1;
    _sumText = false;
    std::fill(_catCount, _catCount + MAX_LABELS, 0.0);
    _catTotal = 0;
    _sum = st::Summary();
    _grouped = st::GroupedSummary();
    _normal = st::Normality();
    _homog = st::Homogeneity();
    _corr = st::Correlation();
    _pairs.clear();
    _sumStatus = SumStatus::EMPTY;
    switch (_mode) {
        case Mode::SUMMARY:
            _sum = st::summaryFromMoments(_given[0], _given[1], _given[2]);
            _sumStatus = _sum.ok ? SumStatus::OK : SumStatus::NEED_GIVEN;
            break;
        case Mode::CLASSES: summarizeClassRows(); break;
        case Mode::VALUES: summarizeValues(); break;
        case Mode::RANDVAR: summarizeRandomVariable(); break;
    }
}

// Outcomes X and probabilities P(X), row by row (blank and excluded rows as
// in the other modes). The graph draws one bar per outcome: _classes holds
// them as narrow classes around each x, with P(X) / ΣP as the height.
void StatisticsApp::summarizeRandomVariable() {
    const ListStore& s = ListStore::instance();
    const int xl = _rvX, pl = _rvP;
    _rv = st::DiscreteRV();
    if (xl == pl || s.kind(xl) != ListKind::Numeric || s.kind(pl) != ListKind::Numeric) {
        _sumStatus = SumStatus::NEED_LISTS;
        return;
    }
    const int rows = std::max(s.rows(xl), s.rows(pl));
    PsVec<double> xs, ps;
    std::vector<int> rowOf;
    for (int r = 0; r < rows; ++r) {
        const int have = (s.has(xl, r) ? 1 : 0) + (s.has(pl, r) ? 1 : 0);
        if (have == 0) continue;
        if (s.muted(xl, r) || s.muted(pl, r)) { ++_excluded; continue; }
        if (have < 2) { ++_skipped; continue; }
        xs.push_back(s.value(xl, r));
        ps.push_back(s.value(pl, r));
        rowOf.push_back(r);
    }
    if (xs.empty()) { _sumStatus = SumStatus::EMPTY; return; }
    _rv = st::discreteRV(xs.data(), ps.data(), xs.size());
    if (_rv.error != st::DiscreteError::NONE) {
        if (_rv.badIndex >= 0) _badRow = rowOf[_rv.badIndex];
        _sumStatus = SumStatus::BAD_PROB;
        return;
    }
    _sumStatus = SumStatus::OK;
    _sum.n = 1.0;   // the heights are probabilities
    // Bars: equal outcomes merged, sorted by x, 0.7 of the smallest gap wide.
    for (size_t i = 0; i < xs.size(); ++i) _data.push_back({xs[i], ps[i] / _rv.sumP});
    std::stable_sort(_data.begin(), _data.end(), [](const st::Weighted& a, const st::Weighted& b) { return a.x < b.x; });
    PsVec<st::Weighted> merged;
    for (const st::Weighted& w : _data) {
        if (!merged.empty() && merged.back().x == w.x) merged.back().w += w.w;
        else merged.push_back(w);
    }
    double gap = INFINITY;
    for (size_t i = 1; i < merged.size(); ++i) gap = std::min(gap, merged[i].x - merged[i - 1].x);
    if (!std::isfinite(gap) || !(gap > 0)) gap = std::max(1.0, std::fabs(merged.front().x));
    const double half = 0.35 * gap;
    for (const st::Weighted& w : merged) _classes.push_back({w.x - half, w.x + half, w.w, -1});
}

// A row counts when every list of the dataset has a value there; a row with
// some of them blank is skipped, one with an excluded value is left out.
void StatisticsApp::summarizeValues() {
    const ListStore& s = ListStore::instance();
    const int v = _valuesList, f = _freqList, g = groupList();
    if (g < 0 || _group >= s.labelCount(g)) _group = -1;
    const bool filter = g >= 0 && _group >= 0;
    _sumText = s.kind(v) == ListKind::Categorical;
    const int rows = std::max({s.rows(v), f >= 0 ? s.rows(f) : 0, filter ? s.rows(g) : 0});
    PsVec<st::Weighted>& data = _data;   // kept (sorted by summarize) for the graphs
    data.reserve(static_cast<size_t>(rows));
    for (int r = 0; r < rows; ++r) {
        const bool hv = s.has(v, r), hf = f < 0 || s.has(f, r), hg = !filter || s.has(g, r);
        if (!hv && (f < 0 || !s.has(f, r)) && (!filter || !s.has(g, r))) continue;   // a blank row of the dataset
        if (s.muted(v, r) || (f >= 0 && s.muted(f, r)) || (filter && s.muted(g, r))) { ++_excluded; continue; }
        if (!hv || !hf || !hg) { ++_skipped; continue; }
        if (filter && static_cast<int>(s.value(g, r)) != _group) continue;   // another group
        const double w = f < 0 ? 1.0 : s.value(f, r);
        if (!(w >= 0) || w != std::floor(w) || w > 1e9) {
            if (_badRow < 0) _badRow = r;
            continue;
        }
        if (_sumText) {
            const int label = static_cast<int>(s.value(v, r));
            if (label >= 0 && label < MAX_LABELS) { _catCount[label] += w; _catTotal += w; }
            continue;
        }
        data.push_back({s.value(v, r), w});
    }
    if (_badRow >= 0) { _sumStatus = SumStatus::BAD_FREQUENCY; return; }
    if (_sumText) { _sumStatus = _catTotal > 0 ? SumStatus::OK : SumStatus::EMPTY; return; }
    _sum = st::summarize(data.data(), data.size(), 10.0);
    _sumStatus = _sum.ok ? SumStatus::OK : SumStatus::EMPTY;
    if (!_sum.ok) return;
    _normal = st::normality(data.data(), data.size());
    if (g >= 0 && !filter) {   // every group shown: is their spread the same?
        const int k = std::min(s.labelCount(g), static_cast<int>(MAX_LABELS));
        std::vector<PsVec<st::Weighted>, cas::PSRAMAllocator<PsVec<st::Weighted>>> parts(k);
        const st::Weighted* ptr[MAX_LABELS];
        size_t len[MAX_LABELS];
        for (int i = 0; i < k; ++i) {
            gatherGroup(i, parts[i]);
            ptr[i] = parts[i].data();
            len[i] = parts[i].size();
        }
        _homog = st::homogeneity(ptr, len, k);
    }
    const int p = pairList();
    if (p >= 0) {   // the rows with a value in both lists (same rules for the rest)
        const int all = std::max({rows, s.rows(p)});
        for (int r = 0; r < all; ++r) {
            if (!s.has(v, r) || !s.has(p, r) || (f >= 0 && !s.has(f, r)) || (filter && !s.has(g, r))) continue;
            if (s.muted(v, r) || s.muted(p, r) || (f >= 0 && s.muted(f, r)) || (filter && s.muted(g, r))) continue;
            if (filter && static_cast<int>(s.value(g, r)) != _group) continue;
            const double w = f < 0 ? 1.0 : s.value(f, r);
            if (!(w >= 0) || w != std::floor(w) || w > 1e9) continue;
            _pairs.push_back({s.value(v, r), s.value(p, r), w});
        }
        std::stable_sort(_pairs.begin(), _pairs.end(), [](const st::Pair& a, const st::Pair& b) {
            return a.x < b.x || (a.x == b.x && a.y < b.y);
        });
        _corr = st::correlate(_pairs.data(), _pairs.size());
    }
}

void StatisticsApp::summarizeClassRows() {
    const ListStore& s = ListStore::instance();
    const int lo = _lowerList, hi = _upperList, f = _classFreqList;
    const bool numbers = s.kind(lo) == ListKind::Numeric && s.kind(hi) == ListKind::Numeric &&
                         s.kind(f) == ListKind::Numeric;
    if (lo == hi || lo == f || hi == f || !numbers) { _sumStatus = SumStatus::NEED_LISTS; return; }
    const int rows = std::max({s.rows(lo), s.rows(hi), s.rows(f)});
    PsVec<st::ClassData>& classes = _classes;   // kept (sorted by lower bound) for the graphs
    classes.reserve(static_cast<size_t>(rows));
    for (int r = 0; r < rows; ++r) {
        const int have = (s.has(lo, r) ? 1 : 0) + (s.has(hi, r) ? 1 : 0) + (s.has(f, r) ? 1 : 0);
        if (have == 0) continue;
        if (s.muted(lo, r) || s.muted(hi, r) || s.muted(f, r)) { ++_excluded; continue; }
        if (have < 3) { ++_skipped; continue; }
        classes.push_back({s.value(lo, r), s.value(hi, r), s.value(f, r), r});
    }
    _grouped = st::summarizeClasses(classes.data(), classes.size());
    _badRow = _grouped.badRow;
    switch (_grouped.status) {
        case st::GroupedSummary::OK:
            _sum = _grouped.moments;
            _sumStatus = SumStatus::OK;
            break;
        case st::GroupedSummary::EMPTY: _sumStatus = SumStatus::EMPTY; break;
        case st::GroupedSummary::BAD_CLASS: _sumStatus = SumStatus::BAD_CLASS; break;
        case st::GroupedSummary::OVERLAP: _sumStatus = SumStatus::OVERLAP; break;
        case st::GroupedSummary::BAD_FREQUENCY: _sumStatus = SumStatus::BAD_FREQUENCY; break;
    }
}

int StatisticsApp::buildLines(Line* out, int max) {
    ensureSummary();
    const ListStore& s = ListStore::instance();
    int n = 0;
    auto add = [&](const Line& l) { if (n < max) out[n++] = l; };
    auto heading = [&](Str str) { Line l; l.kind = Line::HEADING; l.label = tr(str); add(l); };
    auto value = [&](const char* key, const std::string& label, const char* sym, double v, bool bar = false) {
        Line l;
        l.key = key;
        l.label = label;
        l.symbol = sym;
        l.bar = bar;
        l.number = v;
        add(l);
    };
    auto note = [&](const std::string& t, Line::Kind k) { Line l; l.kind = k; l.label = t; add(l); };
    auto leftOut = [&]() {
        if (_skipped > 0) note(countText(_skipped, S_SKIPPED_ONE, S_SKIPPED_MANY), Line::NOTE);
        if (_excluded > 0) note(countText(_excluded, S_LEFT_OUT_ONE, S_LEFT_OUT_MANY), Line::NOTE);
    };

    switch (_sumStatus) {
        case SumStatus::BAD_FREQUENCY: note(trf(S_BAD_FREQ, _badRow + 1), Line::WARNING); return n;
        case SumStatus::BAD_CLASS: note(trf(S_BAD_CLASS, _badRow + 1), Line::WARNING); return n;
        case SumStatus::OVERLAP: note(trf(S_OVERLAP, _badRow + 1), Line::WARNING); return n;
        case SumStatus::NEED_LISTS: note(tr(_mode == Mode::RANDVAR ? S_RV_NEED : S_NEED_LISTS), Line::WARNING); return n;
        case SumStatus::BAD_PROB:
            if (_rv.error == st::DiscreteError::NEGATIVE) note(trf(S_RV_NEGATIVE, _badRow + 1), Line::WARNING);
            else if (_rv.error == st::DiscreteError::ABOVE_ONE) note(trf(S_RV_ABOVE, _badRow + 1), Line::WARNING);
            else note(trf(S_RV_SUM, fmt(_rv.sumP, 8).c_str()), Line::WARNING);
            leftOut();
            return n;
        case SumStatus::NEED_GIVEN: note(tr(S_NEED_GIVEN), Line::NOTE); return n;
        case SumStatus::EMPTY:
            note(trf(S_EMPTY, s.name(_mode == Mode::CLASSES ? _lowerList : _mode == Mode::RANDVAR ? _rvX : _valuesList)),
                 Line::NOTE);
            leftOut();
            return n;
        case SumStatus::OK: break;
    }
    if (_mode == Mode::RANDVAR) {
        const st::DiscreteRV& r = _rv;
        value("outcomes", tr(S_RV_OUTCOMES), "", static_cast<double>(r.n));
        value("sump", tr(S_RV_SUMP), "\xCE\xA3P", r.sumP);
        heading(S_GROUP_CENTRE);
        value("ev", tr(S_RV_EV), "E(X) = \xCE\xBC", r.mean);
        value("median", tr(S_MEDIAN), "", r.median);
        value("mode", tr(S_RV_MOST), "", r.mode);
        heading(S_GROUP_SPREAD);
        value("var", tr(S_VAR), "Var(X) = \xCF\x83" SUP2, r.var);
        value("sd", tr(S_SD), "\xCF\x83", r.sd);
        value("ex2", tr(S_RV_EX2), "E(X" SUP2 ")", r.ex2);
        value("min", tr(S_MIN), "", r.min);
        value("max", tr(S_MAX), "", r.max);
        if (std::fabs(r.sumP - 1.0) > 1e-9) note(trf(S_RV_SCALED, fmt(r.sumP, 8).c_str()), Line::NOTE);
        leftOut();
        return n;
    }
    if (_sumText) {   // a text list: how often each label appears
        heading(S_GROUP_COUNTS);
        for (int i = 0; i < s.labelCount(_valuesList) && i < MAX_LABELS; ++i) {
            Line l;
            l.label = s.label(_valuesList, i);
            l.key = "count:" + l.label;
            std::replace(l.key.begin(), l.key.end(), ' ', '_');
            l.number = _catCount[i];
            char pct[24];
            std::snprintf(pct, sizeof(pct), "%.1f", 100.0 * _catCount[i] / _catTotal);
            l.value = fmt(_catCount[i], 10) + "   (" + pct + " %)";
            add(l);
        }
        leftOut();
        return n;
    }

    const st::Summary& m = _sum;   // n is in the tab's fixed head
    if (_mode == Mode::SUMMARY) {
        heading(S_GROUP_CENTRE);
        value("mean", tr(S_MEAN), "x", m.mean, true);
        heading(S_GROUP_SPREAD);
        value("s", tr(S_SD), "s", m.s);
        value("sigma", tr(S_SIGMA), "\xCF\x83", m.sigma);
        value("var", tr(S_VAR), "s" SUP2, m.var);
        value("varpop", tr(S_VARPOP), "\xCF\x83" SUP2, m.varPop);
        value("se", tr(S_SE), "SE", m.se);
        heading(S_GROUP_SUMS);
        value("sum", tr(S_SUM), "\xCE\xA3x", m.sum);
        value("sumsq", tr(S_SUMSQ), "\xCE\xA3x" SUP2, m.sumSq);
        note(tr(S_NOTE_SUMMARY), Line::NOTE);
        return n;
    }

    const bool classes = _mode == Mode::CLASSES;
    const st::GroupedSummary& g = _grouped;
    heading(S_GROUP_CENTRE);
    value("mean", tr(S_MEAN), "x", m.mean, true);
    value("median", tr(S_MEDIAN), "", classes ? g.median : m.median);
    if (classes) {
        value("mode", tr(S_MODE), "", g.mode);
        Line l;
        l.key = "modal";
        l.label = tr(S_MODAL_CLASS);
        l.value = "[" + fmt(g.modalLower, 8) + ", " + fmt(g.modalUpper, 8) + ")";
        l.number = g.modalLower;
        add(l);
    } else {
        Line l;
        l.key = "mode";
        l.label = tr(S_MODE);
        if (m.modeCount == 0) l.value = tr(S_NO_MODE);
        else {
            for (int i = 0; i < m.modeCount && i < 3; ++i) l.value += (i ? ", " : "") + fmt(m.modes[i], 6);
            if (m.modeCount > 3) l.value += ", \xE2\x80\xA6";
            l.value += "  (\xC3\x97" + fmt(m.modeFrequency, 6) + ")";
        }
        l.number = m.modeCount ? m.modes[0] : NAN;
        add(l);
        value("trimmed", trf(S_TRIMMED, static_cast<int>(m.trimPercent)), "", m.trimmedMean);
    }
    heading(S_GROUP_SPREAD);
    value("s", tr(S_SD), "s", m.s);
    value("sigma", tr(S_SIGMA), "\xCF\x83", m.sigma);
    value("var", tr(S_VAR), "s" SUP2, m.var);
    value("varpop", tr(S_VARPOP), "\xCF\x83" SUP2, m.varPop);
    value("se", tr(S_SE), "SE", m.se);
    value("range", tr(S_RANGE), "", classes ? g.range : m.range);
    value("iqr", tr(S_IQR), spanish() ? "RIC" : "IQR", classes ? g.iqr : m.iqr);
    heading(S_GROUP_POSITION);
    value("min", tr(S_MIN), "", classes ? g.min : m.min);
    value("q1", tr(S_Q1), "Q\xE2\x82\x81", classes ? g.q1 : m.q1);
    value("q3", tr(S_Q3), "Q\xE2\x82\x83", classes ? g.q3 : m.q3);
    value("max", tr(S_MAX), "", classes ? g.max : m.max);
    value("sum", tr(S_SUM), "\xCE\xA3x", m.sum);
    value("sumsq", tr(S_SUMSQ), "\xCE\xA3x" SUP2, m.sumSq);
    heading(S_GROUP_SHAPE);
    value("skew", tr(S_SKEW), "G\xE2\x82\x81", m.skew);
    value("kurt", tr(S_KURT), "G\xE2\x82\x82", m.kurt);
    // A p-value; "< 1e-10" below that (the approximations say no more).
    auto pValue = [&](const char* key, double p, bool above = false) {
        Line l;
        l.key = key;
        l.label = tr(S_P_VALUE);
        l.symbol = "p";
        l.number = p;
        if (above) l.value = "> 0.10";
        else if (p < 1e-10) l.value = "< 1e-10";
        add(l);
    };
    if (!classes) {
        heading(S_GROUP_NORMALITY);
        const st::Normality& t = _normal;
        if (t.swOk) {
            value("sw", tr(S_SHAPIRO), "W", t.w);
            pValue("sw-p", t.pW);
        }
        if (t.lfOk) {
            value("lf", tr(S_LILLIEFORS), "D", t.d);
            pValue("lf-p", t.pD, t.pDAbove);
        }
        if (t.swOk) note(tr(t.pW < 0.05 ? S_NORMAL_NO : S_NORMAL_OK), Line::NOTE);
        else note(tr(S_NORMAL_NEED), Line::NOTE);
    }
    if (_homog.k >= 2) {
        heading(S_GROUP_HOMOG);
        const st::Homogeneity& h = _homog;
        if (h.ok) {
            value("levene", tr(S_LEVENE), "W", h.levene);
            pValue("levene-p", h.leveneP);
        }
        if (h.bartlettOk) {
            value("bartlett", tr(S_BARTLETT), "T", h.bartlett);
            pValue("bartlett-p", h.bartlettP);
        }
        if (h.ok) note(tr(h.leveneP < 0.05 ? S_SPREAD_NO : S_SPREAD_OK), Line::NOTE);
        if (h.bartlettOk) note(tr(S_BARTLETT_NOTE), Line::NOTE);
    }
    if (pairList() >= 0) {
        heading(S_GROUP_TWO);
        const st::Correlation& c = _corr;
        value("pairs", tr(S_PAIRS), "n", c.n);
        if (c.rOk) {
            value("r", tr(S_PEARSON), "r", c.r);
            value("r2", tr(S_R2), "r" SUP2, c.r2);
            if (!std::isnan(c.pR)) pValue("r-p", c.pR);
            value("rho", tr(S_SPEARMAN), "\xCF\x81", c.rho);
            if (!std::isnan(c.pRho)) pValue("rho-p", c.pRho);
        }
        if (c.ok) {
            value("sxy", tr(S_COV), "sxy", c.sxy);
            value("sigmaxy", tr(S_COV_POP), "\xCF\x83xy", c.sigmaXY);
        }
        if (!c.rOk) note(tr(S_CORR_NEED), Line::NOTE);
        note(tr(S_PAIR_NOTE), Line::NOTE);
    }
    if (classes) note(tr(S_NOTE_CLASSES), Line::NOTE);
    leftOut();
    return n;
}

void StatisticsApp::drawStats(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_stats) return;
    lv_area_t a;
    lv_obj_get_coords(_stats, &a);
    const int X = a.x1, Y = a.y1;
    const ListStore& s = ListStore::instance();
    const lv_font_t* label = prose(12);
    const lv_font_t* num = prose(14);
    const int labelLh = lv_font_get_line_height(label), numLh = lv_font_get_line_height(num);
    ensureSummary();

    // Fixed head: which data, and how much of it.
    std::string chip, tag;
    switch (_mode) {
        case Mode::VALUES: {
            chip = s.name(_valuesList);
            if (_freqList >= 0) tag = trf(S_FREQ_TAG, s.name(_freqList));
            const int g = groupList();
            if (g >= 0) {
                if (!tag.empty()) tag += "  \xC2\xB7  ";
                tag += _group >= 0 ? trf(S_GROUP_TAG, s.label(g, _group)) : std::string(tr(S_ALL_GROUPS));
            }
            break;
        }
        case Mode::CLASSES:
            chip = std::string("[") + s.name(_lowerList) + ", " + s.name(_upperList) + ")";
            tag = trf(S_FREQ_TAG, s.name(_classFreqList));
            break;
        case Mode::SUMMARY: chip = tr(S_MODE_SUMMARY); break;
        case Mode::RANDVAR:
            chip = std::string("X  ") + s.name(_rvX);
            tag = std::string("P(X)  ") + s.name(_rvP);
            break;
    }
    const int chipW = textWidth(chip.c_str(), num) + 16;
    drawBox(layer, X + 6, Y + 2, X + 6 + chipW, Y + 19, FOCUS_FILL, 9, 1, ACCENT);
    drawText(layer, chip.c_str(), num, ACCENT_DARK, LV_TEXT_ALIGN_CENTER, X + 6, Y + 2 + (18 - numLh) / 2, X + 6 + chipW,
             Y + 19);
    std::string count;
    if (_sumStatus == SumStatus::OK)
        count = _mode == Mode::RANDVAR ? "E(X) = " + fmt(_rv.mean, 6) : "n = " + fmt(_sumText ? _catTotal : _sum.n, 10);
    const int countW = count.empty() ? 0 : textWidth(count.c_str(), label);
    if (!count.empty())
        drawText(layer, count.c_str(), label, TEXT, LV_TEXT_ALIGN_RIGHT, X + 306 - countW, Y + 2 + (18 - labelLh) / 2,
                 X + 306, Y + 19);
    if (!tag.empty()) {
        const int tx = X + 14 + chipW, tmax = X + 306 - countW - 10 - tx;
        tag = fitHead(tag, label, tmax);
        drawText(layer, tag.c_str(), label, MUTED, LV_TEXT_ALIGN_LEFT, tx, Y + 2 + (18 - labelLh) / 2, tx + tmax, Y + 19);
    }
    drawHLine(layer, X, X + SCREEN_W - 1, Y + STATS_HEAD_H - 1, RULE);

    Line lines[MAX_LINES];
    const int count2 = buildLines(lines, MAX_LINES);
    _statsTop = std::max(0, std::min(_statsTop, count2 - LINES_VISIBLE));
    for (int i = 0; i < LINES_VISIBLE; ++i) {
        const int k = _statsTop + i;
        if (k >= count2) break;
        drawLineRow(layer, lines[k], X, Y + STATS_HEAD_H + 1 + i * LINE_H);
    }
    if (count2 > LINES_VISIBLE) {
        const int track = LINES_VISIBLE * LINE_H - 2;
        const int h = std::max(10, track * LINES_VISIBLE / count2);
        const int y = Y + STATS_HEAD_H + 1 + (track - h) * _statsTop / std::max(1, count2 - LINES_VISIBLE);
        drawBox(layer, X + SCROLL_X, y, X + SCROLL_X + 2, y + h - 1, FAINT, 1);
    }
}

// One result line at y: a heading, a note, or label · symbol · value.
void StatisticsApp::drawLineRow(lv_layer_t* layer, const Line& l, int X, int y) {
    const lv_font_t* label = prose(12);
    const lv_font_t* num = prose(14);
    const int labelLh = lv_font_get_line_height(label), numLh = lv_font_get_line_height(num);
    const int ly = y + (LINE_H - labelLh) / 2;
    if (l.kind == Line::HEADING) {
        const lv_font_t* f = prose(10);
        const int w = textWidth(l.label.c_str(), f);
        drawText(layer, l.label.c_str(), f, ACCENT, LV_TEXT_ALIGN_LEFT, X + 8, y + 4, X + 12 + w, y + LINE_H);
        drawHLine(layer, X + 14 + w, X + 306, y + 10, GRID);
        return;
    }
    if (l.kind == Line::CELLS_HEAD || l.kind == Line::CELLS) {
        // A table row: a name, then 3 to 5 right-aligned columns ending at
        // these x (count tables and group means: 3; comparisons: 4; ANOVA: 5).
        static constexpr int R3[3] = {196, 251, 306}, W3[3] = {52, 52, 52};
        static constexpr int R4[4] = {138, 190, 242, 306}, W4[4] = {48, 48, 48, 56};
        static constexpr int R5[5] = {120, 146, 196, 246, 306}, W5[5] = {52, 22, 46, 46, 56};
        const int cols = l.cols == 5 ? 5 : l.cols == 4 ? 4 : 3;
        const int* COL_R = cols == 5 ? R5 : cols == 4 ? R4 : R3;
        const int* COL_W = cols == 5 ? W5 : cols == 4 ? W4 : W3;
        const bool head = l.kind == Line::CELLS_HEAD;
        const lv_font_t* f = head ? prose(10) : label;
        const int fh = lv_font_get_line_height(f);
        const int fy = y + (LINE_H - fh) / 2;
        const int nameRight = COL_R[0] - COL_W[0] - 4;
        const std::string name = fitHead(l.label, f, nameRight - 8);
        drawText(layer, name.c_str(), f, head ? MUTED : TEXT, LV_TEXT_ALIGN_LEFT, X + 8, fy, X + nameRight, fy + fh);
        size_t from = 0;
        for (int c = 0; c < cols; ++c) {
            const size_t tab = l.value.find('\t', from);
            const std::string cell = l.value.substr(from, tab == std::string::npos ? std::string::npos : tab - from);
            from = tab == std::string::npos ? l.value.size() : tab + 1;
            if (cell.empty()) continue;
            std::string text = cell;
            if (!head) {   // a few pixels of air between columns; 1.86e−4 when even 3 digits do not fit
                const double v = std::strtod(cell.c_str(), nullptr);
                text = fitNumber(v, 6, f, COL_W[c] - 5);
                if (textWidth(text.c_str(), f) > COL_W[c] - 2 && std::isfinite(v) && v != 0.0) {
                    const int e = static_cast<int>(std::floor(std::log10(std::fabs(v))));
                    char m[16];
                    std::snprintf(m, sizeof(m), "%.2f", v / std::pow(10.0, e));
                    text = withMinus(m) + "e" + (e < 0 ? MINUS : "") + std::to_string(std::abs(e));
                }
            }
            const bool emph = !head && (l.emph >> c & 1);
            const uint32_t ink = head ? MUTED : emph ? ACCENT_DARK : (c == 0 ? TEXT : MUTED);
            drawText(layer, text.c_str(), f, ink, LV_TEXT_ALIGN_RIGHT, X + COL_R[c] - COL_W[c], fy, X + COL_R[c], fy + fh);
        }
        if (head) drawHLine(layer, X + 8, X + 306, y + LINE_H - 1, GRID);
        return;
    }
    if (l.kind != Line::VALUE) {
        drawText(layer, l.label.c_str(), label, l.kind == Line::WARNING ? WARN_TEXT : MUTED, LV_TEXT_ALIGN_LEFT,
                 X + 8, ly, X + 306, ly + 2 * labelLh);
        return;
    }
    const int lw = textWidth(l.label.c_str(), label);
    drawText(layer, l.label.c_str(), label, TEXT, LV_TEXT_ALIGN_LEFT, X + 8, ly, X + 8 + lw, ly + labelLh);
    int sx = X + 8 + lw + 6;
    if (!l.symbol.empty()) {
        const int sw = textWidth(l.symbol.c_str(), label);
        drawText(layer, l.symbol.c_str(), label, MUTED, LV_TEXT_ALIGN_LEFT, sx, ly, sx + sw, ly + labelLh);
        if (l.bar) drawHLine(layer, sx, sx + sw - 1, ly + 2, MUTED);   // x̄
        sx += sw + 6;
    }
    const int valueLeft = std::max(sx, X + 150);
    const std::string v = l.value.empty() ? fitNumber(l.number, 10, num, X + 306 - valueLeft) : l.value;
    const int vy = y + (LINE_H - numLh) / 2;
    drawText(layer, v.c_str(), num, TEXT, LV_TEXT_ALIGN_RIGHT, valueLeft, vy, X + 306, vy + numLh);
}

void StatisticsApp::keyStats(const KeyEvent& ev) {
    switch (ev.code) {
        case KeyCode::UP:
            if (_statsTop > 0) --_statsTop;
            else if (ev.action == KeyAction::PRESS) { _tabsFocused = true; invalidateAll(); refreshFooter(); return; }
            break;
        case KeyCode::DOWN: {
            Line lines[MAX_LINES];
            if (_statsTop < buildLines(lines, MAX_LINES) - LINES_VISIBLE) ++_statsTop;
            break;
        }
        case KeyCode::LEFT: case KeyCode::RIGHT: {
            // ←→ walk through the groups when a text list splits the values,
            // otherwise through the lists; classes and x̄/s/n stay put.
            if (ev.action != KeyAction::PRESS || _mode != Mode::VALUES) return;
            const int dir = ev.code == KeyCode::RIGHT ? 1 : -1;
            const int g = groupList();
            if (g >= 0) {
                const int n = ListStore::instance().labelCount(g) + 1;   // every group, then each label
                _group = (_group + 1 + dir + n) % n - 1;
            } else {
                _valuesList = (_valuesList + dir + ListStore::kMaxLists) % ListStore::kMaxLists;
                if (_valuesList == _freqList) _freqList = -1;
            }
            _statsTop = 0;
            _sumDirty = true;
            break;
        }
        case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action == KeyAction::PRESS) { _datasetFocus = 0; openOverlay(Overlay::DATASET); }
            return;
        default: return;
    }
    if (_stats) lv_obj_invalidate(_stats);
    refreshFooter();
}

// ════════════════════════════════════════════════════════════════════════════
// Overlays
// ════════════════════════════════════════════════════════════════════════════

void StatisticsApp::openOverlay(Overlay kind) {
    _overlayKind = kind;
    setHidden(_overlay, false);
    setHidden(_table, true);
    setHidden(_stats, true);
    setHidden(_graph, true);
    setHidden(_tests, true);
    invalidateAll();
    refreshFooter();
}

void StatisticsApp::closeOverlay() {
    _overlayKind = Overlay::NONE;
    setHidden(_overlay, true);
    showTab(_tab);
}

bool StatisticsApp::menuEnabled(Overlay menu, int item) const {
    const ListStore& s = ListStore::instance();
    const int rows = s.rows(_list);
    if (menu == Overlay::MENU) {
        switch (item) {
            case 0: return s.has(_list, _row);   // exclude / include
            case 1: case 2: return _row < rows;  // insert, delete
            default: return true;                // list options
        }
    }
    switch (item) {
        case 1: case 2: return s.kind(_list) == ListKind::Numeric || rows == 0;   // formula, random
        case 3: case 4: case 6: return rows > 0;                                  // sort, clear
        case 5: return rows == 0;                                                 // kind
        default: return true;                                             // rename, clear all
    }
}

void StatisticsApp::openListMenu() {
    _menuFocus = 0;
    openOverlay(Overlay::LIST_MENU);
}

// Cell menu.
void StatisticsApp::menuActivate() {
    ListStore& s = ListStore::instance();
    if (!menuEnabled(Overlay::MENU, _menuFocus)) return;
    switch (_menuFocus) {
        case 0: s.setMuted(_list, _row, !s.muted(_list, _row)); break;
        case 1: s.insertRow(_list, _row); break;
        case 2: s.deleteRow(_list, _row); break;
        default: openListMenu(); return;
    }
    dataChanged();
    closeOverlay();
}

// List menu.
void StatisticsApp::listMenuActivate() {
    ListStore& s = ListStore::instance();
    if (!menuEnabled(Overlay::LIST_MENU, _menuFocus)) return;
    switch (_menuFocus) {
        case 0:
            _nameLen = 0;
            _name[0] = '\0';
            _nameError = 0;
            openOverlay(Overlay::RENAME);
            return;
        case 1:
            _formula.clear();
            _formulaError = 0;
            openOverlay(Overlay::FORMULA);
            return;
        case 2: openRandom(); return;
        case 3: s.sort(_list, false); break;
        case 4: s.sort(_list, true); break;
        case 5:
            s.setKind(_list, s.kind(_list) == ListKind::Numeric ? ListKind::Categorical : ListKind::Numeric);
            break;
        case 6: s.clearList(_list); _row = 0; break;
        default: openOverlay(Overlay::CONFIRM_CLEAR_ALL); return;
    }
    dataChanged();
    closeOverlay();
}

void StatisticsApp::drawOverlay(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_overlay) return;
    lv_area_t a;
    lv_obj_get_coords(_overlay, &a);
    const int X = a.x1, Y = a.y1;
    const ListStore& s = ListStore::instance();
    const lv_font_t* item = prose(14);
    const int itemLh = lv_font_get_line_height(item);
    drawBox(layer, a.x1, a.y1, a.x2, a.y2, 0xFFFFFF, 0);
    switch (_overlayKind) {
        case Overlay::MENU: case Overlay::LIST_MENU: {
            const bool listMenu = _overlayKind == Overlay::LIST_MENU;
            const std::string head =
                listMenu ? std::string(tr(S_LIST_MENU_TITLE)) + "  \xC2\xB7  " + s.name(_list)
                         : std::string(tr(S_MENU_TITLE)) + "  \xC2\xB7  " + s.name(_list) + "(" +
                               std::to_string(_row + 1) + ")";
            drawText(layer, head.c_str(), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 4, X + 300, Y + 17);
            const int count = listMenu ? NUM_LIST_MENU : NUM_CELL_MENU;
            const bool textList = s.kind(_list) == ListKind::Categorical;
            for (int i = 0; i < count; ++i) {
                const bool last = i == count - 1;   // set apart below a rule
                // Eight rows (the list menu) fit in the panel with a tighter pitch.
                const int pitch = count > 7 ? ITEM_H - 2 : ITEM_H, y0 = count > 7 ? 18 : ITEM_Y0;
                const int y = Y + y0 + i * pitch + (last ? (count > 7 ? 4 : 6) : 0);
                const bool focus = i == _menuFocus;
                std::string text;
                if (listMenu) {
                    switch (i) {
                        case 0: text = trf(S_MENU_RENAME, s.name(_list)); break;
                        case 1: text = tr(S_MENU_FORMULA); break;
                        case 2: text = tr(S_MENU_RANDOM); break;
                        case 3: text = tr(S_MENU_SORT_UP); break;
                        case 4: text = tr(S_MENU_SORT_DOWN); break;
                        case 5: text = tr(textList ? S_MENU_MAKE_NUMBERS : S_MENU_MAKE_TEXT); break;
                        case 6: text = trf(S_MENU_CLEAR_LIST, s.name(_list)); break;
                        default: text = tr(S_MENU_CLEAR_ALL); break;
                    }
                } else {
                    switch (i) {
                        case 0: text = tr(s.muted(_list, _row) ? S_MENU_INCLUDE : S_MENU_EXCLUDE); break;
                        case 1: text = tr(S_MENU_INSERT); break;
                        case 2: text = trf(S_MENU_DELETE, s.name(_list)); break;
                        default: text = trf(S_MENU_LIST_OPTIONS, s.name(_list)); break;
                    }
                }
                const bool enabled = menuEnabled(_overlayKind, i);
                if (last) drawHLine(layer, X + 10, X + 310, y - 4, GRID);
                if (focus) drawBox(layer, X + 4, y, X + 315, y + ITEM_H - 2, FOCUS_FILL, 4, 2, ACCENT);
                const int ty = y + (ITEM_H - 1 - itemLh) / 2;
                drawText(layer, text.c_str(), item, !enabled ? FAINT : focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT,
                         X + 12, ty, X + 308, ty + itemLh);
            }
            break;
        }
        case Overlay::CONFIRM_CLEAR_ALL:
            drawText(layer, tr(S_CONFIRM_TITLE), item, TEXT, LV_TEXT_ALIGN_CENTER, X + 10, Y + 46, X + 310, Y + 64);
            drawText(layer, tr(S_CONFIRM_BODY), prose(12), MUTED, LV_TEXT_ALIGN_CENTER, X + 10, Y + 74, X + 310, Y + 90);
            drawText(layer, tr(S_CONFIRM_KEEP), prose(12), MUTED, LV_TEXT_ALIGN_CENTER, X + 10, Y + 92, X + 310, Y + 108);
            break;
        case Overlay::DATASET: {
            drawText(layer, tr(S_DATASET_TITLE), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 4, X + 300, Y + 17);
            // How the data is given, then its fields (four for values, three otherwise).
            Str labels[5] = {S_FIELD_MODE, S_DATASET_VALUES, S_DATASET_FREQ, S_FIELD_GROUPS, S_FIELD_PAIRED};
            if (_mode == Mode::CLASSES) { labels[1] = S_FIELD_FROM; labels[2] = S_FIELD_TO; labels[3] = S_DATASET_FREQ; }
            if (_mode == Mode::SUMMARY) { labels[1] = S_FIELD_MEAN; labels[2] = S_FIELD_SD; labels[3] = S_FIELD_N; }
            if (_mode == Mode::RANDVAR) { labels[1] = S_FIELD_RV_X; labels[2] = S_FIELD_RV_P; }
            const int rows = datasetRows();
            const int rowH = rows > 4 ? ITEM_H + 1 : ITEM_H + 3;
            for (int i = 0; i < rows; ++i) {
                const int y = Y + ITEM_Y0 + i * rowH + (i > 0 ? 4 : 0);
                const bool focus = i == _datasetFocus;
                const bool typing = focus && _fieldTyping;
                if (i == 1) drawHLine(layer, X + 10, X + 310, y - 4, GRID);
                if (focus) drawBox(layer, X + 4, y, X + 315, y + ITEM_H - 2, typing ? TYPING_FILL : FOCUS_FILL, 4, 2, ACCENT);
                const int ty = y + (ITEM_H - 1 - itemLh) / 2;
                drawText(layer, tr(labels[i]), item, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 12, ty, X + 200,
                         ty + itemLh);
                std::string value;
                bool arrows = true;
                if (i == 0) {
                    static const Str modes[] = {S_MODE_VALUES, S_MODE_CLASSES, S_MODE_SUMMARY, S_MODE_RV};
                    value = tr(modes[static_cast<int>(_mode)]);
                } else if (_mode == Mode::SUMMARY) {
                    arrows = false;
                    const double v = _given[i - 1];
                    value = typing ? entryText(_buf, _len) : std::isnan(v) ? std::string("\xE2\x80\x94") : fmt(v, 10);
                } else {
                    const int l = _mode == Mode::CLASSES ? (i == 1 ? _lowerList : i == 2 ? _upperList : _classFreqList)
                                : _mode == Mode::RANDVAR ? (i == 1 ? _rvX : _rvP)
                                                         : (i == 1 ? _valuesList : i == 2 ? _freqList
                                                                       : i == 3 ? _groupList : _pairList);
                    value = l < 0 ? tr(S_NONE) : s.name(l);
                }
                if (arrows) value = "\xE2\x97\x82  " + value + "  \xE2\x96\xB8";
                const int right = typing ? X + 296 : X + 306;
                drawText(layer, value.c_str(), item, TEXT, LV_TEXT_ALIGN_RIGHT, X + 120, ty, right, ty + itemLh);
                if (typing) drawBox(layer, X + 299, ty + itemLh - 3, X + 305, ty + itemLh - 2, ACCENT, 0);
            }
            static const Str explains[] = {S_EXPLAIN_VALUES, S_EXPLAIN_CLASSES, S_EXPLAIN_SUMMARY, S_EXPLAIN_RV};
            const Str explain = explains[static_cast<int>(_mode)];
            const int ey = Y + ITEM_Y0 + rows * rowH + 10;
            drawText(layer, tr(explain), prose(12), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, ey, X + 310, Y + CONTENT_H - 2);
            break;
        }
        case Overlay::RENAME: case Overlay::FORMULA: drawEditor(layer, X, Y); break;
        case Overlay::RANDOM: drawRandom(layer, X, Y); break;
        case Overlay::TEST_LIST: drawTestList(layer, X, Y); break;
        case Overlay::TEST_INPUTS: drawTestInputs(layer, X, Y); break;
        case Overlay::GRAPH_TYPES: {
            drawText(layer, tr(S_GRAPH_TYPES_TITLE), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 4, X + 300, Y + 17);
            const Str* names = GRAPH_NAMES;
            int shown = 0;
            for (int i = 0; i < NUM_GRAPH_TYPES; ++i) shown += graphApplies(static_cast<GraphType>(i)) ? 1 : 0;
            const int pitch = shown > 6 ? ITEM_H + 1 : ITEM_H + 4;   // seven rows still fit
            int row = 0;
            for (int i = 0; i < NUM_GRAPH_TYPES; ++i) {
                if (!graphApplies(static_cast<GraphType>(i))) continue;
                const int y = Y + ITEM_Y0 + row++ * pitch;
                const bool focus = i == _typeFocus;
                if (focus) drawBox(layer, X + 4, y, X + 315, y + ITEM_H + 1, FOCUS_FILL, 4, 2, ACCENT);
                const int ty = y + (ITEM_H + 2 - itemLh) / 2;
                const bool rv = _mode == Mode::RANDVAR;
                drawText(layer, tr(rv ? S_GRAPH_PROB : names[i]), item, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT,
                         X + 12, ty, X + 175, ty + itemLh);
                const int sy = y + (ITEM_H + 2 - lv_font_get_line_height(prose(12))) / 2;
                drawText(layer, tr(rv ? S_DESC_PROB : GRAPH_DESCS[i]), prose(12), MUTED, LV_TEXT_ALIGN_RIGHT, X + 150, sy,
                         X + 306, sy + lv_font_get_line_height(prose(12)));
            }
            break;
        }
        case Overlay::GRAPH_OPTIONS: {
            const Str* names = GRAPH_NAMES;
            const std::string title =
                trf(S_GRAPH_OPTIONS_TITLE, tr(_mode == Mode::RANDVAR ? S_GRAPH_PROB : names[static_cast<int>(_shownType)]));
            drawText(layer, title.c_str(), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 4, X + 300, Y + 17);
            int opts[MAX_GRAPH_OPTIONS];
            const int n = graphOptions(opts);
            for (int i = 0; i < n; ++i) {
                const int o = opts[i];
                const bool last = o == OPT_DATASET;
                const int y = Y + ITEM_Y0 + i * (ITEM_H + 3) + (last && n > 1 ? 6 : 0);
                const bool focus = i == _optionFocus;
                const bool typing = focus && _fieldTyping;
                if (last && n > 1) drawHLine(layer, X + 10, X + 310, y - 4, GRID);
                if (focus) drawBox(layer, X + 4, y, X + 315, y + ITEM_H - 2, typing ? TYPING_FILL : FOCUS_FILL, 4, 2, ACCENT);
                const int ty = y + (ITEM_H - 1 - itemLh) / 2;
                static const Str labels[] = {S_OPT_WIDTH, S_OPT_START, S_OPT_HEIGHTS, S_OPT_POLYGON, S_OPT_OUTLIERS,
                                             S_OPT_LEAF, S_OPT_DATASET};
                drawText(layer, tr(labels[o]), item, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 12, ty, X + 200,
                         ty + itemLh);
                std::string value;
                switch (o) {
                    case OPT_WIDTH: case OPT_START: {
                        const double v = o == OPT_WIDTH ? _binWidth : _binStart;
                        const double a2 = o == OPT_WIDTH ? _autoWidth : _hist.start;
                        if (typing) value = entryText(_buf, _len);
                        else if (std::isnan(v)) value = std::string(tr(S_OPT_AUTO)) + "  \xC2\xB7  " + fmt(a2, 8);
                        else value = fmt(v, 10);
                        break;
                    }
                    case OPT_HEIGHTS: value = "\xE2\x97\x82  " + std::string(tr(_percent ? S_OPT_PERCENT : S_OPT_COUNT)) + "  \xE2\x96\xB8"; break;
                    case OPT_POLYGON: value = "\xE2\x97\x82  " + std::string(tr(_polygon ? S_OPT_ON : S_OPT_OFF)) + "  \xE2\x96\xB8"; break;
                    case OPT_LEAF:
                        value = "\xE2\x97\x82  " +
                                (std::isnan(_leafUnit) ? std::string(tr(S_OPT_AUTO)) + "  \xC2\xB7  " + fmt(_stem.unit, 8)
                                                       : fmt(_leafUnit, 8)) +
                                "  \xE2\x96\xB8";
                        break;
                    case OPT_OUTLIERS:
                        value = "\xE2\x97\x82  " + std::string(tr(_modifiedBox ? S_OPT_RULE : S_OPT_MINMAX)) + "  \xE2\x96\xB8";
                        break;
                    default: break;
                }
                const int right = typing ? X + 296 : X + 306;
                if (!value.empty())
                    drawText(layer, value.c_str(), item, TEXT, LV_TEXT_ALIGN_RIGHT, X + 120, ty, right, ty + itemLh);
                if (typing) drawBox(layer, X + 299, ty + itemLh - 3, X + 305, ty + itemLh - 2, ACCENT, 0);
            }
            if (n == 1)
                drawText(layer, tr(S_OPT_NONE_HERE), prose(12), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + ITEM_Y0 + ITEM_H + 12,
                         X + 310, Y + CONTENT_H - 2);
            break;
        }
        case Overlay::NONE: break;
    }
}

// ←→ on a dataset row. Lists are offered only where they make sense: a
// frequency is a number list, a split is a text list, classes need numbers.
void StatisticsApp::changeDatasetField(int dir) {
    const ListStore& s = ListStore::instance();
    const int n = ListStore::kMaxLists;
    // The next list after `cur` (none = −1 when allowed) that `ok` accepts.
    auto next = [&](int cur, bool allowNone, auto ok) {
        int pos = cur + 1;   // none, L1 … L20 as 0 … 20
        for (int k = 0; k <= n; ++k) {
            pos = (pos + dir + n + 1) % (n + 1);
            if (pos == 0 ? allowNone : ok(pos - 1)) return pos - 1;
        }
        return cur;
    };
    auto numeric = [&](int l) { return s.kind(l) == ListKind::Numeric; };
    if (_datasetFocus == 0) {
        _mode = static_cast<Mode>((static_cast<int>(_mode) + dir + 4) % 4);
    } else if (_mode == Mode::VALUES) {
        if (_datasetFocus == 1) {
            _valuesList = next(_valuesList, false, [](int) { return true; });
            if (_valuesList == _freqList) _freqList = -1;
            if (_valuesList == _groupList) _groupList = -1;
            if (_valuesList == _pairList) _pairList = -1;
        } else if (_datasetFocus == 2) {
            _freqList = next(_freqList, true, [&](int l) { return l != _valuesList && numeric(l); });
        } else if (_datasetFocus == 3) {
            _groupList = next(_groupList, true, [&](int l) { return l != _valuesList && !numeric(l); });
            _group = -1;
        } else {
            _pairList = next(_pairList, true, [&](int l) { return l != _valuesList && numeric(l); });
        }
    } else if (_mode == Mode::CLASSES) {
        int& l = _datasetFocus == 1 ? _lowerList : _datasetFocus == 2 ? _upperList : _classFreqList;
        l = next(l, false, numeric);
    } else if (_mode == Mode::RANDVAR) {
        int& l = _datasetFocus == 1 ? _rvX : _rvP;
        l = next(l, false, numeric);
    }
    _sumDirty = true;
    _statsTop = 0;
}

void StatisticsApp::commitField() {
    if (!_fieldTyping) return;
    _fieldTyping = false;
    double v = 0.0;
    bool empty = false;
    if (!parseEntry(_buf, v, empty)) return;   // unparsable: the old value stays
    _given[_datasetFocus - 1] = empty ? NAN : v;
    _sumDirty = true;
}

void StatisticsApp::keyOverlay(const KeyEvent& ev) {
    const bool press = ev.action == KeyAction::PRESS;
    ListStore& s = ListStore::instance();
    switch (_overlayKind) {
        case Overlay::MENU: case Overlay::LIST_MENU: {
            const int count = _overlayKind == Overlay::LIST_MENU ? NUM_LIST_MENU : NUM_CELL_MENU;
            if (ev.code == KeyCode::UP || ev.code == KeyCode::DOWN) {
                // Skips the items that do not apply here; the last one always does.
                const int step = ev.code == KeyCode::UP ? count - 1 : 1;
                int next = _menuFocus;
                do { next = (next + step) % count; } while (next != _menuFocus && !menuEnabled(_overlayKind, next));
                _menuFocus = next;
            } else if (isExe(ev) && press) {
                if (_overlayKind == Overlay::LIST_MENU) listMenuActivate();
                else menuActivate();
                return;
            } else if (ev.code == KeyCode::TOOLBOX && press) { closeOverlay(); return; }
            else return;
            break;
        }
        case Overlay::RENAME: keyRename(ev); return;
        case Overlay::FORMULA: keyFormula(ev); return;
        case Overlay::RANDOM: keyRandom(ev); return;
        case Overlay::TEST_LIST: keyTestList(ev); return;
        case Overlay::TEST_INPUTS: keyTestInputs(ev); return;
        case Overlay::CONFIRM_CLEAR_ALL:
            if (!press || !isExe(ev)) return;
            for (int l = 0; l < ListStore::kMaxLists; ++l) s.clearList(l);
            _row = 0;
            dataChanged();
            closeOverlay();
            return;
        case Overlay::DATASET: {
            (void)s;
            const bool numberField = _mode == Mode::SUMMARY && _datasetFocus > 0;
            const bool entryKey = keyCodeDigitValue(ev.code) >= 0 || ev.code == KeyCode::DOT || ev.code == KeyCode::EXP ||
                                  ev.code == KeyCode::NEGATE || ev.code == KeyCode::SUB;
            if (numberField && (entryKey || ev.code == KeyCode::DEL)) {
                if (!_fieldTyping) {
                    if (ev.code == KeyCode::EXP && press) return;
                    _fieldTyping = true;
                    _len = 0;
                    _buf[0] = '\0';
                    const double v = _given[_datasetFocus - 1];
                    if (ev.code == KeyCode::DEL && !std::isnan(v)) {   // edit the value, as in a cell
                        std::snprintf(_buf, sizeof(_buf), "%.12g", v);
                        _len = static_cast<int>(std::strlen(_buf));
                    }
                }
                editBuffer(ev);
            } else if (ev.code == KeyCode::AC && _fieldTyping && press) {
                _len = 0;
                _buf[0] = '\0';
            } else if (ev.code == KeyCode::UP || ev.code == KeyCode::DOWN) {
                commitField();
                const int rows = datasetRows();
                _datasetFocus = (_datasetFocus + (ev.code == KeyCode::DOWN ? 1 : rows - 1)) % rows;
            } else if (ev.code == KeyCode::LEFT || ev.code == KeyCode::RIGHT) {
                if (!press || _fieldTyping) return;
                changeDatasetField(ev.code == KeyCode::RIGHT ? 1 : -1);
            } else if (isExe(ev) && press && _fieldTyping) {
                commitField();
            } else if ((isExe(ev) || ev.code == KeyCode::TOOLBOX) && press) {
                commitField();
                closeOverlay();
                return;
            } else {
                return;
            }
            break;
        }
        case Overlay::GRAPH_TYPES:
            if (ev.code == KeyCode::UP || ev.code == KeyCode::DOWN) {
                const int step = ev.code == KeyCode::UP ? NUM_GRAPH_TYPES - 1 : 1;
                int next = _typeFocus;
                do { next = (next + step) % NUM_GRAPH_TYPES; }
                while (next != _typeFocus && !graphApplies(static_cast<GraphType>(next)));
                _typeFocus = next;
            } else if (isExe(ev) && press) {
                if (!graphApplies(static_cast<GraphType>(_typeFocus))) return;
                _graphType = static_cast<GraphType>(_typeFocus);
                _graphDirty = true;
                _cursor = -1;
                closeOverlay();
                return;
            } else return;
            break;
        case Overlay::GRAPH_OPTIONS: {
            int opts[MAX_GRAPH_OPTIONS];
            const int n = graphOptions(opts);
            _optionFocus = std::min(_optionFocus, n - 1);
            const int o = opts[_optionFocus];
            const bool numberField = o == OPT_WIDTH || o == OPT_START;
            const bool entryKey = keyCodeDigitValue(ev.code) >= 0 || ev.code == KeyCode::DOT || ev.code == KeyCode::EXP ||
                                  ev.code == KeyCode::NEGATE || ev.code == KeyCode::SUB;
            double& field = o == OPT_WIDTH ? _binWidth : _binStart;
            if (numberField && (entryKey || ev.code == KeyCode::DEL)) {
                if (!_fieldTyping) {
                    if (ev.code == KeyCode::EXP && press) return;
                    _fieldTyping = true;
                    _len = 0;
                    _buf[0] = '\0';
                    if (ev.code == KeyCode::DEL && !std::isnan(field)) {   // edit the typed value
                        std::snprintf(_buf, sizeof(_buf), "%.12g", field);
                        _len = static_cast<int>(std::strlen(_buf));
                    }
                }
                editBuffer(ev);
            } else if (ev.code == KeyCode::AC && o == OPT_LEAF && press) {
                _leafUnit = NAN;   // back to automatic
                _graphDirty = true;
                _cursor = -1;
            } else if (ev.code == KeyCode::AC && numberField && press) {
                if (_fieldTyping) { _len = 0; _buf[0] = '\0'; }
                else { field = NAN; _graphDirty = true; _cursor = -1; }   // back to automatic
            } else if (ev.code == KeyCode::UP || ev.code == KeyCode::DOWN) {
                commitGraphField();
                _optionFocus = (_optionFocus + (ev.code == KeyCode::DOWN ? 1 : n - 1)) % n;
            } else if (ev.code == KeyCode::LEFT || ev.code == KeyCode::RIGHT) {
                if (!press || _fieldTyping) return;
                changeGraphOption(ev.code == KeyCode::RIGHT ? 1 : -1);
            } else if (isExe(ev) && press && _fieldTyping) {
                commitGraphField();
            } else if (isExe(ev) && press && o == OPT_DATASET) {
                _datasetFocus = 0;
                _overlayKind = Overlay::DATASET;
            } else if ((isExe(ev) || ev.code == KeyCode::TOOLBOX) && press) {
                commitGraphField();
                closeOverlay();
                return;
            } else {
                return;
            }
            break;
        }
        case Overlay::NONE: return;
    }
    if (_overlay) lv_obj_invalidate(_overlay);
    refreshFooter();
}

// ════════════════════════════════════════════════════════════════════════════
// Rename and formula editors
// ════════════════════════════════════════════════════════════════════════════

void StatisticsApp::drawEditor(lv_layer_t* layer, int X, int Y) {
    const ListStore& s = ListStore::instance();
    const lv_font_t* big = prose(14);
    const lv_font_t* small = prose(12);
    const int bigLh = lv_font_get_line_height(big), smallLh = lv_font_get_line_height(small);
    const bool rename = _overlayKind == Overlay::RENAME;
    const std::string title = trf(rename ? S_RENAME_TITLE : S_FORMULA_TITLE, s.name(_list));
    drawText(layer, title.c_str(), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 4, X + 300, Y + 17);

    // The field: a framed line with the entry and an underline caret.
    const int fx1 = X + 8, fx2 = X + 311, fy1 = Y + 22, fy2 = Y + 47;
    drawBox(layer, fx1, fy1, fx2, fy2, 0xFFFFFF, 4, 2, ACCENT);
    const int ty = fy1 + (fy2 - fy1 + 1 - bigLh) / 2;
    int tx = fx1 + 8;
    if (!rename) {   // "L3 =" before the formula
        const std::string lhs = std::string(s.name(_list)) + " =";
        const int w = textWidth(lhs.c_str(), big);
        drawText(layer, lhs.c_str(), big, MUTED, LV_TEXT_ALIGN_LEFT, tx, ty, tx + w, ty + bigLh);
        tx += w + 6;
    }
    const int maxW = fx2 - 16 - tx;
    std::string entry = rename ? std::string(_name, _nameLen) : formulaText();
    const bool placeholder = rename && entry.empty();
    if (placeholder) entry = s.name(_list);   // the current name, faint, until a key is typed
    entry = fitTail(entry, big, maxW);
    const int w = textWidth(entry.c_str(), big);
    drawText(layer, entry.c_str(), big, placeholder ? FAINT : TEXT, LV_TEXT_ALIGN_LEFT, tx, ty, tx + maxW, ty + bigLh);
    const int cx = placeholder ? tx : tx + w + 1;
    drawBox(layer, cx, ty + bigLh - 3, cx + 6, ty + bigLh - 2, ACCENT, 0);

    int y = fy2 + 8;
    // Help lines wrap at word boundaries (two lines at most) instead of being cut.
    auto line = [&](const std::string& text, uint32_t color) {
        lv_point_t size;
        lv_text_get_size(&size, text.c_str(), small, 0, 0, 300, LV_TEXT_FLAG_NONE);
        const int h = std::min<int>(size.y, 2 * smallLh);
        drawText(layer, text.c_str(), small, color, LV_TEXT_ALIGN_LEFT, X + 10, y, X + 310, y + h - 1);
        y += h + 5;
    };
    const int error = rename ? _nameError : _formulaError;
    if (error) {
        const char* arg = rename ? _name : _formulaErrorArg.c_str();
        line(std::strstr(tr(static_cast<Str>(error)), "%s") ? trf(static_cast<Str>(error), arg)
                                                             : std::string(tr(static_cast<Str>(error))),
             WARN_TEXT);
    }
    if (rename) {
        line(tr(S_RENAME_RULE), MUTED);
        return;
    }
    std::string names;
    for (int l = 0; l < ListStore::kMaxLists; ++l) {
        if (l == _list || s.rows(l) == 0 || s.kind(l) != ListKind::Numeric) continue;
        if (!names.empty()) names += ", ";
        names += s.name(l);
    }
    if (!names.empty()) line(trf(S_FORMULA_LISTS, names.c_str()), TEXT);
    line(tr(S_FORMULA_EXAMPLE), MUTED);
    line(tr(S_FORMULA_ONCE), MUTED);
}

void StatisticsApp::keyRename(const KeyEvent& ev) {
    if (ev.action != KeyAction::PRESS && ev.code != KeyCode::DEL) return;
    const char letter = letterOf(ev);
    const int digit = keyCodeDigitValue(ev.code);
    if (letter && letter != ' ') {
        if (_nameLen < NAME_LEN) { _name[_nameLen++] = letter; _name[_nameLen] = '\0'; }
    } else if (digit >= 0) {
        if (_nameLen > 0 && _nameLen < NAME_LEN) { _name[_nameLen++] = static_cast<char>('0' + digit); _name[_nameLen] = '\0'; }
    } else if (ev.code == KeyCode::DEL) {
        if (_nameLen > 0) _name[--_nameLen] = '\0';
    } else if (ev.code == KeyCode::AC) {
        _nameLen = 0;
        _name[0] = '\0';
    } else if (isExe(ev)) {
        applyRename();
        return;
    } else if (ev.code == KeyCode::TOOLBOX) {
        closeOverlay();
        return;
    } else {
        return;
    }
    _nameError = 0;
    if (_overlay) lv_obj_invalidate(_overlay);
}

void StatisticsApp::applyRename() {
    ListStore& s = ListStore::instance();
    const int other = _nameLen ? s.findList(_name) : -1;
    if (_nameLen == 0) _nameError = S_ERR_NAME_EMPTY;
    else if (other >= 0 && other != _list) _nameError = S_ERR_NAME_TAKEN;
    else if (!s.rename(_list, _name)) _nameError = S_ERR_NAME_EMPTY;
    else {
        dataChanged();
        closeOverlay();
        return;
    }
    if (_overlay) lv_obj_invalidate(_overlay);
}

std::string StatisticsApp::formulaText() const {
    std::string out;
    for (const FormulaItem& it : _formula) {
        switch (it.type) {
            case FormulaItem::NUMBER: out += entryText(it.text.c_str(), static_cast<int>(it.text.size())); break;
            case FormulaItem::NAME: case FormulaItem::CONSTANT: out += it.text; break;
            case FormulaItem::OPEN: out += "("; break;
            case FormulaItem::CLOSE: out += ")"; break;
            case FormulaItem::SQUARE: out += SUP2; break;
            case FormulaItem::OP:
                switch (it.op) {
                    case st::FormulaKind::Add: out += "+"; break;
                    case st::FormulaKind::Mul: out += "\xC3\x97"; break;
                    case st::FormulaKind::Div: out += "\xC3\xB7"; break;
                    case st::FormulaKind::Pow: out += "^"; break;
                    default: out += MINUS; break;   // Sub and Neg
                }
                break;
            case FormulaItem::FUNC: {
                static const char* const names[] = {"\xE2\x88\x9A(", "ln(", "log(", "exp(", "abs(", "sin(", "cos(", "tan("};
                out += names[static_cast<int>(it.func)];
                break;
            }
        }
    }
    return out;
}

void StatisticsApp::keyFormula(const KeyEvent& ev) {
    if (ev.action != KeyAction::PRESS && ev.code != KeyCode::DEL) return;
    using FK = st::FormulaKind;
    using FF = st::FormulaFunc;
    using numos::input::SemanticId;
    std::vector<FormulaItem>& f = _formula;
    FormulaItem* last = f.empty() ? nullptr : &f.back();
    const bool full = static_cast<int>(f.size()) >= MAX_FORMULA_ITEMS;
    auto add = [&](FormulaItem::Type type, FK op = FK::Add, FF func = FF::Sqrt) {
        if (full) return;
        FormulaItem it;
        it.type = type;
        it.op = op;
        it.func = func;
        f.push_back(it);
    };
    auto addText = [&](FormulaItem::Type type, const std::string& text, double value = 0.0) {
        if (full) return;
        FormulaItem it;
        it.type = type;
        it.text = text;
        it.value = value;
        f.push_back(it);
    };
    const bool inNumber = last && last->type == FormulaItem::NUMBER;
    const bool inName = last && last->type == FormulaItem::NAME;
    const bool afterE = inNumber && !last->text.empty() && last->text.back() == 'e';
    const char letter = letterOf(ev);
    const int digit = keyCodeDigitValue(ev.code);
    const auto semantic = static_cast<SemanticId>(ev.semanticId);

    if (letter && letter != ' ') {   // a list name: ALPHA L, 1 → L1
        if (inName) { if (static_cast<int>(last->text.size()) < NAME_LEN) last->text += letter; }
        else addText(FormulaItem::NAME, std::string(1, letter));
    } else if (digit >= 0) {
        const char c = static_cast<char>('0' + digit);
        if (inName) { if (static_cast<int>(last->text.size()) < NAME_LEN) last->text += c; }
        else if (inNumber) { if (last->text.size() < 16) last->text += c; }
        else addText(FormulaItem::NUMBER, std::string(1, c));
    } else if (ev.code == KeyCode::DOT) {
        if (!inNumber) addText(FormulaItem::NUMBER, "0.");
        else if (last->text.find_first_of(".e") == std::string::npos) last->text += '.';
    } else if (ev.code == KeyCode::EXP) {
        if (inNumber && last->text.find('e') == std::string::npos && last->text.find_first_of("0123456789") != std::string::npos)
            last->text += 'e';
    } else if (semantic == SemanticId::pow_e) {
        add(FormulaItem::FUNC, FK::Add, FF::Exp);
    } else if (semantic == SemanticId::absolute_value) {
        add(FormulaItem::FUNC, FK::Add, FF::Abs);
    } else {
        switch (ev.code) {
            case KeyCode::ADD: add(FormulaItem::OP, FK::Add); break;
            case KeyCode::SUB: case KeyCode::NEG: case KeyCode::NEGATE:
                if (afterE) last->text += '-';   // 2E−3
                else add(FormulaItem::OP, ev.code == KeyCode::SUB ? FK::Sub : FK::Neg);
                break;
            case KeyCode::MUL: add(FormulaItem::OP, FK::Mul); break;
            case KeyCode::DIV: case KeyCode::DIVIDE: add(FormulaItem::OP, FK::Div); break;
            case KeyCode::POW: add(FormulaItem::OP, FK::Pow); break;
            case KeyCode::SQUARE: add(FormulaItem::SQUARE); break;
            case KeyCode::LPAREN: add(FormulaItem::OPEN); break;
            case KeyCode::RPAREN: add(FormulaItem::CLOSE); break;
            case KeyCode::SQRT: add(FormulaItem::FUNC, FK::Add, FF::Sqrt); break;
            case KeyCode::LN: add(FormulaItem::FUNC, FK::Add, FF::Ln); break;
            case KeyCode::LOG: add(FormulaItem::FUNC, FK::Add, FF::Log); break;
            case KeyCode::SIN: add(FormulaItem::FUNC, FK::Add, FF::Sin); break;
            case KeyCode::COS: add(FormulaItem::FUNC, FK::Add, FF::Cos); break;
            case KeyCode::TAN: add(FormulaItem::FUNC, FK::Add, FF::Tan); break;
            case KeyCode::CONST_PI: addText(FormulaItem::CONSTANT, "\xCF\x80", 3.14159265358979323846); break;
            case KeyCode::CONST_E: addText(FormulaItem::CONSTANT, "e", 2.71828182845904523536); break;
            case KeyCode::DEL:
                if ((inNumber || inName) && last->text.size() > 1) last->text.pop_back();
                else if (!f.empty()) f.pop_back();
                break;
            case KeyCode::AC: f.clear(); break;
            case KeyCode::ENTER: case KeyCode::EXE: applyFormula(); return;
            case KeyCode::TOOLBOX: closeOverlay(); return;
            default: return;
        }
    }
    _formulaError = 0;
    if (_overlay) lv_obj_invalidate(_overlay);
}

// Builds the tokens (resolving list names), evaluates every row and replaces
// the list. A row is blank when an input is blank or the result is not
// defined there; it is excluded when an input value is excluded.
void StatisticsApp::applyFormula() {
    using FK = st::FormulaKind;
    ListStore& s = ListStore::instance();
    std::vector<st::FormulaToken> tokens;
    int open = 0;
    auto push = [&](FK kind, double value = 0.0, int list = -1, st::FormulaFunc func = st::FormulaFunc::Sqrt) {
        st::FormulaToken t;
        t.kind = kind;
        t.value = value;
        t.list = list;
        t.func = func;
        tokens.push_back(t);
    };
    _formulaError = 0;
    for (const FormulaItem& it : _formula) {
        switch (it.type) {
            case FormulaItem::NUMBER: {
                double v = 0.0;
                bool empty = false;
                if (!parseEntry(it.text.c_str(), v, empty) || empty) _formulaError = S_ERR_FORMULA_SYNTAX;
                push(FK::Number, v);
                break;
            }
            case FormulaItem::NAME: {
                const int l = s.findList(it.text.c_str());
                if (l < 0 && !_formulaError) { _formulaError = S_ERR_FORMULA_UNKNOWN; _formulaErrorArg = it.text; }
                else if (l >= 0 && s.kind(l) != ListKind::Numeric && !_formulaError) {
                    _formulaError = S_ERR_FORMULA_TEXT;
                    _formulaErrorArg = it.text;
                }
                push(FK::List, 0.0, l);
                break;
            }
            case FormulaItem::OP: push(it.op); break;
            case FormulaItem::FUNC: push(FK::Func, 0.0, -1, it.func); push(FK::LParen); ++open; break;
            case FormulaItem::OPEN: push(FK::LParen); ++open; break;
            case FormulaItem::CLOSE: push(FK::RParen); --open; break;
            case FormulaItem::CONSTANT: push(FK::Number, it.value); break;
            case FormulaItem::SQUARE: push(FK::Pow); push(FK::Number, 2.0); break;
        }
    }
    while (open-- > 0) push(FK::RParen);   // closing parentheses may be left out
    std::vector<st::FormulaToken> rpn;
    if (!_formulaError) {
        switch (st::compileFormula(tokens.data(), tokens.size(), rpn)) {
            case st::FormulaError::None: break;
            case st::FormulaError::Empty: _formulaError = S_ERR_FORMULA_EMPTY; break;
            case st::FormulaError::Parentheses: _formulaError = S_ERR_FORMULA_PARENS; break;
            case st::FormulaError::NoList: _formulaError = S_ERR_FORMULA_NOLIST; break;
            case st::FormulaError::TooLong: _formulaError = S_ERR_FORMULA_LONG; break;
            default: _formulaError = S_ERR_FORMULA_SYNTAX; break;
        }
    }
    if (_formulaError) {
        if (_overlay) lv_obj_invalidate(_overlay);
        return;
    }

    const std::vector<int> used = st::formulaLists(rpn);
    int rows = 0;
    for (int l : used) rows = std::max(rows, s.rows(l));
    std::vector<double, cas::PSRAMAllocator<double>> out(static_cast<size_t>(rows));
    std::vector<uint8_t, cas::PSRAMAllocator<uint8_t>> mute(static_cast<size_t>(rows), 0);
    const bool degrees = numos::angleModeIsDeg();
    int values = 0, undefined = 0;
    for (int r = 0; r < rows; ++r) {
        out[r] = st::evaluateFormula(rpn, r, storeLookup, &s, degrees);
        bool inputs = true;
        for (int l : used) {
            inputs = inputs && s.has(l, r);
            if (s.has(l, r) && s.muted(l, r)) mute[r] = 1;
        }
        if (!std::isnan(out[r])) ++values;
        else if (inputs) ++undefined;
    }
    if (s.kind(_list) != ListKind::Numeric) s.setKind(_list, ListKind::Numeric);   // empty text list
    if (!s.setValues(_list, out.data(), rows)) { _formulaError = S_ERR_FORMULA_LONG; if (_overlay) lv_obj_invalidate(_overlay); return; }
    for (int r = 0; r < rows; ++r)
        if (mute[r] && s.has(_list, r)) s.setMuted(_list, r, true);
    dataChanged();
    closeOverlay();
    std::string note = trf(S_NOTE_FILLED, s.name(_list), values);
    if (undefined > 0) note += "  \xC2\xB7  " + countText(undefined, S_NOTE_UNDEFINED_ONE, S_NOTE_UNDEFINED_MANY);
    setNote(note, undefined > 0);
}

// ════════════════════════════════════════════════════════════════════════════
// Keys
// ════════════════════════════════════════════════════════════════════════════

void StatisticsApp::handleKey(const KeyEvent& ev) {
    if (!_screen) return;
    if (ev.action != KeyAction::PRESS && ev.action != KeyAction::REPEAT) return;
    if (ev.action == KeyAction::PRESS && !_note.empty()) {
        _note.clear();
        if (_table) lv_obj_invalidate(_table);
    }
    if (_overlayKind != Overlay::NONE) { keyOverlay(ev); return; }
    if (ev.action == KeyAction::PRESS) {
        // SHIFT+1 … SHIFT+4 (soft keys F1 … F4) open a tab directly, even
        // mid-entry (the entry is kept, as with EXE); GRAPH cycles the tabs.
        int target = -1;
        if (ev.code == KeyCode::F1) target = 0;
        else if (ev.code == KeyCode::F2) target = 1;
        else if (ev.code == KeyCode::F3) target = 2;
        else if (ev.code == KeyCode::F4) target = 3;
        else if (ev.code == KeyCode::GRAPH && !_typing) target = (static_cast<int>(_tab) + 1) % NUM_TABS;
        if (target >= 0) {
            commitTyping();
            _tabsFocused = false;
            showTab(static_cast<Tab>(target));
            return;
        }
        if (ev.code == KeyCode::TOOLBOX && !_typing) {
            if (_tab == Tab::DATA && _onHeader) openListMenu();
            else if (_tab == Tab::DATA) {
                // The first item that applies here: exclude needs a value,
                // row edits need a row inside the list.
                _menuFocus = 0;
                while (_menuFocus < NUM_CELL_MENU - 1 && !menuEnabled(Overlay::MENU, _menuFocus)) ++_menuFocus;
                openOverlay(Overlay::MENU);
            }
            else if (_tab == Tab::GRAPH) { ensureGraph(); _optionFocus = 0; _fieldTyping = false; openOverlay(Overlay::GRAPH_OPTIONS); }
            else if (_tab == Tab::TESTS) openTestInputs();
            else { _datasetFocus = 0; openOverlay(Overlay::DATASET); }
            return;
        }
    }
    if (_tabsFocused) { keyTabs(ev); return; }
    if (_tab == Tab::DATA && _onHeader) keyHeader(ev);
    else if (_tab == Tab::DATA) keyData(ev);
    else if (_tab == Tab::GRAPH) keyGraph(ev);
    else if (_tab == Tab::TESTS) keyTests(ev);
    else keyStats(ev);
}

void StatisticsApp::keyTabs(const KeyEvent& ev) {
    const int t = static_cast<int>(_tab);
    switch (ev.code) {
        case KeyCode::LEFT:  if (t > 0) showTab(static_cast<Tab>(t - 1)); return;
        case KeyCode::RIGHT: if (t < NUM_TABS - 1) showTab(static_cast<Tab>(t + 1)); return;
        case KeyCode::DOWN: case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action != KeyAction::PRESS && ev.code != KeyCode::DOWN) return;
            _tabsFocused = false;
            invalidateAll();
            refreshFooter();
            return;
        default: return;
    }
}

bool StatisticsApp::navigateBack() {
    if (!_screen) return false;
    switch (_overlayKind) {
        case Overlay::RANDOM:
            if (_fieldTyping) _fieldTyping = false;   // drop the entry, keep the panel
            else _overlayKind = Overlay::LIST_MENU;   // back to the list menu
            if (_overlay) lv_obj_invalidate(_overlay);
            refreshFooter();
            return true;
        case Overlay::CONFIRM_CLEAR_ALL: case Overlay::RENAME: case Overlay::FORMULA:
            _overlayKind = Overlay::LIST_MENU;   // back to the list menu they came from
            if (_overlay) lv_obj_invalidate(_overlay);
            refreshFooter();
            return true;
        case Overlay::DATASET:
            if (_fieldTyping) {   // drop the entry, keep the panel
                _fieldTyping = false;
                if (_overlay) lv_obj_invalidate(_overlay);
                return true;
            }
            closeOverlay();
            return true;
        case Overlay::MENU: case Overlay::LIST_MENU: case Overlay::GRAPH_TYPES: case Overlay::TEST_LIST:
            closeOverlay();
            return true;
        case Overlay::TEST_INPUTS:
            if (_fieldTyping) {   // drop the entry, keep the panel
                _fieldTyping = false;
                if (_overlay) lv_obj_invalidate(_overlay);
                refreshFooter();
                return true;
            }
            closeOverlay();
            return true;
        case Overlay::GRAPH_OPTIONS:
            if (_fieldTyping) {   // drop the entry, keep the panel
                _fieldTyping = false;
                if (_overlay) lv_obj_invalidate(_overlay);
                refreshFooter();
                return true;
            }
            closeOverlay();
            return true;
        case Overlay::NONE: break;
    }
    if (_typing) { cancelTyping(); scrollIntoView(); refreshFooter(); return true; }
    if (_tab == Tab::GRAPH && _cursor >= 0) {
        _cursor = -1;
        if (_graph) lv_obj_invalidate(_graph);
        refreshFooter();
        return true;
    }
    if (_tab != Tab::DATA) { _tabsFocused = false; showTab(Tab::DATA); return true; }
    if (_tabsFocused) { _tabsFocused = false; invalidateAll(); refreshFooter(); return true; }
    if (_onHeader) { _onHeader = false; _row = 0; scrollIntoView(); refreshFooter(); return true; }
    return false;
}

// ════════════════════════════════════════════════════════════════════════════
// Graph tab
// ════════════════════════════════════════════════════════════════════════════

bool StatisticsApp::graphApplies(GraphType t) const {
    if (_mode == Mode::SUMMARY) return false;
    if (_mode == Mode::RANDVAR) return t == GraphType::HISTOGRAM;   // P(X) bars
    if (_mode == Mode::CLASSES) return t == GraphType::HISTOGRAM || t == GraphType::BOX || t == GraphType::OGIVE;
    const bool text = ListStore::instance().kind(_valuesList) == ListKind::Categorical;
    if (text != (t == GraphType::BAR || t == GraphType::PIE)) return false;
    return t != GraphType::SCATTER || pairList() >= 0;
}

// The values of one group of the split, by the same row rules as the summary.
void StatisticsApp::gatherGroup(int label, PsVec<st::Weighted>& out) const {
    const ListStore& s = ListStore::instance();
    const int v = _valuesList, f = _freqList, g = groupList();
    const int rows = std::max({s.rows(v), f >= 0 ? s.rows(f) : 0, s.rows(g)});
    out.clear();
    for (int r = 0; r < rows; ++r) {
        if (!s.has(v, r) || !s.has(g, r) || (f >= 0 && !s.has(f, r))) continue;
        if (s.muted(v, r) || s.muted(g, r) || (f >= 0 && s.muted(f, r))) continue;
        if (static_cast<int>(s.value(g, r)) != label) continue;
        const double w = f < 0 ? 1.0 : s.value(f, r);
        if (!(w >= 0) || w != std::floor(w) || w > 1e9) continue;
        out.push_back({s.value(v, r), w});
    }
}

void StatisticsApp::ensureGraph() {
    ensureSummary();
    if (!_graphDirty && _graphGeneration == _sumGeneration) return;
    _graphDirty = false;
    _graphGeneration = _sumGeneration;
    _items.clear();
    _boxes.clear();
    _hist = st::Histogram();
    _stem = st::StemPlot();
    _qq = st::QQPlot();
    _groupsTotal = 0;
    _bands = 1;
    _unequalClasses = false;
    _dotUnit = 1;
    _listTop = 0;
    _shownType = _graphType;
    if (!graphApplies(_shownType)) {
        for (int t = 0; t < NUM_GRAPH_TYPES; ++t)
            if (graphApplies(static_cast<GraphType>(t))) { _shownType = static_cast<GraphType>(t); break; }
    }
    if (_cursor >= 0) _cursor = -1;
    if (_mode == Mode::SUMMARY) { _graphStatus = GraphStatus::SUMMARY_ONLY; return; }
    if (_sumStatus != SumStatus::OK) { _graphStatus = GraphStatus::NO_DATA; return; }
    _graphStatus = GraphStatus::OK;
    const bool classes = _mode == Mode::CLASSES || _mode == Mode::RANDVAR;   // P(X) bars are narrow classes
    const ListStore& s = ListStore::instance();
    // Split by a text list and showing every group: one row per group (up to 4).
    const bool split = !classes && groupList() >= 0 && _group < 0 &&
                       (_shownType == GraphType::HISTOGRAM || _shownType == GraphType::BOX ||
                        _shownType == GraphType::DOT);
    PsVec<st::Weighted> part;
    // Calls fn(row, values sorted) for each group with values; returns the rows made.
    auto forGroups = [&](auto&& fn) {
        const int g = groupList();
        _groupsTotal = s.labelCount(g);
        int made = 0;
        for (int k = 0; k < _groupsTotal && made < MAX_BOXES; ++k) {
            gatherGroup(k, part);
            double n = 0;
            for (const st::Weighted& w : part) n += w.w;
            if (!(n > 0)) continue;   // a label with no values left
            std::stable_sort(part.begin(), part.end(),
                             [](const st::Weighted& a, const st::Weighted& b) { return a.x < b.x; });
            _boxLabel[made] = k;
            _bandTotal[made] = n;
            fn(made, part);
            ++made;
        }
        return made;
    };
    // Bins of the pooled values (automatic or typed); false when there is no histogram.
    auto bin = [&]() {
        st::autoBins(_data.data(), _data.size(), _autoStart, _autoWidth);
        const double width = std::isnan(_binWidth) ? _autoWidth : _binWidth;
        double start = _binStart;
        if (std::isnan(start)) {
            start = _autoStart;
            if (!std::isnan(_binWidth) && !_data.empty()) {
                const double q = _data.front().x / width;
                const double r = std::round(q);
                start = (std::fabs(q - r) <= 1e-9 * std::max(1.0, std::fabs(q)) ? r : std::floor(q)) * width;
                if (start == 0.0) start = 0.0;
            }
        }
        _hist = st::histogram(_data.data(), _data.size(), start, width);
        if (_hist.status == st::Histogram::TOO_MANY_BINS) { _graphStatus = GraphStatus::TOO_MANY_BINS; return false; }
        if (_hist.status != st::Histogram::OK) {
            _graphStatus = _hist.below > 0 ? GraphStatus::ALL_BELOW : GraphStatus::NO_DATA;
            return false;
        }
        return true;
    };
    switch (_shownType) {
        case GraphType::HISTOGRAM: {
            if (classes) {
                double w0 = NAN;
                for (const st::ClassData& c : _classes) {
                    const double w = c.upper - c.lower;
                    if (std::isnan(w0)) w0 = w;
                    else if (std::fabs(w - w0) > 1e-9 * std::fabs(w0)) _unequalClasses = true;
                    _items.push_back({-1, 0, c.lower, c.f, c.upper});
                }
                if (_items.empty()) _graphStatus = GraphStatus::NO_DATA;
                break;
            }
            if (!bin()) break;
            const double start = _hist.start, width = _hist.width;
            if (split) {   // the pooled bins for every group
                _bands = forGroups([&](int b, PsVec<st::Weighted>& d) {
                    const st::Histogram h = st::histogram(d.data(), d.size(), start, width);
                    for (int k = 0; k < _hist.bins; ++k)
                        _items.push_back({b, 0, start + k * width, k < h.bins ? h.counts[k] : 0.0, start + (k + 1) * width});
                });
                if (_bands == 0) { _bands = 1; _graphStatus = GraphStatus::NO_DATA; }
                break;
            }
            for (int k = 0; k < _hist.bins; ++k)
                _items.push_back({-1, 0, start + k * width, _hist.counts[k], start + (k + 1) * width});
            break;
        }
        case GraphType::OGIVE: {
            // (lower edge, 0), then the total so far at each upper edge.
            double cum = 0;
            if (classes) {
                if (_classes.empty()) { _graphStatus = GraphStatus::NO_DATA; break; }
                _items.push_back({-1, 0, _classes.front().lower, 0.0, 0.0});
                for (const st::ClassData& c : _classes) {
                    cum += c.f;
                    _items.push_back({-1, 0, c.upper, cum, 0.0});
                }
                break;
            }
            if (!bin()) break;
            cum = _hist.below;   // values before the start still count
            _items.push_back({-1, 0, _hist.start, cum, 0.0});
            for (int k = 0; k < _hist.bins; ++k) {
                cum += _hist.counts[k];
                _items.push_back({-1, 0, _hist.start + (k + 1) * _hist.width, cum, 0.0});
            }
            break;
        }
        case GraphType::BOX: {
            if (classes) {
                _boxes.push_back(st::boxPlotFromClasses(_grouped));
                _boxLabel[0] = -1;
            } else if (split) {
                forGroups([&](int, PsVec<st::Weighted>& d) {
                    _boxes.push_back(st::boxPlot(d.data(), d.size(), _modifiedBox));
                });
            } else {
                _boxes.push_back(st::boxPlot(_data.data(), _data.size(), _modifiedBox));
                _boxLabel[0] = groupList() >= 0 ? _group : -1;
            }
            if (_boxes.empty() || !_boxes[0].ok) { _boxes.clear(); _graphStatus = GraphStatus::NO_DATA; break; }
            _bands = static_cast<int>(_boxes.size());
            // Left to right in each box: low outliers, whisker, Q1, median, Q3, whisker, high outliers.
            for (int b = 0; b < static_cast<int>(_boxes.size()); ++b) {
                const st::BoxPlot& bx = _boxes[b];
                const int kept = std::min(bx.outliers, st::kMaxOutliers);
                for (int i = 0; i < kept; ++i)
                    if (bx.outlier[i] < bx.lowWhisker) _items.push_back({b, PART_OUTLIER, bx.outlier[i], bx.outlierW[i], 0});
                _items.push_back({b, PART_LOW, bx.lowWhisker, 0, 0});
                _items.push_back({b, PART_Q1, bx.q1, 0, 0});
                _items.push_back({b, PART_MEDIAN, bx.median, 0, 0});
                _items.push_back({b, PART_Q3, bx.q3, 0, 0});
                _items.push_back({b, PART_HIGH, bx.highWhisker, 0, 0});
                for (int i = 0; i < kept; ++i)
                    if (bx.outlier[i] > bx.highWhisker) _items.push_back({b, PART_OUTLIER, bx.outlier[i], bx.outlierW[i], 0});
            }
            break;
        }
        case GraphType::DOT: {
            // Distinct values; those closer than a dot on screen share a column.
            double mn = INFINITY, mx = -INFINITY;
            for (const st::Weighted& w : _data)
                if (w.w > 0) { mn = std::min(mn, w.x); mx = std::max(mx, w.x); }
            if (!(mn <= mx)) { _graphStatus = GraphStatus::NO_DATA; break; }
            const st::Axis ax = st::niceAxis(mn, mx, 5);
            const int left = split ? G_LEFT_GROUPS : G_LEFT;
            auto px = [&](double v) { return left + (v - ax.lo) / (ax.hi - ax.lo) * (G_RIGHT - left); };
            double maxCount = 0;
            auto columns = [&](int b, const PsVec<st::Weighted>& d) {
                PsVec<st::Stack> stk(d.size() + 1);
                const size_t n = st::stacks(d.data(), d.size(), stk.data(), stk.size());
                double anchor = 0;
                bool first = true;
                for (size_t i = 0; i < n; ++i) {
                    const double p = px(stk[i].x);
                    if (!first && p - anchor < DOT_PITCH) {
                        _items.back().x2 = stk[i].x;
                        _items.back().w += stk[i].count;
                    } else {
                        _items.push_back({b, 0, stk[i].x, stk[i].count, stk[i].x});
                        anchor = p;
                        first = false;
                    }
                    maxCount = std::max(maxCount, _items.back().w);
                }
            };
            if (split) _bands = std::max(1, forGroups([&](int b, PsVec<st::Weighted>& d) { columns(b, d); }));
            else columns(-1, _data);
            if (_items.empty()) { _graphStatus = GraphStatus::NO_DATA; break; }
            const int rowH = (G_AXIS - G_TOP) / _bands;
            const int room = std::max(1, (rowH - (_bands > 1 ? 4 : 0)) / DOT_PITCH);
            _dotUnit = maxCount <= room ? 1 : std::ceil(maxCount / room);
            break;
        }
        case GraphType::STEM: {
            _stem = st::stemPlot(_data.data(), _data.size(), _leafUnit);
            if (_stem.status == st::StemPlot::TOO_MANY_LINES) { _graphStatus = GraphStatus::TOO_MANY_LINES; break; }
            if (_stem.status == st::StemPlot::TOO_MANY_LEAVES) { _graphStatus = GraphStatus::TOO_MANY_VALUES; break; }
            if (_stem.status != st::StemPlot::OK) { _graphStatus = GraphStatus::NO_DATA; break; }
            for (int i = 0; i < static_cast<int>(_stem.lines.size()); ++i)
                _items.push_back({-1, i, static_cast<double>(_stem.lines[i].stem),
                                  static_cast<double>(_stem.lines[i].count), 0.0});
            break;
        }
        case GraphType::QQ: {
            _qq = st::normalQQ(_data.data(), _data.size());
            if (_qq.status == st::QQPlot::TOO_MANY) { _graphStatus = GraphStatus::TOO_MANY_VALUES; break; }
            if (_qq.status != st::QQPlot::OK) { _graphStatus = GraphStatus::NO_DATA; break; }
            for (size_t i = 0; i < _qq.n; ++i) _items.push_back({-1, static_cast<int>(i), _qq.x[i], 1.0, _qq.z[i]});
            break;
        }
        case GraphType::SCATTER:   // sorted by x: ←→ walks left to right
            for (size_t i = 0; i < _pairs.size(); ++i)
                if (_pairs[i].w > 0) _items.push_back({-1, static_cast<int>(i), _pairs[i].x, _pairs[i].w, _pairs[i].y});
            if (_items.empty()) _graphStatus = GraphStatus::NO_PAIRS;
            break;
        case GraphType::BAR: case GraphType::PIE:
            for (int i = 0; i < s.labelCount(_valuesList) && i < MAX_LABELS; ++i)
                _items.push_back({-1, i, static_cast<double>(i), _catCount[i], static_cast<double>(i)});
            if (_items.empty()) _graphStatus = GraphStatus::NO_DATA;
            break;
    }
}

int StatisticsApp::graphOptions(int* out) const {
    int n = 0;
    if (_graphStatus == GraphStatus::OK || _graphStatus == GraphStatus::TOO_MANY_BINS ||
        _graphStatus == GraphStatus::ALL_BELOW || _graphStatus == GraphStatus::TOO_MANY_LINES) {
        switch (_shownType) {
            case GraphType::HISTOGRAM:
                if (_mode == Mode::RANDVAR) break;   // heights are P(X)
                if (_mode == Mode::VALUES) { out[n++] = OPT_WIDTH; out[n++] = OPT_START; }
                out[n++] = OPT_HEIGHTS;
                out[n++] = OPT_POLYGON;
                break;
            case GraphType::OGIVE:
                if (_mode == Mode::VALUES) { out[n++] = OPT_WIDTH; out[n++] = OPT_START; }
                out[n++] = OPT_HEIGHTS;
                break;
            case GraphType::BOX: if (_mode == Mode::VALUES) out[n++] = OPT_OUTLIERS; break;
            case GraphType::BAR: out[n++] = OPT_HEIGHTS; break;
            case GraphType::STEM: out[n++] = OPT_LEAF; break;
            case GraphType::DOT: case GraphType::QQ: case GraphType::SCATTER: case GraphType::PIE: break;
        }
    }
    out[n++] = OPT_DATASET;
    return n;
}

void StatisticsApp::changeGraphOption(int dir) {
    int opts[MAX_GRAPH_OPTIONS];
    const int n = graphOptions(opts);
    switch (opts[std::min(_optionFocus, n - 1)]) {
        case OPT_HEIGHTS: _percent = !_percent; break;   // two values: either arrow flips them
        case OPT_POLYGON: _polygon = !_polygon; break;
        case OPT_OUTLIERS: _modifiedBox = !_modifiedBox; break;
        case OPT_LEAF: {   // ten times larger or smaller than the unit in use
            const double cur = std::isnan(_leafUnit) ? _stem.unit : _leafUnit;
            const double e = std::round(std::log10(cur)) + (dir > 0 ? 1 : -1);
            if (e < -6 || e > 12) return;
            _leafUnit = std::pow(10.0, e);
            break;
        }
        default: return;
    }
    _graphDirty = true;
    _cursor = -1;
}

void StatisticsApp::commitGraphField() {
    if (!_fieldTyping) return;
    _fieldTyping = false;
    int opts[MAX_GRAPH_OPTIONS];
    const int n = graphOptions(opts);
    const int o = opts[std::min(_optionFocus, n - 1)];
    double v = 0.0;
    bool empty = false;
    if (!parseEntry(_buf, v, empty)) return;   // unparsable: the old value stays
    if (o == OPT_WIDTH) {
        if (empty) _binWidth = NAN;
        else if (v > 0) _binWidth = v;          // a width must be positive
        else return;
    } else if (o == OPT_START) {
        _binStart = empty ? NAN : v;
    }
    _graphDirty = true;
    _cursor = -1;
}

// The info line when nothing is traced.
std::string StatisticsApp::graphInfo() const {
    if (_graphStatus != GraphStatus::OK) return "";
    const char* dot = "  \xC2\xB7  ";
    const bool more = _groupsTotal > MAX_BOXES;
    switch (_shownType) {
        case GraphType::HISTOGRAM: {
            if (_mode == Mode::RANDVAR) return "E(X) = " + fmt(_rv.mean, 6) + dot + "\xCF\x83 = " + fmt(_rv.sd, 6);
            if (_mode == Mode::CLASSES) {
                std::string t = trf(S_INFO_CLASSES, static_cast<int>(_items.size()));
                if (_unequalClasses) t += std::string(dot) + tr(S_INFO_DENSITY);
                return t;
            }
            std::string t = trf(S_INFO_BINS, _hist.bins, fmt(_hist.width, 8).c_str(), fmt(_hist.start, 8).c_str());
            if (_bands > 1) t = (more ? trf(S_INFO_GROUPS_MORE, _groupsTotal) : trf(S_INFO_SAME_SCALE, _bands)) + dot + t;
            if (_hist.below > 0) t += dot + trf(S_INFO_BELOW, fmt(_hist.below, 8).c_str());
            return t;
        }
        case GraphType::BOX: {
            std::string t = tr(_mode == Mode::CLASSES ? S_INFO_BOX_CLASSES : _modifiedBox ? S_INFO_BOX_RULE : S_INFO_BOX_MINMAX);
            if (more) t = trf(S_INFO_GROUPS_MORE, _groupsTotal);
            return t;
        }
        case GraphType::DOT: {
            std::string t = "n = " + fmt(_sum.n, 10) + dot + trf(S_INFO_DOTS, _sum.distinct);
            if (_bands > 1) t = more ? trf(S_INFO_GROUPS_MORE, _groupsTotal) : trf(S_INFO_SAME_SCALE, _bands);
            if (_dotUnit > 1) t += dot + trf(S_INFO_DOT_UNIT, static_cast<int>(_dotUnit));
            return t;
        }
        case GraphType::STEM: {
            // The key, from the last leaf: "1 | 2 = 12".
            std::string t = trf(S_INFO_STEM, fmt(_stem.unit, 8).c_str());
            for (int i = static_cast<int>(_stem.lines.size()) - 1; i >= 0; --i) {
                const st::StemLine& l = _stem.lines[i];
                if (l.count == 0) continue;
                const int leaf = _stem.leaves[l.first + l.count - 1];
                const double v = (l.stem * 10.0 + leaf) * _stem.unit * (l.negative ? -1 : 1);
                t += dot + stemLabel(l) + " | " + std::to_string(leaf) + " = " + fmt(v, 10);
                break;
            }
            return t;
        }
        case GraphType::OGIVE: return trf(_percent ? S_INFO_OGIVE_PCT : S_INFO_OGIVE_COUNT, fmt(_sum.n, 10).c_str());
        case GraphType::QQ: return std::isnan(_qq.r) ? std::string(tr(S_INFO_QQ_FLAT)) : trf(S_INFO_QQ, fmt(_qq.r, 4).c_str());
        case GraphType::SCATTER: {
            std::string t = "n = " + fmt(_corr.n, 10);
            if (_corr.rOk) t += dot + std::string("r = ") + fmt(_corr.r, 4);
            return t;
        }
        case GraphType::BAR: case GraphType::PIE:
            return "n = " + fmt(_catTotal, 10) + dot + countText(static_cast<int>(_items.size()), S_LABELS_ONE, S_LABELS_MANY);
    }
    return "";
}

// The info line for the traced item.
std::string StatisticsApp::itemText(int i) const {
    if (i < 0 || i >= static_cast<int>(_items.size())) return "";
    const GraphItem& it = _items[i];
    const char* sep = "   \xC2\xB7   ";
    char pct[24];
    auto percent = [&](double part, double whole) {
        std::snprintf(pct, sizeof(pct), "%.1f %%", whole > 0 ? 100.0 * part / whole : 0.0);
        return std::string(pct);
    };
    // "A:  " before the item of a group row.
    std::string pre;
    if (_bands > 1 && it.box >= 0 && _boxLabel[it.box] >= 0)
        pre = std::string(ListStore::instance().label(groupList(), _boxLabel[it.box])) + ":  ";
    switch (_shownType) {
        case GraphType::HISTOGRAM: {
            if (_mode == Mode::RANDVAR) {   // X, P(X) and P(X ≤ x)
                double cum = 0;
                for (int k = 0; k <= i; ++k) cum += _items[k].w;
                const double x = (it.x + it.x2) / 2;
                return "X = " + fmt(x, 8) + sep + "P = " + fmt(it.w, 8) + sep + "P(X \xE2\x89\xA4 " + fmt(x, 8) + ") = " +
                       fmt(cum, 6);
            }
            const double n = _bands > 1 && it.box >= 0 ? _bandTotal[it.box] : _sum.n;
            return pre + "[" + fmt(it.x, 8) + ", " + fmt(it.x2, 8) + "):  " + fmt(it.w, 10) + sep + percent(it.w, n);
        }
        case GraphType::OGIVE:
            return "x < " + fmt(it.x, 8) + ":  " + fmt(it.w, 10) + sep + percent(it.w, _sum.n);
        case GraphType::BOX: {
            const st::BoxPlot& b = _boxes[it.box];
            std::string t = pre;
            switch (it.kind) {
                case PART_LOW: t += tr(b.lowWhisker == b.min ? S_PART_MIN : S_PART_LOW); break;
                case PART_Q1: t += "Q\xE2\x82\x81"; break;
                case PART_MEDIAN: t += tr(S_MEDIAN); break;
                case PART_Q3: t += "Q\xE2\x82\x83"; break;
                case PART_HIGH: t += tr(b.highWhisker == b.max ? S_PART_MAX : S_PART_HIGH); break;
                default: t += tr(S_PART_OUTLIER); break;
            }
            t += " = " + fmt(it.x, 10);
            if (it.kind == PART_OUTLIER && it.w > 1) t += "   (\xC3\x97" + fmt(it.w, 10) + ")";
            return t;
        }
        case GraphType::DOT: {
            std::string t = it.x == it.x2 ? "x = " + fmt(it.x, 10) : fmt(it.x, 8) + " \xE2\x80\x93 " + fmt(it.x2, 8);
            return pre + t + sep + "\xC3\x97" + fmt(it.w, 10);
        }
        case GraphType::STEM: {
            const st::StemLine& l = _stem.lines[it.kind];
            std::string t = trf(S_STEM_TRACE, stemLabel(l).c_str());
            if (_stem.split == 2) t += l.high ? " (5\xE2\x80\x93" "9)" : " (0\xE2\x80\x93" "4)";
            t += ":  ";
            if (l.count == 0) return t + tr(S_NONE_HERE);
            for (int k = 0; k < l.count; ++k) {   // the values the leaves stand for
                if (k) t += ", ";
                if (k == 12) { t += "\xE2\x80\xA6"; break; }
                const int leaf = _stem.leaves[l.first + k];
                t += fmt((l.stem * 10.0 + leaf) * _stem.unit * (l.negative ? -1 : 1), 10);
            }
            return t;
        }
        case GraphType::QQ: return "x = " + fmt(it.x, 10) + sep + "z = " + fmt(it.x2, 3);
        case GraphType::SCATTER: {
            const ListStore& s = ListStore::instance();
            std::string t = std::string(s.name(_valuesList)) + " = " + fmt(it.x, 8) + sep + s.name(_pairList) + " = " +
                            fmt(it.x2, 8);
            if (it.w > 1) t += std::string(sep) + "\xC3\x97" + fmt(it.w, 10);
            return t;
        }
        case GraphType::BAR: case GraphType::PIE:
            return std::string(ListStore::instance().label(_valuesList, it.kind)) + ":  " + fmt(it.w, 10) + sep +
                   percent(it.w, _catTotal);
    }
    return "";
}

void StatisticsApp::keyGraph(const KeyEvent& ev) {
    const bool press = ev.action == KeyAction::PRESS;
    ensureGraph();
    const int n = _graphStatus == GraphStatus::OK ? static_cast<int>(_items.size()) : 0;
    switch (ev.code) {
        case KeyCode::LEFT: case KeyCode::RIGHT: {
            if (n == 0) return;
            const bool right = ev.code == KeyCode::RIGHT;
            if (_cursor < 0) _cursor = right ? 0 : n - 1;
            else _cursor = std::max(0, std::min(n - 1, _cursor + (right ? 1 : -1)));
            break;
        }
        case KeyCode::UP:
            if (!press) return;
            _tabsFocused = true;
            invalidateAll();
            break;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (!press) return;
            _typeFocus = static_cast<int>(_shownType);
            openOverlay(Overlay::GRAPH_TYPES);
            return;
        default: return;
    }
    if (_graph) lv_obj_invalidate(_graph);
    refreshFooter();
}

void StatisticsApp::drawGraph(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_graph) return;
    lv_area_t a;
    lv_obj_get_coords(_graph, &a);
    const int X = a.x1, Y = a.y1;
    const ListStore& s = ListStore::instance();
    ensureGraph();
    const lv_font_t* small = prose(10);
    const lv_font_t* label = prose(12);
    const lv_font_t* num = prose(14);
    const int smallLh = lv_font_get_line_height(small), labelLh = lv_font_get_line_height(label);
    const int numLh = lv_font_get_line_height(num);

    // Head: the graph as a chip, the dataset on the right.
    const Str* names = GRAPH_NAMES;
    const bool rv = _mode == Mode::RANDVAR;
    const std::string chip = tr(rv ? S_GRAPH_PROB : names[static_cast<int>(_shownType)]);
    const int chipW = textWidth(chip.c_str(), num) + 16;
    drawBox(layer, X + 6, Y + 2, X + 6 + chipW, Y + 19, FOCUS_FILL, 9, 1, ACCENT);
    drawText(layer, chip.c_str(), num, ACCENT_DARK, LV_TEXT_ALIGN_CENTER, X + 6, Y + 2 + (18 - numLh) / 2, X + 6 + chipW,
             Y + 19);
    std::string what;
    if (_shownType == GraphType::SCATTER && pairList() >= 0) {
        what = std::string("x ") + s.name(_valuesList) + "  \xC2\xB7  y " + s.name(_pairList);
        const int g = groupList();
        if (g >= 0 && _group >= 0) what += "  \xC2\xB7  " + trf(S_GROUP_TAG, s.label(g, _group));
    } else if (_mode == Mode::VALUES) {
        what = s.name(_valuesList);
        const int g = groupList();
        if (g >= 0) what += "  \xC2\xB7  " + (_group >= 0 ? trf(S_GROUP_TAG, s.label(g, _group)) : std::string(tr(S_ALL_GROUPS)));
    } else if (_mode == Mode::CLASSES) {
        what = std::string("[") + s.name(_lowerList) + ", " + s.name(_upperList) + ")";
    } else if (rv) {
        what = std::string("X ") + s.name(_rvX) + "  \xC2\xB7  P(X) " + s.name(_rvP);
    }
    if (!what.empty()) {
        const int tx = X + 14 + chipW;
        what = fitHead(what, label, X + 306 - tx);
        drawText(layer, what.c_str(), label, MUTED, LV_TEXT_ALIGN_RIGHT, tx, Y + 2 + (18 - labelLh) / 2, X + 306, Y + 19);
    }
    drawHLine(layer, X, X + SCREEN_W - 1, Y + G_HEAD_H, RULE);

    if (_graphStatus != GraphStatus::OK) {
        std::string msg;
        switch (_graphStatus) {
            case GraphStatus::SUMMARY_ONLY: msg = tr(S_GRAPH_SUMMARY_ONLY); break;
            case GraphStatus::TOO_MANY_BINS: msg = tr(S_GRAPH_TOO_MANY); break;
            case GraphStatus::ALL_BELOW: msg = tr(S_GRAPH_ALL_BELOW); break;
            case GraphStatus::TOO_MANY_LINES: msg = tr(S_GRAPH_TOO_MANY_LINES); break;
            case GraphStatus::NO_PAIRS: msg = tr(S_GRAPH_NO_PAIRS); break;
            case GraphStatus::TOO_MANY_VALUES:
                msg = trf(S_GRAPH_TOO_MANY_VALUES,
                          _shownType == GraphType::STEM ? st::kMaxLeaves : static_cast<int>(st::kMaxQQPoints));
                break;
            default: {   // the Stats tab's own explanation
                Line lines[MAX_LINES];
                if (buildLines(lines, MAX_LINES) > 0) msg = lines[0].label;
                break;
            }
        }
        const bool warn = _graphStatus == GraphStatus::TOO_MANY_BINS || _graphStatus == GraphStatus::TOO_MANY_LINES ||
                          _graphStatus == GraphStatus::TOO_MANY_VALUES || _sumStatus != SumStatus::OK;
        drawText(layer, msg.c_str(), label, warn ? WARN_TEXT : MUTED, LV_TEXT_ALIGN_CENTER, X + 20, Y + 64, X + 300,
                 Y + 64 + 3 * labelLh);
        return;
    }

    // The info line: the traced item, or what the graph shows.
    auto drawInfo = [&]() {
        std::string info = _cursor >= 0 ? itemText(_cursor) : graphInfo();
        info = fitHead(info, label, 300);
        drawText(layer, info.c_str(), label, _cursor >= 0 ? TEXT : MUTED, LV_TEXT_ALIGN_LEFT, X + 8, Y + G_INFO_Y + 1,
                 X + 312, Y + G_INFO_Y + 1 + labelLh);
    };
    const GraphType type = _shownType;
    if (type == GraphType::STEM || type == GraphType::PIE) {
        if (type == GraphType::STEM) drawStemPlot(layer, X, Y);
        else drawPieChart(layer, X, Y);
        drawInfo();
        return;
    }

    const int top = Y + G_TOP, axis = Y + G_AXIS;
    const bool banded = _bands > 1;   // one row per group
    const bool classes = _mode == Mode::CLASSES || rv;
    const bool yAxis = !banded && (type == GraphType::HISTOGRAM || type == GraphType::OGIVE || type == GraphType::BAR ||
                                   type == GraphType::QQ || type == GraphType::SCATTER);
    const int L = X + (yAxis ? G_LEFT_Y : banded ? G_LEFT_GROUPS : G_LEFT), R = X + G_RIGHT;
    const int nItems = static_cast<int>(_items.size());
    // Row b of a banded graph: from bandTop(b) to its base line bandTop(b + 1).
    auto bandTop = [&](int b) { return top + (axis - top) * b / _bands; };

    // ── x range and ticks ──────────────────────────────────────────────
    double lo = 0, hi = 1, step = 1;
    std::vector<double> edgeTicks;   // ticks on the bin edges; empty: nice steps
    if (type == GraphType::HISTOGRAM || type == GraphType::OGIVE) {
        if (classes) {
            lo = _classes.front().lower;
            hi = _classes.back().upper;
            for (const st::ClassData& c : _classes) edgeTicks.push_back(c.lower);
            edgeTicks.push_back(hi);
        } else {
            lo = _hist.start;
            hi = _hist.start + _hist.bins * _hist.width;
            if (_hist.bins <= 10)
                for (int k = 0; k <= _hist.bins; ++k) edgeTicks.push_back(_hist.start + k * _hist.width);
        }
        if (rv) {   // ticks under the outcomes, a little room at both ends
            const double gap = (_classes.front().upper - _classes.front().lower) / 0.7;
            lo = (_classes.front().lower + _classes.front().upper) / 2 - 0.6 * gap;
            hi = (_classes.back().lower + _classes.back().upper) / 2 + 0.6 * gap;
            edgeTicks.clear();
            for (const st::ClassData& c : _classes) edgeTicks.push_back((c.lower + c.upper) / 2);
        }
        if (edgeTicks.size() > 11) edgeTicks.clear();
        if (edgeTicks.empty()) step = st::niceAxis(lo, hi, 6).step;
        if (type == GraphType::HISTOGRAM && _polygon && !banded && !rv) {   // room for the polygon's ends
            lo -= classes ? _classes.front().upper - _classes.front().lower : _hist.width;
            hi += classes ? _classes.back().upper - _classes.back().lower : _hist.width;
        }
    } else if (type == GraphType::BOX || type == GraphType::DOT) {
        double mn = INFINITY, mx = -INFINITY;
        if (type == GraphType::BOX)
            for (const st::BoxPlot& b : _boxes) { mn = std::min(mn, b.min); mx = std::max(mx, b.max); }
        else
            for (const GraphItem& it : _items) { mn = std::min(mn, it.x); mx = std::max(mx, it.x2); }
        const st::Axis ax = st::niceAxis(mn, mx, 5);
        lo = ax.lo; hi = ax.hi; step = ax.step;
    } else if (type == GraphType::QQ) {
        const st::Axis ax = st::niceAxis(_qq.z.front(), _qq.z.back(), 5);
        lo = ax.lo; hi = ax.hi; step = ax.step;
    } else if (type == GraphType::SCATTER) {
        double mn = INFINITY, mx = -INFINITY;
        for (const GraphItem& it : _items) { mn = std::min(mn, it.x); mx = std::max(mx, it.x); }
        const st::Axis ax = st::niceAxis(mn, mx, 5);
        lo = ax.lo; hi = ax.hi; step = ax.step;
    }
    auto px = [&](double v) { return L + static_cast<int>(std::lround((v - lo) / (hi - lo) * (R - L))); };

    // ── y range ────────────────────────────────────────────────────────
    auto height = [&](const GraphItem& it) {
        double h = it.w;
        if (type == GraphType::HISTOGRAM && _unequalClasses) h /= it.x2 - it.x;
        const double n = type == GraphType::BAR ? _catTotal : banded && it.box >= 0 ? _bandTotal[it.box] : _sum.n;
        if (_percent && n > 0) h *= 100.0 / n;
        return h;
    };
    double yLo = 0, yTop = 1, yStep = 1;
    if (type == GraphType::QQ) {
        const st::Axis ay = st::niceAxis(_qq.x.front(), _qq.x.back(), 4);
        yLo = ay.lo; yTop = ay.hi; yStep = ay.step;
    } else if (type == GraphType::SCATTER) {
        double mn = INFINITY, mx = -INFINITY;
        for (const GraphItem& it : _items) { mn = std::min(mn, it.x2); mx = std::max(mx, it.x2); }
        const st::Axis ay = st::niceAxis(mn, mx, 4);
        yLo = ay.lo; yTop = ay.hi; yStep = ay.step;
    } else if (type != GraphType::BOX && type != GraphType::DOT) {
        double mh = 0;
        for (const GraphItem& it : _items) mh = std::max(mh, height(it));
        if (banded) yTop = mh > 0 ? mh : 1;   // every row on the same scale, no labels
        else {
            const st::Axis ay = st::niceAxis(0, mh > 0 ? mh : 1, 4);
            yTop = ay.hi;
            yStep = ay.step;
        }
    }
    auto py = [&](double v) { return axis - static_cast<int>(std::lround((v - yLo) / (yTop - yLo) * (axis - top))); };
    if (yAxis) {
        const bool pct = _percent && type != GraphType::QQ && type != GraphType::SCATTER;
        const int steps = static_cast<int>(std::lround((yTop - yLo) / yStep));
        for (int k = 0; k <= steps; ++k) {
            double t = yLo + k * yStep;
            if (std::fabs(t) < yStep * 1e-9) t = 0.0;
            const int y = py(t);
            if (k > 0) drawHLine(layer, L, R, y, GRID);
            const std::string lab = fmt(t, 4) + (pct ? "%" : "");
            drawText(layer, lab.c_str(), small, MUTED, LV_TEXT_ALIGN_RIGHT, X, y - smallLh / 2, L - 4, y + smallLh / 2 + 1);
        }
    }

    // Group names on the left, a faint base line under every row but the last.
    auto drawBandLabels = [&]() {
        for (int b = 0; b < _bands; ++b) {
            const int y1 = bandTop(b), y2 = bandTop(b + 1);
            if (b < _bands - 1) drawHLine(layer, L, R, y2, GRID);
            if (_boxLabel[b] < 0) continue;
            const std::string name = fitHead(s.label(groupList(), _boxLabel[b]), label, L - X - 10);
            const int cy = (y1 + y2) / 2;
            drawText(layer, name.c_str(), label, TEXT, LV_TEXT_ALIGN_LEFT, X + 6, cy - labelLh / 2, L - 4,
                     cy + labelLh / 2 + 1);
        }
    };

    // ── marks ──────────────────────────────────────────────────────────
    switch (type) {
        case GraphType::HISTOGRAM: {
            for (int i = 0; i < nItems; ++i) {
                const GraphItem& it = _items[i];
                if (!(it.w > 0)) continue;
                int base = axis, y;
                if (banded) {
                    base = bandTop(it.box + 1);
                    y = base - static_cast<int>(std::lround(height(it) / yTop * (base - bandTop(it.box) - 6)));
                } else {
                    y = py(height(it));
                }
                const int x1 = px(it.x), x2 = px(it.x2);
                if (x2 - x1 >= 2 && base - y >= 1) drawBox(layer, x1 + 1, y + 1, x2 - 1, base - 1, i == _cursor ? BAR_PICK : BAR_FILL, 0);
                drawVLine(layer, x1, y, base, ACCENT);
                drawVLine(layer, x2, y, base, ACCENT);
                drawHLine(layer, x1, x2, y, ACCENT);
            }
            if (banded) drawBandLabels();
            if (_polygon && !banded && !rv) {
                // Through the bin midpoints, closed on the axis half a bin outside.
                int prevX = px(lo + (_items.front().x - lo) / 2), prevY = axis;
                for (int i = 0; i < nItems; ++i) {
                    const GraphItem& it = _items[i];
                    const int x = px((it.x + it.x2) / 2), y = py(height(it));
                    drawLine(layer, prevX, prevY, x, y, LINE_BLUE, 2);
                    prevX = x;
                    prevY = y;
                }
                drawLine(layer, prevX, prevY, px(hi - (hi - _items.back().x2) / 2), axis, LINE_BLUE, 2);
                for (int i = 0; i < nItems; ++i) {
                    const GraphItem& it = _items[i];
                    const int x = px((it.x + it.x2) / 2), y = py(height(it));
                    drawBox(layer, x - 2, y - 2, x + 2, y + 2, LINE_BLUE, LV_RADIUS_CIRCLE);
                }
            }
            break;
        }
        case GraphType::OGIVE: {
            for (int i = 1; i < nItems; ++i)
                drawLine(layer, px(_items[i - 1].x), py(height(_items[i - 1])), px(_items[i].x), py(height(_items[i])),
                         ACCENT, 2);
            for (int i = 0; i < nItems; ++i) {
                const int x = px(_items[i].x), y = py(height(_items[i]));
                const int r = i == _cursor ? 4 : 2;
                drawBox(layer, x - r, y - r, x + r, y + r, i == _cursor ? ACCENT_DARK : ACCENT, LV_RADIUS_CIRCLE);
            }
            break;
        }
        case GraphType::QQ: {
            // The reference line x = mean + s·z, cut to the plot.
            if (_qq.sd > 0) {
                const double zA = (yLo - _qq.mean) / _qq.sd, zB = (yTop - _qq.mean) / _qq.sd;
                const double z0 = std::max(lo, std::min(zA, zB)), z1 = std::min(hi, std::max(zA, zB));
                if (z1 > z0)
                    drawLine(layer, px(z0), py(_qq.mean + _qq.sd * z0), px(z1), py(_qq.mean + _qq.sd * z1), LINE_BLUE, 1);
            }
            for (int i = 0; i < nItems; ++i) {
                const int x = px(_items[i].x2), y = py(_items[i].x);
                drawBox(layer, x - 2, y - 2, x + 2, y + 2, DOT_FILL, LV_RADIUS_CIRCLE);
            }
            if (_cursor >= 0) {
                const int x = px(_items[_cursor].x2), y = py(_items[_cursor].x);
                drawBox(layer, x - 4, y - 4, x + 4, y + 4, ACCENT_DARK, LV_RADIUS_CIRCLE, 1, 0xFFFFFF);
            }
            break;
        }
        case GraphType::SCATTER: {
            for (int i = 0; i < nItems; ++i) {   // a pair given several times is a little larger
                const int x = px(_items[i].x), y = py(_items[i].x2);
                const int r = _items[i].w > 1 ? 3 : 2;
                drawBox(layer, x - r, y - r, x + r, y + r, DOT_FILL, LV_RADIUS_CIRCLE);
            }
            if (_cursor >= 0) {
                const int x = px(_items[_cursor].x), y = py(_items[_cursor].x2);
                drawBox(layer, x - 4, y - 4, x + 4, y + 4, ACCENT_DARK, LV_RADIUS_CIRCLE, 1, 0xFFFFFF);
            }
            break;
        }
        case GraphType::BAR: {
            const double slot = static_cast<double>(R - L) / nItems;
            const int bw = std::max(4, std::min(40, static_cast<int>(slot * 0.62)));
            for (int i = 0; i < nItems; ++i) {
                const GraphItem& it = _items[i];
                const int cx = L + static_cast<int>(slot * (i + 0.5));
                const int y = py(height(it));
                if (it.w > 0) {
                    drawBox(layer, cx - bw / 2, y, cx + bw / 2, axis - 1, i == _cursor ? BAR_PICK : BAR_FILL, 0, 1, ACCENT);
                }
                const std::string name = fitHead(s.label(_valuesList, it.kind), small, static_cast<int>(slot) - 4);
                drawText(layer, name.c_str(), small, i == _cursor ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_CENTER,
                         cx - static_cast<int>(slot / 2) + 1, Y + G_LABEL_Y, cx + static_cast<int>(slot / 2) - 1,
                         Y + G_LABEL_Y + smallLh);
            }
            break;
        }
        case GraphType::BOX: {
            const int nb = static_cast<int>(_boxes.size());
            const GraphItem* pick = _cursor >= 0 ? &_items[_cursor] : nullptr;
            for (int b = 0; b < nb; ++b) {
                const st::BoxPlot& bx = _boxes[b];
                const int rowH = bandTop(b + 1) - bandTop(b);
                const int boxH = std::min(24, rowH - 10);
                const int cy = (bandTop(b) + bandTop(b + 1)) / 2;
                const int y1 = cy - boxH / 2, y2 = cy + boxH / 2;
                if (banded && _boxLabel[b] >= 0) {
                    const std::string name = fitHead(s.label(groupList(), _boxLabel[b]), label, L - X - 10);
                    drawText(layer, name.c_str(), label, TEXT, LV_TEXT_ALIGN_LEFT, X + 6, cy - labelLh / 2, L - 4,
                             cy + labelLh / 2 + 1);
                }
                const int xl = px(bx.lowWhisker), xq1 = px(bx.q1), xm = px(bx.median), xq3 = px(bx.q3), xh = px(bx.highWhisker);
                drawHLine(layer, xl, xq1, cy, TEXT);
                drawHLine(layer, xq3, xh, cy, TEXT);
                drawVLine(layer, xl, cy - boxH / 4, cy + boxH / 4, TEXT);
                drawVLine(layer, xh, cy - boxH / 4, cy + boxH / 4, TEXT);
                drawBox(layer, xq1, y1, std::max(xq1, xq3), y2, BOX_FILL, 0, 1, ACCENT);
                drawBox(layer, xm - 1, y1, xm, y2, ACCENT_DARK, 0);
                const int kept = std::min(bx.outliers, st::kMaxOutliers);
                for (int i = 0; i < kept; ++i) {
                    const int ox = px(bx.outlier[i]);
                    drawBox(layer, ox - DOT_R, cy - DOT_R, ox + DOT_R, cy + DOT_R, 0xFFFFFF, LV_RADIUS_CIRCLE, 2, ACCENT);
                }
                if (pick && pick->box == b) {   // a marker above the traced part
                    const int mx = px(pick->x);
                    drawTriangle(layer, mx - 5, y1 - 9, mx + 5, y1 - 9, mx, y1 - 3, ACCENT_DARK);
                }
            }
            break;
        }
        case GraphType::DOT: {
            for (int i = 0; i < nItems; ++i) {
                const GraphItem& it = _items[i];
                const int base = banded ? bandTop(std::max(0, it.box) + 1) : axis;
                const int cx = px((it.x + it.x2) / 2);
                const int dots = static_cast<int>(std::ceil(it.w / _dotUnit - 1e-9));
                const uint32_t ink = i == _cursor ? ACCENT_DARK : DOT_FILL;
                for (int k = 0; k < dots; ++k) {
                    const int cy = base - DOT_R - 2 - k * DOT_PITCH;
                    drawBox(layer, cx - DOT_R, cy - DOT_R, cx + DOT_R, cy + DOT_R, ink, LV_RADIUS_CIRCLE);
                }
            }
            if (banded) drawBandLabels();
            break;
        }
        case GraphType::STEM: case GraphType::PIE: break;   // drawn above
    }

    // ── x axis: the line, ticks and their labels (never overlapping) ───
    drawHLine(layer, L, R, axis, AXIS_INK);
    if (type != GraphType::BAR) {
        std::vector<double> ticks = edgeTicks;
        if (ticks.empty()) {
            const double first = std::ceil(lo / step - 1e-9) * step;
            for (double t = first; t <= hi + step * 1e-9; t += step) ticks.push_back(std::fabs(t) < step * 1e-9 ? 0.0 : t);
        }
        int lastRight = -1000;
        for (double t : ticks) {
            const int x = px(t);
            drawVLine(layer, x, axis, axis + 3, AXIS_INK);
            const std::string lab = fmt(t, 6);
            const int w = textWidth(lab.c_str(), small);
            int x1 = x - w / 2;
            x1 = std::max(X + 1, std::min(x1, X + SCREEN_W - 2 - w));
            if (x1 <= lastRight + 4) continue;
            drawText(layer, lab.c_str(), small, MUTED, LV_TEXT_ALIGN_LEFT, x1, Y + G_LABEL_Y, x1 + w + 1, Y + G_LABEL_Y + smallLh);
            lastRight = x1 + w;
        }
    }
    drawInfo();
}

// Stem | leaves, one line per row; the traced line is kept on screen.
void StatisticsApp::drawStemPlot(lv_layer_t* layer, int X, int Y) {
    const lv_font_t* f = prose(14);
    const int lh = lv_font_get_line_height(f);
    const int rowH = 17, pitch = 13;   // leaves well apart: "2 4 4 4", not "2444"
    const int y0 = Y + G_HEAD_H + 5;
    const int rows = (Y + G_INFO_Y - 3 - y0) / rowH;
    const int n = static_cast<int>(_stem.lines.size());
    if (_cursor >= 0) {
        if (_cursor < _listTop) _listTop = _cursor;
        else if (_cursor >= _listTop + rows) _listTop = _cursor - rows + 1;
    }
    _listTop = std::max(0, std::min(_listTop, n - rows));
    int stemW = 0;
    for (const st::StemLine& l : _stem.lines) stemW = std::max(stemW, textWidth(stemLabel(l).c_str(), f));
    const int xBar = X + 18 + stemW + 5;
    const int x0 = xBar + 7, xMax = X + 300;
    const int shown = std::min(rows, n - _listTop);
    for (int r = 0; r < shown; ++r) {
        const int i = _listTop + r;
        const st::StemLine& l = _stem.lines[i];
        const int y = y0 + r * rowH;
        const int ty = y + (rowH - lh) / 2;
        if (i == _cursor) drawBox(layer, X + 4, y, X + 315, y + rowH - 1, FOCUS_FILL, 3);
        const std::string stem = stemLabel(l);
        drawText(layer, stem.c_str(), f, i == _cursor ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_RIGHT, X + 6, ty, xBar - 5, ty + lh);
        int x = x0;
        for (int k = 0; k < l.count; ++k) {
            if (x + pitch > xMax - 16 && k < l.count - 1) {   // no room for the rest: "+7"
                const std::string more = "+" + std::to_string(l.count - k);
                drawText(layer, more.c_str(), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, x + 2, ty + 1, X + 314, ty + lh);
                break;
            }
            const char d[2] = {static_cast<char>('0' + _stem.leaves[l.first + k]), '\0'};
            drawText(layer, d, f, TEXT, LV_TEXT_ALIGN_CENTER, x, ty, x + pitch, ty + lh);
            x += pitch;
        }
    }
    if (shown > 0) drawVLine(layer, xBar, y0, y0 + shown * rowH - 1, AXIS_INK);
    if (_listTop > 0) drawTriangle(layer, X + 305, y0 + 6, X + 313, y0 + 6, X + 309, y0 + 1, MUTED);
    if (_listTop + shown < n) {
        const int yb = y0 + shown * rowH - 2;
        drawTriangle(layer, X + 305, yb - 5, X + 313, yb - 5, X + 309, yb, MUTED);
    }
}

// Slices clockwise from the top, the traced one pulled out; a legend on the right.
void StatisticsApp::drawPieChart(lv_layer_t* layer, int X, int Y) {
    const ListStore& s = ListStore::instance();
    const int n = static_cast<int>(_items.size());
    const double total = _catTotal;
    if (!(total > 0) || n == 0) return;
    constexpr int NC = sizeof(PIE_COLORS) / sizeof(PIE_COLORS[0]);
    const int cx = X + 74, cy = Y + 88, rad = 50;
    auto arc = [&](int r, double a0, double a1, uint32_t color) {   // degrees, clockwise from 3 o'clock
        lv_draw_arc_dsc_t d;
        lv_draw_arc_dsc_init(&d);
        d.color = lv_color_hex(color);
        d.width = r;   // as wide as the radius: a filled sector
        d.radius = static_cast<uint16_t>(r);
        d.center.x = cx;
        d.center.y = cy;
        d.rounded = 0;
        d.opa = LV_OPA_COVER;
        int s0 = static_cast<int>(std::lround(a0)), s1 = static_cast<int>(std::lround(a1));
        if (s1 - s0 >= 360) { d.start_angle = 0; d.end_angle = 360; lv_draw_arc(layer, &d); return; }
        if (s1 <= s0) return;
        s0 %= 360;
        s1 %= 360;
        if (s1 == 0) s1 = 360;
        if (s1 > s0) { d.start_angle = s0; d.end_angle = s1; lv_draw_arc(layer, &d); return; }
        d.start_angle = s0; d.end_angle = 360; lv_draw_arc(layer, &d);
        d.start_angle = 0; d.end_angle = s1; lv_draw_arc(layer, &d);
    };
    int slices = 0;
    for (const GraphItem& it : _items) if (it.w > 0) ++slices;
    for (int pass = 0; pass < 2; ++pass) {   // the traced slice last, so nothing covers it
        double acc = 0;
        for (int i = 0; i < n; ++i) {
            const double w = _items[i].w;
            const double a0 = 270 + 360 * acc / total;
            acc += w;
            if (!(w > 0) || (pass == 1) != (i == _cursor)) continue;
            arc(i == _cursor && slices > 1 ? rad + 5 : rad, a0, 270 + 360 * acc / total, PIE_COLORS[i % NC]);
        }
    }
    if (slices > 1) {   // white edges between slices
        double acc = 0;
        for (int i = 0; i < n; ++i) {
            const double w = _items[i].w;
            if (!(w > 0)) continue;
            const double a = (270 + 360 * acc / total) * M_PI / 180.0;
            acc += w;
            drawLine(layer, cx, cy, cx + static_cast<int>(std::lround((rad + 6) * std::cos(a))),
                     cy + static_cast<int>(std::lround((rad + 6) * std::sin(a))), 0xFFFFFF, 2);
        }
    }

    // Legend: swatch, label, share; scrolled to keep the traced label in view.
    const lv_font_t* f = prose(12);
    const int lh = lv_font_get_line_height(f);
    const int lx = X + 150, rowH = 15, ly0 = Y + G_TOP - 2;
    const int rows = (Y + G_INFO_Y - 4 - ly0) / rowH;
    if (_cursor >= 0) {
        if (_cursor < _listTop) _listTop = _cursor;
        else if (_cursor >= _listTop + rows) _listTop = _cursor - rows + 1;
    }
    _listTop = std::max(0, std::min(_listTop, n - rows));
    const int shown = std::min(rows, n - _listTop);
    for (int r = 0; r < shown; ++r) {
        const int i = _listTop + r;
        const int y = ly0 + r * rowH;
        const int ty = y + (rowH - lh) / 2;
        if (i == _cursor) drawBox(layer, lx - 5, y, X + 314, y + rowH - 1, FOCUS_FILL, 3);
        drawBox(layer, lx, y + 3, lx + 9, y + 12, PIE_COLORS[i % NC], 2);
        char pct[24];
        std::snprintf(pct, sizeof(pct), "%.1f %%", 100.0 * _items[i].w / total);
        const int pw = textWidth(pct, f);
        const std::string name = fitHead(s.label(_valuesList, _items[i].kind), f, X + 306 - pw - 10 - (lx + 15));
        drawText(layer, name.c_str(), f, i == _cursor ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, lx + 15, ty,
                 X + 306 - pw - 6, ty + lh);
        drawText(layer, pct, f, MUTED, LV_TEXT_ALIGN_RIGHT, X + 306 - pw - 4, ty, X + 306, ty + lh);
    }
    if (_listTop > 0) drawTriangle(layer, X + 305, ly0 + 6, X + 313, ly0 + 6, X + 309, ly0 + 1, MUTED);
    if (_listTop + shown < n) {
        const int yb = ly0 + shown * rowH - 2;
        drawTriangle(layer, X + 305, yb - 5, X + 313, yb - 5, X + 309, yb, MUTED);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Emulator assertions (read-only)
// ════════════════════════════════════════════════════════════════════════════

bool StatisticsApp::debugCheck(const std::string& query, std::string& detail) {
    std::istringstream in(query);
    std::string what;
    in >> what;
    const ListStore& s = ListStore::instance();
    char buf[96];
    auto near = [](double v, double w) { return std::fabs(v - w) <= 1e-9 * std::max(1.0, std::fabs(w)); };
    auto expectInt = [&](int actual) { int n = -99; in >> n; detail = std::to_string(actual); return n == actual; };
    if (what == "tab") {
        std::string want; in >> want;
        static const char* const tabs[] = {"data", "stats", "graph", "tests"};
        detail = tabs[static_cast<int>(_tab)];
        return want == detail;
    }
    {
        bool result = false;
        if (testsDebugCheck(query, detail, result)) return result;
        if (randomDebugCheck(query, detail, result)) return result;
    }
    if (what == "cell") {   // cell LIST ROW VALUE|empty, both 1-based as on screen
        int l = 0, r = 0; std::string want; in >> l >> r >> want;
        --l; --r;
        if (l < 0 || l >= ListStore::kMaxLists || r < 0 || r >= ListStore::kMaxRows) { detail = "bad cell"; return false; }
        if (!s.has(l, r)) { detail = "empty"; return want == "empty"; }
        if (s.kind(l) == ListKind::Categorical) {   // a label; '_' stands for a space
            detail = s.label(l, static_cast<int>(s.value(l, r)));
            std::replace(want.begin(), want.end(), '_', ' ');
            return want == detail;
        }
        std::snprintf(buf, sizeof(buf), "%.12g", s.value(l, r));
        detail = buf;
        char* end = nullptr;
        const double w = std::strtod(want.c_str(), &end);
        return end && *end == '\0' && near(s.value(l, r), w);
    }
    if (what == "rows") { int l = 0; in >> l; return expectInt(s.rows(l - 1)); }
    if (what == "muted") { int l = 0, r = 0; in >> l >> r; return expectInt(s.muted(l - 1, r - 1) ? 1 : 0); }
    if (what == "focus") {
        int l = 0, r = 0; in >> l >> r;
        std::snprintf(buf, sizeof(buf), "%d %d", _list + 1, _row + 1);
        detail = buf;
        return l == _list + 1 && r == _row + 1;
    }
    if (what == "left") return expectInt(_left + 1);
    if (what == "top") return expectInt(_top + 1);
    if (what == "typing") {   // '_' stands for a space
        std::string want; in >> want;
        std::replace(want.begin(), want.end(), '_', ' ');
        detail = _typing ? (_len ? std::string(_buf) : "empty") : "none";
        return want == detail;
    }
    if (what == "tabs-focused") return expectInt(_tabsFocused ? 1 : 0);
    if (what == "header") return expectInt(_onHeader ? 1 : 0);
    if (what == "menu-focus") return expectInt(_menuFocus + 1);
    if (what == "kind") {   // kind LIST number|text
        int l = 0; std::string want; in >> l >> want;
        detail = s.kind(l - 1) == ListKind::Categorical ? "text" : "number";
        return want == detail;
    }
    if (what == "name") {   // name LIST NAME
        int l = 0; std::string want; in >> l >> want;
        detail = s.name(l - 1);
        return want == detail;
    }
    if (what == "labels") { int l = 0; in >> l; return expectInt(s.labelCount(l - 1)); }
    if (what == "stats-note") {   // stats-note TEXT: one of the Stats tab's notes ('_' for a space)
        std::string want; std::getline(in, want);
        while (!want.empty() && want[0] == ' ') want.erase(0, 1);
        std::replace(want.begin(), want.end(), '_', ' ');
        Line lines[MAX_LINES];
        const int n = buildLines(lines, MAX_LINES);
        detail.clear();
        for (int i = 0; i < n; ++i) {
            if (lines[i].kind != Line::NOTE && lines[i].kind != Line::WARNING) continue;
            if (lines[i].label == want) return true;
            detail += lines[i].label + " | ";
        }
        return false;
    }
    if (what == "note") {   // note none|warn|info
        std::string want; in >> want;
        detail = _note.empty() ? "none" : _noteWarn ? "warn" : "info";
        return want == detail;
    }
    if (what == "formula-error" || what == "name-error") {   // none|empty|syntax|parentheses|no-list|too-long|unknown|text|taken
        std::string want; in >> want;
        const int e = what == "formula-error" ? _formulaError : _nameError;
        switch (e) {
            case 0: detail = "none"; break;
            case S_ERR_FORMULA_EMPTY: case S_ERR_NAME_EMPTY: detail = "empty"; break;
            case S_ERR_FORMULA_PARENS: detail = "parentheses"; break;
            case S_ERR_FORMULA_NOLIST: detail = "no-list"; break;
            case S_ERR_FORMULA_LONG: detail = "too-long"; break;
            case S_ERR_FORMULA_UNKNOWN: detail = "unknown"; break;
            case S_ERR_FORMULA_TEXT: detail = "text"; break;
            case S_ERR_NAME_TAKEN: detail = "taken"; break;
            default: detail = "syntax"; break;
        }
        return want == detail;
    }
    if (what == "overlay") {
        std::string want; in >> want;
        static const char* const names[] = {"none",    "menu",    "list-menu",   "confirm-clear-all", "dataset",
                                            "rename",  "formula", "graph-types", "graph-options",
                                            "test-list", "test-inputs", "random"};
        detail = names[static_cast<int>(_overlayKind)];
        return want == detail;
    }
    if (what == "dataset") {   // dataset VALUES FREQ (FREQ 0 = none)
        int v = 0, f = -1; in >> v >> f;
        std::snprintf(buf, sizeof(buf), "%d %d", _valuesList + 1, _freqList + 1);
        detail = buf;
        return v == _valuesList + 1 && f == _freqList + 1;
    }
    if (what == "pair") {   // pair LIST (0 = none)
        int want = -1; in >> want;
        detail = std::to_string(_pairList + 1);
        return want == _pairList + 1;
    }
    if (what == "mode") {   // mode values|classes|summary
        std::string want; in >> want;
        static const char* const modes[] = {"values", "classes", "summary", "randvar"};
        detail = modes[static_cast<int>(_mode)];
        return want == detail;
    }
    if (what == "group") {   // group none|all|LABEL ('_' for a space)
        std::string want; in >> want;
        std::replace(want.begin(), want.end(), '_', ' ');
        const int g = groupList();
        detail = g < 0 ? "none" : _group < 0 ? "all" : s.label(g, _group);
        return want == detail;
    }
    if (what == "skipped") { ensureSummary(); return expectInt(_skipped); }
    if (what == "excluded") { ensureSummary(); return expectInt(_excluded); }
    if (what == "summary") {
        ensureSummary();
        std::string want; in >> want;
        static const char* const names[] = {"ok", "empty", "bad-frequency", "bad-class", "overlap", "need-lists", "need-given", "bad-prob"};
        detail = names[static_cast<int>(_sumStatus)];
        return want == detail;
    }
    if (what == "stat") {   // stat NAME VALUE|nan (relative 1e-9)
        std::string name, want; in >> name >> want;
        if (name == "n") {
            ensureSummary();
            std::snprintf(buf, sizeof(buf), "%.12g", _sum.n);
            detail = buf;
            if (_sumText) {
                std::snprintf(buf, sizeof(buf), "%.12g", _catTotal);
                detail = buf;
            }
            return _sumStatus == SumStatus::OK && near(_sumText ? _catTotal : _sum.n, std::strtod(want.c_str(), nullptr));
        }
        Line lines[MAX_LINES];
        const int count = buildLines(lines, MAX_LINES);
        for (int i = 0; i < count; ++i) {
            if (name != lines[i].key) continue;
            std::snprintf(buf, sizeof(buf), "%.12g", lines[i].number);
            detail = buf;
            if (want == "nan") return std::isnan(lines[i].number);
            char* end = nullptr;
            const double w = std::strtod(want.c_str(), &end);
            return end && *end == '\0' && near(lines[i].number, w);
        }
        detail = "no such line";
        return false;
    }
    if (what == "graph") {   // graph hist|box|dot|stem|ogive|qq|bar|pie|none (what is drawn)
        ensureGraph();
        std::string want; in >> want;
        static const char* const names[] = {"hist", "box", "dot", "stem", "ogive", "qq", "scatter", "bar", "pie"};
        detail = _graphStatus != GraphStatus::OK ? "none" : names[static_cast<int>(_shownType)];
        return want == detail;
    }
    if (what == "graph-status") {   // ok|no-data|summary-only|too-many-bins|all-below
        ensureGraph();
        std::string want; in >> want;
        static const char* const names[] = {"ok",        "no-data",        "summary-only",   "too-many-bins",
                                            "all-below", "too-many-lines", "too-many-values", "no-pairs"};
        detail = names[static_cast<int>(_graphStatus)];
        return want == detail;
    }
    if (what == "bins") { ensureGraph(); return expectInt(_graphStatus == GraphStatus::OK && _shownType == GraphType::HISTOGRAM ? static_cast<int>(_items.size()) : 0); }
    if (what == "items") { ensureGraph(); return expectInt(static_cast<int>(_items.size())); }
    if (what == "boxes") { ensureGraph(); return expectInt(static_cast<int>(_boxes.size())); }
    if (what == "cursor") return expectInt(_cursor + 1);
    if (what == "bin-width" || what == "bin-start") {
        ensureGraph();
        double w = 0; in >> w;
        const double v = what == "bin-width" ? _hist.width : _hist.start;
        std::snprintf(buf, sizeof(buf), "%.12g", v);
        detail = buf;
        return near(v, w);
    }
    if (what == "item") {   // item K COUNT|VALUE (1-based): a bin or bar's count, a box part's or dot's value
        ensureGraph();
        int k = 0; double w = 0; in >> k >> w;
        if (k < 1 || k > static_cast<int>(_items.size())) { detail = "no such item"; return false; }
        const GraphItem& it = _items[k - 1];
        // a box part's or dot's value, a Q-Q point's z, otherwise a count
        const double v = _shownType == GraphType::BOX || _shownType == GraphType::DOT       ? it.x
                         : _shownType == GraphType::QQ || _shownType == GraphType::SCATTER ? it.x2
                                                                                           : it.w;
        std::snprintf(buf, sizeof(buf), "%.12g", v);
        detail = buf;
        return near(v, w);
    }
    if (what == "bands") { ensureGraph(); return expectInt(_graphStatus == GraphStatus::OK ? _bands : 0); }
    if (what == "split") { ensureGraph(); return expectInt(_stem.split); }
    if (what == "leaf-unit" || what == "qq-r") {
        ensureGraph();
        double w = 0; in >> w;
        const double v = what == "leaf-unit" ? _stem.unit : _qq.r;
        std::snprintf(buf, sizeof(buf), "%.12g", v);
        detail = buf;
        return near(v, w);
    }
    if (what == "stem-line") {   // stem-line K TEXT: "0|2_4_4_4" ('-' for the minus, '_' for a space)
        ensureGraph();
        int k = 0; in >> k;
        std::string want; std::getline(in, want);
        while (!want.empty() && want[0] == ' ') want.erase(0, 1);
        std::replace(want.begin(), want.end(), '_', ' ');
        if (k < 1 || k > static_cast<int>(_stem.lines.size())) { detail = "no such line"; return false; }
        const st::StemLine& l = _stem.lines[k - 1];
        detail = (l.negative ? "-" : "") + std::to_string(l.stem) + "|";
        for (int i = 0; i < l.count; ++i) {
            if (i) detail += ' ';
            detail += static_cast<char>('0' + _stem.leaves[l.first + i]);
        }
        return want == detail;
    }
    if (what == "box") {   // box B PART VALUE: B 1-based, PART min|q1|median|q3|max|low|high|outliers
        ensureGraph();
        int b = 0; std::string part; double w = 0; in >> b >> part >> w;
        if (b < 1 || b > static_cast<int>(_boxes.size())) { detail = "no such box"; return false; }
        const st::BoxPlot& bx = _boxes[b - 1];
        double v = NAN;
        if (part == "min") v = bx.min;
        else if (part == "q1") v = bx.q1;
        else if (part == "median") v = bx.median;
        else if (part == "q3") v = bx.q3;
        else if (part == "max") v = bx.max;
        else if (part == "low") v = bx.lowWhisker;
        else if (part == "high") v = bx.highWhisker;
        else if (part == "outliers") v = bx.outliers;
        std::snprintf(buf, sizeof(buf), "%.12g", v);
        detail = buf;
        return near(v, w);
    }
    if (what == "trace") {   // trace TEXT: the info line, '_' for a space
        ensureGraph();
        std::string want; std::getline(in, want);
        while (!want.empty() && want[0] == ' ') want.erase(0, 1);
        std::replace(want.begin(), want.end(), '_', ' ');
        detail = _cursor >= 0 ? itemText(_cursor) : graphInfo();
        return want == detail;
    }
    if (what == "lang") {
        std::string want; in >> want;
        detail = spanish() ? "es" : "en";
        return want == detail;
    }
    detail = "unknown query";
    return false;
}
