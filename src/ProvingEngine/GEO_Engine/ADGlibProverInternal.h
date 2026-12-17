// ADGlibProverInternal.h: the types, variables and functions the files of the prover's core share
// (ADGlibProver, ADGlibPreprocessing, ADGlibRuleCompiler, ADGlibSaturation, ADGlibProofExtraction).
#ifndef ADGLIBPROVERINTERNAL_H
#define ADGLIBPROVERINTERNAL_H

#include <pthread.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cctype>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <new>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include "ADGlibProver.h"
#include "ADGlibProof.h"
#include "ADGlibSpecification2Diagram.h"
#include "ADGlibSignature.h"

namespace adglib {

using latex::esc;

class ProverRun;

// ------------------------------------------------------------------------------------------------------------------
// Options
// The limits of the search (set by proveOnce from the options)
struct SearchLimits {
    double timeLimit = 60.0;   // seconds
    int firstLevelCap = 8, levelCapStep = 2;   // iterative deepening over the level, used only when case splits occur
    long maxElements = 3000000;   // past it: ResourceOut
    // a rule whose matching in a round exceeds its binding bound is deferred to the next level (after everything else
    // at this level), with the bound multiplied by bindingsGrowth; past bindingsMax: ResourceOut
    static constexpr long bindingsFirstRound = 10000, bindingsMax = 20000000, bindingsGrowth = 4;
    chrono::steady_clock::time_point startTime;
    double elapsedSeconds() const { return chrono::duration<double>(chrono::steady_clock::now() - startTime).count(); }
};
static const int NEVER = 1 << 29;

// ---------------------------------------------------------------------------------------------------------------------

// ------------------------------------------------------------------------------------------------------------------
// Symbols and rules

// ---------------------------------------------------------------------------------------

struct Atom {
    int rel;
    vector<int> a;
};   // a: rule variables

// ---------------------------------------------------------------------------------------

struct Disjunct {
    vector<int> exvars;
    vector<Atom> atoms;
    vector<pair<int, int>> eqs;
    bool isFalse = false;
};

// ---------------------------------------------------------------------------------------

class Rule {
public:
    string name;
    int nvars = 0;
    vector<Atom> prem;   // joins (function atoms included)
    vector<Atom> create;   // conclusion function atoms (lookup or create), in order
    vector<Disjunct> concl;   // one disjunct = Horn
    vector<int> domainVars;   // variables bound by enumerating the domain
    vector<char> singleton;   // premise variables occurring once (existence checks)
    bool trigger = false;   // from a premise-free equation: premises are only triggers
    int minCreateW = 0;   // the level from which the rule can fireIfNew (see postponement)
    int axiom = -1;   // proofs: index into axiomList
    vector<pair<string, int>> vars;   // proofs: axiom variable -> rule variable
    vector<pair<int, TermP>> abs;   // proofs: abstracted term f(X1..Xn) -> rule variable

    void renameVariable(int from, int to);   // (premise equalities t1 = t2 merge their output variables)
};

// ---------------------------------------------------------------------------------------

// The symbols of a run: predicates and functions (a function f/n is a relation of arity n + 1, the last column its
// value), the sorts of their arguments, and the definitions of the elements (for proofs)
struct Relation {
    string name;
    int arity;
    bool isFun;
};

// ---------------------------------------------------------------------------------------

struct ElementDefinition {
    int kind = -1;
    string name;
    int rel = -1;
    vector<int> args;
};   // kind 0: constant, 1: f(args), 2: witness

// ---------------------------------------------------------------------------------------

class Signature {
public:
    vector<Relation> relations;
    map<pair<string, int>, int> relationIndex;   // (name/f or name/p, arity) -> index in relations
    vector<vector<int>> argumentSorts;   // per relation: the sort of each argument
    // Variables only in a conclusion range over all elements of their sort (also terms such as inverse(b)) in
    // single-sorted problems and in problems without a conjecture (refutation, e.g. cnf); otherwise (ADGlib) only over
    // the domain (the conjecture's points and witnesses): over all elements, ADGlib problems time out.
    bool matchOverAllElements = false;
    vector<ElementDefinition> elementDefinitions;   // per element: how it was made (proofs)

