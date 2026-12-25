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

// GiacEngine.cpp — GIAC-A01 production seam implementation.
// Owns THE giac::context (see GiacEngine.h contract). Compiled for firmware,
// emulator_pc and the host harness; everything Giac-typed stays in this TU.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <new>
#include <stdexcept>
#include <sstream>
#include <iostream>
#include <chrono>
#include <array>
#if defined(ARDUINO) && !defined(NATIVE_SIM)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

#include "config.h"
#include "gen.h"
#include "global.h"
#include "identificateur.h"
#include "prog.h"    // cas_setup
#include "subst.h"   // subst, _simplify
#include "derive.h"  // derive
#include "intg.h"    // _integrate: registered command semantics
#include "unary.h"   // unary_function_ptr/_eval full types (result tree walk)
#include "solve.h"   // has_num_coeff
#include "numos_periodic.h"
#include "sym2poly.h"
#include "usual.h"
#include "lin.h"
#include "series.h"
#include "rpn.h"


#include "math/giac/GiacEngine.h"
#include "math/giac/GiacEngineInternal.h"
#include "math/giac/EngineContracts.h"
#include "math/giac/GiacIntegers.h"
#include "Config.h"

#if NUMOS_PRODUCTION_DEMO_PROFILE
#include "demo/DemoLiveness.h"
#endif
#include "math/AngleModeRuntime.h"
#include "math/LongTask.h"

namespace giac {
extern const unary_function_ptr * const at_logb;
// Not exposed by this snapshot's headers; defined in the lexer TU (same
// forward declarations GiacBridge.cpp has always used).
void check_browser_functions();
void lexer_localization(int lang, const context* contextptr);
}

