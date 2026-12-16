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

// StatisticsTestsTab.cpp — the Tests tab of StatisticsApp (STATISTICS-REVAMP-01,
// phase 4A): z and t tests and intervals for one or two means (pooled or
// Welch), paired data, one or two proportions, a variance (χ²) and two
// variances (F). The numbers come from the shared lists or are typed; the
// result shows the sampling distribution with the p-value shaded and the
// critical values dashed. Phase 4B adds the count tests: χ² goodness of fit,
// χ² independence and homogeneity of a two-way table (from two text lists,
// count lists or a typed 2 × 2) and Fisher's exact test, with the observed
// and expected count of every cell. Phase 4C adds one-way ANOVA (with Tukey
// or Bonferroni comparisons) and two-way ANOVA of a balanced design.
// Engine: src/math/stats/StatsInference and StatsAnova.

#include "StatisticsApp.h"
#include "StatisticsUi.h"
#include "../data/ListStore.h"
#include "../math/stats/StatsDistributions.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>

using numos::data::ListKind;
using numos::data::ListStore;
namespace st = numos::stats;
using namespace numos::statsui;

namespace {

// ════════════════════════════════════════════════════════════════════════════
// Strings (English, Spanish)
// ════════════════════════════════════════════════════════════════════════════

enum TStr : int {
    T_NAME_Z1, T_NAME_T1, T_NAME_Z2, T_NAME_T2, T_NAME_PAIRED, T_NAME_PROP1, T_NAME_PROP2, T_NAME_VAR1, T_NAME_VAR2,
    T_NAME_GOF, T_NAME_INDEP, T_NAME_HOMOG, T_NAME_FISHER, T_NAME_ANOVA1, T_NAME_ANOVA2,
    T_NAME_SIGN, T_NAME_WILCOXON, T_NAME_MWU, T_NAME_KRUSKAL,
    T_NAME_PW_T1, T_NAME_PW_T2, T_NAME_PW_PROP1, T_NAME_PW_PROP2, T_NAME_BOOT, T_NAME_PERM,
    T_DESC_Z1, T_DESC_T1, T_DESC_Z2, T_DESC_T2, T_DESC_PAIRED, T_DESC_PROP1, T_DESC_PROP2, T_DESC_VAR1, T_DESC_VAR2,
    T_DESC_GOF, T_DESC_INDEP, T_DESC_HOMOG, T_DESC_FISHER, T_DESC_ANOVA1, T_DESC_ANOVA2,
    T_DESC_SIGN, T_DESC_WILCOXON, T_DESC_MWU, T_DESC_KRUSKAL,
    T_DESC_PW_T1, T_DESC_PW_T2, T_DESC_PW_PROP1, T_DESC_PW_PROP2, T_DESC_BOOT, T_DESC_PERM,
    T_HEAD_MEANS, T_HEAD_PROPS, T_HEAD_VARS, T_HEAD_COUNTS, T_HEAD_ANOVA, T_HEAD_NONPARAM, T_HEAD_POWER, T_LIST_TITLE, T_INPUTS_TITLE,
    T_F_DATA, T_LISTS, T_SUMMARY, T_F_SAMPLE, T_F_FREQ, T_F_MEAN, T_F_SD, T_F_N, T_F_SIGMA, T_F_X, T_F_H0, T_F_H1,
    T_F_VARIANCES, T_UNEQUAL, T_EQUAL, T_F_ALPHA, T_NONE, T_EXPLAIN_PAIRED, T_EXPLAIN_PROP,
    T_STATISTIC, T_DF, T_DF_SYM, T_P, T_REJECT, T_KEEP, T_INTERVAL, T_BOUND_LOW, T_BOUND_HIGH, T_LOWER, T_UPPER,
    T_SAMPLE_MEAN, T_DIFF, T_MEAN_DIFF, T_SAMPLE_PROP, T_SAMPLE_VAR, T_RATIO, T_SE, T_MARGIN, T_POOLED_SD,
    T_POOLED_P, T_SIZE, T_MEAN, T_SD, T_PROPORTION, T_SAMPLE_HEAD, T_DIFF_HEAD, T_SAMPLES_HEAD, T_LEFT_OUT_ONE,
    T_LEFT_OUT_MANY, T_PAIRS,
    T_E_TEXT_LIST, T_E_FEW, T_E_FEW_N, T_E_BAD_FREQ, T_E_NEED_NUMBERS, T_E_NO_SPREAD, T_E_BAD_COUNTS, T_E_BAD_P0,
    T_E_BAD_SIGMA, T_E_BAD_ALPHA, T_E_NO_PAIRS, T_E_NO_RESULT,
    T_HINT_TESTS, T_HINT_LIST, T_HINT_INPUTS, T_HINT_INPUTS_NUMBER,
    // Count tests (phase 4B).
    T_F_OBS, T_F_EXPECTED, T_EQUAL_COUNTS, T_F_NAMES, T_F_TABLE, T_TEXT_LISTS, T_COUNT_LISTS, T_TYPED, T_F_ROWS,
    T_F_COLS, T_F_FIRST_COL, T_F_LAST_COL, T_CELL_RC, T_ROW_N, T_ROW_LIST, T_EXPLAIN_GOF, T_EXPLAIN_GOF_TEXT,
    T_EXPLAIN_TEXT, T_EXPLAIN_COUNTS, T_EXPLAIN_TYPED, T_H0_GOF, T_H0_INDEP, T_H0_HOMOG, T_ODDS_RATIO,
    T_TOTAL, T_CATS_HEAD, T_TABLE_HEAD, T_CELL, T_SMALL_E_ONE, T_SMALL_E_MANY, T_TRY_FISHER, T_MORE_CELLS,
    T_E_NEED_LABELS, T_E_SAME_LIST, T_E_BLANK_CELL, T_E_BAD_COUNT, T_E_BAD_EXPECTED, T_E_FEW_CATS, T_E_SMALL_TABLE,
    T_E_EMPTY_LINE, T_E_NOT_2X2, T_E_TOO_BIG, T_E_BAD_CELLS, T_HINT_TESTS_COUNTS,
    // ANOVA (phase 4C).
    T_F_GROUPS_FROM, T_VALUES_LABELS, T_LIST_PER_GROUP, T_F_VALUES, T_F_GROUPS, T_F_FACTOR_A, T_F_FACTOR_B,
    T_F_FIRST_LIST, T_F_LAST_LIST, T_F_COMPARE, T_TUKEY, T_BONFERRONI, T_EXPLAIN_ANOVA_VALUES,
    T_EXPLAIN_ANOVA_LISTS, T_EXPLAIN_ANOVA2, T_H0_ANOVA1, T_H0_ANOVA2, T_DF1_SYM, T_DF2_SYM, T_ANOVA_HEAD,
    T_SOURCE, T_SS, T_MS, T_GROUPS_ROW, T_ERROR_ROW, T_TOTAL_ROW, T_GROUPS_HEAD, T_CELLS_HEAD, T_GROUP,
    T_MEAN_COL, T_PAIRS_HEAD, T_PAIR, T_DIFF_COL, T_LOWER_COL, T_UPPER_COL, T_EFFECT_REJECT, T_EFFECT_KEEP,
    T_NO_INTERACTION, T_PAIRS_LIMIT, T_MORE_PAIRS, T_MORE_GROUPS,
    T_E_FEW_GROUPS, T_E_EMPTY_GROUP, T_E_FEW_LEVELS, T_E_SAME_FACTOR, T_E_EMPTY_COMBO, T_E_UNBALANCED,
    T_E_NO_ERROR_DF,
    // Non-parametric (phase 5A).
    T_ONE_LIST, T_PAIRED_LISTS, T_MEDIAN_SYM, T_MEDIAN_D_SYM, T_ABOVE, T_BELOW, T_RANKS_POS, T_RANKS_NEG,
    T_U_SAMPLE, T_Z_NORMAL, T_METHOD_BINOM, T_METHOD_EXACT, T_METHOD_PERM, T_METHOD_NORMAL_W, T_METHOD_NORMAL_U,
    T_METHOD_CHI2, T_KW_SMALL, T_AT_H0, T_MEDIAN, T_MEDIAN_COL, T_RANK_COL, T_EXPLAIN_NP_ONE, T_EXPLAIN_MWU,
    T_H0_KRUSKAL, T_KW_GROUPS_HEAD, T_E_ALL_AT_H0, T_E_ALL_EQUAL, T_E_TOO_MANY,
    // Power and sample size (phase 5B).
    T_POWER_PREFIX, T_F_SOLVE, T_SOLVE_POWER, T_SOLVE_N, T_SOLVE_EFFECT, T_F_DELTA, T_F_PW_SD, T_F_PW_N,
    T_F_PW_N_EACH, T_F_PW_POWER, T_F_PW_P0, T_F_PW_P, T_F_PW_P1, T_F_PW_P2, T_POWER, T_BETA, T_N_EACH, T_EFFECT_D,
    T_NONCENTRAL, T_CRIT, T_PW_METHOD_T, T_PW_METHOD_Z, T_PW_SMALLEST_N, T_PW_EFFECT_NOTE, T_EXPLAIN_PW_T1,
    T_EXPLAIN_PW_T2, T_EXPLAIN_PW_PROP2, T_PW_H0_PROP, T_PW_TRUE_PROP, T_PW_AT_N,
    T_E_PW_BAD_N, T_E_PW_BAD_POWER, T_E_PW_BAD_P, T_E_PW_NO_EFFECT, T_E_PW_WRONG_SIDE, T_E_PW_TOO_BIG,
    T_E_PW_UNREACHABLE,
    // Resampling (phase 6).
    T_HEAD_RESAMPLE, T_F_STAT, T_STAT_MEAN, T_STAT_MEDIAN, T_STAT_SD, T_EST_MEAN, T_EST_MEDIAN, T_EST_SD,
    T_F_RESAMPLES, T_F_SEED, T_EXPLAIN_BOOT, T_EXPLAIN_PERM, T_BOOT_INTERVAL, T_BOOT_SE, T_BOOT_BIAS, T_RESAMPLES,
    T_SEED, T_METHOD_BOOT, T_METHOD_PERMT, T_AS_EXTREME, T_OBS_DIFF, T_DIFF_SHORT, T_E_RS_B, T_E_RS_SEED,
    T_E_RS_WORK,
    T_COUNT
};

struct TText { const char* en; const char* es; };
const TText TT[T_COUNT] = {
    {"1-sample z", "z de 1 muestra"},
    {"1-sample t", "t de 1 muestra"},
    {"2-sample z", "z de 2 muestras"},
    {"2-sample t", "t de 2 muestras"},
    {"Paired t", "t pareada"},
    {"1-proportion z", "z de 1 proporci\xC3\xB3n"},
    {"2-proportion z", "z de 2 proporciones"},
    {"\xCF\x87\xC2\xB2 variance", "\xCF\x87\xC2\xB2 de varianza"},
    {"2-sample F", "F de 2 varianzas"},
    {"\xCF\x87\xC2\xB2 goodness of fit", "\xCF\x87\xC2\xB2 de bondad de ajuste"},
    {"\xCF\x87\xC2\xB2 independence", "\xCF\x87\xC2\xB2 de independencia"},
    {"\xCF\x87\xC2\xB2 homogeneity", "\xCF\x87\xC2\xB2 de homogeneidad"},
    {"Fisher exact", "Exacta de Fisher"},
    {"One-way ANOVA", "ANOVA de un factor"},
    {"Two-way ANOVA", "ANOVA de dos factores"},
    {"Sign test", "Prueba de signos"},
    {"Wilcoxon", "Wilcoxon"},
    {"Mann-Whitney", "Mann-Whitney"},
    {"Kruskal-Wallis", "Kruskal-Wallis"},
    {"1-sample t", "t de 1 muestra"},
    {"2-sample t", "t de 2 muestras"},
    {"1-proportion z", "z de 1 proporci\xC3\xB3n"},
    {"2-proportion z", "z de 2 proporciones"},
    {"Bootstrap interval", "Intervalo bootstrap"},
    {"Permutation test", "Prueba de permutaci\xC3\xB3n"},
    {"a mean, \xCF\x83 known", "una media, \xCF\x83 conocida"},
    {"a mean", "una media"},
    {"two means, \xCF\x83 known", "dos medias, \xCF\x83 conocidas"},
    {"two means", "dos medias"},
    {"before and after", "antes y despu\xC3\xA9s"},
    {"a proportion", "una proporci\xC3\xB3n"},
    {"two proportions", "dos proporciones"},
    {"a variance", "una varianza"},
    {"two variances", "dos varianzas"},
    {"counts vs expected", "recuentos vs. esperados"},
    {"two-way table", "tabla de doble entrada"},
    {"same shares in groups", "mismo reparto por grupos"},
    {"2 \xC3\x97 2 table", "tabla 2 \xC3\x97 2"},
    {"means of k groups", "medias de k grupos"},
    {"two factors", "dos factores"},
    {"median, by signs", "mediana, por signos"},
    {"median, signed ranks", "mediana, rangos"},
    {"two samples, ranks", "dos muestras, rangos"},
    {"k groups, ranks", "k grupos, rangos"},
    {"a mean, or paired", "una media, o pareada"},
    {"two means, n each", "dos medias, n cada una"},
    {"a proportion", "una proporci\xC3\xB3n"},
    {"two proportions, n each", "dos prop., n cada una"},
    {"a resampled interval", "intervalo por remuestreo"},
    {"two means, shuffled", "dos medias, barajadas"},
    {"Means", "Medias"},
    {"Proportions", "Proporciones"},
    {"Variances", "Varianzas"},
    {"Counts", "Recuentos"},
    {"ANOVA", "ANOVA"},
    {"Non-parametric", "No param\xC3\xA9tricas"},
    {"Power and sample size", "Potencia y tama\xC3\xB1o muestral"},
    {"Test", "Prueba"},
    {"%s  \xC2\xB7  inputs", "%s  \xC2\xB7  datos"},
    {"Data", "Datos"},
    {"Lists", "Listas"},
    {"Summary", "Resumen"},
    {"Sample%s", "Muestra%s"},
    {"Frequencies%s", "Frecuencias%s"},
    {"Mean%s", "Media%s"},
    {"SD %s", "Desv. t\xC3\xADpica %s"},
    {"Size %s", "Tama\xC3\xB1o %s"},
    {"Known %s", "%s conocida"},
    {"Successes %s", "\xC3\x89xitos %s"},
    {"H\xE2\x82\x80:  %s =", "H\xE2\x82\x80:  %s ="},
    {"H\xE2\x82\x81", "H\xE2\x82\x81"},
    {"Variances", "Varianzas"},
    {"Unequal (Welch)", "Distintas (Welch)"},
    {"Equal (pooled)", "Iguales (agrupada)"},
    {"Significance \xCE\xB1", "Significaci\xC3\xB3n \xCE\xB1"},
    {"none", "ninguna"},
    {"d = %s \xE2\x88\x92 %s on each row with both values.", "d = %s \xE2\x88\x92 %s en cada fila con ambos valores."},
    {"x successes out of n, both whole numbers.", "x \xC3\xA9xitos de n, ambos n\xC3\xBAmeros enteros."},
    {"Statistic", "Estad\xC3\xADstico"},
    {"Degrees of freedom", "Grados de libertad"},
    {"df", "gl"},
    {"p-value", "valor p"},
    {"At \xCE\xB1 = %s: reject H\xE2\x82\x80.", "Con \xCE\xB1 = %s: se rechaza H\xE2\x82\x80."},
    {"At \xCE\xB1 = %s: H\xE2\x82\x80 is not rejected.", "Con \xCE\xB1 = %s: no se rechaza H\xE2\x82\x80."},
    {"%s %% interval for %s", "Intervalo del %s %% para %s"},
    {"%s %% lower bound for %s", "Cota inferior del %s %% para %s"},
    {"%s %% upper bound for %s", "Cota superior del %s %% para %s"},
    {"Lower", "Inferior"},
    {"Upper", "Superior"},
    {"Sample mean", "Media muestral"},
    {"Difference", "Diferencia"},
    {"Mean difference", "Media de diferencias"},
    {"Sample proportion", "Proporci\xC3\xB3n muestral"},
    {"Sample variance", "Varianza muestral"},
    {"Variance ratio", "Raz\xC3\xB3n de varianzas"},
    {"Standard error", "Error est\xC3\xA1ndar"},
    {"Margin of error", "Margen de error"},
    {"Pooled SD", "Desv. t\xC3\xADpica agrupada"},
    {"Pooled proportion", "Proporci\xC3\xB3n agrupada"},
    {"Size", "Tama\xC3\xB1o"},
    {"Mean", "Media"},
    {"SD", "Desv. t\xC3\xADpica"},
    {"Proportion", "Proporci\xC3\xB3n"},
    {"Sample%s", "Muestra%s"},
    {"Differences  \xC2\xB7  %s \xE2\x88\x92 %s", "Diferencias  \xC2\xB7  %s \xE2\x88\x92 %s"},
    {"Samples", "Muestras"},
    {"%s: 1 row left out (blank or excluded).", "%s: 1 fila fuera (vac\xC3\xAD" "a o excluida)."},
    {"%s: %d rows left out (blank or excluded).", "%s: %d filas fuera (vac\xC3\xAD" "as o excluidas)."},
    {"Pairs", "Pares"},
    {"%s holds text, not numbers.", "%s contiene texto, no n\xC3\xBAmeros."},
    {"%s has too few values for this test.", "%s tiene pocos valores para esta prueba."},
    {"n is too small for this test.", "n es demasiado peque\xC3\xB1o para esta prueba."},
    {"Row %d of %s: not a valid frequency.", "Fila %d de %s: frecuencia no v\xC3\xA1lida."},
    {"Some numbers are missing: TOOLS.", "Faltan n\xC3\xBAmeros: TOOLS."},
    {"No spread in the data (s = 0).", "Los datos no var\xC3\xAD" "an (s = 0)."},
    {"x and n: whole numbers, x from 0 to n.", "x y n enteros, con x de 0 a n."},
    {"p\xE2\x82\x80 must be between 0 and 1.", "p\xE2\x82\x80 debe estar entre 0 y 1."},
    {"\xCF\x83 must be above 0.", "\xCF\x83 debe ser mayor que 0."},
    {"\xCE\xB1 must be between 0 and 1.", "\xCE\xB1 debe estar entre 0 y 1."},
    {"Fewer than 2 rows have both values.", "Menos de 2 filas tienen ambos valores."},
    {"No test with these numbers.", "Sin prueba con estos n\xC3\xBAmeros."},
    {"\xE2\x86\x91\xE2\x86\x93 Scroll   \xE2\x86\x90\xE2\x86\x92 H\xE2\x82\x81   EXE Tests   TOOLS Inputs", "\xE2\x86\x91\xE2\x86\x93 Desplazar   \xE2\x86\x90\xE2\x86\x92 H\xE2\x82\x81   EXE Pruebas   TOOLS Datos"},
    {"\xE2\x86\x91\xE2\x86\x93 Choose   EXE Inputs   BACK Close", "\xE2\x86\x91\xE2\x86\x93 Elegir   EXE Datos   BACK Cerrar"},
    {"\xE2\x86\x91\xE2\x86\x93 Field   \xE2\x86\x90\xE2\x86\x92 Change   EXE Done", "\xE2\x86\x91\xE2\x86\x93 Campo   \xE2\x86\x90\xE2\x86\x92 Cambiar   EXE Listo"},
    {"\xE2\x86\x91\xE2\x86\x93 Field   0-9 Type   AC Clear   EXE Done", "\xE2\x86\x91\xE2\x86\x93 Campo   0-9 Escribir   AC Borrar   EXE Listo"},
    {"Observed", "Observados"},
    {"Expected", "Esperados"},
    {"equal", "iguales"},
    {"Names", "Nombres"},
    {"Table from", "Tabla desde"},
    {"Text lists", "Listas de texto"},
    {"Count lists", "Listas de recuentos"},
    {"Typed 2 \xC3\x97 2", "2 \xC3\x97 2 escrita"},
    {"Rows", "Filas"},
    {"Columns", "Columnas"},
    {"First column", "Primera columna"},
    {"Last column", "\xC3\x9Altima columna"},
    {"Row %d \xC2\xB7 column %d", "Fila %d \xC2\xB7 columna %d"},
    {"Row %d", "Fila %d"},
    {"Row %d \xC2\xB7 %s", "Fila %d \xC2\xB7 %s"},
    {"One count per row; expected: equal, or a list (scaled to the total).", "Un recuento por fila; esperados: iguales, o una lista (escalada al total)."},
    {"The labels of a text list are counted; expected: row k for label k.", "Se cuentan las etiquetas de una lista de texto; esperado: fila k para la etiqueta k."},
    {"One row per observation, with a label in each list.", "Una fila por observaci\xC3\xB3n, con una etiqueta en cada lista."},
    {"Each list is a column of counts, each row a row of the table.", "Cada lista es una columna de recuentos y cada fila, una fila de la tabla."},
    {"A 2 \xC3\x97 2 table of whole counts.", "Una tabla 2 \xC3\x97 2 de recuentos enteros."},
    {"H\xE2\x82\x80: the data fit the expected counts.", "H\xE2\x82\x80: los datos se ajustan a lo esperado."},
    {"H\xE2\x82\x80: rows and columns are independent.", "H\xE2\x82\x80: filas y columnas son independientes."},
    {"H\xE2\x82\x80: every row has the same distribution.", "H\xE2\x82\x80: las filas tienen el mismo reparto."},
    {"Odds ratio", "Raz\xC3\xB3n de odds"},
    {"Total", "Total"},
    {"Categories  \xC2\xB7  %d", "Categor\xC3\xAD" "as  \xC2\xB7  %d"},
    {"Table  \xC2\xB7  %d \xC3\x97 %d", "Tabla  \xC2\xB7  %d \xC3\x97 %d"},
    {"Cell", "Celda"},
    {"1 expected count is below 5.", "1 recuento esperado es menor que 5."},
    {"%d expected counts are below 5.", "%d recuentos esperados son menores que 5."},
    {"Small counts in a 2 \xC3\x97 2 table: try Fisher exact.", "Recuentos peque\xC3\xB1os en 2 \xC3\x97 2: prueba la exacta de Fisher."},
    {"%d more cells not shown.", "%d celdas m\xC3\xA1s sin mostrar."},
    {"%s holds numbers, not labels.", "%s contiene n\xC3\xBAmeros, no etiquetas."},
    {"Rows and columns need two different lists.", "Filas y columnas necesitan dos listas distintas."},
    {"Row %d of %s is blank.", "La fila %d de %s est\xC3\xA1 vac\xC3\xAD" "a."},
    {"Row %d of %s: not a whole count.", "Fila %d de %s: no es un recuento entero."},
    {"Row %d of %s: expected must be above 0.", "Fila %d de %s: el esperado debe ser mayor que 0."},
    {"At least 2 categories are needed.", "Hacen falta al menos 2 categor\xC3\xAD" "as."},
    {"The table needs 2 rows and 2 columns at least.", "La tabla necesita al menos 2 filas y 2 columnas."},
    {"A row or column of the table is all zeros.", "Una fila o columna de la tabla es todo ceros."},
    {"Fisher needs a 2 \xC3\x97 2 table (this is %d \xC3\x97 %d).", "Fisher necesita una tabla 2 \xC3\x97 2 (esta es %d \xC3\x97 %d)."},
    {"Too many cells (400 at most).", "Demasiadas celdas (400 como m\xC3\xA1ximo)."},
    {"Counts must be whole numbers, 0 or more.", "Los recuentos deben ser enteros, 0 o m\xC3\xA1s."},
    {"\xE2\x86\x91\xE2\x86\x93 Scroll   EXE Tests   TOOLS Inputs", "\xE2\x86\x91\xE2\x86\x93 Desplazar   EXE Pruebas   TOOLS Datos"},
    {"Groups from", "Grupos desde"},
    {"Values + labels", "Valores + etiquetas"},
    {"One list per group", "Una lista por grupo"},
    {"Values", "Valores"},
    {"Groups", "Grupos"},
    {"Factor A", "Factor A"},
    {"Factor B", "Factor B"},
    {"First list", "Primera lista"},
    {"Last list", "\xC3\x9Altima lista"},
    {"Comparisons", "Comparaciones"},
    {"Tukey", "Tukey"},
    {"Bonferroni", "Bonferroni"},
    {"One row per value, with its group's label in the other list.", "Una fila por valor, con la etiqueta de su grupo en la otra lista."},
    {"Each list holds the values of one group.", "Cada lista contiene los valores de un grupo."},
    {"The same number of values for every pair of levels.", "El mismo n\xC3\xBAmero de valores para cada par de niveles."},
    {"H\xE2\x82\x80: every group has the same mean.", "H\xE2\x82\x80: todos los grupos tienen la misma media."},
    {"H\xE2\x82\x80 on each line: that term has no effect.", "H\xE2\x82\x80 en cada l\xC3\xADnea: ese t\xC3\xA9rmino no influye."},
    {"df\xE2\x82\x81", "gl\xE2\x82\x81"},
    {"df\xE2\x82\x82", "gl\xE2\x82\x82"},
    {"ANOVA table", "Tabla ANOVA"},
    {"Source", "Fuente"},
    {"SS", "SC"},
    {"MS", "CM"},
    {"Groups", "Grupos"},
    {"Error", "Error"},
    {"Total", "Total"},
    {"Groups  \xC2\xB7  %d", "Grupos  \xC2\xB7  %d"},
    {"Cells  \xC2\xB7  %d \xC3\x97 %d  \xC2\xB7  %d each", "Celdas  \xC2\xB7  %d \xC3\x97 %d  \xC2\xB7  %d cada una"},
    {"Group", "Grupo"},
    {"Mean", "Media"},
    {"%s  \xC2\xB7  %s %%", "%s  \xC2\xB7  %s %%"},
    {"Pair", "Par"},
    {"Diff.", "Dif."},
    {"Lower", "Inf."},
    {"Upper", "Sup."},
    {"%s: reject H\xE2\x82\x80 at \xCE\xB1 = %s.", "%s: se rechaza H\xE2\x82\x80 con \xCE\xB1 = %s."},
    {"%s: H\xE2\x82\x80 is not rejected at \xCE\xB1 = %s.", "%s: no se rechaza H\xE2\x82\x80 con \xCE\xB1 = %s."},
    {"One value per cell: no interaction term.", "Un valor por celda: sin t\xC3\xA9rmino de interacci\xC3\xB3n."},
    {"Comparisons: 10 groups at most.", "Comparaciones: 10 grupos como m\xC3\xA1ximo."},
    {"%d more pairs not shown.", "%d pares m\xC3\xA1s sin mostrar."},
    {"%d more lines not shown.", "%d l\xC3\xADneas m\xC3\xA1s sin mostrar."},
    {"At least 2 groups are needed.", "Hacen falta al menos 2 grupos."},
    {"%s has no values.", "%s no tiene valores."},
    {"Each factor needs 2 levels at least.", "Cada factor necesita al menos 2 niveles."},
    {"The two factors need two different lists.", "Los dos factores necesitan dos listas distintas."},
    {"A pair of levels has no values.", "Un par de niveles no tiene valores."},
    {"Every pair of levels needs the same number of values.", "Cada par de niveles necesita el mismo n\xC3\xBAmero de valores."},
    {"Too few values: no degrees of freedom left for the error.", "Pocos valores: no quedan grados de libertad para el error."},
    {"One list", "Una lista"},
    {"Paired lists", "Listas pareadas"},
    {"median", "mediana"},
    {"median d", "mediana d"},
    {"Above the median", "Sobre la mediana"},
    {"Below the median", "Bajo la mediana"},
    {"Positive ranks", "Rangos positivos"},
    {"Negative ranks", "Rangos negativos"},
    {"U of %s", "U de %s"},
    {"Normal approximation", "Aproximaci\xC3\xB3n normal"},
    {"Exact p (binomial, \xC2\xBD each side).", "p exacto (binomial, \xC2\xBD a cada lado)."},
    {"Exact p (no ties).", "p exacto (sin empates)."},
    {"Exact p over all %d sign patterns.", "p exacto con los %d patrones de signos."},
    {"Normal approximation (ties corrected).", "Aproximaci\xC3\xB3n normal (empates corregidos)."},
    {"Normal approx. (ties, continuity).", "Aprox. normal (empates, continuidad)."},
    {"\xCF\x87\xC2\xB2 approximation (ties corrected).", "Aproximaci\xC3\xB3n \xCF\x87\xC2\xB2 (empates corregidos)."},
    {"Groups under 5 values: p is rough.", "Grupos de menos de 5: p aproximado."},
    {"At the H\xE2\x82\x80 median (left out)", "En la mediana H\xE2\x82\x80 (fuera)"},
    {"Median", "Mediana"},
    {"Median", "Mediana"},
    {"Rank", "Rango"},
    {"Values equal to the H\xE2\x82\x80 median are left out.", "Los valores iguales a la mediana H\xE2\x82\x80 quedan fuera."},
    {"Two independent samples, ranked together.", "Dos muestras independientes, ordenadas juntas."},
    {"H\xE2\x82\x80: every group has the same distribution.", "H\xE2\x82\x80: los grupos tienen la misma distribuci\xC3\xB3n."},
    {"Groups  \xC2\xB7  %d  \xC2\xB7  mean ranks", "Grupos  \xC2\xB7  %d  \xC2\xB7  rangos medios"},
    {"Every value equals the H\xE2\x82\x80 median.", "Todos los valores son iguales a la mediana H\xE2\x82\x80."},
    {"Every value is the same.", "Todos los valores son iguales."},
    {"Too many values (5000 at most).", "Demasiados valores (5000 como m\xC3\xA1ximo)."},
    {"Power \xC2\xB7 %s", "Potencia \xC2\xB7 %s"},
    {"Solve for", "Calcular"},
    {"Power", "Potencia"},
    {"Sample size", "Tama\xC3\xB1o muestral"},
    {"Effect", "Efecto"},
    {"Difference \xCE\xB4", "Diferencia \xCE\xB4"},
    {"SD \xCF\x83", "Desv. t\xC3\xADpica \xCF\x83"},
    {"Size n", "Tama\xC3\xB1o n"},
    {"n per group", "n por grupo"},
    {"Power 1 \xE2\x88\x92 \xCE\xB2", "Potencia 1 \xE2\x88\x92 \xCE\xB2"},
    {"H\xE2\x82\x80 proportion p\xE2\x82\x80", "Proporci\xC3\xB3n H\xE2\x82\x80 p\xE2\x82\x80"},
    {"True proportion p", "Proporci\xC3\xB3n real p"},
    {"Proportion p\xE2\x82\x81", "Proporci\xC3\xB3n p\xE2\x82\x81"},
    {"Proportion p\xE2\x82\x82", "Proporci\xC3\xB3n p\xE2\x82\x82"},
    {"Power", "Potencia"},
    {"Type II error", "Error de tipo II"},
    {"Per group", "Por grupo"},
    {"Effect size", "Tama\xC3\xB1o del efecto"},
    {"Noncentrality", "No centralidad"},
    {"Critical value", "Valor cr\xC3\xADtico"},
    {"Noncentral t distribution.", "Distribuci\xC3\xB3n t no central."},
    {"Normal approximation.", "Aproximaci\xC3\xB3n normal."},
    {"Smallest n with power \xE2\x89\xA5 %s.", "Menor n con potencia \xE2\x89\xA5 %s."},
    {"The effect that gives power %s.", "El efecto que da potencia %s."},
    {"\xCE\xB4 = \xCE\xBC \xE2\x88\x92 \xCE\xBC\xE2\x82\x80 (paired: the mean of the differences).", "\xCE\xB4 = \xCE\xBC \xE2\x88\x92 \xCE\xBC\xE2\x82\x80 (pareada: media de las diferencias)."},
    {"\xCE\xB4 = \xCE\xBC\xE2\x82\x81 \xE2\x88\x92 \xCE\xBC\xE2\x82\x82, a common \xCF\x83, n in each group.", "\xCE\xB4 = \xCE\xBC\xE2\x82\x81 \xE2\x88\x92 \xCE\xBC\xE2\x82\x82, \xCF\x83 com\xC3\xBAn, n en cada grupo."},
    {"Normal approximation; n in each group.", "Aproximaci\xC3\xB3n normal; n en cada grupo."},
    {"H\xE2\x82\x80 proportion", "Proporci\xC3\xB3n H\xE2\x82\x80"},
    {"True proportion", "Proporci\xC3\xB3n real"},
    {"1 \xE2\x88\x92 \xCE\xB2 = %s at n = %s", "1 \xE2\x88\x92 \xCE\xB2 = %s con n = %s"},
    {"n must be a whole number (t: 2 or more).", "n debe ser entero (t: 2 o m\xC3\xA1s)."},
    {"1 \xE2\x88\x92 \xCE\xB2 must be between \xCE\xB1 and 1.", "1 \xE2\x88\x92 \xCE\xB2 debe estar entre \xCE\xB1 y 1."},
    {"Proportions must be between 0 and 1.", "Las proporciones deben estar entre 0 y 1."},
    {"No difference: nothing to detect.", "Sin diferencia: nada que detectar."},
    {"The effect points away from H\xE2\x82\x81.", "El efecto va en contra de H\xE2\x82\x81."},
    {"Over 10 000 000 per group would be needed.", "Har\xC3\xAD" "an falta m\xC3\xA1s de 10 000 000 por grupo."},
    {"No effect reaches that power with this n.", "Ning\xC3\xBAn efecto da esa potencia con este n."},
    {"Resampling", "Remuestreo"},
    {"Statistic", "Estad\xC3\xADstico"},
    {"mean", "media"},
    {"median", "mediana"},
    {"SD", "desv. t\xC3\xADpica"},
    {"Sample mean", "Media muestral"},
    {"Sample median", "Mediana muestral"},
    {"Sample SD", "Desv. t\xC3\xADpica muestral"},
    {"Resamples B", "Remuestras B"},
    {"Seed", "Semilla"},
    {"Resamples the list with replacement, B times.", "Remuestrea la lista con reemplazo, B veces."},
    {"Shuffles which list each value belongs to, B times.", "Reparte los valores entre las listas al azar, B veces."},
    {"%s %% interval for the %s", "Intervalo del %s %% para la %s"},
    {"Bootstrap SE", "EE bootstrap"},
    {"Bias", "Sesgo"},
    {"Resamples", "Remuestras"},
    {"Seed", "Semilla"},
    {"Percentile interval from %d resamples.", "Intervalo de percentiles con %d remuestras."},
    {"p = (hits + 1) / (B + 1) from random shuffles.", "p = (aciertos + 1) / (B + 1) de barajados al azar."},
    {"As extreme or more", "Igual o m\xC3\xA1s extremas"},
    {"Observed difference", "Diferencia observada"},
    {"difference", "diferencia"},
    {"B: a whole number from 10 to 10000.", "B: un entero de 10 a 10000."},
    {"Seed: a whole number from 0 to 4294967295.", "Semilla: un entero de 0 a 4294967295."},
    {"B \xC3\x97 n is over 2 000 000: use fewer resamples.", "B \xC3\x97 n supera 2 000 000: usa menos remuestras."},
};

const char* tt(TStr s) { return spanish() ? TT[s].es : TT[s].en; }
std::string ttf(TStr s, const std::string& a, const std::string& b = std::string()) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), tt(s), a.c_str(), b.c_str());
    return buf;
}
std::string ttf(TStr s, const std::string& a, int n) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), tt(s), a.c_str(), n);
    return buf;
}
std::string ttf(TStr s, int n, const std::string& a) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), tt(s), n, a.c_str());
    return buf;
}