    int relationId(const string& n, int ar, bool fun) {
        auto k = make_pair(n + (fun ? "/f" : "/p"), ar);
        auto it = relationIndex.find(k);
        if (it != relationIndex.end()) return it->second;
        relations.push_back({n, fun ? ar + 1 : ar, fun});
        relationIndex[k] = (int)relations.size() - 1;
        return (int)relations.size() - 1;
    }
    void defineElement(int e, ElementDefinition d) {
        if ((int)elementDefinitions.size() <= e) elementDefinitions.resize(e + 1);
        elementDefinitions[e] = d;
    }
};

// ---------------------------------------------------------------------------------------

struct Firing {
    int rule;
    int disj;
    vector<int> bind;
    vector<vector<int>> absArgs;
};

// ---------------------------------------------------------------------------------------

// proofs with case splits: the tree of the search (node 0: the root). A node's own firings are searchTree.firingLog[begin, the first
// kid's begin), or [begin, end) without kids; a kid (a case) begins with the firing of its assumption. bj: the kid that
// closed without its assumption (backjumping), so the node closes with it. Sibling cases reuse element numbers, so
// each node keeps the definitions of its own elements (ebase on).
struct CaseNode {
    int parent = -1;
    size_t begin = 0, end = 0;
    vector<int> kids;
    int bj = -1;
    size_t ebase = 0;
    vector<ElementDefinition> edefs;
};

// ---------------------------------------------------------------------------------------

// The search: the log of the firings and the tree of the case splits (for proofs), and the labels of the cases
class SearchTree {
public:
    vector<Firing> firingLog;
    vector<CaseNode> cases = vector<CaseNode>(1);   // node 0: the root
    int currentCase = 0;
    bool caseSplitUsed = false;
    bool trackLabels = false;   // labels for backjumping are kept only if some rule can split (see main)
    uint64_t caseLabel = 0;   // added to the label of the next firings (the split of a case)
    uint64_t closingLabel = 0;   // the label of the last closure (goal or $false): the splits it depends on
    int currentRule = -1;   // the rule being fired (logged with the firing)
    size_t elementsAtLastRound = 0;   // the number of elements at the previous round (saturate)