namespace numos {

const char* engineFallbackReasonName(EngineFallbackReason reason) {
    switch (reason) {
        case EngineFallbackReason::None: return "none";
        case EngineFallbackReason::DepthLimit: return "depth_limit";
        case EngineFallbackReason::NodeLimit: return "node_limit";
        case EngineFallbackReason::ListLimit: return "list_limit";
        case EngineFallbackReason::SetLimit: return "set_limit";
        case EngineFallbackReason::MatrixDimensions: return "matrix_dimensions";
        case EngineFallbackReason::MatrixNotRectangular: return "matrix_not_rectangular";
        case EngineFallbackReason::PiecewiseBranchLimit: return "piecewise_branch_limit";
        case EngineFallbackReason::CyclicStructure: return "cyclic_structure";
        case EngineFallbackReason::UnsupportedType: return "unsupported_type";
        case EngineFallbackReason::UnsupportedSubtype: return "unsupported_subtype";
        case EngineFallbackReason::UnsupportedFunction: return "unsupported_function";
        case EngineFallbackReason::MalformedTypedStructure: return "malformed_typed_structure";
        case EngineFallbackReason::AstConversionFailed: return "ast_conversion_failed";
        case EngineFallbackReason::RenderedSizeLimit: return "rendered_size_limit";
    }
    return "unknown";
}

// ---------------------------------------------------------------------------
// Engine state
// ---------------------------------------------------------------------------

struct GiacEngine::State {
    giac::context* ctx = nullptr;
    std::string lastInitError;
    std::vector<std::pair<std::string, std::string>> assigned;   // by assign(), for restart()
};

namespace {

StructuredResultDiagnostics g_structuredDiagnostics;

#ifdef NATIVE_SIM
GiacRuntimeDiagnostics g_runtimeDiagnostics;
#endif

const void* g_conversionPath[enginecontract::kMaxResultDepth + 1]{};
int g_conversionPathCount = 0;

struct ConversionPathGuard {
    bool pushed = false;
    explicit ConversionPathGuard(const void* identity) {
        if (identity && g_conversionPathCount <= enginecontract::kMaxResultDepth) {
            g_conversionPath[g_conversionPathCount++] = identity;
            pushed = true;
        }
    }
    ~ConversionPathGuard() {
        if (pushed) --g_conversionPathCount;
    }
};

// Mirrors the historical GiacBridge initGiac() configuration so the shared
// context behaves identically for the UART path during the transition.
void configureContext(giac::context* ctx) {
    giac::xcas_mode(0, ctx);
    giac::approx_mode(false, ctx);
    giac::complex_mode(false, ctx);
    giac::complex_variables(false, ctx);
    giac::i_sqrt_minus1(1, ctx);
    giac::withsqrt(true, ctx);
    giac::eval_level(ctx) = 1;
    giac::step_infolevel(ctx) = 0;
    giac::language(0, ctx);
    giac::check_browser_functions();
    giac::lexer_localization(0, ctx);
    giac::cas_setup(giac::makevecteur(0, 0, 0, 1, 0), ctx);
}

// RAII reentrancy gate: engine calls made while another call is on the
// stack observe entered()==false and are rejected. So are the calls that a
// calculation goes on making after the user has stopped it. Between the two, an
// allocation may leave the call with LongTask::Stopped.
struct CallGuard {
    bool& flag;
    bool ok;
    LongTask::EngineCall stoppable;
    explicit CallGuard(bool& f) : flag(f), ok(!f && !LongTask::stopping()) {
        if (ok) {
            flag = true;
#if NUMOS_PRODUCTION_DEMO_PROFILE
            numos::demo::suspendUiLoopWatchdogForGiac();
#endif
        }
    }
    ~CallGuard() {
        if (ok) {
#if NUMOS_PRODUCTION_DEMO_PROFILE
            numos::demo::resumeUiLoopWatchdogAfterGiac();
#endif
            flag = false;
        }
    }
    bool entered() const { return ok; }
};

// Every text becomes a Giac expression here.
giac::gen parseText(const std::string& text, const giac::context* ctx) {
    LongTask::Whole whole;
    return giac::gen(text, ctx);
}

// Captures cout/cerr/logptr during parse+eval so parser and engine
// messages become MathEngineResult::diagnostic instead of leaking to the
// console (the legacy bridge does the same for [STEP_OUTPUT]).
struct DiagnosticCapture {
    giac::context* ctx;
    std::ostringstream buf;
    std::streambuf* oldCout;
    std::streambuf* oldCerr;
    std::ostream* oldLog;
    explicit DiagnosticCapture(giac::context* c)
        : ctx(c),
          oldCout(std::cout.rdbuf(buf.rdbuf())),
          oldCerr(std::cerr.rdbuf(buf.rdbuf())),
          oldLog(giac::logptr(c)) {
        giac::logptr(&buf, c);
    }
    ~DiagnosticCapture() {
        giac::logptr(oldLog, ctx);
        std::cout.rdbuf(oldCout);
        std::cerr.rdbuf(oldCerr);
    }
    std::string text() const { return buf.str(); }
};

MathEngineResult rejectedReentrant() {
    MathEngineResult r;
    r.status = MathEngineStatus::Unsupported;
    r.diagnostic = LongTask::stopping() ? "stopped" : "GiacEngine is non-reentrant: nested call rejected";
    return r;
}

// ---------------------------------------------------------------------------
// GIAC-B01: gen -> EngineResultNode structural walk. Bounded (depth + node
// budget) so a pathological result degrades to Unsupported, never recurses
// away. Every giac type stays inside this TU.
// ---------------------------------------------------------------------------

constexpr int kTreeMaxDepth = enginecontract::kMaxResultDepth;
constexpr int kTreeNodeBudget = enginecontract::kMaxResultNodes;
constexpr size_t kCalculusMaxSerializedLength =
    enginecontract::kMaxSourceBytes;
constexpr int kCalculusInputNodeBudget = enginecontract::kMaxTreeNodes;
constexpr int kCalculusMaxDepth = enginecontract::kMaxTreeDepth;

void genToNode(const giac::gen& g, giac::context* ctx,
               EngineResultNode& out, int depth, int& budget);

void childrenFromFeuille(const giac::gen& f, giac::context* ctx,
                         EngineResultNode& out, int depth, int& budget) {
    if (f.type == giac::_VECT) {
        out.children.resize(f._VECTptr->size());
        for (size_t i = 0; i < f._VECTptr->size(); ++i)
            genToNode((*f._VECTptr)[i], ctx, out.children[i], depth, budget);
    } else {
        out.children.resize(1);
        genToNode(f, ctx, out.children[0], depth, budget);
    }
}

bool countStructuredTreeBounded(const EngineResultNode& node,
                                uint16_t& count) {
    if (++count > enginecontract::kMaxResultNodes) return false;
    for (const auto& child : node.children) {
        if (!countStructuredTreeBounded(child, count)) return false;
    }
    return true;
}

bool enforceStructuredTreeNodeLimit(EngineResultNode& node) {
    uint16_t boundedCount = 0;
    if (countStructuredTreeBounded(node, boundedCount)) return true;
    node = EngineResultNode{};
    node.kind = EngineNodeKind::Unsupported;
    node.fallbackReason = EngineFallbackReason::NodeLimit;
    return false;
}

void recordStructuredTreeImpl(const EngineResultNode& node, uint16_t depth,
                              uint16_t& count) {
    ++count;
    g_structuredDiagnostics.maximumDepth =
        std::max(g_structuredDiagnostics.maximumDepth, depth);
    const unsigned kind = static_cast<unsigned>(node.kind);
    if (kind <= static_cast<unsigned>(EngineNodeKind::Unsupported))
        ++g_structuredDiagnostics.convertedByKind[kind];
    if (node.kind == EngineNodeKind::Unsupported) {
        ++g_structuredDiagnostics.fallbackCount;
        const unsigned reason = static_cast<unsigned>(node.fallbackReason);
        if (reason <= static_cast<unsigned>(EngineFallbackReason::RenderedSizeLimit))
            ++g_structuredDiagnostics.fallbackByReason[reason];
    }
    for (const auto& child : node.children)
        recordStructuredTreeImpl(child, static_cast<uint16_t>(depth + 1), count);
}

void recordStructuredTree(EngineResultNode& node) {
    // WHY: parents reserve their typed arity before child conversion. If the
    // global node budget expires mid-container, collapse the partial tree so
    // even the fallback object remains inside the hard cap.
    enforceStructuredTreeNodeLimit(node);
    uint16_t count = 0;
    recordStructuredTreeImpl(node, 0, count);
    g_structuredDiagnostics.maximumNodeCount =
        std::max(g_structuredDiagnostics.maximumNodeCount, count);
}

EngineFallbackReason firstFallbackReason(const EngineResultNode& node) {
    if (node.fallbackReason != EngineFallbackReason::None)
        return node.fallbackReason;
    for (const auto& child : node.children) {
        const auto reason = firstFallbackReason(child);
        if (reason != EngineFallbackReason::None) return reason;
    }
    return EngineFallbackReason::None;
}

void genToNode(const giac::gen& g, giac::context* ctx,
               EngineResultNode& out, int depth, int& budget) {
    if (depth == 0) g_conversionPathCount = 0;
    if (depth > kTreeMaxDepth) {
        out.kind = EngineNodeKind::Unsupported;
        out.fallbackReason = EngineFallbackReason::DepthLimit;
        ++g_structuredDiagnostics.rejectedOversized;
        return;
    }
    if (budget <= 0) {
        out.kind = EngineNodeKind::Unsupported;
        out.fallbackReason = EngineFallbackReason::NodeLimit;
        if (budget == 0) ++g_structuredDiagnostics.rejectedOversized;
        budget = -1;
        return;
    }
    --budget;
    const void* identity = nullptr;
    if (g.type == giac::_VECT) identity = g._VECTptr;
    else if (g.type == giac::_SYMB) identity = g._SYMBptr;
    else if (g.type == giac::_FRAC) identity = g._FRACptr;
    else if (g.type == giac::_CPLX) identity = g._CPLXptr;
    if (identity) {
        for (int i = 0; i < g_conversionPathCount; ++i) {
            if (g_conversionPath[i] == identity) {
                out.kind = EngineNodeKind::Unsupported;
                out.fallbackReason = EngineFallbackReason::CyclicStructure;
                return;
            }
        }
    }
    ConversionPathGuard pathGuard(identity);
    if (giac::is_undef(g)) {  // shouldn't reach here (non-Ok upstream)
        out.kind = EngineNodeKind::Undefined;
        return;
    }
    if (g == giac::cst_i) {
        out.kind = EngineNodeKind::ImagUnit;
        return;
    }
    if (g == -giac::cst_i) {
        out.kind = EngineNodeKind::Neg;
        out.children.resize(1);
        out.children[0].kind = EngineNodeKind::ImagUnit;
        return;
    }
    if (g == giac::unsigned_inf) { out.kind = EngineNodeKind::UnsignedInfinity; return; }
    if (g == giac::plus_inf)     { out.kind = EngineNodeKind::PlusInfinity; return; }
    if (g == giac::minus_inf)    { out.kind = EngineNodeKind::MinusInfinity; return; }

    switch (g.type) {
        case giac::_INT_:
        case giac::_ZINT:
            out.kind = EngineNodeKind::Integer;
            out.text = g.print(ctx);
            return;
        case giac::_DOUBLE_:
            out.kind = EngineNodeKind::Decimal;
            out.text = g.print(ctx);
            return;
        case giac::_FRAC:
            out.kind = EngineNodeKind::Rational;
            out.children.resize(2);
            genToNode(g._FRACptr->num, ctx, out.children[0], depth + 1, budget);
            genToNode(g._FRACptr->den, ctx, out.children[1], depth + 1, budget);
            return;
        case giac::_CPLX:
            out.kind = EngineNodeKind::Complex;
            out.children.resize(2);
            genToNode(*g._CPLXptr, ctx, out.children[0], depth + 1, budget);
            genToNode(*(g._CPLXptr + 1), ctx, out.children[1], depth + 1, budget);
            return;
        case giac::_IDNT: {
            if (g == giac::cst_pi) { out.kind = EngineNodeKind::Pi; return; }
            if (g == giac::cst_i)  { out.kind = EngineNodeKind::ImagUnit; return; }
            out.kind = EngineNodeKind::Symbol;
            out.text = g.print(ctx);
            return;
        }
        case giac::_VECT: {
            const size_t count = g._VECTptr->size();
            if (g.subtype == giac::_MATRIX__VECT) {
                const size_t rows = count;
                size_t columns = 0;
                if (rows == 0 || rows > enginecontract::kMaxMatrixRows) {
                    out.kind = EngineNodeKind::Unsupported;
                    out.fallbackReason = EngineFallbackReason::MatrixDimensions;
                    ++g_structuredDiagnostics.rejectedOversized;
                    return;
                }
                for (const auto& row : *g._VECTptr) {
                    if (row.type != giac::_VECT) {
                        out.kind = EngineNodeKind::Unsupported;
                        out.fallbackReason = EngineFallbackReason::MatrixNotRectangular;
                        return;
                    }
                    if (columns == 0) columns = row._VECTptr->size();
                    if (row._VECTptr->size() != columns || columns == 0 ||
                        columns > enginecontract::kMaxMatrixColumns ||
                        rows * columns > enginecontract::kMaxMatrixCells) {
                        out.kind = EngineNodeKind::Unsupported;
                        out.fallbackReason = row._VECTptr->size() != columns
                            ? EngineFallbackReason::MatrixNotRectangular
                            : EngineFallbackReason::MatrixDimensions;
                        ++g_structuredDiagnostics.rejectedOversized;
                        return;
                    }
                }
                out.kind = EngineNodeKind::Matrix;
                out.rows = static_cast<uint8_t>(rows);
                out.columns = static_cast<uint8_t>(columns);
                out.children.resize(rows * columns);
                size_t target = 0;
                for (const auto& row : *g._VECTptr)
                    for (const auto& value : *row._VECTptr)
                        genToNode(value, ctx, out.children[target++], depth + 1, budget);
                return;
            }
            if (g.subtype == giac::_INTERVAL__VECT) {
                if (count != 2) {
                    out.kind = EngineNodeKind::Unsupported;
                    out.fallbackReason = EngineFallbackReason::MalformedTypedStructure;
                    return;
                }
                out.kind = EngineNodeKind::Interval;
                out.leftClosed = true;
                out.rightClosed = true;
                out.children.resize(2);
                genToNode(g._VECTptr->front(), ctx, out.children[0], depth + 1, budget);
                genToNode(g._VECTptr->back(), ctx, out.children[1], depth + 1, budget);
                return;
            }
            const bool isSet = g.subtype == giac::_SET__VECT;
            const size_t limit = isSet ? enginecontract::kMaxSetElements
                                       : enginecontract::kMaxListElements;
            const bool supportedListSubtype =
                g.subtype == 0 || g.subtype == giac::_LIST__VECT ||
                g.subtype == giac::_SEQ__VECT ||
                g.subtype == giac::_TUPLE__VECT ||
                g.subtype == giac::_VECTOR__VECT;
            if (!isSet && !supportedListSubtype) {
                out.kind = EngineNodeKind::Unsupported;
                out.fallbackReason = EngineFallbackReason::UnsupportedSubtype;
                out.text = g.print(ctx);
                return;
            }
            if (count > limit) {
                out.kind = EngineNodeKind::Unsupported;
                out.fallbackReason = isSet ? EngineFallbackReason::SetLimit
                                           : EngineFallbackReason::ListLimit;
                ++g_structuredDiagnostics.rejectedOversized;
                return;
            }
            out.kind = isSet ? EngineNodeKind::Set : EngineNodeKind::List;
            out.children.resize(count);
            for (size_t i = 0; i < count; ++i)
                genToNode((*g._VECTptr)[i], ctx, out.children[i], depth + 1, budget);
            return;
        }
        case giac::_SYMB: {
            const giac::unary_function_ptr& s = g._SYMBptr->sommet;
            const giac::gen& f = g._SYMBptr->feuille;
            if (s == giac::at_plus) {
                out.kind = EngineNodeKind::Add;
                childrenFromFeuille(f, ctx, out, depth + 1, budget);
                return;
            }
            if (s == giac::at_neg) {
                out.kind = EngineNodeKind::Neg;
                out.children.resize(1);
                genToNode(f, ctx, out.children[0], depth + 1, budget);
                return;
            }
            if (s == giac::at_prod) {
                out.kind = EngineNodeKind::Mul;
                childrenFromFeuille(f, ctx, out, depth + 1, budget);
                return;
            }
            if (s == giac::at_inv) {
                out.kind = EngineNodeKind::Inv;
                out.children.resize(1);
                genToNode(f, ctx, out.children[0], depth + 1, budget);
                return;
            }
            if (s == giac::at_sqrt) {
                out.kind = EngineNodeKind::Sqrt;
                out.children.resize(1);
                genToNode(f, ctx, out.children[0], depth + 1, budget);
                return;
            }
            if (s == giac::at_exp && giac::is_one(f)) {
                out.kind = EngineNodeKind::EulerE;
                return;
            }
            if (s == giac::at_pow && f.type == giac::_VECT &&
                f._VECTptr->size() == 2) {
                const giac::gen& base = f._VECTptr->front();
                const giac::gen& expo = f._VECTptr->back();
                // x^(1/2) -> sqrt, x^(1/n) -> nth root (n small positive int)
                if (expo.type == giac::_FRAC &&
                    giac::is_one(expo._FRACptr->num) &&
                    expo._FRACptr->den.type == giac::_INT_ &&
                    expo._FRACptr->den.val >= 2 &&
                    expo._FRACptr->den.val <= 64) {
                    if (expo._FRACptr->den.val == 2) {
                        out.kind = EngineNodeKind::Sqrt;
                        out.children.resize(1);
                        genToNode(base, ctx, out.children[0], depth + 1, budget);
                    } else {
                        out.kind = EngineNodeKind::Root;
                        out.children.resize(2);
                        genToNode(base, ctx, out.children[0], depth + 1, budget);
                        out.children[1].kind = EngineNodeKind::Integer;
                        out.children[1].text = std::to_string(expo._FRACptr->den.val);
                    }
                    return;
                }
                out.kind = EngineNodeKind::Pow;
                out.children.resize(2);
                genToNode(base, ctx, out.children[0], depth + 1, budget);
                genToNode(expo, ctx, out.children[1], depth + 1, budget);
                return;
            }
            if (s == giac::at_equal && f.type == giac::_VECT &&
                f._VECTptr->size() == 2) {
                out.kind = EngineNodeKind::Equation;
                out.children.resize(2);
                genToNode(f._VECTptr->front(), ctx, out.children[0], depth + 1, budget);
                genToNode(f._VECTptr->back(), ctx, out.children[1], depth + 1, budget);
                return;
            }
            if (s == giac::at_sto && f.type == giac::_VECT &&
                f._VECTptr->size() == 2) {
                out.kind = EngineNodeKind::Assignment;
                out.children.resize(2);
                // Giac stores value first and destination second for sto().
                genToNode(f._VECTptr->back(), ctx, out.children[0], depth + 1, budget);
                genToNode(f._VECTptr->front(), ctx, out.children[1], depth + 1, budget);
                return;
            }
            if (s == giac::at_interval && f.type == giac::_VECT &&
                f._VECTptr->size() == 2) {
                out.kind = EngineNodeKind::Interval;
                out.leftClosed = true;
                out.rightClosed = true;
                out.children.resize(2);
                genToNode(f._VECTptr->front(), ctx, out.children[0], depth + 1, budget);
                genToNode(f._VECTptr->back(), ctx, out.children[1], depth + 1, budget);
                return;
            }
            if (s == giac::at_piecewise && f.type == giac::_VECT) {
                const size_t valueCount = f._VECTptr->size();
                const size_t branches = valueCount / 2 + valueCount % 2;
                if (branches == 0 || branches > enginecontract::kMaxPiecewiseBranches) {
                    out.kind = EngineNodeKind::Unsupported;
                    out.fallbackReason = EngineFallbackReason::PiecewiseBranchLimit;
                    ++g_structuredDiagnostics.rejectedOversized;
                    return;
                }
                out.kind = EngineNodeKind::Piecewise;
                out.children.resize(valueCount);
                for (size_t i = 0; i < valueCount; ++i)
                    genToNode((*f._VECTptr)[i], ctx, out.children[i], depth + 1, budget);
                return;
            }
            // Generic named function call (sin, cos, ln, log10, abs, ...).
            const char* name = s.ptr() ? s.ptr()->s : nullptr;
            if (name && *name) {
                out.kind = EngineNodeKind::Function;
                out.text = name;
                childrenFromFeuille(f, ctx, out, depth + 1, budget);
                return;
            }
            out.kind = EngineNodeKind::Unsupported;
            out.text = g.print(ctx);
            out.fallbackReason = EngineFallbackReason::UnsupportedFunction;
            return;
        }
        default:
            out.kind = EngineNodeKind::Unsupported;
            out.text = g.print(ctx);
            out.fallbackReason = EngineFallbackReason::UnsupportedType;
            return;
    }
}

// ---------------------------------------------------------------------------
// GIAC-C01: strict free-variable validation for Grapher-shaped handles.
// Bounded recursive walk over a parsed gen looking for the FIRST identifier
// that is neither an allowed sampling variable nor a mathematical constant
// (pi and the infinity/undef sentinels are _IDNT-typed in Giac but are not
// variables). Returns true and fills `name` when such an identifier exists.
// ---------------------------------------------------------------------------

bool findDisallowedIdent(const giac::gen& g, const giac::gen* allowed,
                         int nAllowed, int depth, int& budget,
                         std::string& name, giac::context* ctx) {
    if (depth > 64 || --budget < 0) return false;
    switch (g.type) {
        case giac::_IDNT: {
            if (g == giac::cst_pi || g == giac::cst_i) return false;
            if (g == giac::unsigned_inf || g == giac::plus_inf ||
                g == giac::minus_inf || giac::is_undef(g)) return false;
            for (int i = 0; i < nAllowed; ++i)
                if (g == allowed[i]) return false;
            name = g.print(ctx);
            return true;
        }
        case giac::_SYMB:
            return findDisallowedIdent(g._SYMBptr->feuille, allowed, nAllowed,
                                       depth + 1, budget, name, ctx);
        case giac::_VECT: {
            for (const giac::gen& child : *g._VECTptr)
                if (findDisallowedIdent(child, allowed, nAllowed, depth + 1,
                                        budget, name, ctx))
                    return true;
            return false;
        }
        case giac::_FRAC:
            return findDisallowedIdent(g._FRACptr->num, allowed, nAllowed,
                                       depth + 1, budget, name, ctx) ||
                   findDisallowedIdent(g._FRACptr->den, allowed, nAllowed,
                                       depth + 1, budget, name, ctx);
        default:
            return false;
    }
}

// File-scope mirrors of the singleton's context/generation. The context
// pointer feeds the giacinternal transition accessor; the generation lets
// CompiledExpression::valid() detect handles orphaned by reset() without
// widening the class API. Both are written only by begin()/reset().
giac::context* s_sharedCtx = nullptr;
uint32_t s_generationForHandles = 0;

} // namespace

// ---------------------------------------------------------------------------
// CompiledExpression
// ---------------------------------------------------------------------------

struct CompiledExpression::Impl {
    giac::gen expr;
    giac::gen var;
    giac::gen var2;         // second sampling variable (2D handles only)
#ifdef NUMOS_MATH_HEADLESS_WASM
    std::string variableName;
    std::string variableName2;
#endif
    uint32_t generation = 0;
    bool parsedOk = false;
    bool twoVars = false;   // compiled via compileNumeric2D
    std::string diag;
};

CompiledExpression::CompiledExpression() : _impl(nullptr) {}
CompiledExpression::~CompiledExpression() {
#ifdef NATIVE_SIM
    if (_impl && _impl->parsedOk && g_runtimeDiagnostics.liveRetainedHandles > 0)
        --g_runtimeDiagnostics.liveRetainedHandles;
#endif
    delete _impl;
}

CompiledExpression::CompiledExpression(CompiledExpression&& other) noexcept
    : _impl(other._impl) {
    other._impl = nullptr;
}

CompiledExpression& CompiledExpression::operator=(
    CompiledExpression&& other) noexcept {
    if (this != &other) {
#ifdef NATIVE_SIM
        if (_impl && _impl->parsedOk && g_runtimeDiagnostics.liveRetainedHandles > 0)
            --g_runtimeDiagnostics.liveRetainedHandles;
#endif
        delete _impl;
        _impl = other._impl;
        other._impl = nullptr;
    }
    return *this;
}

// Generation is checked against the engine's current one so a handle
// compiled before a reset() can never evaluate against the rebuilt context.
bool CompiledExpression::valid() const {
    return _impl && _impl->parsedOk &&
           _impl->generation == s_generationForHandles;
}

const std::string& CompiledExpression::diagnostic() const {
    static const std::string kNoImpl = "empty compiled-expression handle";
    return _impl ? _impl->diag : kNoImpl;
}

// ---------------------------------------------------------------------------
// GiacEngine
// ---------------------------------------------------------------------------

GiacEngine& GiacEngine::instance() {
    static GiacEngine engine;
    return engine;
}

bool GiacEngine::begin() {
    if (_state && _state->ctx) return true;
    LongTask::Whole whole;
    LongTask::afterStop = [] { instance().restart(); };
    try {
        if (!_state) _state = new State();
        _state->ctx = new giac::context;
#ifdef NATIVE_SIM
        ++g_runtimeDiagnostics.contextsCreated;
        ++g_runtimeDiagnostics.activeContexts;
        g_runtimeDiagnostics.generation = _generation;
#endif
        configureContext(_state->ctx);
        s_sharedCtx = _state->ctx;
        s_generationForHandles = _generation;
        return true;
    } catch (const std::exception& e) {
        if (_state) _state->lastInitError = e.what();
        return false;
    } catch (...) {
        return false;
    }
}

// WHY: Giac does not restore its modes (complex, approximate, quoted variables)
// when an exception leaves it, so a calculation that was stopped needs a new
// context. For everybody else nothing happened: the variables come back, and
// compiled handles and earlier answers stay valid.
void GiacEngine::restart() {
    if (_inCall || !_state) return;
    const auto assigned = std::move(_state->assigned);
    const uint32_t generation = _generation;
    reset();
    s_generationForHandles = _generation = generation;
#ifdef NATIVE_SIM
    g_runtimeDiagnostics.generation = _generation;
#endif
    for (const auto& a : assigned) assign(a.first.c_str(), a.second.c_str());
}

void GiacEngine::reset() {
    if (_inCall) return;  // contract: never yank the context mid-call
    if (_state) {
        _state->assigned.clear();
#ifdef NATIVE_SIM
        if (_state->ctx) {
            ++g_runtimeDiagnostics.contextsDestroyed;
            if (g_runtimeDiagnostics.activeContexts > 0)
                --g_runtimeDiagnostics.activeContexts;
        }
#endif
        delete _state->ctx;
        _state->ctx = nullptr;
        s_sharedCtx = nullptr;
    }
    ++_generation;
#ifdef NATIVE_SIM
    g_runtimeDiagnostics.generation = _generation;
#endif
    s_generationForHandles = _generation;
    begin();
}

#ifdef NATIVE_SIM
void GiacEngine::shutdown() {
    if (_inCall) return;  // never yank the context mid-call
    bool destroyedContext = false;
    if (_state) {
        if (_state->ctx) {
            ++g_runtimeDiagnostics.contextsDestroyed;
            if (g_runtimeDiagnostics.activeContexts > 0)
                --g_runtimeDiagnostics.activeContexts;
            destroyedContext = true;
        }
        delete _state->ctx;
        _state->ctx = nullptr;
        s_sharedCtx = nullptr;
    }
    if (destroyedContext) {
        ++_generation;
        g_runtimeDiagnostics.generation = _generation;
        s_generationForHandles = _generation;
    }
}
#endif

// Reads vpam::g_angleMode (AngleModeRuntime single source of truth) into the
// shared context. Giac contexts default to radians, matching the vpam boot
// default; this keeps them aligned when the user flips DEG.
static void syncAngleMode(giac::context* ctx) {
    giac::angle_radian(!numos::angleModeIsDeg(), ctx);
}

// Calculation validates log bases before evaluation rewrites logb into a
// quotient. Giac resolves base expressions and variables, not the renderer.
static bool invalidLogBase(const giac::gen& g, giac::context* ctx, int depth = 0) {
    if (depth > 2 * enginecontract::kMaxTreeDepth + 2) return true;
    if (g.type == giac::_SYMB) {
        const auto& leaf = g._SYMBptr->feuille;
        if (g._SYMBptr->sommet == giac::at_logb && leaf.type == giac::_VECT &&
            leaf._VECTptr->size() == 2) {
            const auto base = giac::eval((*leaf._VECTptr)[1], giac::eval_level(ctx), ctx);
            if (giac::is_zero(base) || giac::is_zero(base - 1)) return true;
        }
        return invalidLogBase(leaf, ctx, depth + 1);
    }
    if (g.type == giac::_VECT)
        for (const auto& c : *g._VECTptr)
            if (invalidLogBase(c, ctx, depth + 1)) return true;
    return false;
}

static bool symbolicDenominator(const giac::gen& g, giac::context* ctx, int depth = 0) {
    if (depth > 2 * enginecontract::kMaxTreeDepth + 2) return true;
    const giac::gen* denominator = nullptr;
    if (g.type == giac::_FRAC) denominator = &g._FRACptr->den;
    if (g.type == giac::_SYMB) {
        const auto& leaf = g._SYMBptr->feuille;
        if (g._SYMBptr->sommet == giac::at_inv) denominator = &leaf;
        if (g._SYMBptr->sommet == giac::at_pow && leaf.type == giac::_VECT &&
            leaf._VECTptr->size() == 2 && leaf._VECTptr->back().type == giac::_INT_ &&
            leaf._VECTptr->back().val < 0) denominator = &leaf._VECTptr->front();
    }
    if (denominator) {
        int budget = enginecontract::kMaxTreeNodes;
        std::string name;
        if (findDisallowedIdent(*denominator, nullptr, 0, 0, budget, name, ctx)) return true;
    }
    if (g.type == giac::_SYMB) return symbolicDenominator(g._SYMBptr->feuille, ctx, depth + 1);
    if (g.type == giac::_VECT)
        for (const auto& child : *g._VECTptr)
            if (symbolicDenominator(child, ctx, depth + 1)) return true;
    if (g.type == giac::_FRAC)
        return symbolicDenominator(g._FRACptr->num, ctx, depth + 1) ||
               symbolicDenominator(g._FRACptr->den, ctx, depth + 1);
    return false;
}

struct OptionalSimplifyScan {
    bool closed;
    bool containsPi;
    bool skip;
};

static OptionalSimplifyScan inspectOptionalSimplify(const giac::gen& g,
                                                     unsigned& budget,
                                                     unsigned depth = 0) {
    // WHY: this Giac snapshot's algebraic-angle simplifier can fail before a
    // C++ exception is recoverable in WASM. Keep eval's valid exact expression
    // for closed forward trig containing pi; symbolic identities still use
    // the existing simplifier. The read-only scan itself never allocates.
    if (!budget || depth > enginecontract::kMaxTreeDepth)
        return {false, false, true};
    --budget;
    switch (g.type) {
        case giac::_INT_: case giac::_ZINT: case giac::_DOUBLE_:
        case giac::_REAL: case giac::_FLOAT_:
            return {true, false, false};
        case giac::_IDNT: {
            const bool pi = g == giac::cst_pi;
            return {pi, pi, false};
        }
        case giac::_SYMB: {
            auto result = inspectOptionalSimplify(g._SYMBptr->feuille, budget, depth + 1);
            const auto function = g._SYMBptr->sommet;
            if (result.closed && result.containsPi &&
                (function == giac::at_sin || function == giac::at_cos ||
                 function == giac::at_tan)) result.skip = true;
            return result;
        }
        case giac::_VECT: {
            OptionalSimplifyScan result{true, false, false};
            for (const auto& child : *g._VECTptr) {
                const auto part = inspectOptionalSimplify(child, budget, depth + 1);
                if (part.skip) return part;
                result.closed &= part.closed;
                result.containsPi |= part.containsPi;
            }
            return result;
        }
        case giac::_FRAC: {
            const auto numerator = inspectOptionalSimplify(g._FRACptr->num, budget, depth + 1);
            if (numerator.skip) return numerator;
            const auto denominator = inspectOptionalSimplify(g._FRACptr->den, budget, depth + 1);
            return {numerator.closed && denominator.closed,
                    numerator.containsPi || denominator.containsPi, denominator.skip};
        }
        default: return {false, false, false};
    }
}

static bool skipOptionalSimplify(const giac::gen& g) {
    unsigned budget = enginecontract::kMaxTreeNodes;
    return inspectOptionalSimplify(g, budget).skip;
}

static MathEngineResult runTextual(giac::context* ctx, const char* expression,
                                   bool simplifyMode,
                                   EngineResultNode* outTree = nullptr,
                                   bool* outHasTree = nullptr,
                                   EngineResultNode* outApproximateTree = nullptr,
                                   bool* outHasApproximateTree = nullptr,
                                   bool calculationPolicy = false,
                                   bool integerRules = true,
                                   bool realValue = false) {
    MathEngineResult r;
    if (outHasTree) *outHasTree = false;
    if (outHasApproximateTree) *outHasApproximateTree = false;
    if (!expression || !*expression) {
        r.status = MathEngineStatus::ParseError;
        r.diagnostic = "empty expression";
        return r;
    }
    try {
        DiagnosticCapture capture(ctx);

        giac::gen parsed = parseText(std::string(expression), ctx);
        if (giac::is_undef(parsed) || (calculationPolicy && parsed.type == giac::_STRNG)) {
            r.status = MathEngineStatus::ParseError;
            r.diagnostic = capture.text();
            if (r.diagnostic.empty()) r.diagnostic = parsed.print(ctx);
            return r;
        }

        if (calculationPolicy && invalidLogBase(parsed, ctx)) {
            r.status = MathEngineStatus::Undefined;
            r.diagnostic = "logarithm base must differ from zero and one";
            return r;
        }
        giac::gen out;
        auto problem = giacinternal::IntegerProblem::None;
        if (integerRules) {
            try {
                const giac::gen prepared = giacinternal::prepare(parsed, ctx);
                if (realValue) problem = giacinternal::undefinedBefore(prepared, ctx);
                if (problem == giacinternal::IntegerProblem::None) {
                    out = giac::eval(prepared, giac::eval_level(ctx), ctx);
                    if (realValue && giac::is_inf(out)) problem = giacinternal::undefinedAfter(prepared, ctx);
                }
                // WHY: printing takes the square of the number of digits.
                if (giacinternal::tooLong(out)) problem = giacinternal::IntegerProblem::TooLarge;
            } catch (const giacinternal::IntegerError& e) { problem = e.problem; }
        } else {
            out = giac::eval(parsed, giac::eval_level(ctx), ctx);
        }
        if (calculationPolicy && problem == giacinternal::IntegerProblem::TooLarge) {
            giacinternal::Decimal decimal;
            if (!giacinternal::decimalOf(parsed, ctx, decimal)) problem = giacinternal::IntegerProblem::LargeNumbers;
            else if (!decimal.inRange) problem = decimal.text.find("e-") != std::string::npos ? giacinternal::IntegerProblem::TooSmall : problem;
            else {
                problem = giacinternal::IntegerProblem::None;
                out = giac::gen(std::strtod(decimal.text.c_str(), nullptr));
            }
        }
        if (problem != giacinternal::IntegerProblem::None) {
            r.status = giacinternal::isUndefined(problem) ? MathEngineStatus::Undefined : MathEngineStatus::EvaluationError;
            r.diagnostic = giacinternal::problemText(problem);
            if (giacinternal::isUndefined(problem)) r.exactText = "undefined";
            if (problem == giacinternal::IntegerProblem::Factorial && outTree && outHasTree) {
                r.status = MathEngineStatus::Undefined;
                *outTree = EngineResultNode{};
                outTree->kind = EngineNodeKind::Undefined;
                r.exactText = "undefined";
                recordStructuredTree(*outTree);
                *outHasTree = true;
            }
            return r;
        }
        if (simplifyMode && !giac::is_undef(out) &&
            // No implicit cancellation of a variable denominator: Calculation
            // has no conditions surface on which to retain the removed hole.
            (!calculationPolicy || (!symbolicDenominator(out, ctx) &&
                                    !skipOptionalSimplify(out)))) {
            try {
                const auto simplified = giac::_simplify(out, ctx);
                // Calculation's default is a compact exact answer. Do not expand
                // asin(sin(x)) into a long floor/piecewise identity just to display
                // it. Explicit Simplify elsewhere keeps its existing policy.
                if (!calculationPolicy || (!giac::is_undef(simplified) &&
                    simplified.print(ctx).size() <= out.print(ctx).size()))
                    out = simplified;
            } catch (const std::length_error&) {
                // WHY: this Giac snapshot's optional simplifier throws from
                // vector::reserve for valid sin(pi/180). Keep the exact value
                // already obtained by eval. Explicit Simplify and bad_alloc
                // still fail; input/domain policy above is never bypassed.
                if (!calculationPolicy) throw;
            }
        }

        // WHY: gcd and lcm ignore an operand that is an error, so gcd(irem(7,0),5)
        // came back as 5. _irem reports a divisor of 0 here as well.
        if (!giac::is_undef(out) && capture.text().find("irem: division by 0") != std::string::npos)
            out = giac::gensizeerr("Division by 0");

        if (giac::is_undef(out)) {
            r.diagnostic = capture.text();
            std::string printed = out.print(ctx);
            if (!printed.empty() && printed != "undef") {
                if (!r.diagnostic.empty()) r.diagnostic += "\n";
                r.diagnostic += printed;
            }
            r.status = (r.diagnostic.find("rror") != std::string::npos)
                           ? MathEngineStatus::EvaluationError
                           : MathEngineStatus::Undefined;
            if (r.status == MathEngineStatus::Undefined && outTree && outHasTree) {
                *outTree = EngineResultNode{};
                outTree->kind = EngineNodeKind::Undefined;
                r.exactText = "undefined";
                recordStructuredTree(*outTree);
                *outHasTree = true;
            }
            return r;
        }

        r.status = MathEngineStatus::Ok;
        r.exactText = out.print(ctx);
        r.diagnostic = capture.text();

        if (outTree && outHasTree) {
            int budget = kTreeNodeBudget;
            genToNode(out, ctx, *outTree, 0, budget);
            recordStructuredTree(*outTree);
            *outHasTree = true;
        }

        // Companion numeric form, only when it adds information.
        try {
            giac::gen approx = giac::evalf(out, 1, ctx);
            giacinternal::Decimal wide;
            if (calculationPolicy && giac::is_inf(approx) && !giac::is_inf(out)) {
                // A finite number that a double cannot hold.
                if (giacinternal::decimalOf(out, ctx, wide) && outApproximateTree && outHasApproximateTree) {
                    r.approximateText = wide.text;
                    *outApproximateTree = EngineResultNode{};
                    outApproximateTree->kind = EngineNodeKind::Decimal;
                    outApproximateTree->text = wide.text;
                    *outHasApproximateTree = true;
                }
            } else if (!giac::is_undef(approx)) {
                std::string printed = approx.print(ctx);
                if (printed != r.exactText) {
                    r.approximateText = printed;
                    if (outApproximateTree && outHasApproximateTree) {
                        int approximateBudget = kTreeNodeBudget;
                        genToNode(approx, ctx, *outApproximateTree, 0,
                                  approximateBudget);
                        enforceStructuredTreeNodeLimit(*outApproximateTree);
                        *outHasApproximateTree =
                            firstFallbackReason(*outApproximateTree) ==
                            EngineFallbackReason::None;
                    }
                }
            }
        } catch (...) {
            // exact result stands on its own
        }
        return r;
    } catch (const std::bad_alloc&) {
        r.status = MathEngineStatus::OutOfMemory;
        r.diagnostic = "allocation failure inside Giac";
        return r;
    } catch (const std::exception& e) {
        r.status = MathEngineStatus::EvaluationError;
        r.diagnostic = e.what();
        return r;
    } catch (...) {
        r.status = MathEngineStatus::EvaluationError;
        r.diagnostic = "unknown Giac exception";
        return r;
    }
}

bool validCalculusVariable(const std::string& name) {
    // CalculusApp currently authors one-character x/y variables. Keep the
    // engine seam slightly more general without admitting command names.
    if (!enginecontract::isPlainIdentifier(name, 31)) return false;
    static const char* const kReserved[] = {
        "pi", "e", "i", "oo", "undef", "diff", "derive", "integrate",
        "solve", "limit", "series", "sin", "cos", "tan", "ln", "log",
        "sqrt", "exp"
    };
    for (const char* reserved : kReserved)
        if (name == reserved) return false;
    return true;
}

bool calculusInputWithinBounds(const giac::gen& g, int depth, int& budget) {
    if (depth > kCalculusMaxDepth || --budget < 0) return false;
    switch (g.type) {
        case giac::_VECT:
            for (const auto& child : *g._VECTptr)
                if (!calculusInputWithinBounds(child, depth + 1, budget))
                    return false;
            return true;
        case giac::_SYMB:
            return calculusInputWithinBounds(g._SYMBptr->feuille,
                                             depth + 1, budget);
        case giac::_FRAC:
            return calculusInputWithinBounds(g._FRACptr->num,
                                             depth + 1, budget) &&
                   calculusInputWithinBounds(g._FRACptr->den,
                                             depth + 1, budget);
        case giac::_CPLX:
            return calculusInputWithinBounds(*g._CPLXptr,
                                             depth + 1, budget) &&
                   calculusInputWithinBounds(*(g._CPLXptr + 1),
                                             depth + 1, budget);
        default:
            return true;
    }
}

bool containsCalculusOperation(const giac::gen& g,
                               CalculusOperation operation,
                               int depth, int& budget) {
    if (depth > kCalculusMaxDepth || --budget < 0) return true;
    if (g.type == giac::_SYMB) {
        const auto sommet = g._SYMBptr->sommet;
        if ((operation == CalculusOperation::Differentiate &&
             sommet == giac::at_derive) ||
            (operation == CalculusOperation::IntegrateIndefinite &&
             sommet == giac::at_integrate)) {
            return true;
        }
        return containsCalculusOperation(g._SYMBptr->feuille, operation,
                                         depth + 1, budget);
    }
    if (g.type == giac::_VECT) {
        for (const auto& child : *g._VECTptr)
            if (containsCalculusOperation(child, operation,
                                          depth + 1, budget))
                return true;
    } else if (g.type == giac::_FRAC) {
        return containsCalculusOperation(g._FRACptr->num, operation,
                                         depth + 1, budget) ||
               containsCalculusOperation(g._FRACptr->den, operation,
                                         depth + 1, budget);
    }
    return false;
}

// DEG symbolic trig is made explicit before invoking Giac algorithms that
// are unstable with a degree-mode context. Equation solving reuses this same
// helper below.
giac::gen explicitDegreeTrig(const giac::gen& value, int depth, int& budget) {
    if (depth > 64 || --budget < 0) return value;
    if (value.type == giac::_VECT) {
        giac::vecteur children;
        children.reserve(value._VECTptr->size());
        for (const auto& child : *value._VECTptr) {
            children.push_back(
                explicitDegreeTrig(child, depth + 1, budget));
        }
        return giac::gen(children, value.subtype);
    }
    if (value.type == giac::_FRAC) {
        return explicitDegreeTrig(value._FRACptr->num, depth + 1, budget) /
               explicitDegreeTrig(value._FRACptr->den, depth + 1, budget);
    }
    if (value.type != giac::_SYMB) return value;

    const auto function = value._SYMBptr->sommet;
    giac::gen leaf =
        explicitDegreeTrig(value._SYMBptr->feuille, depth + 1, budget);
    if (function == giac::at_sin || function == giac::at_cos ||
        function == giac::at_tan) {
        leaf = leaf * giac::cst_pi / giac::gen(180);
        return giac::symbolic(function, leaf);
    }
    if (function == giac::at_asin || function == giac::at_acos ||
        function == giac::at_atan) {
        return giac::gen(180) / giac::cst_pi *
               giac::symbolic(function, leaf);
    }
    return giac::symbolic(function, leaf);
}

class ScopedRadianMode {
public:
    ScopedRadianMode(giac::context* context, bool forceRadians)
        : _context(context)
        , _restore(forceRadians)
        , _wasRadians(giac::angle_radian(context)) {
        if (_restore) giac::angle_radian(true, _context);
    }