std::string ttf2(TStr s, int a, int b) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), tt(s), a, b);
    return buf;
}

#define SUB1 "\xE2\x82\x81"
#define SUB2 "\xE2\x82\x82"
#define ARROWS(v) ("\xE2\x97\x82  " + std::string(v) + "  \xE2\x96\xB8")

// Why a test cannot run (StatisticsApp::_testError).
enum TestError : int {
    E_NONE, E_TEXT_LIST, E_FEW, E_FEW_N, E_BAD_FREQ, E_NEED_NUMBERS, E_NO_SPREAD, E_BAD_COUNTS, E_BAD_P0,
    E_BAD_SIGMA, E_BAD_ALPHA, E_NO_PAIRS, E_NO_RESULT,
    E_NEED_LABELS, E_SAME_LIST, E_BLANK_CELL, E_BAD_COUNT, E_BAD_EXPECTED, E_FEW_CATS, E_SMALL_TABLE, E_EMPTY_LINE,
    E_NOT_2X2, E_TOO_BIG, E_BAD_CELLS,
    E_FEW_GROUPS, E_EMPTY_GROUP, E_FEW_LEVELS, E_SAME_FACTOR, E_EMPTY_COMBO, E_UNBALANCED, E_NO_ERROR_DF,
    E_ALL_AT_H0, E_ALL_EQUAL, E_TOO_MANY,
    E_PW_BAD_N, E_PW_BAD_POWER, E_PW_BAD_P, E_PW_NO_EFFECT, E_PW_WRONG_SIDE, E_PW_TOO_BIG, E_PW_UNREACHABLE,
    E_RS_BAD_B, E_RS_BAD_SEED, E_RS_WORK
};
const char* const ERROR_KEYS[] = {"none",      "text",       "few",    "few",       "bad-frequency", "need-numbers",
                                  "no-spread", "bad-counts", "bad-p0", "bad-sigma", "bad-alpha",     "no-pairs",
                                  "no-result",  "need-labels", "same-list", "blank-cell", "bad-count",
                                  "bad-expected", "few-categories", "small-table", "empty-line", "not-2x2",
                                  "too-big",    "bad-cells",  "few-groups",  "empty-group", "few-levels",
                                  "same-factor", "empty-combo", "unbalanced", "no-error-df",
                                  "all-at-h0", "all-equal", "too-many",
                                  "bad-n", "bad-power", "bad-p", "no-effect", "wrong-side", "too-big-n", "unreachable",
                                  "bad-b", "bad-seed", "too-much-work"};

// By StatisticsApp::TestKind (Z1, T1, Z2, T2, PAIRED, PROP1, PROP2, VAR1, VAR2,
// GOF, INDEP, HOMOG, FISHER, ANOVA1, ANOVA2, SIGN, WILCOXON, MWU, KRUSKAL).
const char* const TEST_KEYS[] = {"z1",    "t1",   "z2",    "t2",    "paired", "prop1",  "prop2", "var1",
                                 "var2",  "gof",  "indep", "homog", "fisher", "anova1", "anova2",
                                 "sign",  "wilcoxon", "mwu", "kruskal", "pw-t1", "pw-t2", "pw-prop1", "pw-prop2",
                                 "boot",  "perm"};
// Non-parametric: the statistic on the curve (normal approximation: z; Kruskal–Wallis: H).
const char* const STAT_SYMBOLS[] = {"z", "t", "z", "t", "t", "z", "z", "\xCF\x87\xC2\xB2", "F",
                                    "\xCF\x87\xC2\xB2", "\xCF\x87\xC2\xB2", "\xCF\x87\xC2\xB2", "OR", "F", "F",
                                    "S+", "z", "z", "H", "", "", "", "", "", ""};
// What the interval is for.
const char* const PARAMS[] = {"\xCE\xBC", "\xCE\xBC", "\xCE\xBC" SUB1 " \xE2\x88\x92 \xCE\xBC" SUB2, "\xCE\xBC" SUB1 " \xE2\x88\x92 \xCE\xBC" SUB2, "\xCE\xBC" "d", "p",
                              "p" SUB1 " \xE2\x88\x92 p" SUB2, "\xCF\x83\xC2\xB2", "\xCF\x83" SUB1 "\xC2\xB2/\xCF\x83" SUB2 "\xC2\xB2",
                              "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", ""};