    // node n keeps the definitions of its own elements (from its ebase on, up to upto)
    void keepElementDefinitions(int n, size_t upto, const vector<ElementDefinition>& defs) {
        CaseNode& t = cases[n];
        upto = min(upto, defs.size());
        t.edefs.assign(defs.begin() + min(t.ebase, upto), defs.begin() + upto);
    }
};

// ---------------------------------------------------------------------------------------

// The rules made from the axioms, and what the search needs to know about them
struct RuleBase {
    vector<Rule> rules;
    // Premise templates: for each function atom in the premises of a (non-trigger) rule, the function and, for each
    // argument, the function producing it within the same premises (-1: any element of the argument's sort).
    vector<pair<int, vector<int>>> premiseTemplates;
    vector<pair<int, vector<int>>> triggerTemplates;   // those only guarded rules need
    vector<vector<Atom>> existentialGoalTerms;   // terms of goals over existential goal variables (templates too)
    set<string> excludedMiddleRules;   // the names of the excluded-middle rules (see encodeNegations)
    map<string, string> partOfAxiom;   // the parts of a conjunction of equations (ax_1, ax_2, ..) -> ax
};

// ---------------------------------------------------------------------------------------

// The state of the translation of an axiom into rules
struct RuleCompilerState {
    int currentAxiom = -1;   // index into axiomList
    map<string, TermP> currentAbstractions;   // abstracted terms of the current axiom
    bool addingTrigger = false;   // the rule being added is a trigger of an equation
    bool conclusionIgnored = false;   // a part of a conclusion was not supported (see addConclusion)
    bool goalUnsupported = false;
};

// ------------------------------------------------------------------------------------------------------------------
// The prover

// ---------------------------------------------------------------------------------------

struct Goal {
    vector<Atom> create;
    vector<Atom> atoms;
    vector<pair<int, int>> eqs;
    int nvars = 0;
};

enum Result { PROVED, SATURATED, TIMEOUT, RESOURCE };

enum { OPEN = 100 };

// ------------------------------------------------------------------------------------------------------------------
// The construction of the proof: writeProof (below) replays the firings in a ProofBuilder, a congruence closure with
// a proof forest; extractProof derives the goal backwards and makes foundProof.

// ---------------------------------------------------------------------------------------

struct GroundLiteral {
    bool eq = false;
    string p;
    vector<int> a;
};

// ---------------------------------------------------------------------------------------

// Equality given as a predicate (detectEqualityPredicate): the proofs are given in terms of its axioms. Every step by a built-in
// equality axiom (reflexivity, symmetry, transitivity, substitution) is derived from the given axioms that detectEqualityPredicate
// dropped (with = for the predicate), and = is written as the predicate in the proof.
struct EqualityPredicateAxiom {
    string name;
    vector<string> vars;
    vector<FormP> prem;
    FormP concl;
};

// ---------------------------------------------------------------------------------------

struct EqualityPredicate {
    bool on = false;
    string pred;
    vector<EqualityPredicateAxiom> axioms;
    vector<pair<string, FormP>> original;
    set<string> builtin;
    string err;
};

// ---------------------------------------------------------------------------------------

struct LemmaInstance {
    int axiom = -1;
    string name;
    vector<pair<string, int>> subst;
    vector<GroundLiteral> prem, concl;
    int seqAt = 0;
};

// ---------------------------------------------------------------------------------------

class ProofBuilder {
public:
    ProverRun* prover = nullptr;   // the run (its axioms, conjecture, equality predicate)
    // hash-consed ground terms
    struct ProofNode {
        string functor;
        vector<int> args;
    };
    vector<ProofNode> nodes;
    map<pair<string, vector<int>>, int> termIndex;
    vector<int> classParent, proofParent, proofEdge;
    vector<char> added;
    vector<vector<int>> uses;
    map<pair<string, vector<int>>, int> signatureTable;
    struct Edge {
        int a, b, inst, seq;
    };
    vector<Edge> edges;
    int seq = 0;
    struct Fact {
        string p;
        vector<int> a;
        int inst, seq;
    };
    vector<Fact> facts;
    map<string, vector<int>> byPred;
    vector<LemmaInstance> lemmaInstances;
    string err;
    int makeTerm(const string& f, const vector<int>& k);
    // a term or the literals of a formula, its variables replaced by the terms of s (ok = false: some could not be)
    int groundTerm(const TermP& t, const map<string, int>& s, bool& ok);
    void groundLiterals(const FormP& f, const map<string, int>& s, vector<GroundLiteral>& out, bool& ok);
    // binds the variables of the literals ps to terms so that they hold, then calls found (true: stop)
    bool matchLiterals(const vector<FormP>& ps, map<string, int>& s, const function<bool()>& found);
    int find(int x);
    pair<string, vector<int>> key(int n);
    vector<array<int, 3>> queue;
    void addTerm(int n);
    void reroot(int x);
    void merge(int a, int b, int inst);
    void flushPending();
    // replay one instance: add its terms, then assert its conclusion
    void replayFiring(int k);
    // ---- output
    set<string> done;
    vector<string> axOrder;
    set<string> axSeen;
    map<string, string> axText;
    set<int> instBusy, instDone;
    string fmt(int n, const string& sep = ", ");
    string statementOf(const GroundLiteral& L);
    GroundLiteral eqLit(int a, int b);
    void useAxiom(const string& name, const string& text);
    struct Step {
        GroundLiteral lit;
        string stmt, ax, line;
        vector<string> from;
        vector<pair<string, int>> inst;
        int instId;
    };
    vector<Step> steps;
    void emitStep(const GroundLiteral& L, const vector<string>& from, const string& ax,
                  const vector<pair<string, int>>& inst, int instId = -1);
    map<string, GroundLiteral> litOf;   // the statements emitted
    bool emitGiven(const GroundLiteral& L, const vector<GroundLiteral>& given, int depth);
    bool matchTerm(const TermP& t, int n, map<string, int>& b);
    // keep only the steps the goal depends on (every step is derived on demand, but this guarantees it)
    void prune(const vector<string>& goals);
    size_t pruned = 0;
    bool proveLit(const GroundLiteral& L, int limit);
    bool proveAtom(const string& p, const vector<int>& a, int limit);
    string subName(string n);
    static string letter(int j);
    void subAxiom(const string& name, const string& f, int n, int i, bool fun);
    int pathMaxSeq(int a, int b);
    // a = b along the proof forest, by transitivity of the edges
    bool proveEq(int a, int b, int limit);
    void symm(int a, int b);
    bool proveUnionEdge(int e, int from, int to);
    bool proveCong(int a, int b, int limit);
    bool proveLemmaInstance(int k);
};

// ---------------------------------------------------------------------------------------

// a goal with disjunctions or existentials (proofGoal.alternatives: its alternatives, conjunctions of literals over the
// conjecture's constants and existential variables)
class ProofGoal {
public:
    vector<vector<FormP>> alternatives;   // the goal's alternatives (conjunctions of literals)
    bool hasAlternatives = false;
    map<string, int> constants;   // the constants of the goal's variables
    bool negated = false;   // the conjecture was turned into a proof by contradiction (contrapositives)