    ~ScopedRadianMode() {
        if (_restore) giac::angle_radian(_wasRadians, _context);
    }

    ScopedRadianMode(const ScopedRadianMode&) = delete;
    ScopedRadianMode& operator=(const ScopedRadianMode&) = delete;

private:
    giac::context* _context;
    bool _restore;
    bool _wasRadians;
};

MathEngineStatus computeCalculusGen(giac::context* ctx,
                                    const CalculusRequest& request,
                                    giac::gen& out,
                                    bool& unevaluated,
                                    std::string& diagnostic) {
    unevaluated = false;
    diagnostic.clear();
    if (request.expression.empty()) {
        diagnostic = "empty calculus expression";
        return MathEngineStatus::ParseError;
    }
    if (request.expression.size() > kCalculusMaxSerializedLength) {
        diagnostic = "calculus expression too long";
        return MathEngineStatus::Unsupported;
    }
    if (!validCalculusVariable(request.variable)) {
        diagnostic = "invalid or reserved calculus variable";
        return MathEngineStatus::ParseError;
    }

    try {
        DiagnosticCapture capture(ctx);
        giac::gen authored = parseText(std::string(request.expression), ctx);
        if (giac::is_undef(authored)) {
            diagnostic = capture.text();
            if (diagnostic.empty()) diagnostic = "unable to parse calculus expression";
            return MathEngineStatus::ParseError;
        }
        int inputBudget = kCalculusInputNodeBudget;
        if (!calculusInputWithinBounds(authored, 0, inputBudget)) {
            diagnostic = "calculus expression exceeds structural limits";
            return MathEngineStatus::Unsupported;
        }

        authored = giacinternal::prepare(authored, ctx);
        const bool authoredInDegrees = !giac::angle_radian(ctx);
        if (authoredInDegrees) {
            int angleBudget = kCalculusInputNodeBudget;
            authored = explicitDegreeTrig(authored, 0, angleBudget);
            if (angleBudget < 0) {
                diagnostic = "calculus angle transform exceeds limits";
                return MathEngineStatus::Unsupported;
            }
        }
        // WHY: embedded Giac's symbolic derivative/integral paths are not
        // stable with a DEG context. Explicit pi/180 conversion preserves
        // authored semantics exactly while this scoped guard ensures every
        // exit restores AngleModeRuntime's synchronized mode.
        ScopedRadianMode radianMode(ctx, authoredInDegrees);
        const giac::gen variable(giac::identificateur(request.variable));
        if (request.operation == CalculusOperation::Differentiate) {
            // The registered first-derivative command evaluates authored
            // quotient/function syntax before calling the derivative kernel.
            // Like integration, parsed ASTs must enter at command level.
            out = giac::_derive(giac::makesequence(authored, variable), ctx);
        } else {
            // F7: integrate_gen expects an already evaluated integrand and
            // bypasses the registered command's quoted-variable evaluation,
            // exactness and integration pipeline. Invoke the real command
            // handler with typed arguments inside this same guarded context.
            // No NumOS rewrites or native fallback participate here.
            // The pinned handler ignores an undef returned while evaluating
            // its integrand (e.g. 0/0), then enters primitive integration with
            // the malformed domain value. Fail closed on Giac's own eval.
            // Match the command's quoted variable and restore it on exceptions.
            struct QuotedVariable {
                giac::vecteur* vars;
                size_t size;
                QuotedVariable(giac::context* c, const giac::gen& v)
                    : vars(c->quoted_global_vars), size(vars ? vars->size() : 0) {
                    if (vars) vars->push_back(v);
                }
                ~QuotedVariable() { if (vars) vars->resize(size); }
            };
            {
                QuotedVariable quoted(ctx, variable);
                if (giac::is_undef(giac::eval(authored, giac::eval_level(ctx), ctx))) {
                    diagnostic = "undefined calculus input";
                    return MathEngineStatus::Undefined;
                }
            } // Restore before the command applies its own binding semantics.
            out = giac::_integrate(giac::makesequence(authored, variable), ctx);
        }

        diagnostic = capture.text();
        if (giac::is_undef(out)) {
            const std::string printed = out.print(ctx);
            if (!printed.empty() && printed != "undef") {
                if (!diagnostic.empty()) diagnostic += "\n";
                diagnostic += printed;
            }
            return diagnostic.find("rror") != std::string::npos
                       ? MathEngineStatus::EvaluationError
                       : MathEngineStatus::Undefined;
        }
        int operationBudget = kTreeNodeBudget;
        unevaluated = containsCalculusOperation(
            out, request.operation, 0, operationBudget);
        return MathEngineStatus::Ok;
    } catch (const giacinternal::IntegerError& e) {
        diagnostic = giacinternal::problemText(e.problem);
        return MathEngineStatus::EvaluationError;
    } catch (const std::bad_alloc&) {
        diagnostic = "allocation failure inside Giac calculus";
        return MathEngineStatus::OutOfMemory;
    } catch (const std::exception& e) {
        diagnostic = e.what();
        return MathEngineStatus::EvaluationError;
    } catch (...) {
        diagnostic = "unknown Giac calculus exception";
        return MathEngineStatus::EvaluationError;
    }
}

MathEngineResult GiacEngine::evaluate(const char* expression) {
    CallGuard guard(_inCall);
    if (!guard.entered()) return rejectedReentrant();
    if (!begin()) {
        MathEngineResult r;
        r.status = MathEngineStatus::OutOfMemory;
        r.diagnostic = "Giac context initialization failed";
        return r;
    }
    syncAngleMode(_state->ctx);
    return runTextual(_state->ctx, expression, /*simplifyMode=*/false);
}

MathEngineResult GiacEngine::simplify(const char* expression) {
    CallGuard guard(_inCall);
    if (!guard.entered()) return rejectedReentrant();
    if (!begin()) {
        MathEngineResult r;
        r.status = MathEngineStatus::OutOfMemory;
        r.diagnostic = "Giac context initialization failed";
        return r;
    }
    syncAngleMode(_state->ctx);
    return runTextual(_state->ctx, expression, /*simplifyMode=*/true);
}

StructuredEngineResult GiacEngine::evaluateStructured(const char* expression, bool calculationPolicy,
                                                       EvaluationAngle angle, bool realValue) {
#ifdef NATIVE_SIM
    ++g_runtimeDiagnostics.structuredEvaluations;
#endif
    StructuredEngineResult sr;
    CallGuard guard(_inCall);
    if (!guard.entered()) {
        sr.base = rejectedReentrant();
        return sr;
    }
    if (!begin()) {
        sr.base.status = MathEngineStatus::OutOfMemory;
        sr.base.diagnostic = "Giac context initialization failed";
        return sr;
    }
    syncAngleMode(_state->ctx);
    ScopedRadianMode radianMode(_state->ctx, angle == EvaluationAngle::Radians);
    sr.base = runTextual(_state->ctx, expression, calculationPolicy,
                         &sr.tree, &sr.hasTree,
                         &sr.approximateTree, &sr.hasApproximateTree, calculationPolicy,
                         /*integerRules=*/true, realValue);
    if (sr.hasTree) sr.fallbackReason = firstFallbackReason(sr.tree);
    return sr;
}

StructuredEngineResult GiacEngine::transformStructured(
    AlgebraTransform operation, const char* expression) {
    StructuredEngineResult sr;
    CallGuard guard(_inCall);
    if (!guard.entered()) {
        sr.base = rejectedReentrant();
        return sr;
    }
    if (!begin()) {
        sr.base.status = MathEngineStatus::OutOfMemory;
        sr.base.diagnostic = "Giac context initialization failed";
        return sr;
    }
    if (!expression || !*expression) {
        sr.base.status = MathEngineStatus::ParseError;
        sr.base.diagnostic = "empty expression";
        return sr;
    }
    syncAngleMode(_state->ctx);
    try {
        DiagnosticCapture capture(_state->ctx);
        giac::gen authored = parseText(std::string(expression), _state->ctx);
        if (giac::is_undef(authored)) {
            sr.base.status = MathEngineStatus::ParseError;
            sr.base.diagnostic = capture.text();
            return sr;
        }
        authored = giacinternal::prepare(authored, _state->ctx);
        giac::gen exact;
        switch (operation) {
            case AlgebraTransform::Simplify:
                exact = giac::_simplify(authored, _state->ctx);
                break;
            case AlgebraTransform::Expand:
                exact = giac::expand(authored, _state->ctx);
                break;
            case AlgebraTransform::Factor:
                exact = giac::_factor(authored, _state->ctx);
                break;
        }
        if (giac::is_undef(exact)) {
            sr.base.status = MathEngineStatus::Undefined;
            sr.base.diagnostic = capture.text();
            return sr;
        }
        sr.base.status = MathEngineStatus::Ok;
        sr.base.exactText = exact.print(_state->ctx);
        sr.base.diagnostic = capture.text();
        int budget = kTreeNodeBudget;
        genToNode(exact, _state->ctx, sr.tree, 0, budget);
        recordStructuredTree(sr.tree);
        sr.hasTree = true;
        sr.fallbackReason = firstFallbackReason(sr.tree);
        giac::gen approximate = giac::evalf(exact, 1, _state->ctx);
        if (!giac::is_undef(approximate)) {
            const std::string printed = approximate.print(_state->ctx);
            if (printed != sr.base.exactText)
                sr.base.approximateText = printed;
        }
    } catch (const giacinternal::IntegerError& e) {
        sr.base.status = MathEngineStatus::EvaluationError;
        sr.base.diagnostic = giacinternal::problemText(e.problem);
    } catch (const std::bad_alloc&) {
        sr.base.status = MathEngineStatus::OutOfMemory;
        sr.base.diagnostic = "allocation failure inside Giac transform";
    } catch (const std::exception& e) {
        sr.base.status = MathEngineStatus::EvaluationError;
        sr.base.diagnostic = e.what();
    } catch (...) {
        sr.base.status = MathEngineStatus::EvaluationError;
        sr.base.diagnostic = "unknown Giac transform exception";
    }
    return sr;
}

StructuredEngineResult GiacEngine::taylorStructured(
    const TaylorRequest& request) {
    StructuredEngineResult sr;
    CallGuard guard(_inCall);
    if (!guard.entered()) {
        sr.base = rejectedReentrant();
        return sr;
    }
    if (!begin()) {
        sr.base.status = MathEngineStatus::OutOfMemory;
        sr.base.diagnostic = "Giac context initialization failed";
        return sr;
    }
    if (request.expression.empty() || request.center.empty() ||
        !validCalculusVariable(request.variable)) {
        sr.base.status = MathEngineStatus::ParseError;
        sr.base.diagnostic = "invalid Taylor request";
        return sr;
    }
    if (request.expression.size() > kCalculusMaxSerializedLength ||
        request.center.size() > 256 || request.order < 0 ||
        request.order > 32) {
        sr.base.status = MathEngineStatus::Unsupported;
        sr.base.diagnostic = "Taylor request exceeds limits";
        return sr;
    }
    syncAngleMode(_state->ctx);
    try {
        DiagnosticCapture capture(_state->ctx);
        giac::gen authored = parseText(std::string(request.expression), _state->ctx);
        giac::gen center = parseText(request.center, _state->ctx);
        if (giac::is_undef(authored) || giac::is_undef(center)) {
            sr.base.status = MathEngineStatus::ParseError;
            sr.base.diagnostic = capture.text();
            return sr;
        }
        int inputBudget = kCalculusInputNodeBudget;
        if (!calculusInputWithinBounds(authored, 0, inputBudget)) {
            sr.base.status = MathEngineStatus::Unsupported;
            sr.base.diagnostic = "Taylor expression exceeds structural limits";
            return sr;
        }
        authored = giacinternal::prepare(authored, _state->ctx);
        center = giacinternal::prepare(center, _state->ctx);
        const giac::gen variable(giac::identificateur(request.variable));
        giac::vecteur coefficients;
        if (!giac::taylor(authored, variable, center, request.order,
                          coefficients, _state->ctx) ||
            coefficients.size() < static_cast<size_t>(request.order + 1)) {
            sr.base.status = MathEngineStatus::EvaluationError;
            sr.base.diagnostic = capture.text();
            if (sr.base.diagnostic.empty())
                sr.base.diagnostic = "Giac Taylor expansion failed";
            return sr;
        }
        coefficients.resize(static_cast<size_t>(request.order + 1));
        const giac::gen exact(coefficients, giac::_LIST__VECT);
        sr.base.status = MathEngineStatus::Ok;
        sr.base.exactText = exact.print(_state->ctx);
        sr.base.diagnostic = capture.text();
        int budget = kTreeNodeBudget;
        genToNode(exact, _state->ctx, sr.tree, 0, budget);
        recordStructuredTree(sr.tree);
        sr.hasTree = true;
        sr.fallbackReason = firstFallbackReason(sr.tree);
    } catch (const giacinternal::IntegerError& e) {
        sr.base.status = MathEngineStatus::EvaluationError;
        sr.base.diagnostic = giacinternal::problemText(e.problem);
    } catch (const std::bad_alloc&) {
        sr.base.status = MathEngineStatus::OutOfMemory;
        sr.base.diagnostic = "allocation failure inside Giac Taylor expansion";
    } catch (const std::exception& e) {
        sr.base.status = MathEngineStatus::EvaluationError;
        sr.base.diagnostic = e.what();
    } catch (...) {
        sr.base.status = MathEngineStatus::EvaluationError;
        sr.base.diagnostic = "unknown Giac Taylor exception";
    }
    return sr;
}

StructuredCalculusResult GiacEngine::evaluateCalculusStructured(
    const CalculusRequest& request) {
    StructuredCalculusResult result;
    CallGuard guard(_inCall);
    if (!guard.entered()) {
        result.status = MathEngineStatus::Unsupported;
        result.diagnostic = "GiacEngine is non-reentrant: nested call rejected";
        return result;
    }
    if (!begin()) {
        result.status = MathEngineStatus::OutOfMemory;
        result.diagnostic = "Giac context initialization failed";
        return result;
    }
    syncAngleMode(_state->ctx);

    giac::gen exact;
    result.status = computeCalculusGen(
        _state->ctx, request, exact, result.unevaluated, result.diagnostic);
    if (!result.ok()) return result;

    result.exactText = exact.print(_state->ctx);
    int treeBudget = kTreeNodeBudget;
    genToNode(exact, _state->ctx, result.tree, 0, treeBudget);
    if (result.unevaluated) {
        EngineResultNode expression = std::move(result.tree);
        result.tree = EngineResultNode{};
        result.tree.kind = EngineNodeKind::Unevaluated;
        result.tree.children.push_back(std::move(expression));
    }
    recordStructuredTree(result.tree);
    result.hasTree = true;
    result.fallbackReason = firstFallbackReason(result.tree);

    try {
        giac::gen approximate = giac::evalf(exact, 1, _state->ctx);
        if (!giac::is_undef(approximate)) {
            const std::string printed = approximate.print(_state->ctx);
            if (printed != result.exactText)
                result.approximateText = printed;
        }
    } catch (...) {
        // Exact Giac output remains authoritative.
    }
    return result;
}

CalculusTutorVerification GiacEngine::verifyCalculusTutor(
    const CalculusRequest& request,
    const std::string& nativeResultExpression) {
    CalculusTutorVerification verification;
    CallGuard guard(_inCall);
    if (!guard.entered()) {
        verification.diagnostic =
            "GiacEngine is non-reentrant: tutor verification rejected";
        return verification;
    }
    if (!begin()) {
        verification.diagnostic = "Giac context initialization failed";
        return verification;
    }
    syncAngleMode(_state->ctx);
    if (nativeResultExpression.empty() ||
        nativeResultExpression.size() > kCalculusMaxSerializedLength) {
        verification.diagnostic = "native tutor result exceeds verification limits";
        return verification;
    }

    giac::gen authoritative;
    bool unevaluated = false;
    MathEngineStatus status = computeCalculusGen(
        _state->ctx, request, authoritative, unevaluated,
        verification.diagnostic);
    if (status != MathEngineStatus::Ok || unevaluated) {
        if (verification.diagnostic.empty())
            verification.diagnostic =
                "authoritative result is not verifiable in closed form";
        return verification;
    }

    try {
        DiagnosticCapture capture(_state->ctx);
        giac::gen native = parseText(nativeResultExpression, _state->ctx);
        if (giac::is_undef(native)) {
            verification.diagnostic = capture.text();
            if (verification.diagnostic.empty())
                verification.diagnostic = "unable to parse native tutor result";
            return verification;
        }
        int nativeBudget = kCalculusInputNodeBudget;
        if (!calculusInputWithinBounds(native, 0, nativeBudget)) {
            verification.diagnostic =
                "native tutor result exceeds structural limits";
            return verification;
        }

        giac::gen delta = native - authoritative;
        giac::gen normalized;
        if (request.operation == CalculusOperation::IntegrateIndefinite) {
            // WHY: antiderivatives are equivalent iff their difference has
            // zero derivative. This accepts harmless additive constants while
            // remaining exact and bounded to one verification derivative.
            const giac::gen variable(giac::identificateur(request.variable));
            normalized = giac::derive(delta, variable, _state->ctx);
        } else {
            normalized = delta;
        }
        normalized = giac::_simplify(normalized, _state->ctx);
        normalized = giac::ratnormal(normalized, _state->ctx);
        verification.agreed = giac::is_zero(normalized, _state->ctx);
        verification.diagnostic = verification.agreed
            ? (request.operation == CalculusOperation::IntegrateIndefinite
                   ? "native antiderivative agrees with Giac modulo a constant"
                   : "normalized native derivative agrees with Giac")
            : "native tutor result disagrees with Giac";
        return verification;
    } catch (const std::bad_alloc&) {
        verification.diagnostic =
            "allocation failure during tutor verification";
    } catch (const std::exception& e) {
        verification.diagnostic = e.what();
    } catch (...) {
        verification.diagnostic =
            "unknown exception during tutor verification";
    }
    return verification;
}

namespace {

constexpr int kSolveWalkBudget = 800;

bool isValidSolveIdentifier(const std::string& name) {
    if (!enginecontract::isPlainIdentifier(name, 31)) return false;

    // WHY: these names are parsed as constants/commands by Giac and therefore
    // cannot safely designate an authored equation variable.
    static const char* const kReserved[] = {
        "pi", "e", "i", "oo", "undef", "solve", "csolve", "fsolve",
        "sin", "cos", "tan", "asin", "acos", "atan", "ln", "log",
        "log10", "sqrt", "surd", "exp", "abs", "diff", "integrate"
    };
    for (const char* reserved : kReserved)
        if (name == reserved) return false;
    return true;
}

bool containsUndef(const giac::gen& g, int depth, int& budget) {
    if (depth > 64 || --budget < 0) return true;
    if (giac::is_undef(g)) return true;
    switch (g.type) {
        case giac::_VECT:
            for (const auto& child : *g._VECTptr)
                if (containsUndef(child, depth + 1, budget)) return true;
            return false;
        case giac::_SYMB:
            return containsUndef(g._SYMBptr->feuille, depth + 1, budget);
        case giac::_FRAC:
            return containsUndef(g._FRACptr->num, depth + 1, budget) ||
                   containsUndef(g._FRACptr->den, depth + 1, budget);
        default:
            return false;
    }
}

bool containsSolveCall(const giac::gen& g, int depth, int& budget) {
    if (depth > 64 || --budget < 0) return true;
    if (g.type == giac::_SYMB) {
        if (g._SYMBptr->sommet == giac::at_solve) return true;
        return containsSolveCall(g._SYMBptr->feuille, depth + 1, budget);
    }
    if (g.type == giac::_VECT) {
        for (const auto& child : *g._VECTptr)
            if (containsSolveCall(child, depth + 1, budget)) return true;
    } else if (g.type == giac::_FRAC) {
        return containsSolveCall(g._FRACptr->num, depth + 1, budget) ||
               containsSolveCall(g._FRACptr->den, depth + 1, budget);
    }
    return false;
}

bool containsAnyVariable(const giac::gen& g,
                         const std::vector<giac::gen>& variables,
                         int depth, int& budget) {
    if (depth > 64 || --budget < 0) return false;
    if (g.type == giac::_IDNT) {
        for (const auto& variable : variables)
            if (g == variable) return true;
        return false;
    }
    if (g.type == giac::_VECT) {
        for (const auto& child : *g._VECTptr)
            if (containsAnyVariable(child, variables, depth + 1, budget))
                return true;
    } else if (g.type == giac::_SYMB) {
        return containsAnyVariable(g._SYMBptr->feuille, variables,
                                   depth + 1, budget);
    } else if (g.type == giac::_FRAC) {
        return containsAnyVariable(g._FRACptr->num, variables,
                                   depth + 1, budget) ||
               containsAnyVariable(g._FRACptr->den, variables,
                                   depth + 1, budget);
    }
    return false;
}

bool splitEquality(const giac::gen& g, giac::gen& lhs, giac::gen& rhs) {
    if (g.type != giac::_SYMB || g._SYMBptr->sommet != giac::at_equal)
        return false;
    const giac::gen& leaf = g._SYMBptr->feuille;
    if (leaf.type != giac::_VECT || leaf._VECTptr->size() != 2) return false;
    lhs = leaf._VECTptr->front();
    rhs = leaf._VECTptr->back();
    return true;
}

bool exactEquivalent(const giac::gen& a, const giac::gen& b,
                     giac::context* ctx) {
    if (a == b) return true;
    try {
        return giac::is_zero(giac::ratnormal(a - b, ctx), ctx);
    } catch (...) {
        return false;
    }
}

bool realApproximation(const giac::gen& exact, giac::context* ctx,
                       double& value, std::string& printed) {
    try {
        giac::gen approx = giac::evalf_double(exact, 1, ctx);
        printed = approx.print(ctx);
        if (approx.type == giac::_DOUBLE_) {
            value = approx._DOUBLE_val;
            return std::isfinite(value);
        }
        if (approx.type == giac::_INT_) {
            value = static_cast<double>(approx.val);
            return true;
        }
        if (approx.type == giac::_CPLX) {
            const giac::gen& re = *approx._CPLXptr;
            const giac::gen& im = *(approx._CPLXptr + 1);
            if (giac::is_zero(im, ctx) && re.type == giac::_DOUBLE_) {
                value = re._DOUBLE_val;
                return std::isfinite(value);
            }
        }
    } catch (...) {
        // The exact solution remains valid without a numeric companion.
    }
    return false;
}

struct RawSolutionGroup {
    std::vector<giac::gen> values;
    std::vector<double> realOrder;
    std::string exactOrder;
    bool allReal = true;
};

bool unwrapSingleValue(const giac::gen& raw, const giac::gen& variable,
                       giac::gen& value) {
    value = raw;
    for (int depth = 0;
         depth < 8 && value.type == giac::_VECT &&
         value._VECTptr->size() == 1;
         ++depth) {
        value = value._VECTptr->front();
    }
    giac::gen lhs, rhs;
    if (!splitEquality(value, lhs, rhs)) return true;
    if (lhs == variable) { value = rhs; return true; }
    if (rhs == variable) { value = lhs; return true; }
    return false;
}

bool adaptSystemGroup(const giac::gen& raw,
                      const std::vector<giac::gen>& variables,
                      RawSolutionGroup& group) {
    giac::gen branch = raw;
    for (int depth = 0;
         depth < 8 && branch.type == giac::_VECT &&
         branch._VECTptr->size() == 1 &&
         branch._VECTptr->front().type == giac::_VECT;
         ++depth) {
        branch = branch._VECTptr->front();
    }
    if (branch.type != giac::_VECT) return false;
    const giac::vecteur& elems = *branch._VECTptr;
    if (elems.size() != variables.size()) return false;

    bool anyEquality = false;
    bool allEquality = true;
    for (const auto& elem : elems) {
        giac::gen lhs, rhs;
        const bool equality = splitEquality(elem, lhs, rhs);
        anyEquality = anyEquality || equality;
        allEquality = allEquality && equality;
    }
    if (anyEquality && !allEquality) return false;

    group.values.resize(variables.size());
    if (!allEquality) {
        for (size_t i = 0; i < elems.size(); ++i) group.values[i] = elems[i];
        return true;
    }

    std::vector<bool> assigned(variables.size(), false);
    for (const auto& elem : elems) {
        giac::gen lhs, rhs;
        splitEquality(elem, lhs, rhs);
        bool matched = false;
        for (size_t i = 0; i < variables.size(); ++i) {
            if (lhs == variables[i] || rhs == variables[i]) {
                if (assigned[i]) return false;
                group.values[i] = (lhs == variables[i]) ? rhs : lhs;
                assigned[i] = true;
                matched = true;
                break;
            }
        }
        if (!matched) return false;
    }
    for (bool present : assigned)
        if (!present) return false;
    return true;
}

std::string rawGroupKey(const RawSolutionGroup& group, giac::context* ctx) {
    std::string key;
    for (const auto& value : group.values) {
        key += value.print(ctx);
        key.push_back('\x1f');
    }
    return key;
}

bool sameRawGroup(const RawSolutionGroup& a, const RawSolutionGroup& b,
                  giac::context* ctx) {
    if (a.values.size() != b.values.size()) return false;
    for (size_t i = 0; i < a.values.size(); ++i)
        if (!exactEquivalent(a.values[i], b.values[i], ctx)) return false;
    return true;
}

StructuredSolveResult rejectedSolveReentrant() {
    StructuredSolveResult result;
    result.status = MathEngineStatus::Unsupported;
    result.setKind = SolutionSetKind::Unsupported;
    result.diagnostic = "GiacEngine is non-reentrant: nested call rejected";
    return result;
}

#include "GiacComposition.inc"
#include "GiacPeriodic.inc"

StructuredSolveResult solveFailure(MathEngineStatus status,const char* diagnostic=nullptr) {
    StructuredSolveResult failure;
    failure.status=status;
    failure.coverage=SolveCoverage::Unconverted;
    // WHY: recovery must work while allocation failure remains armed. The
    // status is sufficient for the existing UI if diagnostic storage fails.
    if(diagnostic)try{failure.diagnostic=diagnostic;}
    catch(const std::bad_alloc&){failure.status=MathEngineStatus::OutOfMemory;}
    return failure;
}

StructuredSolveResult runStructuredSolve(
    giac::context* ctx,
    const std::vector<SolveEquation>& equations,
    const std::vector<std::string>& variableNames,
    SolveDomainPolicy policy, uint32_t generation) {
    StructuredSolveResult result;
    if (equations.empty() || variableNames.empty() ||
        (equations.size() == 1 && variableNames.size() != 1)) {
        result.status = MathEngineStatus::ParseError;
        result.diagnostic = "invalid equation/variable arity";
        return result;
    }
    for (const auto& name : variableNames) {
        if (!isValidSolveIdentifier(name)) {
            result.status = MathEngineStatus::ParseError;
            result.diagnostic = "invalid or reserved solve variable: " + name;
            return result;
        }
    }

    try {
        DiagnosticCapture capture(ctx);
        const bool authoredInDegrees = numos::angleModeIsDeg();
        std::vector<giac::gen> variables;
        variables.reserve(variableNames.size());
        for (const auto& name : variableNames) {
            giac::gen variable = parseText(name, ctx);
            if (variable.type != giac::_IDNT ||
                variable.print(ctx) != name) {
                result.status = MathEngineStatus::ParseError;
                result.diagnostic = "solve variable is not a free identifier: " + name;
                return result;
            }
            variables.push_back(variable);
        }

        giac::vecteur equationGens;
        giac::gen authoredLeft,authoredRight;
        bool containsTrig=false;
        equationGens.reserve(equations.size());
        for (const auto& equation : equations) {
            if (equation.lhs.empty() || equation.rhs.empty()) {
                result.status = MathEngineStatus::ParseError;
                result.diagnostic = "empty equation side";
                return result;
            }
            giac::gen lhs = parseText(equation.lhs, ctx);
            giac::gen rhs = parseText(equation.rhs, ctx);
            if(equations.size()==1){authoredLeft=lhs;authoredRight=rhs;}
            containsTrig=containsTrig||periodicSyntax(lhs)||periodicSyntax(rhs);
            if (giac::is_undef(lhs) || giac::is_undef(rhs)) {
                result.status = MathEngineStatus::ParseError;
                result.diagnostic = capture.text();
                if (result.diagnostic.empty())
                    result.diagnostic = "unable to parse equation side";
                return result;
            }
            lhs = giacinternal::prepare(lhs, ctx);
            rhs = giacinternal::prepare(rhs, ctx);
            if (authoredInDegrees) {
                int angleBudget = kSolveWalkBudget;
                lhs = explicitDegreeTrig(lhs, 0, angleBudget);
                angleBudget = kSolveWalkBudget;
                rhs = explicitDegreeTrig(rhs, 0, angleBudget);
            }
            equationGens.push_back(giac::symb_equal(lhs, rhs));
        }

        if(containsTrig)result.coverage=SolveCoverage::Representatives;
        if(containsTrig && equations.size()==1 && variables.size()==1 && policy==SolveDomainPolicy::RealOnly &&
           tryPeriodicSolve(ctx,authoredLeft,authoredRight,variables.front(),authoredInDegrees,generation,result))return result;

        const bool oldComplex = giac::complex_mode(ctx);
        const bool oldAngleRadians = giac::angle_radian(ctx);
        giac::complex_mode(policy == SolveDomainPolicy::RealAndComplex, ctx);
        giac::angle_radian(true, ctx);
        giac::vecteur raw;
        try {
            if (equationGens.size() == 1 && variables.size() == 1) {
                // TUTOR-ENGINE-01 probe: this vendored direct solve entry can
                // loop on unevaluated parser division nodes. Match the public
                // command's side evaluation while retaining authored syntax
                // separately for domain checks (whole equality eval loses it).
                struct QuotedSolveVariable {
                    giac::context* ctx;
                    size_t size;
                    QuotedSolveVariable(giac::context* c, const giac::gen& v)
                        : ctx(c), size(c->quoted_global_vars ? c->quoted_global_vars->size() : 0) {
                        if(c->quoted_global_vars)c->quoted_global_vars->push_back(v);
                    }
                    ~QuotedSolveVariable(){if(ctx->quoted_global_vars)ctx->quoted_global_vars->resize(size);}
                } quoted(ctx,variables.front());
                giac::gen left,right;
                splitEquality(equationGens.front(),left,right);
                const giac::gen canonical=giac::symb_equal(left.eval(1,ctx),right.eval(1,ctx));
                // WHY: pinned ksolve.cc first applies exp2pow(), then overwrites
                // that result when its input is an equality. For radical nodes
                // (sqrt, surd, x^(1/n)) this loses the normalization and returns
                // [] (sqrt(x)=3, surd(x,3)=-2). The public _solve path always
                // calls equal2diff BEFORE solve; match it for every equation.
                // Keep authored equations above for domain/candidate validation
                // and never use tutor answers here.
                const giac::gen solveInput=giac::equal2diff(canonical);
                raw = giac::solve(solveInput, variables.front(),
                                  policy == SolveDomainPolicy::RealAndComplex ? 1 : 0,
                                  ctx);
            } else {
                // WHY: the public _solve applies equal2diff to every equation
                // before gsolve; its linearity test and elimination expect
                // expressions. Fed raw equalities, nonlinear systems lost roots
                // (y=x^2,y=3x -> only (0,0)) or produced relations. Authored
                // equalities in equationGens stay untouched for verification.
                giac::vecteur differences;
                differences.reserve(equationGens.size());
                for (const auto& equation : equationGens)
                    differences.push_back(giac::equal2diff(equation));
                raw = giac::gsolve(
                    differences, giac::vecteur(variables.begin(), variables.end()),
                    policy == SolveDomainPolicy::RealAndComplex,
                    /*evalf_after=*/0, ctx);
            }
        } catch (...) {
            giac::complex_mode(oldComplex, ctx);
            giac::angle_radian(oldAngleRadians, ctx);
            throw;
        }
        giac::complex_mode(oldComplex, ctx);
        giac::angle_radian(oldAngleRadians, ctx);

        result.rawExactText = giac::gen(raw, giac::_LIST__VECT).print(ctx);
        result.diagnostic = capture.text();

        int undefBudget = kSolveWalkBudget;
        if (containsUndef(giac::gen(raw, giac::_LIST__VECT), 0, undefBudget)) {
            result.status = MathEngineStatus::Undefined;
            result.setKind = SolutionSetKind::Unsupported;
            if (result.diagnostic.empty())
                result.diagnostic = "Giac returned an undefined solution";
            return result;
        }
        if (raw.empty()) {
            result.status = MathEngineStatus::Ok;
            result.setKind = SolutionSetKind::NoSolution;
            return result;
        }

        std::vector<RawSolutionGroup> normalized;
        normalized.reserve(raw.size());
        for (const auto& rawItem : raw) {
            RawSolutionGroup group;
            bool excludedCandidate=false;
            if (variables.size() == 1) {
                giac::gen value;
                if (!unwrapSingleValue(rawItem, variables.front(), value)) {
                    result.status = MathEngineStatus::Unsupported;
                    result.setKind = SolutionSetKind::Unsupported;
                    result.diagnostic = "unsupported Giac equality solution shape";
                    return result;
                }
                group.values.push_back(value);
            } else if (!adaptSystemGroup(rawItem, variables, group)) {
                result.status = MathEngineStatus::Unsupported;
                result.setKind = SolutionSetKind::Unsupported;
                result.diagnostic = "unsupported Giac system solution shape";
                return result;
            }

            // EQUATIONS-APP-REBUILD-01: the pinned gsolve may return relations
            // even for a nonlinear system (x^2=1,y=x -> 1/(2*x),1/(2*x)).
            // A free identifier alone is not evidence of a solution family.
            // Validate a proposed family against the original, unsimplified
            // authored equations before allowing the AllValues classification.
            // All substitution/evaluation remains in Giac; no user bindings.
            struct VerificationScope {
                giac::context* ctx;
                bool angleWasRadians;
                size_t quotedSize;
                VerificationScope(giac::context* c, const std::vector<giac::gen>& vars)
                    : ctx(c), angleWasRadians(giac::angle_radian(c)),
                      quotedSize(c->quoted_global_vars ? c->quoted_global_vars->size() : 0) {
                    if(ctx->quoted_global_vars)
                        ctx->quoted_global_vars->insert(ctx->quoted_global_vars->end(),vars.begin(),vars.end());
                    // WHY: vector growth may throw; do it before changing angle
                    // state, since a failed constructor has no destructor.
                    giac::angle_radian(true,ctx);
                }
                ~VerificationScope() {
                    giac::angle_radian(angleWasRadians,ctx);
                    if(ctx->quoted_global_vars) ctx->quoted_global_vars->resize(quotedSize);
                }
            };
            {
                VerificationScope scope(ctx,variables);
                bool familyCandidate=false;
                for(const auto& value:group.values) {
                    int budget=kSolveWalkBudget;
                    familyCandidate=familyCandidate || containsAnyVariable(value,variables,0,budget);
                }
                for(const auto& original:equationGens) {
                    giac::gen lhs,rhs; splitEquality(original,lhs,rhs);
                    const giac::vecteur vars(variables.begin(),variables.end());
                    const giac::vecteur vals(group.values.begin(),group.values.end());
                    lhs=giac::eval(giac::subst(lhs,vars,vals,false,ctx),1,ctx);
                    rhs=giac::eval(giac::subst(rhs,vars,vals,false,ctx),1,ctx);
                    if(!familyCandidate && (giac::is_undef(lhs)||giac::is_undef(rhs)||giac::is_inf(lhs)||giac::is_inf(rhs))) {
                        excludedCandidate=true;
                        break;
                    }
                    if(familyCandidate && (giac::is_undef(lhs) || giac::is_undef(rhs) || !exactEquivalent(lhs,rhs,ctx))) {
                        result.status=MathEngineStatus::Unsupported;
                        result.setKind=SolutionSetKind::Unsupported;
                        result.groups.clear();
                        result.diagnostic="Giac output could not be verified against the original equations; no solution set is asserted";
                        return result;
                    }
                }
            }
            if(excludedCandidate)continue;

            for (auto& value : group.values) {
                try {
                    value = giac::ratnormal(value, ctx);
                } catch (...) {
                    // Keep Giac's exact solve value if normalization declines.
                }
                int solveBudget = kSolveWalkBudget;
                if (containsSolveCall(value, 0, solveBudget)) {
                    result.status = MathEngineStatus::Unsupported;
                    result.setKind = SolutionSetKind::Unsupported;
                    result.diagnostic = "Giac left the solve operation unevaluated";
                    return result;
                }
                int variableBudget = kSolveWalkBudget;
                if (containsAnyVariable(value, variables, 0, variableBudget)) {
                    result.status = MathEngineStatus::Ok;
                    result.setKind = SolutionSetKind::AllValues;
                    result.groups.clear();
                    return result;
                }
                double realValue = 0.0;
                std::string approximateText;
                if (realApproximation(value, ctx, realValue,
                                      approximateText)) {
                    group.realOrder.push_back(realValue);
                } else {
                    group.allReal = false;
                }
            }
            group.exactOrder = rawGroupKey(group, ctx);
            normalized.push_back(std::move(group));
        }

        std::stable_sort(normalized.begin(), normalized.end(),
                         [](const RawSolutionGroup& a,
                            const RawSolutionGroup& b) {
                             // WHY: numeric approximations are used only as
                             // ordering keys; the retained/displayed values
                             // remain Giac's exact gens. This gives natural,
                             // stable order for real roots such as 30,150
                             // without reconstructing exact data from doubles.
                             if (a.allReal != b.allReal)
                                 return a.allReal;  // real groups first
                             if (a.allReal) {
                                 return std::lexicographical_compare(
                                     a.realOrder.begin(), a.realOrder.end(),
                                     b.realOrder.begin(), b.realOrder.end());
                             }
                             return a.exactOrder < b.exactOrder;
                         });
        std::vector<RawSolutionGroup> unique;
        unique.reserve(normalized.size());
        for (auto& group : normalized) {
            bool duplicate = false;
            for (const auto& accepted : unique) {
                if (sameRawGroup(group, accepted, ctx)) {
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate) unique.push_back(std::move(group));
        }

        result.groups.reserve(unique.size());
        for (const auto& rawGroup : unique) {
            StructuredSolutionGroup group;
            group.values.reserve(rawGroup.values.size());
            for (size_t i = 0; i < rawGroup.values.size(); ++i) {
                StructuredSolution solution;
                solution.variable = variableNames[i];
                solution.exactText = rawGroup.values[i].print(ctx);
                int treeBudget = kTreeNodeBudget;
                genToNode(rawGroup.values[i], ctx, solution.exactValue, 0,
                          treeBudget);
                recordStructuredTree(solution.exactValue);
                solution.hasApproximateReal = realApproximation(
                    rawGroup.values[i], ctx, solution.approximateReal,
                    solution.approximateText);
                group.values.push_back(std::move(solution));
            }
            result.groups.push_back(std::move(group));
        }
        result.status = MathEngineStatus::Ok;
        result.setKind = result.groups.empty()?SolutionSetKind::NoSolution:SolutionSetKind::Solutions;
        return result;
    } catch (const giacinternal::IntegerError& e) {
        return solveFailure(MathEngineStatus::EvaluationError,giacinternal::problemText(e.problem));
    } catch (const std::bad_alloc&) {
        return solveFailure(MathEngineStatus::OutOfMemory);
    } catch (const std::exception& e) {
        return solveFailure(MathEngineStatus::EvaluationError,e.what());
    } catch (...) {
        return solveFailure(MathEngineStatus::EvaluationError,"unknown Giac solve exception");
    }
    return result;
}

} // namespace

StructuredSolveResult GiacEngine::solveStructured(
    const SolveEquation& equation, const std::string& variable,
    SolveDomainPolicy policy) {
#ifdef NATIVE_SIM
    ++g_runtimeDiagnostics.structuredSolves;
#endif
    CallGuard guard(_inCall);
    if (!guard.entered()) return rejectedSolveReentrant();
    if (!begin()) {
        StructuredSolveResult result;
        result.status = MathEngineStatus::OutOfMemory;
        result.diagnostic = "Giac context initialization failed";
        return result;
    }
    try {
        syncAngleMode(_state->ctx);
        return runStructuredSolve(_state->ctx, {equation}, {variable}, policy,_generation);
    } catch(const std::bad_alloc&) {return solveFailure(MathEngineStatus::OutOfMemory);}
}

bool GiacEngine::periodicAnswerCurrent(const StructuredSolveResult& answer) {
    if(answer.origin!=SolveOrigin::GiacAllTrig)return true;
    if(answer.engineGeneration!=_generation||answer.degrees!=numos::angleModeIsDeg())return false;
    CallGuard guard(_inCall);if(!guard.entered()||!begin())return false;
    try {
        for(const auto& f:answer.families)if(_state->ctx->tabptr&&_state->ctx->tabptr->find(f.variable.c_str())!=_state->ctx->tabptr->end())return false;
        for(const auto& b:answer.bindings)if(parseText(b.name,_state->ctx).eval(1,_state->ctx).print(_state->ctx)!=b.value)return false;}
    catch(...){return false;}return true;
}
SetComparison GiacEngine::comparePeriodicSets(const std::vector<AffinePeriodicFamily>& left,
                                             const std::vector<AffinePeriodicFamily>& right) {
    CallGuard guard(_inCall);if(!guard.entered()||!begin())return SetComparison::Unknown;
    try {DiagnosticCapture capture(_state->ctx);return comparePeriodic(_state->ctx,left,right);}
    catch(...){return SetComparison::Unknown;}
}
#ifdef NATIVE_SIM
void GiacEngine::debugPeriodicFault(unsigned fault){g_periodicFault=fault;}
uint64_t GiacEngine::debugPeriodicContextState() const {
    if(!_state||!_state->ctx)return 0;
    auto* c=_state->ctx;
    return uint64_t(giac::all_trig_sol(c))|uint64_t(giac::angle_radian(c))<<1|
        uint64_t(giac::complex_mode(c))<<2|
        uint64_t(c->quoted_global_vars?c->quoted_global_vars->size():0)<<8;
}
#endif

StructuredSolveResult GiacEngine::solveSystemStructured(
    const std::vector<SolveEquation>& equations,
    const std::vector<std::string>& solveVariables,
    SolveDomainPolicy policy) {
#ifdef NATIVE_SIM
    ++g_runtimeDiagnostics.structuredSolves;
#endif
    CallGuard guard(_inCall);
    if (!guard.entered()) return rejectedSolveReentrant();
    if (!begin()) {
        StructuredSolveResult result;
        result.status = MathEngineStatus::OutOfMemory;
        result.diagnostic = "Giac context initialization failed";
        return result;
    }
    syncAngleMode(_state->ctx);
    return runStructuredSolve(_state->ctx, equations, solveVariables, policy,_generation);
}

#ifdef NUMOS_GIAC_HOST_HARNESS
bool GiacEngine::debugStructuredSolveAdapterForms() {
    CallGuard guard(_inCall);
    if (!guard.entered() || !begin()) return false;

    giac::context* ctx = _state->ctx;
    const giac::gen x(giac::identificateur("x"));
    const giac::gen y(giac::identificateur("y"));

    // Single-value adapter: [[x=2]] -> 2.
    const giac::gen xEquality = giac::symb_equal(x, giac::gen(2));
    giac::vecteur nestedOnceItems;
    nestedOnceItems.push_back(xEquality);
    const giac::gen nestedOnce(nestedOnceItems, giac::_LIST__VECT);
    giac::vecteur nestedTwiceItems;
    nestedTwiceItems.push_back(nestedOnce);
    const giac::gen nestedTwice(nestedTwiceItems, giac::_LIST__VECT);
    giac::gen singleValue;
    if (!unwrapSingleValue(nestedTwice, x, singleValue) ||
        !exactEquivalent(singleValue, giac::gen(2), ctx)) {
        return false;
    }

    // System adapter: equality order is deliberately y,x; output must follow
    // the requested UI order x,y.
    giac::vecteur equalitySystemItems;
    equalitySystemItems.push_back(giac::symb_equal(y, giac::gen(1)));
    equalitySystemItems.push_back(giac::symb_equal(x, giac::gen(2)));
    const giac::gen equalitySystem(equalitySystemItems, giac::_LIST__VECT);
    RawSolutionGroup group;
    const std::vector<giac::gen> variables{x, y};
    return adaptSystemGroup(equalitySystem, variables, group) &&
           group.values.size() == 2 &&
           exactEquivalent(group.values[0], giac::gen(2), ctx) &&
           exactEquivalent(group.values[1], giac::gen(1), ctx);
}

StructuredResultDiagnostics
GiacEngine::debugStructuredResultDiagnostics() const {
    return g_structuredDiagnostics;
}

void GiacEngine::debugResetStructuredResultDiagnostics() {
    g_structuredDiagnostics = StructuredResultDiagnostics{};
}

void GiacEngine::debugRecordStructuredResultLayout(uint16_t width,
                                                   uint16_t height) {
    g_structuredDiagnostics.maximumRenderedWidth = std::max(
        g_structuredDiagnostics.maximumRenderedWidth, width);
    g_structuredDiagnostics.maximumRenderedHeight = std::max(
        g_structuredDiagnostics.maximumRenderedHeight, height);
}
#endif

MathEngineResult GiacEngine::assign(const char* name,
                                    const char* valueExpression) {
    MathEngineResult bad;
    bad.status = MathEngineStatus::ParseError;
    if (!name || !*name || !valueExpression || !*valueExpression) {
        bad.diagnostic = "assign: empty name or value";
        return bad;
    }
    if (!enginecontract::isPlainIdentifier(name)) {
        bad.diagnostic = "assign: name is not a plain identifier";
        return bad;
    }
    std::string stmt;
    stmt.reserve(std::strlen(name) + std::strlen(valueExpression) + 8);
    stmt += name;
    stmt += ":=(";
    stmt += valueExpression;
    stmt += ")";

    CallGuard guard(_inCall);
    if (!guard.entered()) return rejectedReentrant();
    if (!begin()) {
        MathEngineResult r;
        r.status = MathEngineStatus::OutOfMemory;
        r.diagnostic = "Giac context initialization failed";
        return r;
    }
    syncAngleMode(_state->ctx);
    MathEngineResult result = runTextual(_state->ctx, stmt.c_str(), /*simplifyMode=*/false, nullptr, nullptr, nullptr, nullptr,
                                         /*calculationPolicy=*/false, /*integerRules=*/false);   // it was computed with them
    LongTask::Whole whole;
    auto& kept = _state->assigned;
    auto it = std::find_if(kept.begin(), kept.end(), [&](const auto& a) { return a.first == name; });
    if (it == kept.end()) it = kept.insert(it, {name, ""});
    it->second = valueExpression;
    return result;
}

CompiledExpression GiacEngine::compileNumeric(const char* expression,
                                              const char* variable,
                                              bool strictVariables) {
    CompiledExpression handle;
    handle._impl = new CompiledExpression::Impl();
    handle._impl->generation = _generation;

    CallGuard guard(_inCall);
    if (!guard.entered()) {
        handle._impl->diag = "GiacEngine is non-reentrant: nested call rejected";
        return handle;
    }
    if (!begin() || !expression || !*expression || !variable || !*variable) {
        handle._impl->diag = "invalid input or Giac context unavailable";
        return handle;
    }
    syncAngleMode(_state->ctx);
    try {
        DiagnosticCapture capture(_state->ctx);
        handle._impl->var = giac::gen(giac::identificateur(variable));
#ifdef NUMOS_MATH_HEADLESS_WASM
        handle._impl->variableName = variable;
#endif
        giac::gen parsed = parseText(std::string(expression), _state->ctx);
        if (giac::is_undef(parsed)) {
            handle._impl->diag = capture.text();
            if (handle._impl->diag.empty())
                handle._impl->diag = parsed.print(_state->ctx);
            return handle;
        }
        if (strictVariables) {
            // Grapher contract: no free identifier beyond the sampling
            // variable, and NO context eval() — retaining the raw parse means
            // a context assignment (x:=5) or a DEG-folded constant can never
            // be baked into the handle. Angle mode therefore only matters at
            // evaluateNumeric() time. The integer rules are only checked.
            giacinternal::prepare(parsed, _state->ctx);
            std::string offender;
            int budget = 4096;
            if (findDisallowedIdent(parsed, &handle._impl->var, 1, 0, budget,
                                    offender, _state->ctx)) {
                handle._impl->diag = "unknown variable: " + offender;
                return handle;
            }
            handle._impl->expr = parsed;
        } else {
            // One symbolic normalization up front; samples reuse the DAG.
            handle._impl->expr =
                giac::eval(giacinternal::prepare(parsed, _state->ctx), giac::eval_level(_state->ctx), _state->ctx);
            if (giac::is_undef(handle._impl->expr)) {
                handle._impl->diag = capture.text();
                return handle;
            }
        }
        handle._impl->parsedOk = true;
#ifdef NATIVE_SIM
        ++g_runtimeDiagnostics.retainedCompiles;
        ++g_runtimeDiagnostics.liveRetainedHandles;
#endif
    } catch (const giacinternal::IntegerError& e) {
        handle._impl->diag = giacinternal::problemText(e.problem);
    } catch (const std::exception& e) {
        handle._impl->diag = e.what();
    } catch (...) {
        handle._impl->diag = "unknown Giac exception";
    }
    return handle;
}

CompiledExpression GiacEngine::compileNumeric2D(const char* expression,
                                                const char* variableA,
                                                const char* variableB) {
    CompiledExpression handle;
    handle._impl = new CompiledExpression::Impl();
    handle._impl->generation = _generation;

    CallGuard guard(_inCall);
    if (!guard.entered()) {
        handle._impl->diag = "GiacEngine is non-reentrant: nested call rejected";
        return handle;
    }
    if (!begin() || !expression || !*expression ||
        !variableA || !*variableA || !variableB || !*variableB ||
        std::strcmp(variableA, variableB) == 0) {
        handle._impl->diag = "invalid input or Giac context unavailable";
        return handle;
    }
    syncAngleMode(_state->ctx);
    try {
        DiagnosticCapture capture(_state->ctx);
        handle._impl->var  = giac::gen(giac::identificateur(variableA));
        handle._impl->var2 = giac::gen(giac::identificateur(variableB));
#ifdef NUMOS_MATH_HEADLESS_WASM
        handle._impl->variableName = variableA;
        handle._impl->variableName2 = variableB;
#endif
        handle._impl->twoVars = true;
        giac::gen parsed = parseText(std::string(expression), _state->ctx);
        if (giac::is_undef(parsed)) {
            handle._impl->diag = capture.text();
            if (handle._impl->diag.empty())
                handle._impl->diag = parsed.print(_state->ctx);
            return handle;
        }
        giacinternal::prepare(parsed, _state->ctx);
        // Always strict (see compileNumeric strictVariables): raw parse
        // retained, only the two sampling variables may appear free.
        const giac::gen allowed[2] = { handle._impl->var, handle._impl->var2 };
        std::string offender;
        int budget = 4096;
        if (findDisallowedIdent(parsed, allowed, 2, 0, budget, offender,
                                _state->ctx)) {
            handle._impl->diag = "unknown variable: " + offender;
            return handle;
        }
        handle._impl->expr = parsed;
        handle._impl->parsedOk = true;
#ifdef NATIVE_SIM
        ++g_runtimeDiagnostics.retainedCompiles;
        ++g_runtimeDiagnostics.liveRetainedHandles;
#endif
    } catch (const giacinternal::IntegerError& e) {
        handle._impl->diag = giacinternal::problemText(e.problem);
    } catch (const std::exception& e) {
        handle._impl->diag = e.what();
    } catch (...) {
        handle._impl->diag = "unknown Giac exception";
    }
    return handle;
}

// Shared result classification for the retained-sample evaluators: real
// doubles and signed infinities are samples; anything else (undef, unsigned
// infinity, complex, symbolic residue) is an honest rejection.
static bool classifyNumericResult(const giac::gen& num, double& out) {
    if (num.type == giac::_DOUBLE_) {
        out = num._DOUBLE_val;
        return true;
    }
    // Preserve pole behavior: signed infinities are legitimate samples.
    if (num == giac::plus_inf) {
        out = INFINITY;
        return true;
    }
    if (num == giac::minus_inf) {
        out = -INFINITY;
        return true;
    }
    return false;  // symbolic residue / undef / unsigned infinity
}

bool GiacEngine::evaluateNumeric(const CompiledExpression& expr, double x,
                                 double& out) {
#ifdef NATIVE_SIM
    ++g_runtimeDiagnostics.numericSamples;
#endif
    out = NAN;
    if (!expr.valid() || expr._impl->twoVars) return false;

    CallGuard guard(_inCall);
    if (!guard.entered()) return false;
    if (!begin()) return false;
    syncAngleMode(_state->ctx);
    try {
#ifdef NUMOS_MATH_HEADLESS_WASM
        // Recreate the identifier at sample time. The isolated khicas Wasm
        // link can otherwise retain a parser-owned identifier instance whose
        // address does not alias the separately constructed compile-time key.
        const giac::gen variable(
            giac::identificateur(expr._impl->variableName));
        giac::gen sub = giac::subst(expr._impl->expr, variable,
                                    giac::gen(x), false, _state->ctx);
#else
        giac::gen sub = giac::subst(expr._impl->expr, expr._impl->var,
                                    giac::gen(x), false, _state->ctx);
#endif
        giac::gen num = giac::evalf_double(sub, 1, _state->ctx);
        return classifyNumericResult(num, out);
    } catch (...) {
        return false;
    }
}

bool GiacEngine::evaluateNumeric2D(const CompiledExpression& expr, double a,
                                   double b, double& out) {
#ifdef NATIVE_SIM
    ++g_runtimeDiagnostics.numericSamples;
#endif
    out = NAN;
    if (!expr.valid() || !expr._impl->twoVars) return false;

    CallGuard guard(_inCall);
    if (!guard.entered()) return false;
    if (!begin()) return false;
    syncAngleMode(_state->ctx);
    try {
#ifdef NUMOS_MATH_HEADLESS_WASM
        // Simultaneous substitution of both sampling variables — the shared
        // context is never written, so a stored x/y value cannot capture the
        // graph variables and no per-sample assignment state accumulates.
        // Both replacements are numeric and the authored variables are
        // distinct, so sequential substitution is semantically simultaneous.
        // The scalar overload also avoids a khicas/Emscripten vector-subst
        // no-op observed in the isolated headless link.
        const giac::gen variableA(
            giac::identificateur(expr._impl->variableName));
        const giac::gen variableB(
            giac::identificateur(expr._impl->variableName2));
        giac::gen sub = giac::subst(expr._impl->expr, variableA,
                                    giac::gen(a), false, _state->ctx);
        sub = giac::subst(sub, variableB, giac::gen(b), false,
                          _state->ctx);
#else
        giac::vecteur vars(2), vals(2);
        vars[0] = expr._impl->var;  vars[1] = expr._impl->var2;
        vals[0] = giac::gen(a);     vals[1] = giac::gen(b);
        giac::gen sub = giac::subst(expr._impl->expr, vars, vals, false,
                                    _state->ctx);
#endif
        giac::gen num = giac::evalf_double(sub, 1, _state->ctx);
        return classifyNumericResult(num, out);
    } catch (...) {
        return false;
    }
}

#ifdef NATIVE_SIM
GiacRuntimeDiagnostics GiacEngine::runtimeDiagnostics() const {
    GiacRuntimeDiagnostics diagnostics = g_runtimeDiagnostics;
    diagnostics.generation = _generation;
    return diagnostics;
}
#endif

// ---------------------------------------------------------------------------
// Transition access for the legacy GiacBridge UART path
// ---------------------------------------------------------------------------

namespace giacinternal {

giac::context* sharedContext() {
    if (!GiacEngine::instance().begin()) return nullptr;
    return s_sharedCtx;
}

} // namespace giacinternal

#include "../tutor/Messages.inc"
#include "GiacTutor.inc"

} // namespace numos