// The parameter in H0 / H1: one sample against a number, two samples against each other.
const char* const H_ONE[] = {"\xCE\xBC", "\xCE\xBC", nullptr, nullptr, "\xCE\xBC" "d", "p", nullptr, "\xCF\x83", nullptr,
                             nullptr, nullptr, nullptr, "OR", nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                             nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
const char* const H_TWO[][2] = {{"", ""},
                                {"", ""},
                                {"\xCE\xBC" SUB1, "\xCE\xBC" SUB2},
                                {"\xCE\xBC" SUB1, "\xCE\xBC" SUB2},
                                {"", ""},
                                {"", ""},
                                {"p" SUB1, "p" SUB2},
                                {"", ""},
                                {"\xCF\x83" SUB1, "\xCF\x83" SUB2},
                                {"", ""},
                                {"", ""},
                                {"", ""},
                                {"", ""},
                                {"", ""},
                                {"", ""},
                                {"", ""},
                                {"", ""},
                                {"", ""},
                                {"", ""},
                                {"\xCE\xBC", "\xCE\xBC\xE2\x82\x80"},
                                {"\xCE\xBC" SUB1, "\xCE\xBC" SUB2},
                                {"p", "p\xE2\x82\x80"},
                                {"p" SUB1, "p" SUB2},
                                {"", ""},
                                {"\xCE\xBC" SUB1, "\xCE\xBC" SUB2}};

// By StatisticsApp::TestField.
const char* const FIELD_KEYS[] = {"source", "list1",   "freq1",  "list2",  "freq2",  "mean1",  "sd1",  "n1",
                                  "mean2",  "sd2",     "n2",     "sigma1", "sigma2", "x1",     "trials1",
                                  "x2",     "trials2", "mu0",    "p0",     "sigma0", "pooled", "tail", "alpha",
                                  "obs",    "expected", "cats",  "table",  "rowvar", "colvar", "tfreq", "from",
                                  "to",     "a",       "b",      "c",      "d",      "groups-from", "values",
                                  "factor-a", "factor-b", "compare", "np-data",
                                  "solve", "delta", "sd", "n", "power", "pa", "pb", "statistic", "resamples", "seed"};

// "μ ≠ 5", "μ₁ = μ₂": H0 (alternative false) or H1 for tail 0 (≠), 1 (<), 2 (>).
// `one` / `a`, `b`: names in place of the table's (the median; two lists).
std::string hypothesis(int test, int tail, double value, bool alternative, const char* one = nullptr,
                       const char* a = nullptr, const char* b = nullptr) {
    const char* rel = !alternative ? "=" : tail == 0 ? "\xE2\x89\xA0" : tail == 1 ? "<" : ">";
    if (!one) one = H_ONE[test];
    if (one) return std::string(one) + " " + rel + " " + fmt(value, 8);
    return std::string(a ? a : H_TWO[test][0]) + " " + rel + " " + (b ? b : H_TWO[test][1]);
}

std::string pText(double p) { return p < 1e-10 ? std::string("< 1e-10") : fmt(p, 10); }

// The test list: headings and tests, in this order.
struct PickRow { int heading; int test; };
const PickRow PICK_ROWS[] = {{T_HEAD_MEANS, -1}, {-1, 0}, {-1, 1}, {-1, 2}, {-1, 3}, {-1, 4},
                             {T_HEAD_PROPS, -1}, {-1, 5}, {-1, 6}, {T_HEAD_VARS, -1}, {-1, 7}, {-1, 8},
                             {T_HEAD_COUNTS, -1}, {-1, 9}, {-1, 10}, {-1, 11}, {-1, 12},
                             {T_HEAD_ANOVA, -1}, {-1, 13}, {-1, 14},
                             {T_HEAD_NONPARAM, -1}, {-1, 15}, {-1, 16}, {-1, 17}, {-1, 18},
                             {T_HEAD_POWER, -1}, {-1, 19}, {-1, 20}, {-1, 21}, {-1, 22},
                             {T_HEAD_RESAMPLE, -1}, {-1, 23}, {-1, 24}};
constexpr int NUM_PICK_ROWS = sizeof(PICK_ROWS) / sizeof(PICK_ROWS[0]);
constexpr int PICK_PITCH = ITEM_H + 1;
constexpr int PICK_VISIBLE = (CONTENT_H - ITEM_Y0) / PICK_PITCH;     // 7
constexpr int INPUT_PITCH = ITEM_H + 1;
constexpr int INPUTS_VISIBLE = (CONTENT_H - ITEM_Y0) / INPUT_PITCH;  // 7

int pickRowOf(int test) {
    for (int i = 0; i < NUM_PICK_ROWS; ++i)
        if (PICK_ROWS[i].test == test) return i;
    return 1;
}

// The first row on screen so that `row` shows, with its group's heading when
// both fit; `top` is the current first row.
int pickTopFor(int row, int top) {
    int h = row;
    while (h > 0 && PICK_ROWS[h].heading < 0) --h;   // the group's heading
    if (row - h < PICK_VISIBLE && h < top) top = h;
    if (row < top) top = row;
    if (row >= top + PICK_VISIBLE) top = row - PICK_VISIBLE + 1;
    return std::max(0, std::min(top, NUM_PICK_ROWS - PICK_VISIBLE));
}

// Results: the curve (4 line heights), then lines.
constexpr int CURVE_H = 4 * LINE_H;
constexpr int RESULTS_H = CONTENT_H - STATS_HEAD_H - 1;
constexpr uint32_t SHADE = 0xFFCC80;
constexpr uint32_t CURVE_INK = 0xB33F00;

// Count tables: at most this many cells, and this many cell lines shown.
constexpr int MAX_CELLS = 400;
constexpr int MAX_CELL_LINES = 30;
// ANOVA: groups (one-way), comparisons up to this many groups, lines shown.
constexpr int MAX_GROUPS = 20;
constexpr int MAX_COMPARE_GROUPS = 10;
constexpr int MAX_PAIR_LINES = 26;
constexpr int MAX_GROUP_LINES = 24;
// Non-parametric: values at most (frequencies counted).
constexpr size_t MAX_NP_VALUES = 5000;
// Resampling: at most this many values drawn in all (B × n), so the
// calculator answers in about a second.
constexpr double MAX_RS_WORK = 2e6;
constexpr int RS_BINS = 30;
constexpr uint32_t RS_BAR = 0xEDEDED;

using DVec = std::vector<double, cas::PSRAMAllocator<double>>;   // StatisticsApp::PsVec<double>

// n, mean and sample SD of a group (two passes).
st::GroupStat summarizeGroup(const DVec& v) {
    st::GroupStat g;
    g.n = static_cast<double>(v.size());
    if (v.empty()) return g;
    double sum = 0;
    for (double x : v) sum += x;
    g.mean = sum / g.n;
    if (v.size() > 1) {
        double ss = 0;
        for (double x : v) ss += (x - g.mean) * (x - g.mean);
        g.s = std::sqrt(ss / (g.n - 1));
    }
    return g;
}

double medianOf(DVec v) {
    if (v.empty()) return NAN;
    std::sort(v.begin(), v.end());
    const size_t n = v.size();
    return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

// A CELLS line: `label`, then numbers (NaN: a blank column) in v.size() columns.
StatisticsApp::Line cellsLine(const std::string& label, std::initializer_list<double> v, uint8_t emph = 0) {
    StatisticsApp::Line l;
    l.kind = StatisticsApp::Line::CELLS;
    l.label = label;
    l.cols = static_cast<uint8_t>(v.size());
    l.emph = emph;
    char buf[32];
    bool first = true;
    for (double x : v) {
        if (!first) l.value += '\t';
        first = false;
        if (std::isfinite(x)) {
            std::snprintf(buf, sizeof(buf), "%.17g", x);
            l.value += buf;
        }
    }
    return l;
}
StatisticsApp::Line cellsHead(const std::string& label, std::initializer_list<const char*> v) {
    StatisticsApp::Line l;
    l.kind = StatisticsApp::Line::CELLS_HEAD;
    l.label = label;
    l.cols = static_cast<uint8_t>(v.size());
    bool first = true;
    for (const char* x : v) {
        if (!first) l.value += '\t';
        first = false;
        l.value += x;
    }
    return l;
}

// The first item (0 the curve, k the result line k − 1) from which the rest fits.
int resultsMaxTop(int lines, bool curve) {
    const int items = lines + (curve ? 1 : 0);
    int h = 0, top = items;
    while (top > 0) {
        const int ih = curve && top - 1 == 0 ? CURVE_H : LINE_H;
        if (h + ih > RESULTS_H) break;
        h += ih;
        --top;
    }
    return top;
}

}  // namespace

// ════════════════════════════════════════════════════════════════════════════
// Inputs
// ════════════════════════════════════════════════════════════════════════════

bool StatisticsApp::testNumberField(TestField f) {
    return (f >= TF_MEAN1 && f <= TF_SIGMA0) || f == TF_ALPHA || (f >= TF_CA && f <= TF_CD) ||
           (f >= TF_PW_DELTA && f <= TF_PW_PB) || f == TF_RS_B || f == TF_RS_SEED;
}

double StatisticsApp::testDefault(TestField f) {
    switch (f) {
        case TF_MU0: return 0.0;
        case TF_P0: return 0.5;
        case TF_SIGMA0: case TF_SIGMA1: case TF_SIGMA2: return 1.0;
        case TF_ALPHA: return 0.05;
        case TF_PW_DELTA: return 5.0;
        case TF_PW_SD: return 10.0;
        case TF_PW_N: return 30.0;
        case TF_PW_POWER: return 0.8;
        case TF_PW_PA: return 0.5;
        case TF_PW_PB: return 0.6;
        case TF_RS_B: return 1000.0;
        case TF_RS_SEED: return 1.0;
        default: return NAN;
    }
}

std::string StatisticsApp::testName(TestKind k) const {
    const std::string name = tt(static_cast<TStr>(T_NAME_Z1 + static_cast<int>(k)));
    return k >= TestKind::PW_T1 && k <= TestKind::PW_PROP2 ? ttf(T_POWER_PREFIX, name) : name;
}

bool StatisticsApp::testPower() const { return _test >= TestKind::PW_T1 && _test <= TestKind::PW_PROP2; }

bool StatisticsApp::testResample() const { return _test == TestKind::BOOT || _test == TestKind::PERM; }

bool StatisticsApp::testTwoSamples() const {
    switch (_test) {
        case TestKind::Z2: case TestKind::T2: case TestKind::PAIRED: case TestKind::PROP2: case TestKind::VAR2:
        case TestKind::MWU: case TestKind::PERM: return true;
        case TestKind::SIGN: case TestKind::WILCOXON: return _npPaired;
        default: return false;
    }
}

bool StatisticsApp::testNonParam() const {
    return _test == TestKind::SIGN || _test == TestKind::WILCOXON || _test == TestKind::MWU || _test == TestKind::KRUSKAL;
}

bool StatisticsApp::testCounts() const {
    return _test == TestKind::GOF || _test == TestKind::INDEP || _test == TestKind::HOMOG || _test == TestKind::FISHER;
}

bool StatisticsApp::testCurve() const {
    if (_testError != E_NONE || _test == TestKind::FISHER || _test == TestKind::ANOVA2) return false;
    // Non-parametric: only an approximation has a curve (exact p: none).
    if (testNonParam()) return _rank.method == st::RankMethod::NORMAL || _rank.method == st::RankMethod::CHI2;
    if (testPower()) return _pwCurveCount > 1;
    if (testResample()) return _rsDist.size() > 1;
    return true;
}

bool StatisticsApp::testAnova() const { return _test == TestKind::ANOVA1 || _test == TestKind::ANOVA2; }

bool StatisticsApp::testRightTailOnly() const {
    return (testCounts() && _test != TestKind::FISHER) || testAnova() || _test == TestKind::KRUSKAL ||
           _test == TestKind::BOOT;   // an interval: no H₁
}

bool StatisticsApp::testUsesLists() const {
    if (_test == TestKind::PAIRED || testResample()) return true;
    if (_test == TestKind::PROP1 || _test == TestKind::PROP2) return false;
    return !_testSummary;
}

// The input rows of the current test, top to bottom.
int StatisticsApp::testFields(TestField* out) const {
    int n = 0;
    auto add = [&](TestField f) { if (n < MAX_TEST_FIELDS) out[n++] = f; };
    const bool two = testTwoSamples();
    switch (_test) {
        case TestKind::PAIRED: add(TF_LIST1); add(TF_LIST2); add(TF_MU0); break;
        case TestKind::PROP1: add(TF_X1); add(TF_TRIALS1); add(TF_P0); break;
        case TestKind::PROP2: add(TF_X1); add(TF_TRIALS1); add(TF_X2); add(TF_TRIALS2); break;
        case TestKind::GOF:
            add(TF_OBS); add(TF_EXPECTED);
            if (ListStore::instance().kind(_gofObs) != ListKind::Categorical) add(TF_CATS);
            add(TF_ALPHA);
            return n;
        case TestKind::INDEP: case TestKind::HOMOG: case TestKind::FISHER:
            add(TF_TABLE);
            if (_tableSource == 0) { add(TF_ROWVAR); add(TF_COLVAR); add(TF_TFREQ); }
            else if (_tableSource == 1) { add(TF_FROM); add(TF_TO); }
            else { add(TF_CA); add(TF_CB); add(TF_CC); add(TF_CD); }
            if (_test != TestKind::FISHER) { add(TF_ALPHA); return n; }
            break;
        case TestKind::ANOVA1:
            add(TF_ANOVA_SRC);
            if (_anovaSource == 0) { add(TF_RESP); add(TF_FACTOR_A); }
            else { add(TF_FROM); add(TF_TO); }
            add(TF_POSTHOC);
            add(TF_ALPHA);
            return n;
        case TestKind::ANOVA2:
            add(TF_RESP); add(TF_FACTOR_A); add(TF_FACTOR_B); add(TF_ALPHA);
            return n;
        case TestKind::SIGN: case TestKind::WILCOXON:
            add(TF_NP_PAIRED);
            add(TF_LIST1);
            if (_npPaired) add(TF_LIST2);
            else add(TF_FREQ1);
            add(TF_MU0);
            break;
        case TestKind::MWU: add(TF_LIST1); add(TF_FREQ1); add(TF_LIST2); add(TF_FREQ2); break;
        case TestKind::BOOT:
            add(TF_LIST1); add(TF_FREQ1); add(TF_RS_STAT); add(TF_RS_B); add(TF_RS_SEED); add(TF_ALPHA);
            return n;
        case TestKind::PERM: add(TF_LIST1); add(TF_LIST2); add(TF_RS_B); add(TF_RS_SEED); break;
        case TestKind::PW_T1: case TestKind::PW_T2: case TestKind::PW_PROP1: case TestKind::PW_PROP2: {
            const bool t = _test == TestKind::PW_T1 || _test == TestKind::PW_T2;
            add(TF_PW_SOLVE);
            if (t) {
                if (_pwSolve != 2) add(TF_PW_DELTA);
                add(TF_PW_SD);
            } else {
                add(TF_PW_PA);
                if (_pwSolve != 2) add(TF_PW_PB);
            }
            if (_pwSolve != 1) add(TF_PW_N);
            if (_pwSolve != 0) add(TF_PW_POWER);
            break;
        }
        case TestKind::KRUSKAL:
            add(TF_ANOVA_SRC);
            if (_anovaSource == 0) { add(TF_RESP); add(TF_FACTOR_A); }
            else { add(TF_FROM); add(TF_TO); }
            add(TF_ALPHA);
            return n;
        default: {
            add(TF_SOURCE);
            if (!_testSummary) {
                add(TF_LIST1); add(TF_FREQ1);
                if (two) { add(TF_LIST2); add(TF_FREQ2); }
            } else {
                const bool mean = _test != TestKind::VAR1 && _test != TestKind::VAR2;
                const bool sd = _test != TestKind::Z1 && _test != TestKind::Z2;
                for (int k = 0; k < (two ? 2 : 1); ++k) {
                    if (mean) add(k ? TF_MEAN2 : TF_MEAN1);
                    if (sd) add(k ? TF_SD2 : TF_SD1);
                    add(k ? TF_N2 : TF_N1);
                }
            }
            if (_test == TestKind::Z1) add(TF_SIGMA1);
            if (_test == TestKind::Z2) { add(TF_SIGMA1); add(TF_SIGMA2); }
            if (_test == TestKind::Z1 || _test == TestKind::T1) add(TF_MU0);
            if (_test == TestKind::T2) add(TF_POOLED);
            if (_test == TestKind::VAR1) add(TF_SIGMA0);
            break;
        }
    }
    add(TF_TAIL);
    add(TF_ALPHA);
    return n;
}

// n, mean and s of a list (frequencies optional); blank and excluded rows are
// counted and left out. False, with _testError set, for a text list or a bad
// frequency.
bool StatisticsApp::sampleFromList(int list, int freq, TestSample& out) {
    const ListStore& s = ListStore::instance();
    out = TestSample();
    if (s.kind(list) != ListKind::Numeric) { _testError = E_TEXT_LIST; _testErrorList = list; return false; }
    if (freq >= 0 && s.kind(freq) != ListKind::Numeric) { _testError = E_TEXT_LIST; _testErrorList = freq; return false; }
    const int rows = s.rows(list);
    // Calls fn(x, w) for every row that counts.
    auto visit = [&](auto fn) -> bool {
        for (int r = 0; r < rows; ++r) {
            if (!s.has(list, r) || (freq >= 0 && !s.has(freq, r))) { ++out.skipped; continue; }
            if (s.muted(list, r) || (freq >= 0 && s.muted(freq, r))) { ++out.excluded; continue; }
            double w = 1.0;
            if (freq >= 0) {
                w = s.value(freq, r);
                if (!(w >= 0.0) || w != std::floor(w) || w > 1e9) {
                    _testError = E_BAD_FREQ;
                    _testErrorList = freq;
                    _testErrorRow = r;
                    return false;
                }
            }
            fn(s.value(list, r), w);
        }
        return true;
    };
    double n = 0, sum = 0;
    if (!visit([&](double x, double w) { n += w; sum += w * x; })) return false;
    const int skipped = out.skipped, excluded = out.excluded;
    out.n = n;
    if (n > 0) {
        out.mean = sum / n;
        double ss = 0;
        out.skipped = out.excluded = 0;
        visit([&](double x, double w) { ss += w * (x - out.mean) * (x - out.mean); });
        out.skipped = skipped;
        out.excluded = excluded;
        if (n > 1) out.s = std::sqrt(ss / (n - 1));
    }
    return true;
}

void StatisticsApp::ensureTests() {
    const ListStore& s = ListStore::instance();
    auto numeric = [&](int l) { return s.kind(l) == ListKind::Numeric; };
    if (!_testsReady) {   // first visit: the Stats dataset's lists
        _testsReady = true;
        for (int f = 0; f < TF_COUNT; ++f) _testNum[f] = testDefault(static_cast<TestField>(f));
        int first = _mode == Mode::VALUES && numeric(_valuesList) ? _valuesList : -1;
        for (int l = 0; first < 0 && l < ListStore::kMaxLists; ++l)
            if (numeric(l)) first = l;
        if (first < 0) first = 0;
        _testList[0] = first;
        _testFreq[0] = _mode == Mode::VALUES && first == _valuesList ? _freqList : -1;
        int second = pairList();
        if (second < 0 || second == first) {
            second = first;
            for (int k = 1; k < ListStore::kMaxLists; ++k) {
                const int l = (first + k) % ListStore::kMaxLists;
                if (numeric(l) && l != _testFreq[0]) { second = l; break; }
            }
        }
        _testList[1] = second;
        // Count tests: the first numeric lists and the first text lists.
        int texts[2] = {-1, -1}, nums[2] = {-1, -1};
        for (int l = 0; l < ListStore::kMaxLists; ++l) {
            int* slot = numeric(l) ? nums : texts;
            if (slot[0] < 0) slot[0] = l;
            else if (slot[1] < 0 && s.rows(l) > 0) slot[1] = l;
        }
        _gofObs = first;
        _gofCats = -1;
        _rowVar = texts[0] >= 0 ? texts[0] : 0;
        _colVar = texts[1] >= 0 ? texts[1] : (_rowVar + 1) % ListStore::kMaxLists;
        _tableSource = texts[0] >= 0 && texts[1] >= 0 ? 0 : 1;
        _tableFrom = first;
        _tableTo = second;
        _anovaValues = first;
        _factorA = _rowVar;
        _factorB = _colVar;
        _anovaSource = texts[0] >= 0 ? 0 : 1;
    }
    if (!_testDirty && _testRevision == s.revision()) return;
    _testDirty = false;
    _testRevision = s.revision();
    _inf = st::Inference();
    _sample[0] = _sample[1] = TestSample();
    _testError = E_NONE;
    _testErrorRow = _testErrorList = -1;
    if (testCounts()) { ensureCountTest(); return; }
    if (testAnova()) { ensureAnova(); return; }
    if (testNonParam()) { ensureNonParam(); return; }
    if (testPower()) { ensurePower(); return; }
    if (testResample()) { ensureResample(); return; }
    auto fail = [&](int e, int list = -1) { _testError = e; _testErrorList = list; };
    auto num = [&](TestField f) { return _testNum[f]; };
    const bool two = testTwoSamples();

    // 1. The samples.
    if (_test == TestKind::PAIRED) {
        const int l1 = _testList[0], l2 = _testList[1];
        if (!numeric(l1)) { fail(E_TEXT_LIST, l1); return; }
        if (!numeric(l2)) { fail(E_TEXT_LIST, l2); return; }
        const int rows = std::max(s.rows(l1), s.rows(l2));
        TestSample& d = _sample[0];
        auto visit = [&](auto fn) {
            for (int r = 0; r < rows; ++r) {
                if (!s.has(l1, r) || !s.has(l2, r)) continue;
                if (s.muted(l1, r) || s.muted(l2, r)) continue;
                fn(s.value(l1, r) - s.value(l2, r));
            }
        };
        for (int r = 0; r < rows; ++r) {
            if (!s.has(l1, r) || !s.has(l2, r)) ++d.skipped;
            else if (s.muted(l1, r) || s.muted(l2, r)) ++d.excluded;
        }
        double n = 0, sum = 0;
        visit([&](double v) { n += 1; sum += v; });
        d.n = n;
        if (n > 0) {
            d.mean = sum / n;
            double ss = 0;
            visit([&](double v) { ss += (v - d.mean) * (v - d.mean); });
            if (n > 1) d.s = std::sqrt(ss / (n - 1));
        }
    } else if (_test == TestKind::PROP1 || _test == TestKind::PROP2) {
        for (int k = 0; k < (two ? 2 : 1); ++k) {
            _sample[k].n = num(k ? TF_TRIALS2 : TF_TRIALS1);
            _sample[k].mean = num(k ? TF_X2 : TF_X1) / _sample[k].n;
        }
    } else if (testUsesLists()) {
        if (!sampleFromList(_testList[0], _testFreq[0], _sample[0])) return;
        if (two && !sampleFromList(_testList[1], _testFreq[1], _sample[1])) return;
    } else {
        for (int k = 0; k < (two ? 2 : 1); ++k) {
            _sample[k].n = num(k ? TF_N2 : TF_N1);
            _sample[k].mean = num(k ? TF_MEAN2 : TF_MEAN1);
            _sample[k].s = num(k ? TF_SD2 : TF_SD1);
        }
    }

    // 2. Every number shown in the inputs is needed.
    TestField fields[MAX_TEST_FIELDS];
    const int nf = testFields(fields);
    for (int i = 0; i < nf; ++i)
        if (testNumberField(fields[i]) && !std::isfinite(_testNum[fields[i]])) { fail(E_NEED_NUMBERS); return; }
    const double alpha = num(TF_ALPHA);
    if (!(alpha > 0.0 && alpha < 1.0)) { fail(E_BAD_ALPHA); return; }

    // 3. The test.
    const st::Tail tail = _testTail;
    const TestSample& a = _sample[0];
    const TestSample& b = _sample[1];
    auto few = [&](int k, double need) {
        if (_sample[k].n >= need) return false;
        if (testUsesLists()) fail(E_FEW, _testList[k]);
        else fail(E_FEW_N);
        return true;
    };
    auto counts = [&](double x, double n) {
        return x == std::floor(x) && n == std::floor(n) && n >= 1 && x >= 0 && x <= n;
    };
    switch (_test) {
        case TestKind::Z1:
            if (few(0, 1)) return;
            if (!(num(TF_SIGMA1) > 0)) { fail(E_BAD_SIGMA); return; }
            _inf = st::zMean(a.mean, num(TF_SIGMA1), a.n, num(TF_MU0), tail, alpha);
            break;
        case TestKind::T1:
            if (few(0, 2)) return;
            if (!(a.s > 0)) { fail(E_NO_SPREAD); return; }
            _inf = st::tMean(a.mean, a.s, a.n, num(TF_MU0), tail, alpha);
            break;
        case TestKind::Z2:
            if (few(0, 1) || few(1, 1)) return;
            if (!(num(TF_SIGMA1) > 0) || !(num(TF_SIGMA2) > 0)) { fail(E_BAD_SIGMA); return; }
            _inf = st::zMean2(a.mean, num(TF_SIGMA1), a.n, b.mean, num(TF_SIGMA2), b.n, tail, alpha);
            break;
        case TestKind::T2:
            if (few(0, 2) || few(1, 2)) return;
            if (!(a.s > 0) && !(b.s > 0)) { fail(E_NO_SPREAD); return; }
            _inf = st::tMean2(a.mean, a.s, a.n, b.mean, b.s, b.n, _testPooled, tail, alpha);
            break;
        case TestKind::PAIRED:
            if (a.n < 2) { fail(E_NO_PAIRS); return; }
            if (!(a.s > 0)) { fail(E_NO_SPREAD); return; }
            _inf = st::tMean(a.mean, a.s, a.n, num(TF_MU0), tail, alpha);
            break;
        case TestKind::PROP1:
            if (!counts(num(TF_X1), num(TF_TRIALS1))) { fail(E_BAD_COUNTS); return; }
            if (!(num(TF_P0) > 0 && num(TF_P0) < 1)) { fail(E_BAD_P0); return; }
            _inf = st::zProp(num(TF_X1), num(TF_TRIALS1), num(TF_P0), tail, alpha);
            break;
        case TestKind::PROP2:
            if (!counts(num(TF_X1), num(TF_TRIALS1)) || !counts(num(TF_X2), num(TF_TRIALS2))) { fail(E_BAD_COUNTS); return; }
            _inf = st::zProp2(num(TF_X1), num(TF_TRIALS1), num(TF_X2), num(TF_TRIALS2), tail, alpha);
            break;
        case TestKind::VAR1:
            if (few(0, 2)) return;
            if (!(num(TF_SIGMA0) > 0)) { fail(E_BAD_SIGMA); return; }
            _inf = st::chi2Var(a.s, a.n, num(TF_SIGMA0), tail, alpha);
            break;
        case TestKind::VAR2:
            if (few(0, 2) || few(1, 2)) return;
            if (!(b.s > 0)) { fail(E_NO_SPREAD); return; }
            _inf = st::fVar2(a.s, a.n, b.s, b.n, tail, alpha);
            break;
    }
    if (!_inf.ok) fail(E_NO_RESULT);
}

// The count tests: build the table (or the categories), then the engine.
void StatisticsApp::ensureCountTest() {
    const ListStore& s = ListStore::instance();
    auto numeric = [&](int l) { return s.kind(l) == ListKind::Numeric; };
    auto text = [&](int l) { return s.kind(l) == ListKind::Categorical; };
    auto fail = [&](int e, int list = -1, int row = -1) {
        _testError = e;
        _testErrorList = list;
        _testErrorRow = row;
    };
    auto whole = [](double v) { return v >= 0.0 && v == std::floor(v) && v <= 1e9; };
    _cellObs.clear();
    _cellExp.clear();
    _cellContrib.clear();
    _rowIds.clear();
    _colIds.clear();
    _tableRows = _tableCols = 0;
    TestSample& tot = _sample[0];
    const double alpha = _testNum[TF_ALPHA];
    if (!std::isfinite(alpha)) { fail(E_NEED_NUMBERS); return; }
    if (!(alpha > 0.0 && alpha < 1.0)) { fail(E_BAD_ALPHA); return; }

    // ── Goodness of fit ──────────────────────────────────────────────────
    if (_test == TestKind::GOF) {
        const int obs = _gofObs, exp = _gofExp;
        if (exp >= 0 && !numeric(exp)) { fail(E_TEXT_LIST, exp); return; }
        PsVec<double> weights;
        if (text(obs)) {   // a list of labels: count them
            const int k = s.labelCount(obs);
            _cellObs.assign(k, 0.0);
            for (int r = 0; r < s.rows(obs); ++r) {
                if (!s.has(obs, r)) { ++tot.skipped; continue; }
                if (s.muted(obs, r)) { ++tot.excluded; continue; }
                const int li = static_cast<int>(s.value(obs, r));
                if (li >= 0 && li < k) _cellObs[li] += 1.0;
            }
            for (int i = 0; i < k; ++i) _rowIds.push_back(static_cast<int16_t>(i));
            if (exp >= 0 && k >= 2) {
                for (int i = 0; i < k; ++i) {
                    const double v = s.has(exp, i) ? s.value(exp, i) : NAN;
                    if (!(v > 0.0) || !std::isfinite(v)) { fail(E_BAD_EXPECTED, exp, i); return; }
                    weights.push_back(v);
                }
            }
        } else {
            const int rows = std::max(s.rows(obs), exp >= 0 ? s.rows(exp) : 0);
            for (int r = 0; r < rows; ++r) {
                if (!s.has(obs, r) || (exp >= 0 && !s.has(exp, r))) { ++tot.skipped; continue; }
                if (s.muted(obs, r) || (exp >= 0 && s.muted(exp, r))) { ++tot.excluded; continue; }
                const double o = s.value(obs, r);
                if (!whole(o)) { fail(E_BAD_COUNT, obs, r); return; }
                if (exp >= 0) {
                    const double e = s.value(exp, r);
                    if (!(e > 0.0) || !std::isfinite(e)) { fail(E_BAD_EXPECTED, exp, r); return; }
                    weights.push_back(e);
                }
                if (static_cast<int>(_cellObs.size()) >= MAX_CELLS) { fail(E_TOO_BIG); return; }
                _cellObs.push_back(o);
                _rowIds.push_back(static_cast<int16_t>(r));
            }
        }
        const int k = static_cast<int>(_cellObs.size());
        if (k < 2) { fail(E_FEW_CATS); return; }
        for (double o : _cellObs) tot.n += o;
        _tableRows = k;
        _tableCols = 1;
        _cellExp.assign(k, NAN);
        _cellContrib.assign(k, NAN);
        _inf = st::chi2Fit(_cellObs.data(), weights.empty() ? nullptr : weights.data(), k, alpha, _cellExp.data(),
                           _cellContrib.data());
        if (!_inf.ok) fail(E_NO_RESULT);
        return;
    }

    // ── A two-way table ──────────────────────────────────────────────────
    if (_tableSource == 2) {   // typed 2 × 2
        const TestField f[4] = {TF_CA, TF_CB, TF_CC, TF_CD};
        for (TestField k : f) if (!std::isfinite(_testNum[k])) { fail(E_NEED_NUMBERS); return; }
        for (TestField k : f) if (!whole(_testNum[k])) { fail(E_BAD_CELLS); return; }
        for (TestField k : f) _cellObs.push_back(_testNum[k]);
        _rowIds = {0, 1};
        _colIds = {0, 1};
    } else if (_tableSource == 0) {   // two text lists, one observation per row
        const int rv = _rowVar, cv = _colVar, fq = _tableFreq;
        if (!text(rv)) { fail(E_NEED_LABELS, rv); return; }
        if (!text(cv)) { fail(E_NEED_LABELS, cv); return; }
        if (rv == cv) { fail(E_SAME_LIST); return; }
        if (fq >= 0 && !numeric(fq)) { fail(E_TEXT_LIST, fq); return; }
        const int R = s.labelCount(rv), C = s.labelCount(cv);
        PsVec<double> full(static_cast<size_t>(R) * C, 0.0);
        const int rows = std::max({s.rows(rv), s.rows(cv), fq >= 0 ? s.rows(fq) : 0});
        for (int r = 0; r < rows; ++r) {
            if (!s.has(rv, r) || !s.has(cv, r) || (fq >= 0 && !s.has(fq, r))) { ++tot.skipped; continue; }
            if (s.muted(rv, r) || s.muted(cv, r) || (fq >= 0 && s.muted(fq, r))) { ++tot.excluded; continue; }
            const double w = fq >= 0 ? s.value(fq, r) : 1.0;
            if (!whole(w)) { fail(E_BAD_FREQ, fq, r); return; }
            const int ri = static_cast<int>(s.value(rv, r)), ci = static_cast<int>(s.value(cv, r));
            if (ri < 0 || ri >= R || ci < 0 || ci >= C) continue;
            full[static_cast<size_t>(ri) * C + ci] += w;
        }
        // Labels nobody has are left out of the table.
        for (int i = 0; i < R; ++i) {
            double t = 0;
            for (int j = 0; j < C; ++j) t += full[static_cast<size_t>(i) * C + j];
            if (t > 0) _rowIds.push_back(static_cast<int16_t>(i));
        }
        for (int j = 0; j < C; ++j) {
            double t = 0;
            for (int i = 0; i < R; ++i) t += full[static_cast<size_t>(i) * C + j];
            if (t > 0) _colIds.push_back(static_cast<int16_t>(j));
        }
        for (int16_t i : _rowIds)
            for (int16_t j : _colIds) _cellObs.push_back(full[static_cast<size_t>(i) * C + j]);
    } else {   // count lists: one list per column
        const int lo = std::min(_tableFrom, _tableTo), hi = std::max(_tableFrom, _tableTo);
        for (int l = lo; l <= hi; ++l) if (!numeric(l)) { fail(E_TEXT_LIST, l); return; }
        const int C = hi - lo + 1;
        if (C < 2) { fail(E_SMALL_TABLE); return; }
        int rows = 0;
        for (int l = lo; l <= hi; ++l) rows = std::max(rows, s.rows(l));
        for (int r = 0; r < rows; ++r) {
            int blank = -1, filled = 0;
            bool muted = false;
            for (int l = lo; l <= hi; ++l) {
                if (!s.has(l, r)) { if (blank < 0) blank = l; continue; }
                ++filled;
                muted = muted || s.muted(l, r);
            }
            if (filled == 0) { ++tot.skipped; continue; }
            if (blank >= 0) { fail(E_BLANK_CELL, blank, r); return; }
            if (muted) { ++tot.excluded; continue; }
            for (int l = lo; l <= hi; ++l)
                if (!whole(s.value(l, r))) { fail(E_BAD_COUNT, l, r); return; }
            if (static_cast<int>(_cellObs.size()) + C > MAX_CELLS) { fail(E_TOO_BIG); return; }
            for (int l = lo; l <= hi; ++l) _cellObs.push_back(s.value(l, r));
            _rowIds.push_back(static_cast<int16_t>(r));
        }
        for (int l = lo; l <= hi; ++l) _colIds.push_back(static_cast<int16_t>(l));
    }
    const int R = static_cast<int>(_rowIds.size()), C = static_cast<int>(_colIds.size());
    _tableRows = R;
    _tableCols = C;
    for (double o : _cellObs) tot.n += o;
    if (R < 2 || C < 2) { fail(E_SMALL_TABLE); return; }
    // Expected counts R_i·C_j/N (shown for Fisher too).
    std::vector<double> rowSum(R, 0.0), colSum(C, 0.0);
    for (int i = 0; i < R; ++i)
        for (int j = 0; j < C; ++j) {
            rowSum[i] += _cellObs[i * C + j];
            colSum[j] += _cellObs[i * C + j];
        }
    _cellExp.assign(R * C, NAN);
    _cellContrib.assign(R * C, NAN);
    if (_test == TestKind::FISHER) {
        if (R != 2 || C != 2) { fail(E_NOT_2X2); _testErrorRow = R; _testErrorCols = C; return; }
        if (tot.n > 0)
            for (int i = 0; i < 4; ++i) _cellExp[i] = rowSum[i / 2] * colSum[i % 2] / tot.n;
        _inf = st::fisherExact(_cellObs[0], _cellObs[1], _cellObs[2], _cellObs[3], _testTail, alpha);
    } else {
        for (double v : rowSum) if (!(v > 0)) { fail(E_EMPTY_LINE); return; }
        for (double v : colSum) if (!(v > 0)) { fail(E_EMPTY_LINE); return; }
        _inf = st::chi2Table(_cellObs.data(), R, C, alpha, _cellExp.data(), _cellContrib.data());
    }
    if (!_inf.ok) fail(E_NO_RESULT);
}

// "Group A · Yes", "Row 3 · L2", "Row 1 · column 2": the name of cell i.
std::string StatisticsApp::cellLabel(int i) const {
    const ListStore& s = ListStore::instance();
    if (_test == TestKind::GOF) {
        const int id = _rowIds[i];
        if (s.kind(_gofObs) == ListKind::Categorical) return s.label(_gofObs, id);
        if (_gofCats >= 0 && s.kind(_gofCats) == ListKind::Categorical && s.has(_gofCats, id))
            return s.label(_gofCats, static_cast<int>(s.value(_gofCats, id)));
        return ttf(T_ROW_N, id + 1, "");
    }
    const int ri = _rowIds[i / _tableCols], ci = _colIds[i % _tableCols];
    switch (_tableSource) {
        case 0: return std::string(s.label(_rowVar, ri)) + " \xC2\xB7 " + s.label(_colVar, ci);
        case 1: return ttf(T_ROW_LIST, ri + 1, s.name(ci));
        default: return ttf2(T_CELL_RC, ri + 1, ci + 1);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Result lines
// ════════════════════════════════════════════════════════════════════════════

int StatisticsApp::buildTestLines(Line* out, int max) {
    ensureTests();
    if (testCounts()) return buildCountLines(out, max);
    if (testAnova()) return buildAnovaLines(out, max);
    if (testNonParam()) return buildNonParamLines(out, max);
    if (testPower()) return buildPowerLines(out, max);
    if (testResample()) return buildResampleLines(out, max);
    const ListStore& s = ListStore::instance();
    int n = 0;
    auto add = [&](const Line& l) { if (n < max) out[n++] = l; };
    auto heading = [&](const std::string& t) { Line l; l.kind = Line::HEADING; l.label = t; add(l); };
    auto value = [&](const char* key, const std::string& label, const std::string& symbol, double v, bool bar = false) {
        Line l;
        l.key = key;
        l.label = label;
        l.symbol = symbol;
        l.bar = bar;
        l.number = v;
        add(l);
    };
    auto note = [&](const std::string& t, Line::Kind k) { Line l; l.kind = k; l.label = t; add(l); };
    const int test = static_cast<int>(_test);
    const bool two = testTwoSamples();
    const bool lists = testUsesLists();
    auto leftOut = [&]() {
        if (!lists) return;
        if (_test == TestKind::PAIRED) {
            const int k = _sample[0].skipped + _sample[0].excluded;
            const std::string name = std::string(s.name(_testList[0])) + ", " + s.name(_testList[1]);
            if (k == 1) note(ttf(T_LEFT_OUT_ONE, name), Line::NOTE);
            else if (k > 1) note(ttf(T_LEFT_OUT_MANY, name, k), Line::NOTE);
            return;
        }
        for (int i = 0; i < (two ? 2 : 1); ++i) {
            const int k = _sample[i].skipped + _sample[i].excluded;
            if (k == 1) note(ttf(T_LEFT_OUT_ONE, s.name(_testList[i])), Line::NOTE);
            else if (k > 1) note(ttf(T_LEFT_OUT_MANY, s.name(_testList[i]), k), Line::NOTE);
        }
    };

    if (_testError != E_NONE) {
        const std::string list = _testErrorList >= 0 ? std::string(s.name(_testErrorList)) : std::string();
        switch (_testError) {
            case E_TEXT_LIST: note(ttf(T_E_TEXT_LIST, list), Line::WARNING); break;
            case E_FEW: note(ttf(T_E_FEW, list), Line::WARNING); break;
            case E_FEW_N: note(tt(T_E_FEW_N), Line::WARNING); break;
            case E_BAD_FREQ: note(ttf(T_E_BAD_FREQ, _testErrorRow + 1, list), Line::WARNING); break;
            case E_NEED_NUMBERS: note(tt(T_E_NEED_NUMBERS), Line::NOTE); break;
            case E_NO_SPREAD: note(tt(T_E_NO_SPREAD), Line::WARNING); break;
            case E_BAD_COUNTS: note(tt(T_E_BAD_COUNTS), Line::WARNING); break;
            case E_BAD_P0: note(tt(T_E_BAD_P0), Line::WARNING); break;
            case E_BAD_SIGMA: note(tt(T_E_BAD_SIGMA), Line::WARNING); break;
            case E_BAD_ALPHA: note(tt(T_E_BAD_ALPHA), Line::WARNING); break;
            case E_NO_PAIRS: note(tt(T_E_NO_PAIRS), Line::WARNING); break;
            default: note(tt(T_E_NO_RESULT), Line::WARNING); break;
        }
        leftOut();
        return n;
    }

    const st::Inference& r = _inf;
    const int tail = static_cast<int>(_testTail);
    const double h0 = _test == TestKind::PROP1 ? _testNum[TF_P0]
                    : _test == TestKind::VAR1  ? _testNum[TF_SIGMA0]
                                               : _testNum[TF_MU0];
    note("H\xE2\x82\x80: " + hypothesis(test, tail, h0, false) + "     H\xE2\x82\x81: " + hypothesis(test, tail, h0, true), Line::NOTE);
    value("stat", tt(T_STATISTIC), STAT_SYMBOLS[test], r.stat);
    if (r.dist == st::Dist::F) {
        value("df", tt(T_DF), std::string(tt(T_DF_SYM)) + SUB1, r.df1);
        value("df2", tt(T_DF), std::string(tt(T_DF_SYM)) + SUB2, r.df2);
    } else if (r.dist != st::Dist::NORMAL) {
        value("df", tt(T_DF), tt(T_DF_SYM), r.df1);
    }
    {
        Line l;
        l.key = "p";
        l.label = tt(T_P);
        l.symbol = "p";
        l.number = r.p;
        if (r.p < 1e-10) l.value = "< 1e-10";
        add(l);
    }
    const double alpha = _testNum[TF_ALPHA];
    note(ttf(r.p < alpha ? T_REJECT : T_KEEP, fmt(alpha, 6)), Line::NOTE);

    // The interval, one-sided with the alternative.
    const std::string conf = fmt((1.0 - alpha) * 100.0, 6);
    const TStr intervalHead = _testTail == st::Tail::TWO ? T_INTERVAL
                            : _testTail == st::Tail::GREATER ? T_BOUND_LOW : T_BOUND_HIGH;
    heading(ttf(intervalHead, conf, PARAMS[test]));
    switch (_test) {
        case TestKind::Z1: case TestKind::T1: value("est", tt(T_SAMPLE_MEAN), "x", r.estimate, true); break;
        case TestKind::PAIRED: value("est", tt(T_MEAN_DIFF), "d", r.estimate, true); break;
        case TestKind::PROP1: value("est", tt(T_SAMPLE_PROP), "", r.estimate); break;
        case TestKind::VAR1: value("est", tt(T_SAMPLE_VAR), "s\xC2\xB2", r.estimate); break;
        case TestKind::VAR2: value("est", tt(T_RATIO), "s" SUB1 "\xC2\xB2/s" SUB2 "\xC2\xB2", r.estimate); break;
        default: value("est", tt(T_DIFF), "", r.estimate); break;
    }
    const bool location = r.dist == st::Dist::NORMAL || r.dist == st::Dist::T;
    if (location) value("se", tt(T_SE), "SE", r.se);
    if (location && _testTail == st::Tail::TWO) value("margin", tt(T_MARGIN), "", r.margin);
    const std::string boundSym = _test == TestKind::VAR1 ? "\xCF\x83\xC2\xB2" : "";
    if (_testTail != st::Tail::LESS) value("lo", tt(T_LOWER), boundSym, r.lo);
    if (_testTail != st::Tail::GREATER) value("hi", tt(T_UPPER), boundSym, r.hi);
    if (_test == TestKind::VAR1) {   // the same interval for σ
        if (_testTail != st::Tail::LESS) value("sd-lo", tt(T_LOWER), "\xCF\x83", std::sqrt(r.lo));
        if (_testTail != st::Tail::GREATER) value("sd-hi", tt(T_UPPER), "\xCF\x83", std::sqrt(r.hi));
    }

    // What went in.
    if (_test == TestKind::PROP1 || _test == TestKind::PROP2) {
        heading(two ? std::string(tt(T_SAMPLES_HEAD)) : ttf(T_SAMPLE_HEAD, ""));
        for (int k = 0; k < (two ? 2 : 1); ++k) {
            const std::string sub = two ? (k ? SUB2 : SUB1) : "";
            value(k ? "n2" : "n1", tt(T_SIZE), "n" + sub, _sample[k].n);
            value(k ? "phat2" : "phat1", tt(T_PROPORTION), "x" + sub + "/n" + sub, _sample[k].mean);
        }
        if (_test == TestKind::PROP2) value("pooled", tt(T_POOLED_P), "", r.pooled);
    } else if (_test == TestKind::PAIRED) {
        heading(ttf(T_DIFF_HEAD, s.name(_testList[0]), s.name(_testList[1])));
        value("n1", tt(T_PAIRS), "n", _sample[0].n);
        value("mean1", tt(T_MEAN), "d", _sample[0].mean, true);
        value("s1", tt(T_SD), "s", _sample[0].s);
    } else {
        for (int k = 0; k < (two ? 2 : 1); ++k) {
            const std::string sub = two ? (k ? SUB2 : SUB1) : "";
            std::string head = ttf(T_SAMPLE_HEAD, two ? (k ? " 2" : " 1") : "");
            if (lists) head += std::string("  \xC2\xB7  ") + s.name(_testList[k]);
            heading(head);
            const char* keys[2][3] = {{"n1", "mean1", "s1"}, {"n2", "mean2", "s2"}};
            value(keys[k][0], tt(T_SIZE), "n" + sub, _sample[k].n);
            if (std::isfinite(_sample[k].mean)) value(keys[k][1], tt(T_MEAN), "x" + sub, _sample[k].mean, true);
            if (std::isfinite(_sample[k].s)) value(keys[k][2], tt(T_SD), "s" + sub, _sample[k].s);
        }
        if (_test == TestKind::T2 && _testPooled) value("sp", tt(T_POOLED_SD), "sp", r.pooled);
    }
    leftOut();
    return n;
}

// The count tests: H0, the statistic (χ²) or the odds ratio (Fisher), p, the
// decision, warnings about small expected counts, then one line per cell.
int StatisticsApp::buildCountLines(Line* out, int max) {
    const ListStore& s = ListStore::instance();
    int n = 0;
    auto add = [&](const Line& l) { if (n < max) out[n++] = l; };
    auto note = [&](const std::string& t, Line::Kind k) { Line l; l.kind = k; l.label = t; add(l); };
    auto value = [&](const char* key, const std::string& label, const std::string& symbol, double v) {
        Line l;
        l.key = key;
        l.label = label;
        l.symbol = symbol;
        l.number = v;
        add(l);
    };
    const bool fisher = _test == TestKind::FISHER;
    // Rows left out of the table, named by the lists they come from.
    auto leftOut = [&]() {
        const int k = _sample[0].skipped + _sample[0].excluded;
        if (k == 0) return;
        std::string name;
        if (_test == TestKind::GOF) name = s.name(_gofObs);
        else if (_tableSource == 0) name = std::string(s.name(_rowVar)) + ", " + s.name(_colVar);
        else if (_tableSource == 1)
            name = std::string(s.name(std::min(_tableFrom, _tableTo))) + "\xE2\x80\x93" + s.name(std::max(_tableFrom, _tableTo));
        else return;
        note(k == 1 ? ttf(T_LEFT_OUT_ONE, name) : ttf(T_LEFT_OUT_MANY, name, k), Line::NOTE);
    };

    if (_testError != E_NONE) {
        const std::string list = _testErrorList >= 0 ? std::string(s.name(_testErrorList)) : std::string();
        const int row = _testErrorRow + 1;
        switch (_testError) {
            case E_TEXT_LIST: note(ttf(T_E_TEXT_LIST, list), Line::WARNING); break;
            case E_BAD_FREQ: note(ttf(T_E_BAD_FREQ, row, list), Line::WARNING); break;
            case E_NEED_NUMBERS: note(tt(T_E_NEED_NUMBERS), Line::NOTE); break;
            case E_BAD_ALPHA: note(tt(T_E_BAD_ALPHA), Line::WARNING); break;
            case E_NEED_LABELS: note(ttf(T_E_NEED_LABELS, list), Line::WARNING); break;
            case E_SAME_LIST: note(tt(T_E_SAME_LIST), Line::WARNING); break;
            case E_BLANK_CELL: note(ttf(T_E_BLANK_CELL, row, list), Line::WARNING); break;
            case E_BAD_COUNT: note(ttf(T_E_BAD_COUNT, row, list), Line::WARNING); break;
            case E_BAD_EXPECTED: note(ttf(T_E_BAD_EXPECTED, row, list), Line::WARNING); break;
            case E_FEW_CATS: note(tt(T_E_FEW_CATS), Line::WARNING); break;
            case E_SMALL_TABLE: note(tt(T_E_SMALL_TABLE), Line::WARNING); break;
            case E_EMPTY_LINE: note(tt(T_E_EMPTY_LINE), Line::WARNING); break;
            case E_NOT_2X2: note(ttf2(T_E_NOT_2X2, _testErrorRow, _testErrorCols), Line::WARNING); break;
            case E_TOO_BIG: note(tt(T_E_TOO_BIG), Line::WARNING); break;
            case E_BAD_CELLS: note(tt(T_E_BAD_CELLS), Line::WARNING); break;
            default: note(tt(T_E_NO_RESULT), Line::WARNING); break;
        }
        leftOut();
        return n;
    }

    const st::Inference& r = _inf;
    const int test = static_cast<int>(_test);
    if (fisher) {
        const int tail = static_cast<int>(_testTail);
        note("H\xE2\x82\x80: " + hypothesis(test, tail, 1.0, false) + "     H\xE2\x82\x81: " + hypothesis(test, tail, 1.0, true),
             Line::NOTE);
        Line l;
        l.key = "or";
        l.label = tt(T_ODDS_RATIO);
        l.symbol = "OR";
        l.number = r.estimate;
        if (std::isinf(r.estimate)) l.value = "\xE2\x88\x9E";
        else if (std::isnan(r.estimate)) l.value = "\xE2\x80\x94";
        add(l);
    } else {
        note(tt(_test == TestKind::GOF ? T_H0_GOF : _test == TestKind::INDEP ? T_H0_INDEP : T_H0_HOMOG), Line::NOTE);
        value("stat", tt(T_STATISTIC), STAT_SYMBOLS[test], r.stat);
        value("df", tt(T_DF), tt(T_DF_SYM), r.df1);
    }
    {
        Line l;
        l.key = "p";
        l.label = tt(T_P);
        l.symbol = "p";
        l.number = r.p;
        if (r.p < 1e-10) l.value = "< 1e-10";
        add(l);
    }
    const double alpha = _testNum[TF_ALPHA];
    note(ttf(r.p < alpha ? T_REJECT : T_KEEP, fmt(alpha, 6)), Line::NOTE);
    const int cells = static_cast<int>(_cellObs.size());
    if (!fisher) {   // the χ² approximation wants expected counts of 5 or more
        int small = 0;
        for (double e : _cellExp) if (e < 5.0) ++small;
        if (small == 1) note(tt(T_SMALL_E_ONE), Line::WARNING);
        else if (small > 1) note(ttf(T_SMALL_E_MANY, small, ""), Line::WARNING);
        if (small > 0 && _tableRows == 2 && _tableCols == 2) note(tt(T_TRY_FISHER), Line::NOTE);
    }

    // The cells: observed, expected and (χ²) the contribution.
    {
        Line h;
        h.kind = Line::HEADING;
        h.label = _test == TestKind::GOF ? ttf(T_CATS_HEAD, cells, "") : ttf2(T_TABLE_HEAD, _tableRows, _tableCols);
        add(h);
    }
    value("total", tt(T_TOTAL), "n", _sample[0].n);
    {
        Line h;
        h.kind = Line::CELLS_HEAD;
        h.label = tt(T_CELL);
        h.value = fisher ? std::string("O\tE\t") : std::string("O\tE\t(O\xE2\x88\x92" "E)\xC2\xB2/E");
        add(h);
    }
    char buf[96];
    const int shown = std::min(cells, MAX_CELL_LINES);
    for (int i = 0; i < shown; ++i) {
        Line l;
        l.kind = Line::CELLS;
        l.label = cellLabel(i);
        if (fisher) std::snprintf(buf, sizeof(buf), "%.17g\t%.17g\t", _cellObs[i], _cellExp[i]);
        else std::snprintf(buf, sizeof(buf), "%.17g\t%.17g\t%.17g", _cellObs[i], _cellExp[i], _cellContrib[i]);
        l.value = buf;
        add(l);
    }
    if (cells > shown) note(ttf(T_MORE_CELLS, cells - shown, ""), Line::NOTE);
    leftOut();
    return n;
}

// ANOVA: the groups (one-way) or the cells (two-way), then the engine.
void StatisticsApp::ensureAnova() {
    const ListStore& s = ListStore::instance();
    auto numeric = [&](int l) { return s.kind(l) == ListKind::Numeric; };
    auto text = [&](int l) { return s.kind(l) == ListKind::Categorical; };
    auto fail = [&](int e, int list = -1) { _testError = e; _testErrorList = list; };
    for (st::AnovaRow& r : _anovaRows) r = st::AnovaRow();
    _anovaLines = 0;
    _anovaInteraction = false;
    _anovaPerCell = 0;
    _groupStats.clear();
    _groupIds.clear();
    _comparisons.clear();
    _rowIds.clear();
    _colIds.clear();
    TestSample& tot = _sample[0];
    const double alpha = _testNum[TF_ALPHA];
    if (!std::isfinite(alpha)) { fail(E_NEED_NUMBERS); return; }
    if (!(alpha > 0.0 && alpha < 1.0)) { fail(E_BAD_ALPHA); return; }

    if (_test == TestKind::ANOVA2) {
        const int y = _anovaValues, fa = _factorA, fb = _factorB;
        if (!numeric(y)) { fail(E_TEXT_LIST, y); return; }
        if (!text(fa)) { fail(E_NEED_LABELS, fa); return; }
        if (!text(fb)) { fail(E_NEED_LABELS, fb); return; }
        if (fa == fb) { fail(E_SAME_FACTOR); return; }
        const int rows = std::max({s.rows(y), s.rows(fa), s.rows(fb)});
        PsVec<double> vals;
        std::vector<int> la, lb;
        for (int r = 0; r < rows; ++r) {
            if (!s.has(y, r) || !s.has(fa, r) || !s.has(fb, r)) { ++tot.skipped; continue; }
            if (s.muted(y, r) || s.muted(fa, r) || s.muted(fb, r)) { ++tot.excluded; continue; }
            vals.push_back(s.value(y, r));
            la.push_back(static_cast<int>(s.value(fa, r)));
            lb.push_back(static_cast<int>(s.value(fb, r)));
        }
        // The levels in use, renumbered 0 … in label order.
        int mapA[MAX_LABELS], mapB[MAX_LABELS];
        auto levels = [&](const std::vector<int>& ids, int list, int* map, PsVec<int16_t>& out) {
            bool used[MAX_LABELS] = {};
            for (int v : ids) if (v >= 0 && v < MAX_LABELS) used[v] = true;
            for (int i = 0; i < MAX_LABELS && i < s.labelCount(list); ++i) {
                map[i] = used[i] ? static_cast<int>(out.size()) : -1;
                if (used[i]) out.push_back(static_cast<int16_t>(i));
            }
        };
        levels(la, fa, mapA, _rowIds);
        levels(lb, fb, mapB, _colIds);
        const int nA = static_cast<int>(_rowIds.size()), nB = static_cast<int>(_colIds.size());
        tot.n = static_cast<double>(vals.size());
        if (nA < 2 || nB < 2) { fail(E_FEW_LEVELS); return; }
        std::vector<int> ia(vals.size()), ib(vals.size());
        for (size_t i = 0; i < vals.size(); ++i) { ia[i] = mapA[la[i]]; ib[i] = mapB[lb[i]]; }
        const st::Anova2 r = st::anova2(vals.data(), ia.data(), ib.data(), static_cast<int>(vals.size()), nA, nB);
        switch (r.status) {
            case st::Anova2::OK: break;
            case st::Anova2::EMPTY_CELL: fail(E_EMPTY_COMBO); return;
            case st::Anova2::UNBALANCED: fail(E_UNBALANCED); return;
            case st::Anova2::NO_SPREAD: fail(E_NO_SPREAD); return;
            default: fail(E_NO_RESULT); return;
        }
        // The cells' means, A-major.
        for (int a = 0; a < nA; ++a)
            for (int b = 0; b < nB; ++b) {
                PsVec<double> cell;
                for (size_t i = 0; i < vals.size(); ++i) if (ia[i] == a && ib[i] == b) cell.push_back(vals[i]);
                _groupStats.push_back(summarizeGroup(cell));
            }
        _anovaInteraction = r.interaction;
        _anovaPerCell = r.r;
        _anovaRows[_anovaLines++] = r.a;
        _anovaRows[_anovaLines++] = r.b;
        if (r.interaction) _anovaRows[_anovaLines++] = r.ab;
        _anovaRows[_anovaLines++] = r.error;
        _anovaRows[_anovaLines++] = r.total;
        _inf = st::Inference();
        _inf.ok = true;
        _inf.dist = st::Dist::F;
        _inf.p = r.a.p;   // not shown: two-way has a p per line
        return;
    }

    // One-way.
    std::vector<PsVec<double>> groups;
    if (!collectGroups(groups)) return;
    for (const PsVec<double>& g : groups) _groupStats.push_back(summarizeGroup(g));
    const int k = static_cast<int>(_groupStats.size());
    for (const st::GroupStat& g : _groupStats) tot.n += g.n;
    if (k < 2) { fail(E_FEW_GROUPS); return; }
    if (tot.n - k < 1) { fail(E_NO_ERROR_DF); return; }
    st::AnovaRow rows[3];
    _inf = st::anova1(_groupStats.data(), k, alpha, rows);
    if (!_inf.ok) { fail(E_NO_SPREAD); return; }
    for (const st::AnovaRow& r : rows) _anovaRows[_anovaLines++] = r;
    const st::PostHoc kind = static_cast<st::PostHoc>(_postHoc);
    if (kind != st::PostHoc::NONE && k <= MAX_COMPARE_GROUPS) {
        _comparisons.resize(k * (k - 1) / 2);
        const int n = st::comparePairs(kind, _groupStats.data(), k, rows[1].ms, rows[1].df, alpha, _comparisons.data(),
                                       static_cast<int>(_comparisons.size()));
        _comparisons.resize(n);
    }
}

// The groups of a one-way design (one-way ANOVA, Kruskal–Wallis): values
// with a text list of groups (labels nobody uses are left out), or the lists
// From..To, one per group. Fills _groupIds and the left-out rows in
// _sample[0]; false, with _testError set, when the inputs do not allow it.
bool StatisticsApp::collectGroups(std::vector<PsVec<double>>& out) {
    const ListStore& s = ListStore::instance();
    auto numeric = [&](int l) { return s.kind(l) == ListKind::Numeric; };
    auto text = [&](int l) { return s.kind(l) == ListKind::Categorical; };
    auto fail = [&](int e, int list = -1) { _testError = e; _testErrorList = list; };
    TestSample& tot = _sample[0];
    out.clear();
    _groupIds.clear();
    if (_anovaSource == 0) {
        const int y = _anovaValues, fa = _factorA;
        if (!numeric(y)) { fail(E_TEXT_LIST, y); return false; }
        if (!text(fa)) { fail(E_NEED_LABELS, fa); return false; }
        const int labels = std::min(s.labelCount(fa), static_cast<int>(MAX_LABELS));
        std::vector<PsVec<double>> byLabel(labels);
        const int rows = std::max(s.rows(y), s.rows(fa));
        for (int r = 0; r < rows; ++r) {
            if (!s.has(y, r) || !s.has(fa, r)) { ++tot.skipped; continue; }
            if (s.muted(y, r) || s.muted(fa, r)) { ++tot.excluded; continue; }
            const int g = static_cast<int>(s.value(fa, r));
            if (g >= 0 && g < labels) byLabel[g].push_back(s.value(y, r));
        }
        for (int g = 0; g < labels; ++g) {
            if (byLabel[g].empty()) continue;   // labels nobody uses
            out.push_back(std::move(byLabel[g]));
            _groupIds.push_back(static_cast<int16_t>(g));
        }
    } else {
        const int lo = std::min(_tableFrom, _tableTo), hi = std::max(_tableFrom, _tableTo);
        if (hi - lo + 1 > MAX_GROUPS) { fail(E_TOO_BIG); return false; }
        for (int l = lo; l <= hi; ++l) if (!numeric(l)) { fail(E_TEXT_LIST, l); return false; }
        for (int l = lo; l <= hi; ++l) {
            PsVec<double> v;
            for (int r = 0; r < s.rows(l); ++r) {
                if (!s.has(l, r)) { ++tot.skipped; continue; }
                if (s.muted(l, r)) { ++tot.excluded; continue; }
                v.push_back(s.value(l, r));
            }
            if (v.empty() && hi > lo) { fail(E_EMPTY_GROUP, l); return false; }
            out.push_back(std::move(v));
            _groupIds.push_back(static_cast<int16_t>(l));
        }
    }
    return true;
}

// "A", "L3" (one-way) or "A · T" (two-way cell).
std::string StatisticsApp::groupLabel(int i) const {
    const ListStore& s = ListStore::instance();
    if (_test == TestKind::ANOVA2) {
        const int nB = static_cast<int>(_colIds.size());
        if (nB == 0) return std::string();
        return std::string(s.label(_factorA, _rowIds[i / nB])) + " \xC2\xB7 " + s.label(_factorB, _colIds[i % nB]);
    }
    if (_anovaSource == 0) return s.label(_factorA, _groupIds[i]);
    return s.name(_groupIds[i]);
}

// The source column of ANOVA table line i.
std::string StatisticsApp::anovaRowLabel(int i) const {
    const ListStore& s = ListStore::instance();
    if (i == _anovaLines - 1) return tt(T_TOTAL_ROW);
    if (i == _anovaLines - 2) return tt(T_ERROR_ROW);
    if (_test == TestKind::ANOVA1) return tt(T_GROUPS_ROW);
    if (i == 0) return s.name(_factorA);
    if (i == 1) return s.name(_factorB);
    return std::string(s.name(_factorA)) + " \xC3\x97 " + s.name(_factorB);
}

// One-way: H0, F, df, p, the decision, the ANOVA table, the groups, the
// comparisons. Two-way: the table, a decision per term, the cells.
int StatisticsApp::buildAnovaLines(Line* out, int max) {
    const ListStore& s = ListStore::instance();
    int n = 0;
    auto add = [&](const Line& l) { if (n < max) out[n++] = l; };
    auto note = [&](const std::string& t, Line::Kind k) { Line l; l.kind = k; l.label = t; add(l); };
    auto heading = [&](const std::string& t) { Line l; l.kind = Line::HEADING; l.label = t; add(l); };
    auto value = [&](const char* key, const std::string& label, const std::string& symbol, double v) {
        Line l;
        l.key = key;
        l.label = label;
        l.symbol = symbol;
        l.number = v;
        add(l);
    };
    auto leftOut = [&]() {
        const int k = _sample[0].skipped + _sample[0].excluded;
        if (k == 0) return;
        std::string name;
        if (_test == TestKind::ANOVA2)
            name = std::string(s.name(_anovaValues)) + ", " + s.name(_factorA) + ", " + s.name(_factorB);
        else if (_anovaSource == 0) name = std::string(s.name(_anovaValues)) + ", " + s.name(_factorA);
        else name = std::string(s.name(std::min(_tableFrom, _tableTo))) + "\xE2\x80\x93" + s.name(std::max(_tableFrom, _tableTo));
        note(k == 1 ? ttf(T_LEFT_OUT_ONE, name) : ttf(T_LEFT_OUT_MANY, name, k), Line::NOTE);
    };
    if (_testError != E_NONE) {
        const std::string list = _testErrorList >= 0 ? std::string(s.name(_testErrorList)) : std::string();
        switch (_testError) {
            case E_TEXT_LIST: note(ttf(T_E_TEXT_LIST, list), Line::WARNING); break;
            case E_NEED_LABELS: note(ttf(T_E_NEED_LABELS, list), Line::WARNING); break;
            case E_NEED_NUMBERS: note(tt(T_E_NEED_NUMBERS), Line::NOTE); break;
            case E_BAD_ALPHA: note(tt(T_E_BAD_ALPHA), Line::WARNING); break;
            case E_NO_SPREAD: note(tt(T_E_NO_SPREAD), Line::WARNING); break;
            case E_TOO_BIG: note(tt(T_E_TOO_BIG), Line::WARNING); break;
            case E_FEW_GROUPS: note(tt(T_E_FEW_GROUPS), Line::WARNING); break;
            case E_EMPTY_GROUP: note(ttf(T_E_EMPTY_GROUP, list), Line::WARNING); break;
            case E_FEW_LEVELS: note(tt(T_E_FEW_LEVELS), Line::WARNING); break;
            case E_SAME_FACTOR: note(tt(T_E_SAME_FACTOR), Line::WARNING); break;
            case E_EMPTY_COMBO: note(tt(T_E_EMPTY_COMBO), Line::WARNING); break;
            case E_UNBALANCED: note(tt(T_E_UNBALANCED), Line::WARNING); break;
            case E_NO_ERROR_DF: note(tt(T_E_NO_ERROR_DF), Line::WARNING); break;
            default: note(tt(T_E_NO_RESULT), Line::WARNING); break;
        }
        leftOut();
        return n;
    }
    const double alpha = _testNum[TF_ALPHA];
    const std::string alphaText = fmt(alpha, 6);
    // The ANOVA table.
    auto table = [&]() {
        heading(tt(T_ANOVA_HEAD));
        add(cellsHead(tt(T_SOURCE), {tt(T_SS), tt(T_DF_SYM), tt(T_MS), "F", "p"}));
        for (int i = 0; i < _anovaLines; ++i) {
            const st::AnovaRow& r = _anovaRows[i];
            const uint8_t emph = std::isfinite(r.p) && r.p < alpha ? 0x10 : 0;
            add(cellsLine(anovaRowLabel(i), {r.ss, r.df, r.ms, r.f, r.p}, emph));
        }
    };
    // Groups or cells: n, mean, s.
    auto groups = [&](const std::string& head) {
        heading(head);
        add(cellsHead(tt(_test == TestKind::ANOVA2 ? T_CELL : T_GROUP), {"n", tt(T_MEAN_COL), "s"}));
        const int k = static_cast<int>(_groupStats.size());
        const int shown = std::min(k, MAX_GROUP_LINES);
        for (int i = 0; i < shown; ++i) {
            const st::GroupStat& g = _groupStats[i];
            add(cellsLine(groupLabel(i), {g.n, g.mean, g.s}));
        }
        if (k > shown) note(ttf(T_MORE_GROUPS, k - shown, ""), Line::NOTE);
    };

    if (_test == TestKind::ANOVA2) {
        note(tt(T_H0_ANOVA2), Line::NOTE);
        for (int i = 0; i < _anovaLines - 2; ++i)
            note(ttf(_anovaRows[i].p < alpha ? T_EFFECT_REJECT : T_EFFECT_KEEP, anovaRowLabel(i), alphaText), Line::NOTE);
        if (!_anovaInteraction) note(tt(T_NO_INTERACTION), Line::NOTE);
        table();
        char buf[96];
        std::snprintf(buf, sizeof(buf), tt(T_CELLS_HEAD), static_cast<int>(_rowIds.size()), static_cast<int>(_colIds.size()),
                      _anovaPerCell);
        groups(buf);
        leftOut();
        return n;
    }

    note(tt(T_H0_ANOVA1), Line::NOTE);
    value("stat", tt(T_STATISTIC), "F", _inf.stat);
    value("df", tt(T_DF), tt(T_DF1_SYM), _inf.df1);
    value("df2", tt(T_DF), tt(T_DF2_SYM), _inf.df2);
    {
        Line l;
        l.key = "p";
        l.label = tt(T_P);
        l.symbol = "p";
        l.number = _inf.p;
        if (_inf.p < 1e-10) l.value = "< 1e-10";
        add(l);
    }
    note(ttf(_inf.p < alpha ? T_REJECT : T_KEEP, alphaText), Line::NOTE);
    table();
    groups(ttf(T_GROUPS_HEAD, static_cast<int>(_groupStats.size()), ""));
    const int k = static_cast<int>(_groupStats.size());
    if (_postHoc != 0) {
        const std::string conf = fmt((1.0 - alpha) * 100.0, 6);
        heading(ttf(T_PAIRS_HEAD, tt(_postHoc == 1 ? T_TUKEY : T_BONFERRONI), conf));
        if (k > MAX_COMPARE_GROUPS) {
            note(tt(T_PAIRS_LIMIT), Line::NOTE);
        } else {
            add(cellsHead(tt(T_PAIR), {tt(T_DIFF_COL), tt(T_LOWER_COL), tt(T_UPPER_COL), "p"}));
            const int pairs = static_cast<int>(_comparisons.size());
            const int shown = std::min(pairs, MAX_PAIR_LINES);
            for (int i = 0; i < shown; ++i) {
                const st::Comparison& c = _comparisons[i];
                add(cellsLine(groupLabel(c.i) + " \xE2\x88\x92 " + groupLabel(c.j), {c.diff, c.lo, c.hi, c.p},
                              c.p < alpha ? 0x08 : 0));
            }
            if (pairs > shown) note(ttf(T_MORE_PAIRS, pairs - shown, ""), Line::NOTE);
        }
    }
    leftOut();
    return n;
}

// ════════════════════════════════════════════════════════════════════════════
// Non-parametric tests (phase 5A)
// ════════════════════════════════════════════════════════════════════════════

// The values of a list, each repeated by its frequency (whole numbers); blank
// and excluded rows are counted and left out. False, with _testError set, for
// a text list, a bad frequency or too many values.
bool StatisticsApp::valuesFromList(int list, int freq, PsVec<double>& out, TestSample& info) {
    const ListStore& s = ListStore::instance();
    out.clear();
    info = TestSample();
    if (s.kind(list) != ListKind::Numeric) { _testError = E_TEXT_LIST; _testErrorList = list; return false; }
    if (freq >= 0 && s.kind(freq) != ListKind::Numeric) { _testError = E_TEXT_LIST; _testErrorList = freq; return false; }
    const int rows = s.rows(list);
    for (int r = 0; r < rows; ++r) {
        if (!s.has(list, r) || (freq >= 0 && !s.has(freq, r))) { ++info.skipped; continue; }
        if (s.muted(list, r) || (freq >= 0 && s.muted(freq, r))) { ++info.excluded; continue; }
        double w = 1.0;
        if (freq >= 0) {
            w = s.value(freq, r);
            if (!(w >= 0.0) || w != std::floor(w) || w > 1e9) {
                _testError = E_BAD_FREQ;
                _testErrorList = freq;
                _testErrorRow = r;
                return false;
            }
        }
        if (static_cast<double>(out.size()) + w > static_cast<double>(MAX_NP_VALUES)) {
            _testError = E_TOO_MANY;
            return false;
        }
        for (int k = 0; k < static_cast<int>(w); ++k) out.push_back(s.value(list, r));
    }
    info.n = static_cast<double>(out.size());
    return true;
}

void StatisticsApp::ensureNonParam() {
    const ListStore& s = ListStore::instance();
    auto numeric = [&](int l) { return s.kind(l) == ListKind::Numeric; };
    auto fail = [&](int e, int list = -1) { _testError = e; _testErrorList = list; };
    _rank = st::RankResult();
    _npMedian[0] = _npMedian[1] = NAN;
    _groupStats.clear();
    _groupIds.clear();
    _groupMedians.clear();
    _meanRanks.clear();
    _comparisons.clear();
    const bool median = _test == TestKind::SIGN || _test == TestKind::WILCOXON;
    if (median && !std::isfinite(_testNum[TF_MU0])) { fail(E_NEED_NUMBERS); return; }
    const double alpha = _testNum[TF_ALPHA];
    if (!std::isfinite(alpha)) { fail(E_NEED_NUMBERS); return; }
    if (!(alpha > 0.0 && alpha < 1.0)) { fail(E_BAD_ALPHA); return; }
    const st::Tail tail = _testTail;

    if (_test == TestKind::KRUSKAL) {
        std::vector<PsVec<double>> groups;
        if (!collectGroups(groups)) return;
        const int k = static_cast<int>(groups.size());
        PsVec<double> y;
        std::vector<int> g;
        for (int i = 0; i < k; ++i) {
            _groupStats.push_back(summarizeGroup(groups[i]));
            _groupMedians.push_back(medianOf(groups[i]));
            for (double v : groups[i]) { y.push_back(v); g.push_back(i); }
        }
        _sample[0].n = static_cast<double>(y.size());
        if (k < 2) { fail(E_FEW_GROUPS); return; }
        if (y.size() > MAX_NP_VALUES) { fail(E_TOO_MANY); return; }
        _meanRanks.resize(k);
        _rank = st::kruskalWallis(y.data(), g.data(), static_cast<int>(y.size()), k, _meanRanks.data());
        if (!_rank.ok) { fail(E_ALL_EQUAL); return; }
        _inf = st::Inference();
        _inf.ok = true;
        _inf.dist = st::Dist::CHI2;
        _inf.df1 = _rank.df;
        _inf.stat = _rank.stat;
        _inf.p = _rank.p;
        _inf.critHi = st::chi2Isf(alpha, _rank.df);
        return;
    }

    if (_test == TestKind::MWU) {
        PsVec<double> a, b;
        if (!valuesFromList(_testList[0], _testFreq[0], a, _sample[0])) return;
        if (!valuesFromList(_testList[1], _testFreq[1], b, _sample[1])) return;
        if (a.empty()) { fail(E_FEW, _testList[0]); return; }
        if (b.empty()) { fail(E_FEW, _testList[1]); return; }
        if (a.size() + b.size() > MAX_NP_VALUES) { fail(E_TOO_MANY); return; }
        _npMedian[0] = medianOf(a);
        _npMedian[1] = medianOf(b);
        _rank = st::mannWhitney(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), tail);
        if (!_rank.ok) { fail(E_ALL_EQUAL); return; }
    } else {
        // Sign and Wilcoxon: d = x − m0, or (paired) x − y − m0.
        const double m0 = _testNum[TF_MU0];
        PsVec<double> v;
        if (_npPaired) {
            const int l1 = _testList[0], l2 = _testList[1];
            if (!numeric(l1)) { fail(E_TEXT_LIST, l1); return; }
            if (!numeric(l2)) { fail(E_TEXT_LIST, l2); return; }
            const int rows = std::max(s.rows(l1), s.rows(l2));
            for (int r = 0; r < rows; ++r) {
                if (!s.has(l1, r) || !s.has(l2, r)) { ++_sample[0].skipped; continue; }
                if (s.muted(l1, r) || s.muted(l2, r)) { ++_sample[0].excluded; continue; }
                v.push_back(s.value(l1, r) - s.value(l2, r));
            }
            _sample[0].n = static_cast<double>(v.size());
            if (v.empty()) { fail(E_NO_PAIRS); return; }
        } else {
            if (!valuesFromList(_testList[0], _testFreq[0], v, _sample[0])) return;
            if (v.empty()) { fail(E_FEW, _testList[0]); return; }
        }
        _npMedian[0] = medianOf(v);
        for (double& x : v) x -= m0;
        const int n = static_cast<int>(v.size());
        _rank = _test == TestKind::SIGN ? st::signTest(v.data(), n, tail) : st::wilcoxonSignedRank(v.data(), n, tail);
        if (!_rank.ok) { fail(E_ALL_AT_H0); return; }
    }
    // The head's p, and the normal curve when the p-value comes from it.
    _inf = st::Inference();
    _inf.ok = true;
    _inf.dist = st::Dist::NORMAL;
    _inf.stat = _rank.z;
    _inf.p = _rank.p;
    if (_rank.method == st::RankMethod::NORMAL) {
        switch (tail) {
            case st::Tail::LESS: _inf.critLo = st::normalQuantile(alpha); break;
            case st::Tail::GREATER: _inf.critHi = st::normalIsf(alpha); break;
            default: _inf.critHi = st::normalIsf(alpha / 2); _inf.critLo = -_inf.critHi; break;
        }
    }
}

// H0 and H1, the statistics, p, the decision, how p was found, then the
// samples (or the groups: n, median, mean rank).
int StatisticsApp::buildNonParamLines(Line* out, int max) {
    const ListStore& s = ListStore::instance();
    int n = 0;
    auto add = [&](const Line& l) { if (n < max) out[n++] = l; };
    auto note = [&](const std::string& t, Line::Kind k) { Line l; l.kind = k; l.label = t; add(l); };
    auto heading = [&](const std::string& t) { Line l; l.kind = Line::HEADING; l.label = t; add(l); };
    auto value = [&](const char* key, const std::string& label, const std::string& symbol, double v) {
        Line l;
        l.key = key;
        l.label = label;
        l.symbol = symbol;
        l.number = v;
        add(l);
    };
    const bool kw = _test == TestKind::KRUSKAL, mwu = _test == TestKind::MWU;
    auto leftOut = [&]() {
        if (kw) {
            const int k = _sample[0].skipped + _sample[0].excluded;
            if (k == 0) return;
            const std::string name = _anovaSource == 0
                ? std::string(s.name(_anovaValues)) + ", " + s.name(_factorA)
                : std::string(s.name(std::min(_tableFrom, _tableTo))) + "\xE2\x80\x93" + s.name(std::max(_tableFrom, _tableTo));
            note(k == 1 ? ttf(T_LEFT_OUT_ONE, name) : ttf(T_LEFT_OUT_MANY, name, k), Line::NOTE);
            return;
        }
        const bool paired = !mwu && _npPaired;
        for (int i = 0; i < (mwu ? 2 : 1); ++i) {
            const int k = _sample[i].skipped + _sample[i].excluded;
            const std::string name = paired ? std::string(s.name(_testList[0])) + ", " + s.name(_testList[1])
                                            : std::string(s.name(_testList[i]));
            if (k == 1) note(ttf(T_LEFT_OUT_ONE, name), Line::NOTE);
            else if (k > 1) note(ttf(T_LEFT_OUT_MANY, name, k), Line::NOTE);
        }
    };
    if (_testError != E_NONE) {
        const std::string list = _testErrorList >= 0 ? std::string(s.name(_testErrorList)) : std::string();
        switch (_testError) {
            case E_TEXT_LIST: note(ttf(T_E_TEXT_LIST, list), Line::WARNING); break;
            case E_NEED_LABELS: note(ttf(T_E_NEED_LABELS, list), Line::WARNING); break;
            case E_FEW: note(ttf(T_E_FEW, list), Line::WARNING); break;
            case E_BAD_FREQ: note(ttf(T_E_BAD_FREQ, _testErrorRow + 1, list), Line::WARNING); break;
            case E_NEED_NUMBERS: note(tt(T_E_NEED_NUMBERS), Line::NOTE); break;
            case E_BAD_ALPHA: note(tt(T_E_BAD_ALPHA), Line::WARNING); break;
            case E_NO_PAIRS: note(tt(T_E_NO_PAIRS), Line::WARNING); break;
            case E_TOO_BIG: note(tt(T_E_TOO_BIG), Line::WARNING); break;
            case E_FEW_GROUPS: note(tt(T_E_FEW_GROUPS), Line::WARNING); break;
            case E_EMPTY_GROUP: note(ttf(T_E_EMPTY_GROUP, list), Line::WARNING); break;
            case E_ALL_AT_H0: note(tt(T_E_ALL_AT_H0), Line::WARNING); break;
            case E_ALL_EQUAL: note(tt(T_E_ALL_EQUAL), Line::WARNING); break;
            case E_TOO_MANY: note(tt(T_E_TOO_MANY), Line::WARNING); break;
            default: note(tt(T_E_NO_RESULT), Line::WARNING); break;
        }
        leftOut();
        return n;
    }
    const st::RankResult& r = _rank;
    const double alpha = _testNum[TF_ALPHA];
    const int test = static_cast<int>(_test);
    const int tail = static_cast<int>(_testTail);
    if (kw) {
        note(tt(T_H0_KRUSKAL), Line::NOTE);
    } else if (mwu) {
        const char* a = s.name(_testList[0]);
        const char* b = s.name(_testList[1]);
        note("H\xE2\x82\x80: " + hypothesis(test, tail, 0, false, nullptr, a, b) + "     H\xE2\x82\x81: " +
                 hypothesis(test, tail, 0, true, nullptr, a, b), Line::NOTE);
    } else {
        const char* m = tt(_npPaired ? T_MEDIAN_D_SYM : T_MEDIAN_SYM);
        const double m0 = _testNum[TF_MU0];
        note("H\xE2\x82\x80: " + hypothesis(test, tail, m0, false, m) + "     H\xE2\x82\x81: " + hypothesis(test, tail, m0, true, m),
             Line::NOTE);
    }
    switch (_test) {
        case TestKind::SIGN:
            value("stat", tt(T_ABOVE), "S+", r.stat);
            value("stat2", tt(T_BELOW), "S\xE2\x88\x92", r.stat2);
            break;
        case TestKind::WILCOXON:
            value("stat", tt(T_RANKS_POS), "W+", r.stat);
            value("stat2", tt(T_RANKS_NEG), "W\xE2\x88\x92", r.stat2);
            break;
        case TestKind::MWU:
            value("stat", ttf(T_U_SAMPLE, s.name(_testList[0])), "U" SUB1, r.stat);
            value("stat2", ttf(T_U_SAMPLE, s.name(_testList[1])), "U" SUB2, r.stat2);
            break;
        default:
            value("stat", tt(T_STATISTIC), "H", r.stat);
            value("df", tt(T_DF), tt(T_DF_SYM), r.df);
            break;
    }
    if (r.method == st::RankMethod::NORMAL) value("z", tt(T_Z_NORMAL), "z", r.z);
    {
        Line l;
        l.key = "p";
        l.label = tt(T_P);
        l.symbol = "p";
        l.number = r.p;
        if (r.p < 1e-10) l.value = "< 1e-10";
        add(l);
    }
    note(ttf(r.p < alpha ? T_REJECT : T_KEEP, fmt(alpha, 6)), Line::NOTE);
    switch (r.method) {
        case st::RankMethod::EXACT: note(tt(_test == TestKind::SIGN ? T_METHOD_BINOM : T_METHOD_EXACT), Line::NOTE); break;
        case st::RankMethod::PERMUTATION: {
            char buf[96];
            std::snprintf(buf, sizeof(buf), tt(T_METHOD_PERM), 1 << r.n);
            note(buf, Line::NOTE);
            break;
        }
        case st::RankMethod::NORMAL: note(tt(mwu ? T_METHOD_NORMAL_U : T_METHOD_NORMAL_W), Line::NOTE); break;
        case st::RankMethod::CHI2: note(tt(T_METHOD_CHI2), Line::NOTE); break;
    }

    if (kw) {
        bool small = false;
        for (const st::GroupStat& g : _groupStats) small = small || g.n < 5;
        if (small) note(tt(T_KW_SMALL), Line::NOTE);
        const int k = static_cast<int>(_groupStats.size());
        heading(ttf(T_KW_GROUPS_HEAD, k, ""));
        add(cellsHead(tt(T_GROUP), {"n", tt(T_MEDIAN_COL), tt(T_RANK_COL)}));
        const int shown = std::min(k, MAX_GROUP_LINES);
        for (int i = 0; i < shown; ++i) add(cellsLine(groupLabel(i), {_groupStats[i].n, _groupMedians[i], _meanRanks[i]}));
        if (k > shown) note(ttf(T_MORE_GROUPS, k - shown, ""), Line::NOTE);
    } else if (mwu) {
        for (int k = 0; k < 2; ++k) {
            heading(ttf(T_SAMPLE_HEAD, k ? " 2" : " 1") + "  \xC2\xB7  " + s.name(_testList[k]));
            value(k ? "n2" : "n1", tt(T_SIZE), k ? "n" SUB2 : "n" SUB1, _sample[k].n);
            value(k ? "median2" : "median1", tt(T_MEDIAN), "", _npMedian[k]);
        }
    } else {
        if (_npPaired) heading(ttf(T_DIFF_HEAD, s.name(_testList[0]), s.name(_testList[1])));
        else heading(ttf(T_SAMPLE_HEAD, "") + "  \xC2\xB7  " + s.name(_testList[0]));
        value("n1", tt(_npPaired ? T_PAIRS : T_SIZE), "n", _sample[0].n);
        value("zeros", tt(T_AT_H0), "", r.zeros);
        value("median1", tt(T_MEDIAN), "", _npMedian[0]);
    }
    leftOut();
    return n;
}

// ════════════════════════════════════════════════════════════════════════════
// Power and sample size (phase 5B)
// ════════════════════════════════════════════════════════════════════════════

st::PowerSpec StatisticsApp::powerSpec() const {
    st::PowerSpec s;
    switch (_test) {
        case TestKind::PW_T2: s.kind = st::PowerKind::T2; break;
        case TestKind::PW_PROP1: s.kind = st::PowerKind::PROP1; break;
        case TestKind::PW_PROP2: s.kind = st::PowerKind::PROP2; break;
        default: s.kind = st::PowerKind::T1; break;
    }
    s.tail = _testTail;
    s.alpha = _testNum[TF_ALPHA];
    s.n = _testNum[TF_PW_N];
    s.delta = _testNum[TF_PW_DELTA];
    s.sigma = _testNum[TF_PW_SD];
    s.pa = _testNum[TF_PW_PA];
    s.pb = _testNum[TF_PW_PB];
    return s;
}

void StatisticsApp::ensurePower() {
    auto fail = [&](int e) { _testError = e; };
    _pw = st::PowerResult();
    _pwN = _pwEffect = NAN;
    _pwCurveCount = 0;
    TestField fields[MAX_TEST_FIELDS];
    const int nf = testFields(fields);
    for (int i = 0; i < nf; ++i)
        if (testNumberField(fields[i]) && !std::isfinite(_testNum[fields[i]])) { fail(E_NEED_NUMBERS); return; }
    st::PowerSpec s = powerSpec();
    if (!(s.alpha > 0.0 && s.alpha < 1.0)) { fail(E_BAD_ALPHA); return; }
    const bool t = s.kind == st::PowerKind::T1 || s.kind == st::PowerKind::T2;
    const double nmin = t ? 2.0 : 1.0;
    if (t && !(s.sigma > 0)) { fail(E_BAD_SIGMA); return; }
    auto prop = [](double p) { return p > 0 && p < 1; };
    if (!t && (!prop(s.pa) || (_pwSolve != 2 && !prop(s.pb)))) { fail(E_PW_BAD_P); return; }
    if (_pwSolve != 1 && !(s.n >= nmin && s.n == std::floor(s.n) && s.n <= 1e7)) { fail(E_PW_BAD_N); return; }
    const double target = _testNum[TF_PW_POWER];
    if (_pwSolve != 0 && !(target > s.alpha && target < 1)) { fail(E_PW_BAD_POWER); return; }
    if (_pwSolve == 1) {
        const double e = t ? s.delta : s.kind == st::PowerKind::PROP1 ? s.pb - s.pa : s.pa - s.pb;
        if (e == 0) { fail(E_PW_NO_EFFECT); return; }
        if ((_testTail == st::Tail::GREATER && e < 0) || (_testTail == st::Tail::LESS && e > 0)) {
            fail(E_PW_WRONG_SIDE);
            return;
        }
        _pwN = st::solveN(s, target);
        if (std::isnan(_pwN)) { fail(E_PW_TOO_BIG); return; }
        s.n = _pwN;
    } else if (_pwSolve == 2) {
        _pwEffect = st::solveEffect(s, target);
        if (std::isnan(_pwEffect)) { fail(E_PW_UNREACHABLE); return; }
        if (t) s.delta = _pwEffect;
        else s.pb = _pwEffect;
    }
    _pw = st::power(s);
    if (!_pw.ok) { fail(E_NO_RESULT); return; }
    _pwN = s.n;
    if (_pwSolve != 2) _pwEffect = t ? s.delta : s.pb;
    // The power against n, from the smallest n to past this one.
    _pwCurveN0 = nmin;
    _pwCurveN1 = std::max(nmin + 8, std::ceil(2.2 * s.n));
    _pwCurve.resize(PW_SAMPLES);
    _pwCurveCount = PW_SAMPLES;
    for (int i = 0; i < PW_SAMPLES; ++i) {
        s.n = _pwCurveN0 + (_pwCurveN1 - _pwCurveN0) * i / (PW_SAMPLES - 1);
        const st::PowerResult r = st::power(s);
        _pwCurve[i] = r.ok ? r.power : NAN;
    }
}

int StatisticsApp::buildPowerLines(Line* out, int max) {
    int n = 0;
    auto add = [&](const Line& l) { if (n < max) out[n++] = l; };
    auto note = [&](const std::string& t, Line::Kind k) { Line l; l.kind = k; l.label = t; add(l); };
    auto value = [&](const char* key, const std::string& label, const std::string& symbol, double v) {
        Line l;
        l.key = key;
        l.label = label;
        l.symbol = symbol;
        l.number = v;
        add(l);
    };
    if (_testError != E_NONE) {
        switch (_testError) {
            case E_NEED_NUMBERS: note(tt(T_E_NEED_NUMBERS), Line::NOTE); break;
            case E_BAD_ALPHA: note(tt(T_E_BAD_ALPHA), Line::WARNING); break;
            case E_BAD_SIGMA: note(tt(T_E_BAD_SIGMA), Line::WARNING); break;
            case E_PW_BAD_N: note(tt(T_E_PW_BAD_N), Line::WARNING); break;
            case E_PW_BAD_POWER: note(tt(T_E_PW_BAD_POWER), Line::WARNING); break;
            case E_PW_BAD_P: note(tt(T_E_PW_BAD_P), Line::WARNING); break;
            case E_PW_NO_EFFECT: note(tt(T_E_PW_NO_EFFECT), Line::WARNING); break;
            case E_PW_WRONG_SIDE: note(tt(T_E_PW_WRONG_SIDE), Line::WARNING); break;
            case E_PW_TOO_BIG: note(tt(T_E_PW_TOO_BIG), Line::WARNING); break;
            case E_PW_UNREACHABLE: note(tt(T_E_PW_UNREACHABLE), Line::WARNING); break;
            default: note(tt(T_E_NO_RESULT), Line::WARNING); break;
        }
        return n;
    }
    const int test = static_cast<int>(_test);
    const int tail = static_cast<int>(_testTail);
    const bool t = _test == TestKind::PW_T1 || _test == TestKind::PW_T2;
    const bool two = _test == TestKind::PW_T2 || _test == TestKind::PW_PROP2;
    note("H\xE2\x82\x80: " + hypothesis(test, tail, 0, false) + "     H\xE2\x82\x81: " + hypothesis(test, tail, 0, true), Line::NOTE);
    value("power", tt(T_POWER), "1 \xE2\x88\x92 \xCE\xB2", _pw.power);
    value("beta", tt(T_BETA), "\xCE\xB2", 1.0 - _pw.power);
    value("n", tt(two ? T_N_EACH : T_SIZE), "n", _pwN);
    if (two) value("n-total", tt(T_TOTAL), "2n", 2 * _pwN);
    if (t) {
        const double sd = _testNum[TF_PW_SD];
        value("delta", tt(T_DIFF), "\xCE\xB4", _pwEffect);
        value("d", tt(T_EFFECT_D), "d = \xCE\xB4/\xCF\x83", _pwEffect / sd);
        value("nc", tt(T_NONCENTRAL), "\xCE\xBB", _pw.nc);
        value("df", tt(T_DF), tt(T_DF_SYM), _pw.df);
        value("crit", tt(T_CRIT), "t*", _pw.crit);
    } else {
        const double pa = _testNum[TF_PW_PA];
        if (_test == TestKind::PW_PROP1) {
            value("pa", tt(T_PW_H0_PROP), "p\xE2\x82\x80", pa);
            value("pb", tt(T_PW_TRUE_PROP), "p", _pwEffect);
        } else {
            value("pa", tt(T_PROPORTION), "p" SUB1, pa);
            value("pb", tt(T_PROPORTION), "p" SUB2, _pwEffect);
        }
        value("crit", tt(T_CRIT), "z*", _pw.crit);
    }
    note(tt(t ? T_PW_METHOD_T : T_PW_METHOD_Z), Line::NOTE);
    const std::string target = fmt(_testNum[TF_PW_POWER], 6);
    if (_pwSolve == 1) note(ttf(T_PW_SMALLEST_N, target), Line::NOTE);
    else if (_pwSolve == 2) note(ttf(T_PW_EFFECT_NOTE, target), Line::NOTE);
    return n;
}

// Power (0 to 1) against n: the curve, a dashed line at the power reached
// (or aimed at), a solid line at this n.
void StatisticsApp::drawPowerCurve(lv_layer_t* layer, int X, int Y, int W, int H) {
    const double lo = _pwCurveN0, hi = _pwCurveN1;
    const int L = X + 28, R = X + W - 16;
    const int labelY = Y + 1, top = Y + 15, base = Y + H - 15;
    const lv_font_t* small = prose(10);
    const int smallLh = lv_font_get_line_height(small);
    auto px = [&](double v) { return L + static_cast<int>(std::lround((v - lo) / (hi - lo) * (R - L))); };
    auto py = [&](double p) { return base - static_cast<int>(std::lround(std::min(1.0, std::max(0.0, p)) * (base - top))); };
    // Axes: n below, 0 and 1 on the left, a faint line at 1.
    drawHLine(layer, L - 4, R + 4, base, AXIS_INK);
    drawHLine(layer, L, R, py(1.0), GRID);
    drawText(layer, "1", small, MUTED, LV_TEXT_ALIGN_RIGHT, X + 2, py(1.0) - smallLh / 2, L - 6, py(1.0) + smallLh / 2);
    drawText(layer, "0", small, MUTED, LV_TEXT_ALIGN_RIGHT, X + 2, base - smallLh / 2, L - 6, base + smallLh / 2);
    const st::Axis ax = st::niceAxis(lo, hi, 6);
    if (ax.step > 0) {
        for (double v = ax.lo; v <= hi + ax.step * 1e-6; v += ax.step) {
            if (v < lo - ax.step * 1e-6) continue;
            const int tx = px(v);
            drawVLine(layer, tx, base + 1, base + 3, AXIS_INK);
            const std::string tl = fmt(v, 6);
            drawText(layer, tl.c_str(), small, MUTED, LV_TEXT_ALIGN_CENTER, tx - 20, base + 3, tx + 20, base + 3 + smallLh);
        }
    }
    // The power reached, dashed across.
    const int ly = py(_pw.power);
    for (int xx = L; xx < R; xx += 5) drawHLine(layer, xx, std::min(xx + 2, R), ly, MUTED);
    // The curve.
    for (int i = 1; i < _pwCurveCount; ++i) {
        if (std::isnan(_pwCurve[i - 1]) || std::isnan(_pwCurve[i])) continue;
        const double n0 = lo + (hi - lo) * (i - 1) / (_pwCurveCount - 1), n1 = lo + (hi - lo) * i / (_pwCurveCount - 1);
        drawLine(layer, px(n0), py(_pwCurve[i - 1]), px(n1), py(_pwCurve[i]), CURVE_INK, 2);
    }
    // This n.
    const int mx = px(std::max(lo, std::min(hi, _pwN)));
    drawBox(layer, mx, top - 2, std::min(mx + 1, R + 4), base - 1, ACCENT, 0);
    char buf[96];
    std::snprintf(buf, sizeof(buf), tt(T_PW_AT_N), fmt(_pw.power, 4).c_str(), fmt(_pwN, 8).c_str());
    const int w = textWidth(buf, small);
    const int lx = std::max(X + 4, std::min(mx - w / 2, X + W - 10 - w));
    drawText(layer, buf, small, ACCENT_DARK, LV_TEXT_ALIGN_LEFT, lx, labelY, lx + w, labelY + smallLh);
}

// ════════════════════════════════════════════════════════════════════════════
// Resampling (phase 6): a bootstrap interval, a permutation test
// ════════════════════════════════════════════════════════════════════════════

void StatisticsApp::ensureResample() {
    auto fail = [&](int e, int list = -1) { _testError = e; _testErrorList = list; };
    _boot = st::BootResult();
    _perm = st::PermResult();
    _rsDist.clear();
    _rsMean[0] = _rsMean[1] = NAN;
    const double alpha = _testNum[TF_ALPHA], b = _testNum[TF_RS_B], seed = _testNum[TF_RS_SEED];
    if (!std::isfinite(alpha) || !std::isfinite(b) || !std::isfinite(seed)) { fail(E_NEED_NUMBERS); return; }
    if (!(alpha > 0.0 && alpha < 1.0)) { fail(E_BAD_ALPHA); return; }
    if (b != std::floor(b) || b < 10 || b > st::MAX_RESAMPLES) { fail(E_RS_BAD_B); return; }
    if (seed != std::floor(seed) || seed < 0 || seed > 4294967295.0) { fail(E_RS_BAD_SEED); return; }
    const int resamples = static_cast<int>(b);
    const auto s32 = static_cast<uint32_t>(seed);
    if (_test == TestKind::BOOT) {
        PsVec<double> v;
        if (!valuesFromList(_testList[0], _testFreq[0], v, _sample[0])) return;
        if (v.size() < 2) { fail(E_FEW, _testList[0]); return; }
        if (static_cast<double>(v.size()) * b > MAX_RS_WORK) { fail(E_RS_WORK); return; }
        _boot = st::bootstrap(v.data(), v.size(), static_cast<st::BootStat>(_rsStat % 3), resamples, 1.0 - alpha, s32,
                              &_rsDist);
        if (!_boot.ok) { fail(E_NO_RESULT); return; }
        _inf = st::Inference();
        _inf.ok = true;
        return;
    }
    // Permutation: the two lists as they are (no frequencies).
    PsVec<double> x, y;
    if (!valuesFromList(_testList[0], -1, x, _sample[0])) return;
    if (!valuesFromList(_testList[1], -1, y, _sample[1])) return;
    if (x.size() < 2) { fail(E_FEW, _testList[0]); return; }
    if (y.size() < 2) { fail(E_FEW, _testList[1]); return; }
    if (static_cast<double>(x.size() + y.size()) * b > MAX_RS_WORK) { fail(E_RS_WORK); return; }
    _rsMean[0] = summarizeGroup(x).mean;
    _rsMean[1] = summarizeGroup(y).mean;
    _perm = st::permutationTest(x.data(), x.size(), y.data(), y.size(), _testTail, resamples, s32, &_rsDist);
    if (!_perm.ok) { fail(E_NO_RESULT); return; }
    _inf = st::Inference();
    _inf.ok = true;
    _inf.p = _perm.p;
}

int StatisticsApp::buildResampleLines(Line* out, int max) {
    const ListStore& s = ListStore::instance();
    int n = 0;
    auto add = [&](const Line& l) { if (n < max) out[n++] = l; };
    auto note = [&](const std::string& t, Line::Kind k) { Line l; l.kind = k; l.label = t; add(l); };
    auto heading = [&](const std::string& t) { Line l; l.kind = Line::HEADING; l.label = t; add(l); };
    auto value = [&](const char* key, const std::string& label, const std::string& symbol, double v) {
        Line l;
        l.key = key;
        l.label = label;
        l.symbol = symbol;
        l.number = v;
        add(l);
    };
    const bool boot = _test == TestKind::BOOT;
    auto leftOut = [&]() {
        for (int i = 0; i < (boot ? 1 : 2); ++i) {
            const int k = _sample[i].skipped + _sample[i].excluded;
            if (k == 1) note(ttf(T_LEFT_OUT_ONE, s.name(_testList[i])), Line::NOTE);
            else if (k > 1) note(ttf(T_LEFT_OUT_MANY, s.name(_testList[i]), k), Line::NOTE);
        }
    };
    if (_testError != E_NONE) {
        const std::string list = _testErrorList >= 0 ? std::string(s.name(_testErrorList)) : std::string();
        switch (_testError) {
            case E_TEXT_LIST: note(ttf(T_E_TEXT_LIST, list), Line::WARNING); break;
            case E_FEW: note(ttf(T_E_FEW, list), Line::WARNING); break;
            case E_BAD_FREQ: note(ttf(T_E_BAD_FREQ, _testErrorRow + 1, list), Line::WARNING); break;
            case E_NEED_NUMBERS: note(tt(T_E_NEED_NUMBERS), Line::NOTE); break;
            case E_BAD_ALPHA: note(tt(T_E_BAD_ALPHA), Line::WARNING); break;
            case E_RS_BAD_B: note(tt(T_E_RS_B), Line::WARNING); break;
            case E_RS_BAD_SEED: note(tt(T_E_RS_SEED), Line::WARNING); break;
            case E_RS_WORK: note(tt(T_E_RS_WORK), Line::WARNING); break;
            default: note(tt(T_E_NO_RESULT), Line::WARNING); break;
        }
        leftOut();
        return n;
    }
    const double alpha = _testNum[TF_ALPHA];
    const int resamples = static_cast<int>(_testNum[TF_RS_B]);
    if (boot) {
        static const TStr est[] = {T_EST_MEAN, T_EST_MEDIAN, T_EST_SD};
        static const TStr stat[] = {T_STAT_MEAN, T_STAT_MEDIAN, T_STAT_SD};
        const int k = _rsStat % 3;
        char buf[96];
        std::snprintf(buf, sizeof(buf), tt(T_METHOD_BOOT), resamples);
        value("estimate", tt(est[k]), "", _boot.estimate);
        heading(ttf(T_BOOT_INTERVAL, fmt(100.0 * (1.0 - alpha), 6), tt(stat[k])));
        value("lo", tt(T_LOWER), "", _boot.lo);
        value("hi", tt(T_UPPER), "", _boot.hi);
        value("se", tt(T_BOOT_SE), "SE*", _boot.se);
        value("bias", tt(T_BOOT_BIAS), "", _boot.bias);
        note(buf, Line::NOTE);
        heading(ttf(T_SAMPLE_HEAD, "") + "  \xC2\xB7  " + s.name(_testList[0]));
        value("n1", tt(T_SIZE), "n", _sample[0].n);
        value("b", tt(T_RESAMPLES), "B", resamples);
        value("seed", tt(T_SEED), "", _testNum[TF_RS_SEED]);
        leftOut();
        return n;
    }
    const int test = static_cast<int>(_test);
    const int tail = static_cast<int>(_testTail);
    note("H\xE2\x82\x80: " + hypothesis(test, tail, 0, false) + "     H\xE2\x82\x81: " + hypothesis(test, tail, 0, true),
         Line::NOTE);
    value("diff", tt(T_OBS_DIFF), "x\xE2\x82\x81 \xE2\x88\x92 x\xE2\x82\x82", _perm.observed);
    {
        Line l;
        l.key = "p";
        l.label = tt(T_P);
        l.symbol = "p";
        l.number = _perm.p;
        add(l);
    }
    note(ttf(_perm.p < alpha ? T_REJECT : T_KEEP, fmt(alpha, 6)), Line::NOTE);
    value("hits", tt(T_AS_EXTREME), "", _perm.hits);
    value("b", tt(T_RESAMPLES), "B", resamples);
    note(tt(T_METHOD_PERMT), Line::NOTE);
    for (int k = 0; k < 2; ++k) {
        heading(ttf(T_SAMPLE_HEAD, k ? " 2" : " 1") + "  \xC2\xB7  " + s.name(_testList[k]));
        value(k ? "n2" : "n1", tt(T_SIZE), k ? "n" SUB2 : "n" SUB1, _sample[k].n);
        value(k ? "mean2" : "mean1", tt(T_MEAN), "", _rsMean[k]);
    }
    value("seed", tt(T_SEED), "", _testNum[TF_RS_SEED]);
    leftOut();
    return n;
}

// The B resampled statistics as a histogram. Bootstrap: the bars inside the
// interval shaded, its ends dashed, the sample's statistic solid. Permutation:
// the bars at least as extreme as the observed difference shaded (the
// p-value), the observed difference solid and, two-sided, its mirror dashed.
void StatisticsApp::drawResampleCurve(lv_layer_t* layer, int X, int Y, int W, int H) {
    const st::PsDoubles& d = _rsDist;
    if (d.size() < 2) return;
    const bool boot = _test == TestKind::BOOT;
    const double mark = boot ? _boot.estimate : _perm.observed;
    double lo = d.front(), hi = d.back();
    lo = std::min(lo, mark);
    hi = std::max(hi, mark);
    if (!boot && _testTail == st::Tail::TWO) { lo = std::min(lo, -std::fabs(mark)); hi = std::max(hi, std::fabs(mark)); }
    if (!(hi > lo)) { lo -= 1; hi += 1; }
    const double pad = (hi - lo) * 0.04;
    lo -= pad;
    hi += pad;
    const int L = X + 16, R = X + W - 16;
    const int labelY = Y + 1, top = Y + 15, base = Y + H - 15;
    auto px = [&](double v) { return L + static_cast<int>(std::lround((v - lo) / (hi - lo) * (R - L))); };
    int counts[RS_BINS] = {};
    const double width = (hi - lo) / RS_BINS;
    for (double v : d) counts[std::max(0, std::min(RS_BINS - 1, static_cast<int>((v - lo) / width)))]++;
    int most = 1;
    for (int c : counts) most = std::max(most, c);
    const double eps = 1e-10 * std::max(1.0, std::fabs(mark));
    auto shaded = [&](double c) {   // a bin's centre
        if (boot) return c >= _boot.lo && c <= _boot.hi;
        switch (_testTail) {
            case st::Tail::GREATER: return c >= mark - eps;
            case st::Tail::LESS: return c <= mark + eps;
            default: return std::fabs(c) >= std::fabs(mark) - eps;
        }
    };
    for (int k = 0; k < RS_BINS; ++k) {
        if (counts[k] == 0) continue;
        const int x1 = px(lo + k * width), x2 = px(lo + (k + 1) * width) - 1;
        const int y = base - static_cast<int>(std::lround(static_cast<double>(counts[k]) / most * (base - top)));
        const uint32_t fill = shaded(lo + (k + 0.5) * width) ? SHADE : RS_BAR;
        if (y < base) drawBox(layer, x1, y, std::max(x1, x2), base - 1, fill, 0);
        drawHLine(layer, x1, std::max(x1, x2), y, CURVE_INK);
    }
    // Axis and ticks.
    drawHLine(layer, L - 4, R + 4, base, AXIS_INK);
    const st::Axis ax = st::niceAxis(lo, hi, 6);
    const lv_font_t* small = prose(10);
    const int smallLh = lv_font_get_line_height(small);
    if (ax.step > 0) {
        for (double v = ax.lo; v <= hi + ax.step * 1e-6; v += ax.step) {
            if (v < lo - ax.step * 1e-6) continue;
            const int tx = px(v);
            drawVLine(layer, tx, base + 1, base + 3, AXIS_INK);
            const std::string t = fmt(std::fabs(v) < ax.step * 1e-9 ? 0.0 : v, 4);
            drawText(layer, t.c_str(), small, MUTED, LV_TEXT_ALIGN_CENTER, tx - 20, base + 3, tx + 20, base + 3 + smallLh);
        }
    }
    auto dashed = [&](double v) {
        if (v < lo || v > hi) return;
        const int cx = px(v);
        for (int yy = top; yy < base; yy += 5) drawVLine(layer, cx, yy, std::min(yy + 2, base - 1), MUTED);
    };
    if (boot) { dashed(_boot.lo); dashed(_boot.hi); }
    else if (_testTail == st::Tail::TWO && mark != 0) dashed(-mark);
    // The statistic, solid, with its value above.
    const int mx = px(mark);
    drawBox(layer, mx, top - 2, std::min(mx + 1, R + 4), base - 1, ACCENT, 0);
    static const TStr stat[] = {T_STAT_MEAN, T_STAT_MEDIAN, T_STAT_SD};
    const std::string label = std::string(tt(boot ? stat[_rsStat % 3] : T_DIFF_SHORT)) + " = " + fmt(mark, 4);
    const int w = textWidth(label.c_str(), small);
    const int lx = std::max(X + 4, std::min(mx - w / 2, X + W - 14 - w));
    drawText(layer, label.c_str(), small, ACCENT_DARK, LV_TEXT_ALIGN_LEFT, lx, labelY, lx + w, labelY + smallLh);
    // Legend on the other side: what the shading means.
    const std::string legend = boot ? fmt(100.0 * (1.0 - _testNum[TF_ALPHA]), 6) + " %" : std::string("p");
    const int lw = textWidth(legend.c_str(), small);
    const bool legendLeft = mx > (L + R) / 2;
    int gx = legendLeft ? X + 6 : X + 306 - (13 + lw);
    drawBox(layer, gx, labelY + 3, gx + 9, labelY + smallLh - 3, SHADE, 1);
    gx += 13;
    drawText(layer, legend.c_str(), small, MUTED, LV_TEXT_ALIGN_LEFT, gx, labelY, gx + lw, labelY + smallLh);
}

// ════════════════════════════════════════════════════════════════════════════
// Drawing
// ════════════════════════════════════════════════════════════════════════════

void StatisticsApp::drawTests(lv_event_t* e) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer || !_tests) return;
    lv_area_t a;
    lv_obj_get_coords(_tests, &a);
    const int X = a.x1, Y = a.y1;
    const lv_font_t* label = prose(12);
    const lv_font_t* num = prose(14);
    const int labelLh = lv_font_get_line_height(label), numLh = lv_font_get_line_height(num);
    ensureTests();

    // Fixed head: the test, and its p-value.
    const std::string chip = testName(_test);
    const int chipW = textWidth(chip.c_str(), num) + 16;
    drawBox(layer, X + 6, Y + 2, X + 6 + chipW, Y + 19, FOCUS_FILL, 9, 1, ACCENT);
    drawText(layer, chip.c_str(), num, ACCENT_DARK, LV_TEXT_ALIGN_CENTER, X + 6, Y + 2 + (18 - numLh) / 2, X + 6 + chipW,
             Y + 19);
    if (_testError == E_NONE && testPower()) {
        // The solved quantity.
        std::string v;
        if (_pwSolve == 0) v = "1 \xE2\x88\x92 \xCE\xB2 = " + fmt(_pw.power, 4);
        else if (_pwSolve == 1) v = "n = " + fmt(_pwN, 10);
        else {
            const char* sym = _test == TestKind::PW_PROP1 ? "p" : _test == TestKind::PW_PROP2 ? "p" SUB2 : "\xCE\xB4";
            v = std::string(sym) + " = " + fmt(_pwEffect, 6);
        }
        drawText(layer, v.c_str(), label, TEXT, LV_TEXT_ALIGN_RIGHT, X + 150, Y + 2 + (18 - labelLh) / 2, X + 306, Y + 19);
    } else if (_testError == E_NONE && _test == TestKind::BOOT) {   // the interval
        const std::string v = "[" + fmt(_boot.lo, 5) + ", " + fmt(_boot.hi, 5) + "]";
        drawText(layer, v.c_str(), label, TEXT, LV_TEXT_ALIGN_RIGHT, X + 150, Y + 2 + (18 - labelLh) / 2, X + 306, Y + 19);
    } else if (_testError == E_NONE && _test != TestKind::ANOVA2) {
        const std::string p = "p = " + (_inf.p < 1e-10 ? std::string("< 1e-10") : fmt(_inf.p, 4));
        drawText(layer, p.c_str(), label, TEXT, LV_TEXT_ALIGN_RIGHT, X + 150, Y + 2 + (18 - labelLh) / 2, X + 306, Y + 19);
    }
    drawHLine(layer, X, X + SCREEN_W - 1, Y + STATS_HEAD_H - 1, RULE);

    Line lines[MAX_LINES];
    const int count = buildTestLines(lines, MAX_LINES);
    const bool curve = testCurve();
    _resultsTop = std::max(0, std::min(_resultsTop, resultsMaxTop(count, curve)));
    int y = Y + STATS_HEAD_H + 1;
    const int bottom = Y + CONTENT_H;
    int k = _resultsTop;
    if (curve && k == 0) {
        if (testPower()) drawPowerCurve(layer, X, y, SCREEN_W, CURVE_H);
        else if (testResample()) drawResampleCurve(layer, X, y, SCREEN_W, CURVE_H);
        else drawTestCurve(layer, X, y, SCREEN_W, CURVE_H);
        y += CURVE_H;
        k = 1;
    }
    for (int i = curve ? k - 1 : k; i < count && y + LINE_H <= bottom; ++i, y += LINE_H) drawLineRow(layer, lines[i], X, y);

    const int maxTop = resultsMaxTop(count, curve);
    if (maxTop > 0) {
        const int items = count + (curve ? 1 : 0);
        const int track = RESULTS_H - 2;
        const int h = std::max(10, track * (items - maxTop) / items);
        const int ty = Y + STATS_HEAD_H + 1 + (track - h) * _resultsTop / maxTop;
        drawBox(layer, X + SCROLL_X, ty, X + SCROLL_X + 2, ty + h - 1, FAINT, 1);
    }
}