    // the alternatives of a goal (existentials dropped, disjunctions of conjunctions); false: unsupported or too many
    static bool alternativesOf(const FormP& f, vector<vector<FormP>>& out);
};

// ---------------------------------------------------------------------------------------

// Sort inference (as in Vampire): argument and result positions linked by shared variables or by equations get the same sort.
// Positions: "V<formula>:<var>", "F:<f>/<n>:<i>" or ":out", "P:<p>/<n>:<i>".
class Sorts {
public:
    map<string, int> nodeIndex;
    vector<int> parent;
    int node(const string& k) {
        auto it = nodeIndex.find(k);
        if (it != nodeIndex.end()) return it->second;
        nodeIndex[k] = (int)parent.size();
        parent.push_back((int)parent.size());
        return (int)parent.size() - 1;
    }
    int find(int x) {
        while (parent[x] != x) x = parent[x] = parent[parent[x]];
        return x;
    }
    void unite(int a, int b) {
        a = find(a);
        b = find(b);
        if (a != b) parent[b] = a;
    }
    int term(const TermP& u, int fi) {
        if (u->isVar) return node("V" + to_string(fi) + ":" + u->name);
        string base = "F:" + u->name + "/" + to_string(u->args.size());
        for (size_t i = 0; i < u->args.size(); i++) unite(term(u->args[i], fi), node(base + ":" + to_string(i)));
        return node(base + ":out");
    }
    void formula(const FormP& f, int fi) {
        if (f->kind == "atom")
            for (size_t i = 0; i < f->args.size(); i++)
                unite(term(f->args[i], fi),
                      node("P:" + f->pred + "/" + to_string(f->args.size()) + ":" + to_string(i)));
        if (f->kind == "eq") unite(term(f->args[0], fi), term(f->args[1], fi));
        for (auto& g : f->sub) formula(g, fi);
    }
    explicit Sorts(const vector<Input>& in) {
        for (size_t i = 0; i < in.size(); i++) formula(in[i].f, (int)i);
    }
    int of(const string& k) {
        auto it = nodeIndex.find(k);
        return it == nodeIndex.end() ? -1 : find(it->second);
    }
};

// ------------------------------------------------------------------------------------------------------------------
// One run of the prover: its state and its stages. The stages are defined in ADGlibProver.cpp (the run: loading the
// problem, sorts, the search), ADGlibPreprocessing.cpp (the transformations of the input), ADGlibRuleCompiler.cpp (the
// axioms as rules), ADGlibSaturation.cpp (matching, firing, levels and case splits) and ADGlibProofExtraction.cpp (the
// proof from the log of firings). A run is used once (the SInE fallback is another run).

class Saturation;
class ProofTree;
struct Pending;

// ---------------------------------------------------------------------------------------

class ProverRun {
public:
    // the problem in (it is changed), base: the name of the figure files
    GeoResult run(vector<Input> in, const string& base, const GeoOptions& o);

