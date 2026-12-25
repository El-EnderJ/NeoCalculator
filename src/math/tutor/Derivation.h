// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "TraceAllocator.h"
#include "Locale.h"
#include "../PeriodicMath.h"
#include <array>
#include <cstdint>
#include <string>
#include <memory>

namespace numos { struct EngineResultNode; }

namespace numos::tutor {
// Stable, engine-neutral wire model. Mathematical strings use the existing
// Giac serialization grammar; translated text is NEVER parsed as mathematics.
enum class Verdict : uint8_t { Unknown, Verified, Rejected };
enum class Status : uint8_t { Unsupported, Partial, Complete, CheckFailed, ReconciliationFailed };
enum class Relation : uint8_t {
    Equivalent,
    Candidates,
    ExhaustiveSplit,
    Rejection,
    Terminal,
    Approximation
};
enum class Rule : uint8_t {
    Domain,
    SubstituteValues,
    Expand,
    Collect,
    SwapSides,
    AddBoth,
    DivideBoth,
    ClearDenominators,
    Factor,
    SquareRoots,
    QuadraticFormula,
    ZeroProduct,
    RejectCandidate,
    AlreadySolved,
    Identity,
    Contradiction,
    Finish,
    RowSwap,
    RowScale,
    RowAdd,
    SystemFinish,
    RangeCondition, AbsCases, RadicalCandidates, NonnegativeImpossible,
    CheckOriginal, RejectOriginal, DuplicateCandidate, RadicandDomain,
    PositiveDomain, BaseDomain, ExpRange, ExpInjective, ExpInverse, ExpExactPower,
    LogInverse, LogInjective, PositiveImpossible,
    TrigRange, TrigPrincipal, TrigFamilies, FamilyShift, FamilyDivide,
    FamilyNormalize, FamilyFinish, TrigImpossible,
    SubstitutionDefine, SubstitutionRewrite, SubstitutionAuxiliary,
    SubstitutionReject, SubstitutionPullback, SubstitutionFinish, SquarePreimage
};
enum class Message : uint8_t {
    Domain,
    SubstituteValues,
    Expand,
    Collect,
    SwapSides,
    Add,
    Subtract,
    Divide,
    ClearDenominators,
    Factor,
    SquareRoots,
    QuadraticFormula,
    ZeroProduct,
    RejectCandidate,
    AlreadySolved,
    Identity,
    ConditionalIdentity,
    Contradiction,
    NoRealRoots,
    Finish,
    RowSwap,
    RowScale,
    RowAdd,
    RowSubtract,
    UniqueSystem,
    DependentSystem,
    InconsistentSystem,
    Unsupported,
    Partial,
    CheckFailed,
    ReconciliationFailed,
    RepeatedFactor,
    EmptyAfterExclusions,
    RowAddUnit,
    RowSubtractUnit,
    Alternative,
    ActiveAlternative,
    RejectedAlternative,
    EquationRow,
    FormulaUnavailable,
    AddCollect,
    SubtractCollect,
    AddZeroRight,
    SubtractZeroRight,
    AddDisplayedIsolate,
    SubtractDisplayedIsolate,
    AddDisplayedZeroRight,
    SubtractDisplayedZeroRight,
    AddSystem,
    SubtractSystem,
    AddDisplayedSystem,
    SubtractDisplayedSystem,
    DivideSquare,
    DivideDisplayed,
    DivideDisplayedSquare,
    SquareRootZero,
    RowScaleDisplayed,
    RowAddScaled,
    RowSubtractScaled,
    ViewStep, ViewSummary, ViewStart, ViewSolutions, ViewNoSolution, ViewFamily,
    ViewAlready, ViewIdentity, ViewGuidedHint, ViewSummaryHint,
    ViewBefore, ViewAfter, ViewRestrictions, ViewOperand, ViewUnchangedCase,
    ViewSolutionNumber, ViewSystemTogether, ViewVerified, ViewPartial,
    ViewCoefficients, ViewDiscriminant, ViewFormula, ViewSubstitution,
    ViewMatchCoefficients, ViewComputeDiscriminant, ViewUseFormula, ViewReadRoots,
    ViewStandardForm, ViewCoefficientValues, ViewDefinition, ViewEvaluated,
    ViewStartingSystem, ViewStartEquation, ViewOriginal, ViewCurrent, ViewUnavailable,
    ViewExpand, ViewCollect, ViewBalance, ViewDivide, ViewClear, ViewFactor,
    ViewSquareRoots, ViewCases, ViewCheckCandidate, ViewRowSwap, ViewRowScale,
    ViewRowAdd, ViewSavedValues, ViewDomain, ViewSolveFirst, ViewZeroRight,
    AbsRange, RadicalRange, RadicalDomain, AbsCases, AbsZero, RadicalSquare,
    AbsImpossible, RadicalImpossible, OriginalWorks, OriginalFails,
    SignFails, RadicandFails, DuplicateValue,
    AbsAdd, AbsSubtract, AbsDivide, RadicalAdd, RadicalSubtract, RadicalDivide,
    ViewSign, ViewAbsCases, ViewSquareBoth, ViewOriginalCheck, ViewEmptyCase,
    ViewSubcase, ViewActiveSubcase, ViewRejectedSubcase,
    ViewCandidates, ViewReadCandidates,
    LogDomain, BaseValid, ExpRange, ExpInjective, ExpInverse, ExpBaseInverse,
    ExpExactPower, LogInverse, LogBaseInverse, LogInjective, PositiveImpossible,
    TransAdd, TransSubtract, TransDivide, LogDomainFails,
    ViewInjective, ViewInverse, ViewExactPower,
    ViewAddAmount, ViewSubtractAmount, ViewDivideAmount,
    TrigRange, TrigPrincipal, SineFamilies, CosineFamilies, TangentFamilies,
    FamilyShift, FamilyDivide, FamilyNormalize, FamilyFinish, TrigImpossible,
    ViewPeriodic, ViewInteger, ViewFamilyNumber, ViewPrincipal, ViewRange, ViewRepresentatives,
    TangentDomain, ViewDegreeConvention, ViewRepresentativesTitle,
    ViewPeriodicAgreement, ViewPeriodicIndependent, ViewPeriodicResults, ViewOr,
    ViewSteps, ViewResult, ViewResultHint, ViewPeriodicHint, ViewResultPagesHint, ViewRecoveryHint, ViewSolveAgain, ViewInvalidEquation, ViewUnresolved, ViewNoMemory, ViewSolveFailed, ViewSolveError, ViewPresentationUnavailable, ViewNoComplex, ViewNoReal, ViewConditionalFamily, ViewDependentSystem, ViewTuple2, ViewTuple3, ViewFamilyRelations, ViewUnresolvedExclusions, ViewConditionalIdentity, ViewConditionalExplanation, ViewAllValues, ViewEveryComplex, ViewEveryReal, ViewUnresolvedResult, ViewNumericalCandidates, ViewNumericalNote, ViewCandidateNumber, ViewExactText, ViewDisplayLimit, ViewPageReal, ViewPageComplex, ViewCountRealOne, ViewCountRealMany, ViewCountComplexOne, ViewCountComplexMany, ViewLanguage, ViewEnglish, ViewSpanish,
    ViewSolving, ViewWait, ViewSettingsHint,
    SubstitutionDefine, SubstitutionRewrite, SubstitutionAuxiliary,
    SubstitutionRejectSquare, SubstitutionRejectExp, SubstitutionRejectTrig,
    SubstitutionPullback, SubstitutionFinish, SubstitutionSquare,
    ViewAuxiliary, ViewPullback, ViewSubstitutionRange,
    ViewDefineSubstitution, ViewAuxiliaryEquation, ViewAuxiliaryNumber,
    ViewReturnEquation, SubstitutionFinishEmpty, ViewPeriodicGroupsHint, ViewPeriodicPage,
    ViewNoUnknown,
    Count
};
enum class ParameterKind : uint8_t { Expression, Variable, Row, Integer };
struct Parameter {
    ParameterKind kind = ParameterKind::Expression;
    std::string value;
};
struct Equation {
    std::string lhs, rhs;
};
struct Binding {
    std::string variable, value;
};
struct Snapshot {
    Vector<Equation> authored;
    Vector<std::string> variables;
    Vector<Binding> bindings;
    Vector<Binding> contextValues; // solve-variable assignments/assumptions, never overwritten
    uint32_t inputEpoch = 0, engineGeneration = 0;
    bool complex = false, degrees = false;
    // Only private composition children carry a scope. Public requests cannot
    // author an auxiliary by spelling its display letter.
    uint64_t parentScope = 0;
    uint8_t childRole = 0; // 1: auxiliary t, 2: pullback, 3: affine-square pullback
};
struct Path {
    uint8_t equation = 0, side = 0;
    Vector<uint8_t> children;
};
enum class ConditionKind : uint8_t { Nonzero, Nonnegative, Positive, NotOne };
enum class ConditionRole : uint8_t { Denominator, Radicand, IsolatedRange, LogArgument, ExponentialBase, LogarithmBase, ExponentialTarget, TangentPole, AuxiliaryRange };
struct Condition {
    std::string nonzero;
    Path source;
    ConditionKind kind = ConditionKind::Nonzero;
    ConditionRole role = ConditionRole::Denominator;
    uint16_t sourceState = 0;
    Verdict verification = Verdict::Unknown;
    // Shared immutable typed mathematical value; no Giac type/context lifetime.
    // Legacy denominator records retain their existing canonical representation.
    std::shared_ptr<const EngineResultNode> expression;
};
bool sameCondition(const Condition& a, const Condition& b);
enum class BranchStatus : uint8_t { Active, Rejected, Empty, Duplicate };
struct Branch {
    uint8_t id = 0;
    BranchStatus status = BranchStatus::Active;
    Vector<Equation> equations;
    uint8_t origin = 0;
    Verdict originalCheck = Verdict::Unknown;
};
// The binder has local scope identified by the complete snapshot fingerprint.
// No parameter spelling or Giac identifier occurs in the semantic family.
using IntegerDomain = numos::IntegerDomain;
struct PeriodicFamily : numos::AffinePeriodicFamily {
    uint16_t theoremStep = 0;
    uint8_t theoremBranch = 0;
    Verdict originalCheck = Verdict::Unknown;
};
bool sameFamilies(const Vector<PeriodicFamily>& a, const Vector<PeriodicFamily>& b);
enum class Conclusion : uint8_t { None, Finite, Empty, Identity, Family, Periodic };
struct State {
    Vector<Branch> branches;
    Vector<Condition> conditions;
    Vector<PeriodicFamily> families; // at most two; never finite root samples
    uint8_t periodicStage = 0;
    Conclusion conclusion = Conclusion::None;
    uint64_t fingerprint = 0;
};
struct Step {
    Rule rule = Rule::Collect;
    Relation relation = Relation::Equivalent;
    uint16_t before = 0, after = 0;
    uint8_t branch = 0, row = 0, otherRow = 0;
    std::string operand;             // exact declared operation, including sign
    Vector<std::string> auxiliaries; // factors or a,b,c,discriminant
    Vector<Path> affected;
    Vector<uint8_t> prerequisites, introduced, discharged;
    Message explanation = Message::Collect;
    Vector<Parameter> parameters;
    uint16_t group = 0;        // contiguous verified primitives, detail retained
    Vector<uint16_t> substeps; // optional references; primitive plans leave empty
    Verdict verification = Verdict::Unknown;
    // Lift an EXISTING polynomial primitive into one nonlinear case. The
    // checker projects that case and independently replays the original rule.
    uint16_t caseStart = UINT16_MAX;
    uint8_t caseBranch = 0;
};
struct Limits {
    static constexpr unsigned steps = 48, branches = 4, equations = 3;
    static constexpr unsigned conditions = 8, depth = 20, sourceNodes = 160;
    static constexpr unsigned sourceBytes = 512, expressionBytes = 512;
    // Full replay of dense rational 3x3 elimination needs more calls than a
    // single equation. This bounds BOTH construction checks and final replay.
    static constexpr unsigned retainedBytes = 64 * 1024, symbolicCalls = 4096;
};
struct Metrics {
    uint32_t retainedBytes = 0, symbolicCalls = 0, elapsedMicros = 0, vectorHeapBytes = 0,
             peakVectorHeapBytes = 0;
};
struct Composition;
struct Derivation {
    Snapshot input;
    Vector<State> states;
    Vector<Step> steps;
    Status status = Status::Unsupported;
    Verdict validity = Verdict::Unknown, completeness = Verdict::Unknown,
            candidates = Verdict::Unknown, reconciliation = Verdict::Unknown;
    Metrics metrics;
    std::string diagnostic; // developer diagnostic; UI uses semantic status key
    std::shared_ptr<Composition> composition; // absent in every existing method
};
struct Preimage {
    std::string value;
    uint8_t child = 0; // 0 means a checked range rejection; child 0 is auxiliary
    Verdict range = Verdict::Unknown;
};
struct Composition {
    uint64_t scope = 0;
    uint16_t auxiliaryId = 1;
    uint8_t kind = 0;
    uint8_t sourceSide = 0;
    std::string definition;
    std::array<std::string,3> coefficients;
    Vector<Condition> originalConditions, auxiliaryConditions;
    Vector<Derivation> children; // one auxiliary and at most two pullbacks
    Vector<Preimage> preimages;
};
const char *ruleId(Rule rule);
const char *messageKey(Message key);
// Allocation-free localized fallback for a zero-parameter recovery message.
const char *messageFallback(Message key, Locale locale = Locale::English);
const char *messageSchema(Message key);
bool hasTranslation(Message key, Locale locale);
std::string explain(Message key, const Vector<Parameter> &parameters,
                    Locale locale = Locale::English);
bool validateMessage(Message key, const Vector<Parameter> &parameters);
bool validateCatalogs();
uint64_t fingerprint(const State &state);
uint64_t fingerprint(const Snapshot &snapshot);
size_t retainedBytes(const Derivation &trace);
std::string replayJson(const Derivation &trace, Locale locale = Locale::English);
} // namespace numos::tutor