// The statistic's distribution under H0: the p-value shaded, the critical
// values dashed, the statistic as a solid line.
void StatisticsApp::drawTestCurve(lv_layer_t* layer, int X, int Y, int W, int H) {
    const st::Inference& r = _inf;
    const st::Dist d = r.dist;
    const double a = r.df1, b = r.df2, x = r.stat;
    const bool symmetric = d == st::Dist::NORMAL || d == st::Dist::T;

    // x range: ±4 at least for z and t, the bulk of the distribution for χ² and
    // F; widened to the critical values and (within reason) the statistic.
    double lo = 0, hi = 1;
    if (symmetric) {
        double span = 4.0;
        if (std::isfinite(r.critHi)) span = std::max(span, std::fabs(r.critHi) * 1.15);
        if (std::isfinite(r.critLo)) span = std::max(span, std::fabs(r.critLo) * 1.15);
        if (std::isfinite(x)) span = std::max(span, std::min(std::fabs(x) * 1.15, 8.0));
        span = std::min(span, 20.0);
        lo = -span;
        hi = span;
    } else {
        hi = st::distQuantile(d, d == st::Dist::CHI2 ? 0.995 : 0.99, a, b);
        if (std::isfinite(r.critHi)) hi = std::max(hi, r.critHi * 1.1);
        if (std::isfinite(x) && x > hi) hi = std::min(x * 1.1, st::distQuantile(d, 0.999999, a, b));
        if (!(hi > 0) || !std::isfinite(hi)) hi = 1;
    }
    const int L = X + 16, R = X + W - 16;
    const int labelY = Y + 1, top = Y + 15, base = Y + H - 15;
    auto px = [&](double v) { return L + static_cast<int>(std::lround((v - lo) / (hi - lo) * (R - L))); };

    // The pdf every 2 px. The height scale ignores the first 2 % of χ² and F,
    // where the density can grow without bound (df ≤ 2): it is clipped there.
    constexpr int MAX_SAMPLES = 200;
    double ys[MAX_SAMPLES];
    const int samples = std::min(MAX_SAMPLES, (R - L) / 2 + 1);
    const double from = symmetric ? lo : st::distQuantile(d, 0.02, a, b);
    double ymax = 0;
    for (int i = 0; i < samples; ++i) {
        double v = lo + (hi - lo) * (2.0 * i) / (R - L);
        if (!symmetric && i == 0) v = (hi - lo) * 0.5 / (R - L);
        const double y = st::distPdf(d, v, a, b);
        ys[i] = std::isfinite(y) ? y : 0.0;
        if (v >= from) ymax = std::max(ymax, ys[i]);
    }
    if (!(ymax > 0)) ymax = 1;
    auto py = [&](double p) { return base - static_cast<int>(std::lround(std::min(1.0, p / ymax) * (base - top))); };

    // The p-value: v ≤ cutLo or v ≥ cutHi. Two-sided χ² and F: the statistic's
    // tail and the opposite tail of the same probability.
    double cutLo = -INFINITY, cutHi = INFINITY;
    switch (testRightTailOnly() ? st::Tail::GREATER : _testTail) {
        case st::Tail::GREATER: cutHi = x; break;
        case st::Tail::LESS: cutLo = x; break;
        case st::Tail::TWO:
            if (symmetric) { cutHi = std::fabs(x); cutLo = -std::fabs(x); }
            else {
                const double pl = st::distCdf(d, x, a, b);
                if (pl <= 0.5) { cutLo = x; cutHi = st::distQuantile(d, 1.0 - pl, a, b); }
                else { cutHi = x; cutLo = st::distQuantile(d, 1.0 - pl, a, b); }
            }
            break;
    }
    for (int i = 0; i < samples; ++i) {
        const double v = lo + (hi - lo) * (2.0 * i) / (R - L);
        if (!(v <= cutLo || v >= cutHi)) continue;
        const int cx = L + 2 * i, cy = py(ys[i]);
        if (cy < base) drawBox(layer, cx, cy, std::min(cx + 1, R), base - 1, SHADE, 0);
    }
    // Axis and ticks.
    drawHLine(layer, L - 4, R + 4, base, AXIS_INK);
    const st::Axis ax = st::niceAxis(lo, hi, symmetric ? 7 : 5);
    const lv_font_t* small = prose(10);
    const int smallLh = lv_font_get_line_height(small);
    if (ax.step > 0) {
        for (double v = ax.lo; v <= hi + ax.step * 1e-6; v += ax.step) {
            if (v < lo - ax.step * 1e-6) continue;
            const int tx = px(v);
            drawVLine(layer, tx, base + 1, base + 3, AXIS_INK);
            const std::string t = fmt(std::fabs(v) < ax.step * 1e-9 ? 0.0 : v, 4);
            drawText(layer, t.c_str(), small, MUTED, LV_TEXT_ALIGN_CENTER, tx - 20, base + 3, tx + 20, base + 3 + smallLh);
        }
    }
    // Critical values, dashed.
    bool dashed = false;
    for (double c : {r.critLo, r.critHi}) {
        if (!std::isfinite(c) || c < lo || c > hi) continue;
        dashed = true;
        const int cx = px(c);
        for (int yy = top; yy < base; yy += 5) drawVLine(layer, cx, yy, std::min(yy + 2, base - 1), MUTED);
    }
    // The curve.
    for (int i = 1; i < samples; ++i) drawLine(layer, L + 2 * (i - 1), py(ys[i - 1]), L + 2 * i, py(ys[i]), CURVE_INK, 2);
    // The statistic: a solid line; past the edge, an arrow at the edge.
    std::string label;
    int mx = -1;
    if (std::isfinite(x)) {
        const bool left = x < lo, right = x > hi;
        mx = px(std::max(lo, std::min(hi, x)));
        drawBox(layer, mx, top - 2, std::min(mx + 1, R + 4), base - 1, ACCENT, 0);
        label = std::string(left ? "\xE2\x97\x82 " : "") + STAT_SYMBOLS[static_cast<int>(_test)] + " = " + fmt(x, 4) +
                (right ? " \xE2\x96\xB8" : "");
        const int w = textWidth(label.c_str(), small);
        const int lx = std::max(X + 4, std::min(mx - w / 2, X + W - 14 - w));
        drawText(layer, label.c_str(), small, ACCENT_DARK, LV_TEXT_ALIGN_LEFT, lx, labelY, lx + w, labelY + smallLh);
    }
    // Legend on the side away from the statistic: shaded p, dashed α.
    const bool legendLeft = mx < 0 || mx > (L + R) / 2;
    const std::string alpha = "\xCE\xB1 = " + fmt(_testNum[TF_ALPHA], 4);
    const int pw = textWidth("p", small), aw = textWidth(alpha.c_str(), small);
    const int legendW = 10 + 3 + pw + (dashed ? 10 + 6 + aw : 0);
    int lx = legendLeft ? X + 6 : X + 306 - legendW;   // clear of the scroll bar
    drawBox(layer, lx, labelY + 3, lx + 9, labelY + smallLh - 3, SHADE, 1);
    lx += 13;
    drawText(layer, "p", small, MUTED, LV_TEXT_ALIGN_LEFT, lx, labelY, lx + pw, labelY + smallLh);
    lx += pw + 10;
    if (dashed) {
        for (int yy = labelY + 1; yy < labelY + smallLh - 1; yy += 5) drawVLine(layer, lx + 2, yy, yy + 2, MUTED);
        lx += 6;
        drawText(layer, alpha.c_str(), small, MUTED, LV_TEXT_ALIGN_LEFT, lx, labelY, lx + aw, labelY + smallLh);
    }
}