    // ---- the result
    Proof foundProof;   // the proof as data (if proofFound)
    bool proofFound = false;
    vector<pair<string, FormP>> axiomList;   // the axioms as given, after the transformations
    Conjecture conjecture;

private:
    friend class Saturation;
    friend class ProofBuilder;
    friend class Matcher;

    // ---- options
    bool buildProof = false;   // build the proof as data
    string proofFile;   // the caller's export of the proof to this file (exportProof)
    ProofExport exportProof = nullptr;
    string figureDir;
    bool figureOnly = false;

    // ---- the state
    SearchLimits limits;
    Signature signature;
    SearchTree searchTree;
    RuleBase ruleBase;
    RuleCompilerState compiler;
    ProofGoal proofGoal;
    EqualityPredicate equalityPredicate;
    vector<int> fireArgs, fireTuple, holdsBinding, holdsArgs, holdsTuple;   // reused buffers

    // ---- the stages
    // ADGlibProver.cpp: the run: loading the problem, sorts, the axioms as rules, the search
    void assignSorts(Saturation& S, Sorts& sorts);
    bool loadConjecture(Saturation& S, const vector<Input>& in, Sorts& sorts, vector<Goal>& goals, vector<int>& gconst);
    string makeFigure(const vector<Input>& in, const string& base, const FigRules& rules);
    void prepareRules(Saturation& S);
    Result search(Saturation& S, vector<Goal>& goals, vector<int>& gconst);
    void addAxioms(const vector<Input>& in, double sine, int sineDepth);

    // ADGlibPreprocessing.cpp: the transformations of the input: equality given as a predicate, contrapositives, negations
    void addContrapositives(vector<Input>& in, bool refutation);
    void contrapositiveStepInfo(ProofBuilder& P, const ProofBuilder::Step& st, ProofStep& s,
                                const function<ProofTerm(int)>& pt);
    void detectEqualityPredicate(vector<Input>& in);
    void encodeNegations(vector<Input>& in);

    // ADGlibRuleCompiler.cpp: the axioms as rules: flattening, abstraction of argument terms, triggers of equations
    void addAxiom(const string& name, FormP f);
    void addConclusion(Rule& r, map<string, int>& vmap, const FormP& c);
    bool addConditionalEquation(const string& name, const vector<FormP>& prem, const FormP& c);
    void addEquationAxiom(const string& name, const TermP& s, const TermP& t);
    bool addNormalizedRule(const string& name, const vector<FormP>& prem, const FormP& concl);
    bool addRule(const string& name, const vector<FormP>& prem0, const FormP& concl0);
    void addEquationRules(const string& name, const TermP& s, const TermP& t);
    // the triggers of an equation s = t over the variables all: alternatives of premises "u exists" (none: no term binds them all)
    static vector<vector<FormP>> equationTriggers(const TermP& s, const TermP& t, const set<string>& all);

