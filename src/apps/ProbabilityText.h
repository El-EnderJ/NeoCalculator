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

// ProbabilityText.h — every text of the Probability app, English and Spanish.

#pragma once

namespace numos::probui {

enum Str : int {
    S_DISCRETE, S_CONTINUOUS,
    S_TAB_CALC, S_TAB_INVERSE, S_TAB_TABLE, S_TAB_DETAILS,
    // Footers: one line, at most 308 px in the 10 px font.
    S_F_LIST, S_F_PARAMS, S_F_PARAMS_LAST, S_F_TYPING, S_F_TABS, S_F_CALC, S_F_BOUND, S_F_BOUND_TWO, S_F_INVERSE, S_F_INVERSE_P,
    S_F_TABLE, S_F_DETAILS, S_F_MENU, S_F_FIND, S_F_SUM, S_F_METHOD, S_F_APPROX, S_F_APPROX_MORE, S_F_APPROX_BOUND, S_F_APPROX_TWO, S_F_STORE, S_F_STORE_TWO,
    // Field errors
    S_E_MISSING, S_E_UNFINISHED, S_E_UNDEFINED, S_E_WHOLE, S_E_RANGE, S_E_POSITIVE, S_E_ZERO_P, S_E_K_ABOVE, S_E_DRAW_ABOVE,
    S_E_ORDER, S_E_NARROW, S_E_LARGE,
    // Calculate
    S_PROBABILITY, S_VALUE, S_SAME_AS, S_POINT_ZERO, S_DENSITY, S_EMPTY_INTERVAL, S_UNFINISHED_BOUND,
    // Inverse
    S_STEP_LEFT, S_STEP_RIGHT, S_STEP_CLOSEST, S_STEP_CLOSER, S_CENTRAL_NOTE, S_NO_END, S_EACH_TAIL, S_OUTER_NOTE, S_OUTER_NONE,
    // Details
    S_H_CENTER, S_H_VALUES, S_MEAN, S_VARIANCE, S_SD, S_VALUES, S_Z_OF, S_UNDEFINED, S_GENERAL, S_WITH_VALUES, S_UP_TO,
    // Table
    S_DENSITY_COLUMN,
    // Menu
    S_MENU, S_PARAMS_OF, S_M_PARAMS, S_M_LIST, S_M_FIND, S_OR, S_M_APPROX, S_M_APPROX_BINOMIAL, S_M_SUM, S_M_STORE, S_M_USE, S_STORE_IN, S_STORED,
    // A missing parameter
    S_FIND_X, S_FIND_P, S_FIND_K, S_FIND_TARGET,
    S_X_BAD_P, S_X_BELOW, S_X_ABOVE, S_X_AT_MEAN, S_X_NEEDS_MEAN, S_X_NEVER_P, S_X_NEVER_1, S_X_TOO_MANY, S_X_SUCCESSES,
    S_X_TARGET, S_X_OUTSIDE, S_FIND_STEP, S_FIND_NUMERIC,
    // Approximations
    S_EXACT, S_GOOD, S_POOR, S_POISSON_GOOD, S_POISSON_POOR, S_SAMPLE_GOOD, S_SAMPLE_POOR, S_PLAIN_POINT, S_NO_NORMAL, S_NO_APPROX,
    // aX + bY
    S_SUM_INDEPENDENT, S_SUM_TIMES, S_SUM_OF_Y, S_SUM_BINOMIAL, S_SUM_POISSON, S_SUM_ONLY, S_SUM_OTHER_P, S_SUM_ZERO,
    // Events, tree and Bayes
    S_EVENTS, S_EVENTS_USE, S_TAB_TREE, S_TAB_BAYES, S_TAB_COUNT,
    S_F_EVENTS, S_F_EV_FIELD, S_F_EV_FACT, S_F_TREE, S_F_BAYES, S_F_CT_FIELD, S_F_CT_LIST, S_F_EV_TABS, S_F_ALL,
    S_EV_KNOWN, S_EV_INDEPENDENT, S_EV_EXCLUSIVE, S_EV_IS_INDEPENDENT, S_EV_NOT_INDEPENDENT, S_EV_IS_EXCLUSIVE,
    S_E_FACT_RANGE, S_E_CONDITION, S_E_NOT_EXCLUSIVE, S_E_BRANCHES, S_E_DATA,
    S_EV_BRANCH, S_EV_THEN, S_EV_JOINT, S_EV_TOTAL, S_EV_BRANCHES, S_EV_IF_B, S_EV_IF_NOT_B, S_EV_BEFORE, S_EV_AFTER,
    S_M_ALL, S_M_BRANCHES, S_EV_ONE, S_EV_P_ONE, S_EV_INDEPENDENCE,
    // Counting: the lines in the order of CountKind, and what each one means
    S_CT_N, S_CT_K, S_CT_FEW,
    S_CT_C, S_CT_P, S_CT_CR, S_CT_PR, S_CT_F,
    S_CT_C_NOTE, S_CT_P_NOTE, S_CT_CR_NOTE, S_CT_PR_NOTE, S_CT_F_NOTE,
    // Multinomial
    S_MULTI, S_MULTI_USE, S_MU_OUTCOME, S_MU_EXPECTED, S_MU_ORDERS, S_MU_ONE_ORDER, S_MU_MORE, S_MU_FEWER, S_F_MULTI, S_E_OUTCOMES, S_E_TRIALS,
    // Data and random samples
    S_M_DATA, S_M_SAMPLE, S_F_DATA, S_F_DATA_NONE, S_F_SAMPLE, S_F_SAMPLE_LIST, S_F_SAMPLE_GO, S_DATA_NONE, S_DATA_OUTSIDE, S_ONE_VALUE, S_MANY_VALUES,
    S_SAMPLE_TITLE, S_SAMPLE_SIZE, S_SAMPLE_LIST, S_SAMPLE_SEED, S_SAMPLE_EMPTY, S_SAMPLE_SAME, S_SAMPLE_FILL, S_SAMPLE_REPLACE, S_SAMPLE_LOST,
    S_COUNT
};

const char* tr(Str s);
const char* lawName(int kind);
const char* paramMeaning(int kind, int index);
const char* lawConvention(int kind);      // what X counts and what the parameters mean

// Not translated.
extern const char* const PARAM_SYMBOL[15][3];
extern const char* const LAW_NOTATION[15];   // B(n, p)
extern const char* const LAW_PREFIX[15];     // B

}  // namespace numos::probui