void StatisticsApp::drawTestList(lv_layer_t* layer, int X, int Y) {
    const lv_font_t* item = prose(14);
    const lv_font_t* desc = prose(12);
    const int itemLh = lv_font_get_line_height(item), descLh = lv_font_get_line_height(desc);
    drawText(layer, tt(T_LIST_TITLE), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 4, X + 300, Y + 17);
    for (int i = 0; i < PICK_VISIBLE; ++i) {
        const int row = _testPickTop + i;
        if (row >= NUM_PICK_ROWS) break;
        const int y = Y + ITEM_Y0 + i * PICK_PITCH;
        const PickRow& pr = PICK_ROWS[row];
        if (pr.heading >= 0) {
            const lv_font_t* f = prose(10);
            const char* t = tt(static_cast<TStr>(pr.heading));
            const int w = textWidth(t, f);
            drawText(layer, t, f, ACCENT, LV_TEXT_ALIGN_LEFT, X + 10, y + 6, X + 14 + w, y + PICK_PITCH);
            drawHLine(layer, X + 16 + w, X + 306, y + 12, GRID);
            continue;
        }
        const bool focus = pr.test == _testPick;
        if (focus) drawBox(layer, X + 4, y, X + 309, y + ITEM_H - 1, FOCUS_FILL, 4, 2, ACCENT);
        const int ty = y + (ITEM_H - itemLh) / 2;
        const char* name = tt(static_cast<TStr>(T_NAME_Z1 + pr.test));
        drawText(layer, name, item, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 12, ty, X + 175, ty + itemLh);
        const int sy = y + (ITEM_H - descLh) / 2;
        drawText(layer, tt(static_cast<TStr>(T_DESC_Z1 + pr.test)), desc, MUTED, LV_TEXT_ALIGN_RIGHT, X + 140, sy, X + 302,
                 sy + descLh);
    }
    if (NUM_PICK_ROWS > PICK_VISIBLE) {
        const int track = PICK_VISIBLE * PICK_PITCH - 2;
        const int h = std::max(10, track * PICK_VISIBLE / NUM_PICK_ROWS);
        const int ty = Y + ITEM_Y0 + (track - h) * _testPickTop / (NUM_PICK_ROWS - PICK_VISIBLE);
        drawBox(layer, X + SCROLL_X, ty, X + SCROLL_X + 2, ty + h - 1, FAINT, 1);
    }
}