    // ADGlibSaturation.cpp: matching, firing, levels and case splits
    int applyConclusion(Saturation& S, const Rule& R, vector<int> b, const Disjunct& D);
    void buildPremiseTemplates();
    bool conclusionHolds(Saturation& S, const Rule& R, const vector<int>& b0, const Disjunct& D);
    long createTermsUpToWeight(Saturation& S, int L);
    bool findCaseSplit(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst, bool goalOnly,
                       Pending& out);
    int fireIfNew(Saturation& S, const Rule& R, vector<int> b, const Disjunct& D);
    bool goalHolds(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst);
    bool goalHoldsWithLabel(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst);
    void logFiringAt(Saturation& S, const Rule& R, const vector<int>& b, int disj);
    uint64_t premisesLabel(Saturation& S, const Rule& R, const vector<int>& b);
    int ruleVariableSort(const Rule& R, int x);
    Result saturate(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst, int splitDepth, int cap);
    void logFiring(Saturation& S, const Rule& R, const vector<int>& b, const Disjunct& D);

    // ADGlibProofExtraction.cpp: the proof from the log of firings (foundProof)
    string buildProofTree(ProofBuilder P, vector<int> enode, int n, bool skipAssumption, int out, ProofTree& T,
                          const vector<GroundLiteral>& goal0);
    string extractProof(ProofBuilder& P, const vector<pair<string, GroundLiteral>>& hyps, vector<GroundLiteral> goal);
    string extractProofFromFirings(Saturation& /*S*/);
    string firingLemmaInstance(ProofBuilder& P, const function<int(int)>& elem, const Firing& F, LemmaInstance& I);
    string proveGoalAlternatives(ProofBuilder& P, vector<GroundLiteral>& goal);
    string writeProof(Saturation& S);
};

// ------------------------------------------------------------------------------------------------------------------
// The database (e-graph as relations)

// ---------------------------------------------------------------------------------------

struct VecHash {
    size_t operator()(const vector<int>& v) const {
        size_t h = v.size();
        for (int x : v) h = h * 1000003u ^ (size_t)(unsigned)x;
        return h;
    }
};

// ---------------------------------------------------------------------------------------

class Table {
public:
    int arity = 0;
    bool isFun = false;
    vector<int> data;   // tuples, flattened
    vector<int> stamp;   // round in which the tuple appeared
    vector<uint64_t> caseLabels;   // the case splits the tuple depends on (bit d: the case taken at split depth d)
    int maxStamp = -1;   // the latest stamp
    vector<int> delta;   // tuples new in the current round (built with the indexes)
    unordered_map<vector<int>, int, VecHash> tupleIndex;   // predicates: tuple -> index; functions: args -> index
    vector<unordered_map<int, vector<int>>> columnIndex;   // per column: element -> tuple indices
    size_t size() const { return arity ? data.size() / arity : stamp.size(); }
    int at(size_t t, int c) const { return data[t * arity + c]; }
};

// ---------------------------------------------------------------------------------------

// The facts of the search: an e-graph as relations (a table per predicate and function), the union-find of the
// elements, the levels and the postponed firings. Copied for each case of a split.
class Saturation {
public:
    ProverRun* prover = nullptr;   // the run (its signature, search tree and options)
    vector<int> parent;
    vector<int> depth, weight, esort;   // union-find; minimal term depth and weight, and the sort of each element
    int level = 1;   // all well-sorted terms of weight <= level exist; firings needing heavier terms wait
    map<int, vector<pair<int, vector<int>>>> blocked;
    long nblocked = 0;   // weight needed -> (rule, binding)
    vector<char> postponed;   // rules skipped because their conclusions are too heavy for the level
    vector<int> deferLevel;
    vector<long> bindBound;   // rules deferred (too many bindings in a round): until this level, and their bound
    bool guardTerms = false;   // the terms of the guards of guarded rules are made too (ruleBase.triggerTemplates)
    vector<Table> tables;
    vector<int> domain;   // elements that domain variables range over
    int round = 0;
    vector<pair<int, int>> pendingUnions;
    vector<uint64_t> pendingLab;
    // Backjumping: labels (sets of case splits, as bits) of tuples and of the unions of each class. curLab: the label of
    // what is inserted now (the premises of the firing rule and, for a case of a split, the split); anyLab: some label != 0
    vector<uint64_t> clab;
    uint64_t curLab = 0;
    bool anyLab = false;
    vector<pair<int, vector<int>>>
        disjPending;   // disjunctive firings not yet split (rule, binding); kept across rounds
    long nUnions = 0;
    int find(int x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    }
    int fresh(int d, int w = 1, int s = -1) {
        parent.push_back((int)parent.size());
        depth.push_back(d);
        weight.push_back(w);
        esort.push_back(s);
        clab.push_back(0);
        return (int)parent.size() - 1;
    }
    void unite(int a, int b, uint64_t l) {
        pendingUnions.push_back({a, b});
        pendingLab.push_back(l);
        if (l) anyLab = true;
    }
    void unite(int a, int b) { unite(a, b, curLab); }
    bool applyUnions() {
        bool any = false;
        for (size_t u = 0; u < pendingUnions.size(); u++) {
            auto [a0, b0] = pendingUnions[u];
            int a = find(a0), b = find(b0);
            if (a == b) continue;
            if (depth[a] > depth[b] || (depth[a] == depth[b] && a > b)) swap(a, b);
            clab[a] |= clab[b] | pendingLab[u];
            parent[b] = a;
            depth[a] = min(depth[a], depth[b]);
            weight[a] = min(weight[a], weight[b]);
            if (esort[a] < 0) esort[a] = esort[b];
            any = true;
            nUnions++;
        }
        pendingUnions.clear();
        pendingLab.clear();
        return any;
    }
    // insert a predicate tuple; returns true if new
    // a table per relation of the signature (also for relations added since the last call)
    void initTables(const Signature& sg) {
        tables.resize(sg.relations.size());
        for (size_t i = 0; i < sg.relations.size(); i++) {
            tables[i].arity = sg.relations[i].arity;
            tables[i].isFun = sg.relations[i].isFun;
        }
    }
    bool insertPred(int rel, const vector<int>& t0) {
        Table& T = tables[rel];
        vector<int>& t = lookBuf;
        t.resize(t0.size());
        for (size_t i = 0; i < t0.size(); i++) t[i] = find(t0[i]);
        if (T.tupleIndex.count(t)) return false;
        T.tupleIndex[t] = (int)T.size();
        T.data.insert(T.data.end(), t.begin(), t.end());
        T.stamp.push_back(round);
        if (prover->searchTree.trackLabels) T.caseLabels.push_back(curLab);
        T.maxStamp = round;
        if (curLab) anyLab = true;
        return true;
    }
    int lookupFun(int rel, const vector<int>& a) {
        Table& T = tables[rel];
        vector<int>& args = lookBuf;
        args.resize(a.size());
        for (size_t i = 0; i < a.size(); i++) args[i] = find(a[i]);
        auto it = T.tupleIndex.find(args);
        if (it == T.tupleIndex.end()) return -1;
        return find(T.at(it->second, T.arity - 1));
    }
    // f(args) = out (out may be -1: create)
    int insertFun(int rel, vector<int> args, int out) {
        Table& T = tables[rel];
        for (int& x : args) x = find(x);
        auto it = T.tupleIndex.find(args);
        if (it != T.tupleIndex.end()) {
            int o = find(T.at(it->second, T.arity - 1));
            if (out >= 0 && find(out) != o) unite(o, out);
            return o;
        }
        if (out < 0) {
            int d = 0, w = 1;
            for (int x : args) {
                d = max(d, depth[x]);
                w += weight[x];
            }
            out = fresh(d + 1, w,
                        rel < (int)prover->signature.argumentSorts.size() ? prover->signature.argumentSorts[rel].back()
                                                                          : -1);
            if (prover->buildProof) {
                ElementDefinition D;
                D.kind = 1;
                D.rel = rel;
                D.args = args;
                prover->signature.defineElement(out, D);
            }
        }
        T.tupleIndex[args] = (int)T.size();
        T.data.insert(T.data.end(), args.begin(), args.end());
        T.data.push_back(find(out));
        T.stamp.push_back(round);
        if (prover->searchTree.trackLabels) T.caseLabels.push_back(curLab);
        T.maxStamp = round;
        if (curLab) anyLab = true;
        return find(out);
    }
    // rewrite all tuples to representatives; congruence; repeat until stable
    void rebuild() {
        applyUnions();
        for (;;) {
            for (size_t rel = 0; rel < tables.size(); rel++) {
                Table& T = tables[rel];
                if (T.arity == 0) continue;
                size_t n = T.size();
                vector<int> nd;
                vector<int> ns;
                vector<uint64_t> nl;
                nd.reserve(T.data.size());
                ns.reserve(n);
                nl.reserve(n);
                T.tupleIndex.clear();
                for (size_t t = 0; t < n; t++) {
                    vector<int> tup(T.data.begin() + t * T.arity, T.data.begin() + (t + 1) * T.arity);
                    bool changed = false;
                    for (int& x : tup) {
                        int y = find(x);
                        if (y != x) {
                            changed = true;
                            x = y;
                        }
                    }
                    int st = changed ? round : T.stamp[t];
                    vector<int> k = T.isFun ? vector<int>(tup.begin(), tup.end() - 1) : tup;
                    auto it = T.tupleIndex.find(k);
                    if (it != T.tupleIndex.end()) {
                        int j = it->second;
                        if (T.isFun) {
                            int o = nd[(size_t)j * T.arity + T.arity - 1];
                            // (the congruence also depends on the unions that made the arguments equal: their labels)
                            if (find(o) != find(tup.back())) {
                                uint64_t l = 0;
                                if (prover->searchTree.trackLabels) {
                                    l = nl[j] | T.caseLabels[t];
                                    for (int x : k) l |= clab[find(x)];
                                }
                                unite(o, tup.back(), l);
                            }
                        } else if (prover->searchTree.trackLabels &&
                                   __builtin_popcountll(T.caseLabels[t]) < __builtin_popcountll(nl[j]))
                            nl[j] = T.caseLabels[t];   // either justification will do
                        ns[j] = max(ns[j], st);
                        T.maxStamp = max(T.maxStamp, st);   // (the merged tuple is new for the delta)
                        continue;
                    }
                    T.tupleIndex[k] = (int)ns.size();
                    nd.insert(nd.end(), tup.begin(), tup.end());
                    ns.push_back(st);
                    if (prover->searchTree.trackLabels) nl.push_back(T.caseLabels[t]);
                    T.maxStamp = max(T.maxStamp, st);
                }
                T.data.swap(nd);
                T.stamp.swap(ns);
                T.caseLabels.swap(nl);
            }
            if (!applyUnions()) break;
        }
        for (int& d : domain) d = find(d);
        sort(domain.begin(), domain.end());
        domain.erase(unique(domain.begin(), domain.end()), domain.end());
    }
    // ADGlibSaturation.cpp
    void postponeFiring(int lvl, int ri, const vector<int>& b);   // the firing waits for the level lvl
    bool findWitness(const Disjunct& D, vector<int>& b, size_t i);   // elements for the existential variables of D
    int witnessWeight(const vector<int>& b, const Disjunct& D);   // the weight of the fresh witnesses of D
    void buildIndexes() {
        for (auto& T : tables) {
            T.columnIndex.assign(T.arity, {});
            for (size_t t = 0; t < T.size(); t++)
                for (int c = 0; c < T.arity; c++) T.columnIndex[c][T.at(t, c)].push_back((int)t);
            T.delta.clear();
            for (size_t t = 0; t < T.size(); t++)
                if (T.stamp[t] >= round) T.delta.push_back((int)t);
        }
    }

private:
    vector<int> lookBuf;   // a reused key buffer (no allocation per lookup)
};

// ---- functions on formulas and inputs (no state of a run)
void specializeOnDemand(vector<Input>& in);   // ADGlibPreprocessing.cpp

}   // namespace adglib

#endif