void StatisticsApp::drawTestInputs(lv_layer_t* layer, int X, int Y) {
    const ListStore& s = ListStore::instance();
    const lv_font_t* item = prose(14);
    const int itemLh = lv_font_get_line_height(item);
    const std::string title = ttf(T_INPUTS_TITLE, testName(_test));
    drawText(layer, title.c_str(), prose(10), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, Y + 4, X + 300, Y + 17);
    TestField fields[MAX_TEST_FIELDS];
    const int n = testFields(fields);
    const bool two = testTwoSamples();
    const std::string s1 = two ? " 1" : "", sub1 = two ? SUB1 : "";
    const int test = static_cast<int>(_test);
    for (int i = 0; i < INPUTS_VISIBLE; ++i) {
        const int idx = _testTop + i;
        if (idx >= n) break;
        const TestField f = fields[idx];
        const int y = Y + ITEM_Y0 + i * INPUT_PITCH;
        const bool focus = idx == _testFocus;
        const bool typing = focus && _fieldTyping;
        if (focus) drawBox(layer, X + 4, y, X + 309, y + ITEM_H - 1, typing ? TYPING_FILL : FOCUS_FILL, 4, 2, ACCENT);
        const int ty = y + (ITEM_H - itemLh) / 2;
        std::string label, value;
        switch (f) {
            case TF_SOURCE: label = tt(T_F_DATA); value = ARROWS(tt(_testSummary ? T_SUMMARY : T_LISTS)); break;
            case TF_LIST1: label = ttf(T_F_SAMPLE, s1); value = ARROWS(s.name(_testList[0])); break;
            case TF_LIST2: label = ttf(T_F_SAMPLE, " 2"); value = ARROWS(s.name(_testList[1])); break;
            case TF_FREQ1: case TF_FREQ2: {
                const int k = f == TF_FREQ1 ? 0 : 1;
                label = ttf(T_F_FREQ, k ? std::string(" 2") : s1);
                value = ARROWS(_testFreq[k] < 0 ? std::string(tt(T_NONE)) : std::string(s.name(_testFreq[k])));
                break;
            }
            case TF_MEAN1: label = ttf(T_F_MEAN, s1); break;
            case TF_MEAN2: label = ttf(T_F_MEAN, " 2"); break;
            case TF_SD1: label = ttf(T_F_SD, "s" + sub1); break;
            case TF_SD2: label = ttf(T_F_SD, "s" SUB2); break;
            case TF_N1: case TF_TRIALS1: label = ttf(T_F_N, "n" + sub1); break;
            case TF_N2: case TF_TRIALS2: label = ttf(T_F_N, "n" SUB2); break;
            case TF_SIGMA1: label = ttf(T_F_SIGMA, "\xCF\x83" + sub1); break;
            case TF_SIGMA2: label = ttf(T_F_SIGMA, "\xCF\x83" SUB2); break;
            case TF_X1: label = ttf(T_F_X, "x" + sub1); break;
            case TF_X2: label = ttf(T_F_X, "x" SUB2); break;
            case TF_MU0:
                if (_test == TestKind::SIGN || _test == TestKind::WILCOXON)
                    label = ttf(T_F_H0, tt(_npPaired ? T_MEDIAN_D_SYM : T_MEDIAN_SYM));
                else
                    label = ttf(T_F_H0, _test == TestKind::PAIRED ? "\xCE\xBC" "d" : "\xCE\xBC");
                break;
            case TF_NP_PAIRED: label = tt(T_F_DATA); value = ARROWS(tt(_npPaired ? T_PAIRED_LISTS : T_ONE_LIST)); break;
            case TF_PW_SOLVE:
                label = tt(T_F_SOLVE);
                value = ARROWS(tt(_pwSolve == 0 ? T_SOLVE_POWER : _pwSolve == 1 ? T_SOLVE_N : T_SOLVE_EFFECT));
                break;
            case TF_PW_DELTA: label = tt(T_F_DELTA); break;
            case TF_PW_SD: label = tt(T_F_PW_SD); break;
            case TF_PW_N:
                label = tt(_test == TestKind::PW_T2 || _test == TestKind::PW_PROP2 ? T_F_PW_N_EACH : T_F_PW_N);
                break;
            case TF_PW_POWER: label = tt(T_F_PW_POWER); break;
            case TF_PW_PA: label = tt(_test == TestKind::PW_PROP1 ? T_F_PW_P0 : T_F_PW_P1); break;
            case TF_PW_PB: label = tt(_test == TestKind::PW_PROP1 ? T_F_PW_P : T_F_PW_P2); break;
            case TF_RS_STAT: {
                static const TStr stats[] = {T_STAT_MEAN, T_STAT_MEDIAN, T_STAT_SD};
                label = tt(T_F_STAT);
                value = ARROWS(tt(stats[_rsStat % 3]));
                break;
            }
            case TF_RS_B: label = tt(T_F_RESAMPLES); break;
            case TF_RS_SEED: label = tt(T_F_SEED); break;
            case TF_P0: label = ttf(T_F_H0, "p"); break;
            case TF_SIGMA0: label = ttf(T_F_H0, "\xCF\x83"); break;
            case TF_POOLED: label = tt(T_F_VARIANCES); value = ARROWS(tt(_testPooled ? T_EQUAL : T_UNEQUAL)); break;
            case TF_TAIL: {
                const double h0 = _test == TestKind::PROP1    ? _testNum[TF_P0]
                                : _test == TestKind::VAR1     ? _testNum[TF_SIGMA0]
                                : _test == TestKind::FISHER   ? 1.0
                                                              : _testNum[TF_MU0];
                label = tt(T_F_H1);
                if (_test == TestKind::SIGN || _test == TestKind::WILCOXON)
                    value = ARROWS(hypothesis(test, static_cast<int>(_testTail), h0, true,
                                              tt(_npPaired ? T_MEDIAN_D_SYM : T_MEDIAN_SYM)));
                else if (_test == TestKind::MWU || _test == TestKind::PERM)
                    value = ARROWS(hypothesis(test, static_cast<int>(_testTail), h0, true, nullptr, s.name(_testList[0]),
                                              s.name(_testList[1])));
                else
                    value = ARROWS(hypothesis(test, static_cast<int>(_testTail), h0, true));
                break;
            }
            case TF_ALPHA: label = tt(T_F_ALPHA); break;
            case TF_OBS: label = tt(T_F_OBS); value = ARROWS(s.name(_gofObs)); break;
            case TF_EXPECTED:
                label = tt(T_F_EXPECTED);
                value = ARROWS(_gofExp < 0 ? std::string(tt(T_EQUAL_COUNTS)) : std::string(s.name(_gofExp)));
                break;
            case TF_CATS:
                label = tt(T_F_NAMES);
                value = ARROWS(_gofCats < 0 ? std::string(tt(T_NONE)) : std::string(s.name(_gofCats)));
                break;
            case TF_TABLE:
                label = tt(T_F_TABLE);
                value = ARROWS(tt(_tableSource == 0 ? T_TEXT_LISTS : _tableSource == 1 ? T_COUNT_LISTS : T_TYPED));
                break;
            case TF_ROWVAR: label = tt(T_F_ROWS); value = ARROWS(s.name(_rowVar)); break;
            case TF_COLVAR: label = tt(T_F_COLS); value = ARROWS(s.name(_colVar)); break;
            case TF_TFREQ:
                label = ttf(T_F_FREQ, "");
                value = ARROWS(_tableFreq < 0 ? std::string(tt(T_NONE)) : std::string(s.name(_tableFreq)));
                break;
            case TF_FROM:
                label = tt(testCounts() ? T_F_FIRST_COL : T_F_FIRST_LIST);
                value = ARROWS(s.name(_tableFrom));
                break;
            case TF_TO:
                label = tt(testCounts() ? T_F_LAST_COL : T_F_LAST_LIST);
                value = ARROWS(s.name(_tableTo));
                break;
            case TF_ANOVA_SRC:
                label = tt(T_F_GROUPS_FROM);
                value = ARROWS(tt(_anovaSource == 0 ? T_VALUES_LABELS : T_LIST_PER_GROUP));
                break;
            case TF_RESP: label = tt(T_F_VALUES); value = ARROWS(s.name(_anovaValues)); break;
            case TF_FACTOR_A:
                label = tt(_test == TestKind::ANOVA2 ? T_F_FACTOR_A : T_F_GROUPS);   // one-way, Kruskal–Wallis
                value = ARROWS(s.name(_factorA));
                break;
            case TF_FACTOR_B: label = tt(T_F_FACTOR_B); value = ARROWS(s.name(_factorB)); break;
            case TF_POSTHOC:
                label = tt(T_F_COMPARE);
                value = ARROWS(tt(_postHoc == 1 ? T_TUKEY : _postHoc == 2 ? T_BONFERRONI : T_NONE));
                break;
            case TF_CA: case TF_CB: case TF_CC: case TF_CD: {
                const int k = f - TF_CA;
                label = ttf2(T_CELL_RC, k / 2 + 1, k % 2 + 1);
                break;
            }
            default: break;
        }
        if (testNumberField(f)) {
            const double v = _testNum[f];
            value = typing ? entryText(_buf, _len) : std::isnan(v) ? std::string("\xE2\x80\x94") : fmt(v, 10);
        }
        drawText(layer, label.c_str(), item, focus ? ACCENT_DARK : TEXT, LV_TEXT_ALIGN_LEFT, X + 12, ty, X + 200,
                 ty + itemLh);
        const int right = typing ? X + 294 : X + 304;
        drawText(layer, value.c_str(), item, TEXT, LV_TEXT_ALIGN_RIGHT, X + 110, ty, right, ty + itemLh);
        if (typing) drawBox(layer, X + 297, ty + itemLh - 3, X + 303, ty + itemLh - 2, ACCENT, 0);
    }
    // A short explanation when it fits under the rows.
    const int shown = std::min(n - _testTop, INPUTS_VISIBLE);
    const int ey = Y + ITEM_Y0 + shown * INPUT_PITCH + 8;
    std::string explain;
    const bool npMedian = _test == TestKind::SIGN || _test == TestKind::WILCOXON;
    if (_test == TestKind::PAIRED || (npMedian && _npPaired))
        explain = ttf(T_EXPLAIN_PAIRED, s.name(_testList[0]), s.name(_testList[1]));
    else if (npMedian) explain = tt(T_EXPLAIN_NP_ONE);
    else if (_test == TestKind::MWU) explain = tt(T_EXPLAIN_MWU);
    else if (_test == TestKind::KRUSKAL)
        explain = tt(_anovaSource == 0 ? T_EXPLAIN_ANOVA_VALUES : T_EXPLAIN_ANOVA_LISTS);
    else if (_test == TestKind::PW_T1) explain = tt(T_EXPLAIN_PW_T1);
    else if (_test == TestKind::PW_T2) explain = tt(T_EXPLAIN_PW_T2);
    else if (_test == TestKind::PW_PROP1) explain = tt(T_PW_METHOD_Z);
    else if (_test == TestKind::PW_PROP2) explain = tt(T_EXPLAIN_PW_PROP2);
    else if (_test == TestKind::BOOT) explain = tt(T_EXPLAIN_BOOT);
    else if (_test == TestKind::PERM) explain = tt(T_EXPLAIN_PERM);
    else if (_test == TestKind::PROP1 || _test == TestKind::PROP2) explain = tt(T_EXPLAIN_PROP);
    else if (_test == TestKind::GOF)
        explain = tt(s.kind(_gofObs) == ListKind::Categorical ? T_EXPLAIN_GOF_TEXT : T_EXPLAIN_GOF);
    else if (testCounts())
        explain = tt(_tableSource == 0 ? T_EXPLAIN_TEXT : _tableSource == 1 ? T_EXPLAIN_COUNTS : T_EXPLAIN_TYPED);
    else if (_test == TestKind::ANOVA1)
        explain = tt(_anovaSource == 0 ? T_EXPLAIN_ANOVA_VALUES : T_EXPLAIN_ANOVA_LISTS);
    else if (_test == TestKind::ANOVA2)
        explain = tt(T_EXPLAIN_ANOVA2);
    if (!explain.empty() && ey + 2 * lv_font_get_line_height(prose(12)) <= Y + CONTENT_H)
        drawText(layer, explain.c_str(), prose(12), MUTED, LV_TEXT_ALIGN_LEFT, X + 10, ey, X + 310, Y + CONTENT_H - 2);
    if (n > INPUTS_VISIBLE) {
        const int track = INPUTS_VISIBLE * INPUT_PITCH - 2;
        const int h = std::max(10, track * INPUTS_VISIBLE / n);
        const int ty = Y + ITEM_Y0 + (track - h) * _testTop / (n - INPUTS_VISIBLE);
        drawBox(layer, X + SCROLL_X, ty, X + SCROLL_X + 2, ty + h - 1, FAINT, 1);
    }
}

// ════════════════════════════════════════════════════════════════════════════
// Keys
// ════════════════════════════════════════════════════════════════════════════

const char* StatisticsApp::testsHint() const {
    if (_overlayKind == Overlay::TEST_LIST) return tt(T_HINT_LIST);
    if (_overlayKind == Overlay::TEST_INPUTS) {
        TestField fields[MAX_TEST_FIELDS];
        const int n = testFields(fields);
        const TestField f = fields[std::min(_testFocus, n - 1)];
        return tt(testNumberField(f) ? T_HINT_INPUTS_NUMBER : T_HINT_INPUTS);
    }
    return tt(testRightTailOnly() ? T_HINT_TESTS_COUNTS : T_HINT_TESTS);
}

void StatisticsApp::keyTests(const KeyEvent& ev) {
    switch (ev.code) {
        case KeyCode::UP:
            if (_resultsTop > 0) --_resultsTop;
            else if (ev.action == KeyAction::PRESS) { _tabsFocused = true; invalidateAll(); refreshFooter(); return; }
            break;
        case KeyCode::DOWN: {
            Line lines[MAX_LINES];
            const int count = buildTestLines(lines, MAX_LINES);
            if (_resultsTop < resultsMaxTop(count, testCurve())) ++_resultsTop;
            break;
        }
        case KeyCode::LEFT: case KeyCode::RIGHT:
            if (ev.action != KeyAction::PRESS) return;
            if (testRightTailOnly()) return;   // χ² and ANOVA: right tail only
            changeTestField(TF_TAIL, ev.code == KeyCode::RIGHT ? 1 : -1);
            break;
        case KeyCode::ENTER: case KeyCode::EXE:
            if (ev.action == KeyAction::PRESS) openTestList();
            return;
        default: return;
    }
    if (_tests) lv_obj_invalidate(_tests);
    refreshFooter();
}

void StatisticsApp::openTestList() {
    _testPick = static_cast<int>(_test);
    _testPickTop = pickTopFor(pickRowOf(_testPick), NUM_PICK_ROWS);
    openOverlay(Overlay::TEST_LIST);
}

void StatisticsApp::openTestInputs() {
    ensureTests();
    _testFocus = 0;
    _testTop = 0;
    _fieldTyping = false;
    openOverlay(Overlay::TEST_INPUTS);
}

void StatisticsApp::keyTestList(const KeyEvent& ev) {
    const bool press = ev.action == KeyAction::PRESS;
    if (ev.code == KeyCode::UP || ev.code == KeyCode::DOWN) {
        _testPick = (_testPick + (ev.code == KeyCode::DOWN ? 1 : NUM_TESTS - 1)) % NUM_TESTS;
        _testPickTop = pickTopFor(pickRowOf(_testPick), _testPickTop);
    } else if (isExe(ev) && press) {
        if (_testPick != static_cast<int>(_test)) {
            _test = static_cast<TestKind>(_testPick);
            _testDirty = true;
            _resultsTop = 0;
        }
        // Straight on to the inputs of the chosen test.
        _testFocus = 0;
        _testTop = 0;
        _fieldTyping = false;
        _overlayKind = Overlay::TEST_INPUTS;
    } else if (ev.code == KeyCode::TOOLBOX && press) {
        closeOverlay();
        return;
    } else {
        return;
    }
    if (_overlay) lv_obj_invalidate(_overlay);
    refreshFooter();
}

void StatisticsApp::changeTestField(TestField f, int dir) {
    const ListStore& s = ListStore::instance();
    const int n = ListStore::kMaxLists;
    auto numeric = [&](int l) { return s.kind(l) == ListKind::Numeric; };
    auto text = [&](int l) { return s.kind(l) == ListKind::Categorical; };
    // The next list after `cur` (none = −1 when allowed) that `ok` accepts.
    auto next = [&](int cur, bool allowNone, auto ok) {
        int pos = cur + 1;   // none, L1 … L20 as 0 … 20
        for (int k = 0; k <= n; ++k) {
            pos = (pos + dir + n + 1) % (n + 1);
            if (pos == 0 ? allowNone : ok(pos - 1)) return pos - 1;
        }
        return cur;
    };
    switch (f) {
        case TF_SOURCE: _testSummary = !_testSummary; break;
        case TF_LIST1: case TF_LIST2: {
            const int k = f == TF_LIST1 ? 0 : 1;
            _testList[k] = next(_testList[k], false, numeric);
            if (_testFreq[k] == _testList[k]) _testFreq[k] = -1;
            break;
        }
        case TF_FREQ1: case TF_FREQ2: {
            const int k = f == TF_FREQ1 ? 0 : 1;
            _testFreq[k] = next(_testFreq[k], true, [&](int l) { return l != _testList[k] && numeric(l); });
            break;
        }
        case TF_POOLED: _testPooled = !_testPooled; break;
        case TF_NP_PAIRED: _npPaired = !_npPaired; break;
        case TF_PW_SOLVE: _pwSolve = static_cast<uint8_t>((_pwSolve + dir + 3) % 3); break;
        case TF_RS_STAT: _rsStat = static_cast<uint8_t>((_rsStat + dir + 3) % 3); break;
        case TF_OBS: _gofObs = next(_gofObs, false, [&](int) { return true; }); break;
        case TF_EXPECTED: _gofExp = next(_gofExp, true, [&](int l) { return l != _gofObs && numeric(l); }); break;
        case TF_CATS: _gofCats = next(_gofCats, true, text); break;
        case TF_TABLE: _tableSource = static_cast<uint8_t>((_tableSource + dir + 3) % 3); break;
        case TF_ROWVAR: _rowVar = next(_rowVar, false, text); break;
        case TF_COLVAR: _colVar = next(_colVar, false, text); break;
        case TF_TFREQ: _tableFreq = next(_tableFreq, true, numeric); break;
        case TF_FROM: _tableFrom = next(_tableFrom, false, numeric); break;
        case TF_TO: _tableTo = next(_tableTo, false, numeric); break;
        case TF_ANOVA_SRC: _anovaSource = static_cast<uint8_t>(1 - _anovaSource); break;
        case TF_RESP: _anovaValues = next(_anovaValues, false, numeric); break;
        case TF_FACTOR_A: _factorA = next(_factorA, false, text); break;
        case TF_FACTOR_B: _factorB = next(_factorB, false, text); break;
        case TF_POSTHOC: {   // Tukey, Bonferroni, none
            static const uint8_t ORDER[3] = {1, 2, 0};
            int i = _postHoc == 1 ? 0 : _postHoc == 2 ? 1 : 2;
            i = (i + dir + 3) % 3;
            _postHoc = ORDER[i];
            break;
        }
        case TF_TAIL: _testTail = static_cast<st::Tail>((static_cast<int>(_testTail) + dir + 3) % 3); break;
        default: return;
    }
    _testDirty = true;
}

void StatisticsApp::commitTestField() {
    if (!_fieldTyping) return;
    _fieldTyping = false;
    TestField fields[MAX_TEST_FIELDS];
    const int n = testFields(fields);
    const TestField f = fields[std::min(_testFocus, n - 1)];
    double v = 0.0;
    bool empty = false;
    if (!parseEntry(_buf, v, empty)) return;   // unparsable: the old value stays
    _testNum[f] = empty ? NAN : v;
    _testDirty = true;
}

void StatisticsApp::keyTestInputs(const KeyEvent& ev) {
    const bool press = ev.action == KeyAction::PRESS;
    TestField fields[MAX_TEST_FIELDS];
    int n = testFields(fields);
    _testFocus = std::min(_testFocus, n - 1);
    const TestField f = fields[_testFocus];
    const bool number = testNumberField(f);
    const bool entryKey = keyCodeDigitValue(ev.code) >= 0 || ev.code == KeyCode::DOT || ev.code == KeyCode::EXP ||
                          ev.code == KeyCode::NEGATE || ev.code == KeyCode::SUB;
    if (number && (entryKey || ev.code == KeyCode::DEL)) {
        if (!_fieldTyping) {
            if (ev.code == KeyCode::EXP && press) return;
            _fieldTyping = true;
            _len = 0;
            _buf[0] = '\0';
            const double v = _testNum[f];
            if (ev.code == KeyCode::DEL && !std::isnan(v)) {   // edit the value
                std::snprintf(_buf, sizeof(_buf), "%.12g", v);
                _len = static_cast<int>(std::strlen(_buf));
            }
        }
        editBuffer(ev);
    } else if (ev.code == KeyCode::AC && number && press) {
        if (_fieldTyping) { _len = 0; _buf[0] = '\0'; }
        else { _testNum[f] = testDefault(f); _testDirty = true; }
    } else if (ev.code == KeyCode::UP || ev.code == KeyCode::DOWN) {
        commitTestField();
        _testFocus = (_testFocus + (ev.code == KeyCode::DOWN ? 1 : n - 1)) % n;
    } else if (ev.code == KeyCode::LEFT || ev.code == KeyCode::RIGHT) {
        if (!press || _fieldTyping) return;
        changeTestField(f, ev.code == KeyCode::RIGHT ? 1 : -1);
        n = testFields(fields);   // Data: lists ↔ summary changes the rows
        _testFocus = std::min(_testFocus, n - 1);
    } else if (isExe(ev) && press && _fieldTyping) {
        commitTestField();
    } else if ((isExe(ev) || ev.code == KeyCode::TOOLBOX) && press) {
        commitTestField();
        closeOverlay();
        return;
    } else {
        return;
    }
    if (_testFocus < _testTop) _testTop = _testFocus;
    if (_testFocus >= _testTop + INPUTS_VISIBLE) _testTop = _testFocus - INPUTS_VISIBLE + 1;
    _testTop = std::max(0, std::min(_testTop, std::max(0, n - INPUTS_VISIBLE)));
    if (_overlay) lv_obj_invalidate(_overlay);
    refreshFooter();
}

// ════════════════════════════════════════════════════════════════════════════
// Emulator assertions (read-only)
// ════════════════════════════════════════════════════════════════════════════

bool StatisticsApp::testsDebugCheck(const std::string& query, std::string& detail, bool& result) {
    std::istringstream in(query);
    std::string what;
    in >> what;
    char buf[64];
    if (what == "test") {   // test z1|t1|z2|t2|paired|prop1|prop2|var1|var2|gof|indep|homog|fisher
        std::string want; in >> want;
        detail = TEST_KEYS[static_cast<int>(_test)];
        result = want == detail;
        return true;
    }
    if (what == "test-pick") {   // the focused row of the test list
        std::string want; in >> want;
        detail = TEST_KEYS[_testPick];
        result = want == detail;
        return true;
    }
    if (what == "test-field") {   // test-field KEY: the focused input row
        std::string want; in >> want;
        TestField fields[MAX_TEST_FIELDS];
        const int n = testFields(fields);
        detail = FIELD_KEYS[fields[std::min(_testFocus, n - 1)]];
        result = want == detail;
        return true;
    }
    if (what == "test-fields") {   // test-fields N: how many input rows
        int want = -1; in >> want;
        TestField fields[MAX_TEST_FIELDS];
        const int n = testFields(fields);
        detail = std::to_string(n);
        result = want == n;
        return true;
    }
    if (what == "tail") {   // tail two|less|greater
        std::string want; in >> want;
        static const char* const tails[] = {"two", "less", "greater"};
        detail = tails[static_cast<int>(_testTail)];
        result = want == detail;
        return true;
    }
    if (what == "test-error") {   // test-error none|text|few|bad-frequency|need-numbers|…
        ensureTests();
        std::string want; in >> want;
        detail = ERROR_KEYS[_testError];
        result = want == detail;
        return true;
    }
    if (what == "results-top") {
        int want = -1; in >> want;
        detail = std::to_string(_resultsTop);
        result = want == _resultsTop;
        return true;
    }
    if (what == "result") {   // result KEY VALUE|nan|inf|-inf (relative 1e-9)
        std::string name, want; in >> name >> want;
        Line lines[MAX_LINES];
        const int count = buildTestLines(lines, MAX_LINES);
        for (int i = 0; i < count; ++i) {
            if (name != lines[i].key) continue;
            const double v = lines[i].number;
            std::snprintf(buf, sizeof(buf), "%.12g", v);
            detail = buf;
            if (want == "nan") result = std::isnan(v);
            else if (want == "inf") result = std::isinf(v) && v > 0;
            else if (want == "-inf") result = std::isinf(v) && v < 0;
            else {
                char* end = nullptr;
                const double w = std::strtod(want.c_str(), &end);
                result = end && *end == '\0' && std::fabs(v - w) <= 1e-9 * std::max(1.0, std::fabs(w));
            }
            return true;
        }
        detail = "no such line";
        result = false;
        return true;
    }
    if (what == "no-result") {   // no-result KEY: the line is not shown
        std::string name; in >> name;
        Line lines[MAX_LINES];
        const int count = buildTestLines(lines, MAX_LINES);
        result = true;
        detail = "absent";
        for (int i = 0; i < count; ++i)
            if (name == lines[i].key) { result = false; detail = "shown"; }
        return true;
    }
    if (what == "test-cells") {   // test-cells N: cells in the table (categories for χ² fit)
        ensureTests();
        int want = -1; in >> want;
        const int cells = _testError == E_NONE ? static_cast<int>(_cellObs.size()) : 0;
        detail = std::to_string(cells) + " (" + std::to_string(_tableRows) + "x" + std::to_string(_tableCols) + ")";
        result = want == cells;
        return true;
    }
    if (what == "test-cell") {   // test-cell K o|e|c VALUE: cell K (1-based, row-major), relative 1e-9
        ensureTests();
        int k = 0; std::string which, want; in >> k >> which >> want;
        const PsVec<double>& v = which == "o" ? _cellObs : which == "e" ? _cellExp : _cellContrib;
        if (_testError != E_NONE || k < 1 || k > static_cast<int>(v.size())) { detail = "no such cell"; result = false; return true; }
        const double x = v[k - 1];
        std::snprintf(buf, sizeof(buf), "%.12g", x);
        detail = buf + std::string(" ") + cellLabel(k - 1);
        char* end = nullptr;
        const double w = std::strtod(want.c_str(), &end);
        result = end && *end == '\0' && std::fabs(x - w) <= 1e-9 * std::max(1.0, std::fabs(w));
        return true;
    }
    if (what == "test-cell-label") {   // test-cell-label K TEXT ('_' for a space)
        ensureTests();
        int k = 0; in >> k;
        std::string want; std::getline(in, want);
        while (!want.empty() && want[0] == ' ') want.erase(0, 1);
        std::replace(want.begin(), want.end(), '_', ' ');
        if (_testError != E_NONE || k < 1 || k > static_cast<int>(_cellObs.size())) { detail = "no such cell"; result = false; return true; }
        detail = cellLabel(k - 1);
        result = detail == want;
        return true;
    }
    if (what == "anova-row") {   // anova-row groups|a|b|ab|error|total ss|df|ms|f|p VALUE|nan
        ensureTests();
        std::string row, col, want; in >> row >> col >> want;
        int i = -1;
        if (_testError == E_NONE && testAnova()) {
            if (row == "total") i = _anovaLines - 1;
            else if (row == "error") i = _anovaLines - 2;
            else if (row == "groups" || row == "a") i = 0;
            else if (row == "b" && _test == TestKind::ANOVA2) i = 1;
            else if (row == "ab" && _anovaInteraction) i = 2;
        }
        if (i < 0) { detail = "no such line"; result = false; return true; }
        const st::AnovaRow& r = _anovaRows[i];
        const double v = col == "ss" ? r.ss : col == "df" ? r.df : col == "ms" ? r.ms : col == "f" ? r.f : r.p;
        std::snprintf(buf, sizeof(buf), "%.12g", v);
        detail = buf;
        if (want == "nan") { result = std::isnan(v); return true; }
        char* end = nullptr;
        const double w = std::strtod(want.c_str(), &end);
        result = end && *end == '\0' && std::fabs(v - w) <= 1e-9 * std::max(1.0, std::fabs(w));
        return true;
    }
    if (what == "anova-groups" || what == "anova-pairs") {   // anova-groups N / anova-pairs N
        ensureTests();
        int want = -1; in >> want;
        const int got = _testError != E_NONE ? 0
                      : what == "anova-groups" ? static_cast<int>(_groupStats.size()) : static_cast<int>(_comparisons.size());
        detail = std::to_string(got);
        result = want == got;
        return true;
    }
    if (what == "rank-method") {   // rank-method exact|permutation|normal|chi2 (non-parametric tests)
        ensureTests();
        std::string want; in >> want;
        static const char* const methods[] = {"exact", "permutation", "normal", "chi2"};
        detail = _testError != E_NONE || !testNonParam() ? "none" : methods[static_cast<int>(_rank.method)];
        result = want == detail;
        return true;
    }
    if (what == "anova-group" || what == "anova-pair") {   // anova-group K n|mean|s|median|rank VALUE / anova-pair K diff|lo|hi|p VALUE (1-based)
        ensureTests();
        int k = 0; std::string col, want; in >> k >> col >> want;
        const int count = what == "anova-group" ? static_cast<int>(_groupStats.size()) : static_cast<int>(_comparisons.size());
        if (_testError != E_NONE || k < 1 || k > count) { detail = "no such " + what; result = false; return true; }
        double v = NAN;
        if (what == "anova-group") {
            const st::GroupStat& g = _groupStats[k - 1];
            v = col == "n" ? g.n : col == "mean" ? g.mean : col == "s" ? g.s
              : col == "median" && k <= static_cast<int>(_groupMedians.size()) ? _groupMedians[k - 1]
              : col == "rank" && k <= static_cast<int>(_meanRanks.size()) ? _meanRanks[k - 1] : NAN;
            detail = groupLabel(k - 1);
        } else {
            const st::Comparison& c = _comparisons[k - 1];
            v = col == "diff" ? c.diff : col == "lo" ? c.lo : col == "hi" ? c.hi : c.p;
            detail = groupLabel(c.i) + " - " + groupLabel(c.j);
        }
        std::snprintf(buf, sizeof(buf), " %.12g", v);
        detail += buf;
        if (want == "nan") { result = std::isnan(v); return true; }
        char* end = nullptr;
        const double w = std::strtod(want.c_str(), &end);
        result = end && *end == '\0' && std::fabs(v - w) <= 1e-9 * std::max(1.0, std::fabs(w));
        return true;
    }
    if (what == "anova-group-label") {   // anova-group-label K TEXT ('_' for a space)
        ensureTests();
        int k = 0; in >> k;
        std::string want; std::getline(in, want);
        while (!want.empty() && want[0] == ' ') want.erase(0, 1);
        std::replace(want.begin(), want.end(), '_', ' ');
        if (_testError != E_NONE || k < 1 || k > static_cast<int>(_groupStats.size())) { detail = "no such group"; result = false; return true; }
        detail = groupLabel(k - 1);
        result = detail == want;
        return true;
    }
    if (what == "test-note") {   // test-note TEXT ('_' for a space)
        std::string want; std::getline(in, want);
        while (!want.empty() && want[0] == ' ') want.erase(0, 1);
        std::replace(want.begin(), want.end(), '_', ' ');
        Line lines[MAX_LINES];
        const int count = buildTestLines(lines, MAX_LINES);
        detail.clear();
        result = false;
        for (int i = 0; i < count; ++i) {
            if (lines[i].kind != Line::NOTE && lines[i].kind != Line::WARNING) continue;
            if (lines[i].label == want) { result = true; return true; }
            detail += lines[i].label + " | ";
        }
        return true;
    }
    return false;
}
