// ADGlibGeoProver: a forward-chaining prover for coherent logic with equality and function symbols (2026-12-07).
//
// Input: TPTP fof problems (includes resolved against -I<root>, default: the current directory). Axioms of the form
//   ! [X..] : ( P1 & ... & Pn => D1 | ... | Dm ),  Di = ? [Y..] : ( A1 & ... & Ak ),  or plain conjunctions of atoms;
// atoms: p(t1,..,tn), t1 = t2, $true, $false. The conjecture ! [X..] : ( P1 & ... & Pn => G ) is proved by grounding
// X to fresh constants (the domain), adding P1..Pn as facts, and saturating until G holds.
//
// Engine ("Datalog with equality"): function symbols are relations with a functional dependency (f(x..) = y is the
// tuple F(x..,y)); equality is a union-find over elements; after each round all tuples are rewritten to the
// representatives (rebuild), and tuples of a function with equal arguments merge their outputs (congruence). Rules are
// joins evaluated semi-naively (each round, only matches that use a tuple that is new since the previous round). A
// conclusion term that does not exist yet is created (existential introduction for function symbols), up to a term
// depth bound. Premise-free equations (s = t) get triggers: they fire on existing instances of a side, or, if only one
// side contains all variables, on existing proper subterms that together contain them (e.g. the angle sum law).
// Existential conclusions introduce fresh domain elements; disjunctive conclusions are split (depth-first) after Horn
// saturation, as in coherent-logic provers.
//
// Called through prove(inputs, name, options) (ADGlibGeoProver.h); the result is the SZS status (Theorem / GaveUp /
// Timeout / ResourceOut) and the proof as data (THE_PROOF).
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
#include "ADGlibGeoProver.h"
#include "ADGlibGeoProof.h"
#include "ADGlibSpecification2Diagram.h"
#include "ADGLib_signature.h"

namespace adglibgeoprover {

using latex::esc;


// ------------------------------------------------------------------------------------------------------------------
// Options
// The limits of the search (set by proveOnce from the options)
struct SearchLimits {
    double timeLimit = 60.0;                     // seconds
    int firstLevelCap = 8, levelCapStep = 2;     // iterative deepening over the level, used only when case splits occur
    long maxElements = 3000000;                  // past it: ResourceOut
    // a rule whose matching in a round exceeds its binding bound is deferred to the next level (after everything else
    // at this level), with the bound multiplied by bindingsGrowth; past bindingsMax: ResourceOut
    static constexpr long bindingsFirstRound = 10000, bindingsMax = 20000000, bindingsGrowth = 4;
    chrono::steady_clock::time_point startTime;
    double elapsedSeconds() const { return chrono::duration<double>(chrono::steady_clock::now() - startTime).count(); }
};
static SearchLimits LIMITS;
static const int NEVER = 1 << 29;
string OPT_FIG; static bool OPT_FIGONLY = false;

// ------------------------------------------------------------------------------------------------------------------
// The input: the syntax trees of the axioms and the conjecture, given by the caller

// set by a parser that read cnf clauses: a proof from them is reported as Unsatisfiable
bool READ_CNF = false;


// ---------------------------------------------------------------------------------------------------------------------


// ------------------------------------------------------------------------------------------------------------------
// Symbols and rules


struct Atom { int rel; vector<int> a; };                    // a: rule variables
struct Disjunct { vector<int> exvars; vector<Atom> atoms; vector<pair<int, int>> eqs; bool isFalse = false; };
struct Rule {
    string name; int nvars = 0;
    vector<Atom> prem;                                        // joins (function atoms included)
    vector<Atom> create;                                      // conclusion function atoms (lookup or create), in order
    vector<Disjunct> concl;                                   // one disjunct = Horn
    vector<int> domainVars;                                   // variables bound by enumerating the domain
    vector<int> varDepthSrc;
    vector<char> singleton;                                   // premise variables occurring once (existence checks)
    bool trigger = false;                                     // from a premise-free equation: premises are only triggers
    int minCreateW = 0;                                       // the level from which the rule can fireIfNew (see postponement)
    int axiom = -1;                                           // proofs: index into AXIOMS
    vector<pair<string, int>> vars;                           // proofs: axiom variable -> rule variable
    vector<pair<int, TermP>> abs;                             // proofs: abstracted term f(X1..Xn) -> rule variable
};
// proof recording: the axioms, element definitions and the log of firings
bool OPT_PROOF = false; string OPT_PROOF_FILE;
vector<pair<string, FormP>> AXIOMS;
// The symbols of a run: predicates and functions (a function f/n is a relation of arity n + 1, the last column its
// value), the sorts of their arguments, and the definitions of the elements (for proofs)
struct Relation { string name; int arity; bool isFun; };
struct ElementDefinition { int kind = -1; string name; int rel = -1; vector<int> args; };   // kind 0: constant, 1: f(args), 2: witness
struct Signature {
    vector<Relation> relations;
    map<pair<string, int>, int> relationIndex;   // (name/f or name/p, arity) -> index in relations
    vector<vector<int>> argumentSorts;           // per relation: the sort of each argument
    // Variables only in a conclusion range over all elements of their sort (also terms such as inverse(b)) in
    // single-sorted problems and in problems without a conjecture (refutation, e.g. cnf); otherwise (ADGlib) only over
    // the domain (the conjecture's points and witnesses): over all elements, ADGlib problems time out.
    bool matchOverAllElements = false;
    vector<ElementDefinition> elementDefinitions;   // per element: how it was made (proofs)

    int relationId(const string& n, int ar, bool fun) {
        auto k = make_pair(n + (fun ? "/f" : "/p"), ar);
        auto it = relationIndex.find(k);
        if (it != relationIndex.end()) return it->second;
        relations.push_back({n, fun ? ar + 1 : ar, fun}); relationIndex[k] = (int)relations.size() - 1;
        return (int)relations.size() - 1;
    }
    void defineElement(int e, ElementDefinition d) {
        if ((int)elementDefinitions.size() <= e) elementDefinitions.resize(e + 1);
        elementDefinitions[e] = d;
    }
};
static Signature SIGNATURE;
struct Firing { int rule; int disj; vector<int> bind; vector<vector<int>> absArgs; };
// proofs with case splits: the tree of the search (node 0: the root). A node's own firings are SEARCH.firingLog[begin, the first
// kid's begin), or [begin, end) without kids; a kid (a case) begins with the firing of its assumption. bj: the kid that
// closed without its assumption (backjumping), so the node closes with it. Sibling cases reuse element numbers, so
// each node keeps the definitions of its own elements (ebase on).
struct CaseNode { int parent = -1; size_t begin = 0, end = 0; vector<int> kids; int bj = -1; size_t ebase = 0; vector<ElementDefinition> edefs; };
// The search: the log of the firings and the tree of the case splits (for proofs), and the labels of the cases
struct SearchTree {
    vector<Firing> firingLog;
    vector<CaseNode> cases = vector<CaseNode>(1);   // node 0: the root
    int currentCase = 0;
    bool caseSplitUsed = false;
    bool trackLabels = false;          // labels for backjumping are kept only if some rule can split (see main)
    uint64_t caseLabel = 0;            // added to the label of the next firings (the split of a case)
    uint64_t closingLabel = 0;         // the label of the last closure (goal or $false): the splits it depends on
    int currentRule = -1;              // the rule being fired (logged with the firing)
    size_t elementsAtLastRound = 0;    // the number of elements at the previous round (saturate)

    // node n keeps the definitions of its own elements (from its ebase on, up to upto)
    void keepElementDefinitions(int n, size_t upto) {
        CaseNode& t = cases[n]; const auto& defs = SIGNATURE.elementDefinitions; upto = min(upto, defs.size());
        t.edefs.assign(defs.begin() + min(t.ebase, upto), defs.begin() + upto);
    }
};
static SearchTree SEARCH;
// The rules made from the axioms, and what the search needs to know about them
struct RuleBase {
    vector<Rule> rules;
    // Premise templates: for each function atom in the premises of a (non-trigger) rule, the function and, for each
    // argument, the function producing it within the same premises (-1: any element of the argument's sort).
    vector<pair<int, vector<int>>> premiseTemplates;
    vector<pair<int, vector<int>>> triggerTemplates;   // those only guarded rules need
    vector<vector<Atom>> existentialGoalTerms;          // terms of goals over existential goal variables (templates too)
    set<string> excludedMiddleRules;                    // the names of the excluded-middle rules (see encodeNegations)
    map<string, string> partOfAxiom;                    // the parts of a conjunction of equations (ax_1, ax_2, ..) -> ax
};
static RuleBase RULEBASE;
// The state of the translation of an axiom into rules
struct RuleCompilerState {
    int currentAxiom = -1;                       // index into AXIOMS
    map<string, TermP> currentAbstractions;      // abstracted terms of the current axiom
    bool addingTrigger = false;                  // the rule being added is a trigger of an equation
    bool conclusionIgnored = false;              // a part of a conclusion was not supported (see addConclusion)
    bool goalUnsupported = false;
};
static RuleCompilerState COMPILER;

// Flattening of terms into function atoms. In premises, the term must exist (atom joins); in conclusions, it is
// created if missing (atom goes to `create`).
struct Flattener {
    Rule& r; map<string, int>& vmap;
    Flattener(Rule& rr, map<string, int>& vm) : r(rr), vmap(vm) {}
    int var(const string& n) { auto it = vmap.find(n); if (it != vmap.end()) return it->second; vmap[n] = r.nvars; return r.nvars++; }
    int flat(const TermP& t, vector<Atom>& sink) {
        if (t->isVar) return var(t->name);
        vector<int> a; for (auto& s : t->args) a.push_back(flat(s, sink));
        int rel = SIGNATURE.relationId(t->name, (int)t->args.size(), true);
        for (auto& b : sink) if (b.rel == rel && equal(a.begin(), a.end(), b.a.begin())) return b.a.back();   // shared subterm
        int out = r.nvars++; a.push_back(out);
        sink.push_back({rel, a});
        return out;
    }
};

// ---------------------------------------------------------------------------------------

// the first symbol of the inputs that is not ADGlib's ("" if none): predicates, function symbols and constants
string nonADGlibSymbol(const vector<Input>& in) {
    string bad;
    function<void(const TermP&)> term = [&](const TermP& u) {
        if (!bad.empty() || u->isVar || u->name.empty() || isupper((unsigned char)u->name[0])) return;
        if (!IsADGlibSymbol(u->name)) { bad = u->name; return; }
        for (auto& a : u->args) term(a);
    };
    function<void(const FormP&)> form = [&](const FormP& f) {
        if (!bad.empty() || !f) return;
        if (f->kind == "atom" && !IsADGlibSymbol(f->pred)) { bad = f->pred; return; }
        for (auto& a : f->args) term(a);
        for (auto& s : f->sub) form(s);
    };
    for (auto& x : in) {
        form(x.f);
        if (!bad.empty()) return bad + " (in " + x.name + ")";
    }
    return "";
}

// ---------------------------------------------------------------------------------------

void conjuncts(const FormP& f, vector<FormP>& out) {
    if (f->kind == "and") for (auto& s : f->sub) conjuncts(s, out);
    else out.push_back(f);
}

// ---------------------------------------------------------------------------------------

// variable renaming (premise equalities t1 = t2 merge their output variables)
static void renameRuleVariable(Rule& r, int from, int to) {
    auto fix = [&](vector<Atom>& v) { for (auto& a : v) for (auto& x : a.a) if (x == from) x = to; };
    fix(r.prem); fix(r.create);
    for (auto& d : r.concl) { fix(d.atoms); for (auto& e : d.eqs) { if (e.first == from) e.first = to; if (e.second == from) e.second = to; }
        for (auto& x : d.exvars) if (x == from) x = to; }
}

// ---------------------------------------------------------------------------------------

static bool hasVar(const TermP& t) { if (t->isVar) return true; for (auto& s : t->args) if (hasVar(s)) return true; return false; }

// ---------------------------------------------------------------------------------------

static void varsOf(const TermP& t, set<string>& v) { if (t->isVar) v.insert(t->name); for (auto& s : t->args) varsOf(s, v); }

// ---------------------------------------------------------------------------------------

static void subterms(const TermP& t, vector<TermP>& out) { if (t->isVar) return; out.push_back(t); for (auto& s : t->args) subterms(s, out); }

// ---------------------------------------------------------------------------------------

static bool sameTerm(const TermP& a, const TermP& b) {
    if (a->isVar != b->isVar || a->name != b->name || a->args.size() != b->args.size()) return false;
    for (size_t i = 0; i < a->args.size(); i++) if (!sameTerm(a->args[i], b->args[i])) return false;
    return true;
}

// ---------------------------------------------------------------------------------------

static bool isSubterm(const TermP& small, const TermP& big) {
    if (sameTerm(small, big)) return true;
    for (auto& s : big->args) if (isSubterm(small, s)) return true;
    return false;
}

// Build a rule from premises (formulas: atoms / eqs) and a conclusion (disjunction of ex-conjunctions)
// An unsupported part of a conclusion (<=>, a nested quantifier or implication) is ignored: sound for axioms (a weaker
// axiom), not for a goal (a weaker goal): then COMPILER.conclusionIgnored, and the conjecture is refused (Inappropriate).

// ---------------------------------------------------------------------------------------

static void addConclusion(Rule& r, map<string, int>& vmap, const FormP& c) {
    // disjuncts; an existential over a disjunction is distributed: ?[Z]: (A | B) becomes (?[Z]: A) | (?[Z]: B)
    vector<FormP> disj;
    function<void(const FormP&, const vector<string>&)> split = [&](const FormP& f, const vector<string>& ev) {
        if (f->kind == "or") { for (auto& s : f->sub) split(s, ev); return; }
        if (f->kind == "ex") { auto ev2 = ev; ev2.insert(ev2.end(), f->vars.begin(), f->vars.end()); split(f->sub[0], ev2); return; }
        if (ev.empty()) { disj.push_back(f); return; }
        auto e = make_shared<Formula>(); e->kind = "ex"; e->vars = ev; e->sub = {f}; disj.push_back(e);
    };
    split(c, {});
    for (auto& d0 : disj) {
        Disjunct D; FormP d = d0;
        map<string, int> vm = vmap; Flattener F(r, vm);
        while (d->kind == "ex") { for (auto& v : d->vars) { int x = r.nvars++; vm[v] = x; D.exvars.push_back(x); } d = d->sub[0]; }
        vector<FormP> cs; conjuncts(d, cs);
        for (auto& a : cs) {
            if (a->kind == "true") continue;
            if (a->kind == "false") { D.isFalse = true; continue; }
            if (a->kind == "atom") {
                vector<int> args; for (auto& t : a->args) args.push_back(F.flat(t, r.create));
                D.atoms.push_back({SIGNATURE.relationId(a->pred, (int)a->args.size(), false), args});
            } else if (a->kind == "eq") {
                int x = F.flat(a->args[0], r.create), y = F.flat(a->args[1], r.create);
                D.eqs.push_back({x, y});
            } else { COMPILER.conclusionIgnored = true; }
        }
        for (auto& kv : vm) if (!vmap.count(kv.first)) vmap[kv.first] = kv.second;   // keep ex-vars known for bookkeeping
        r.concl.push_back(D);
    }
    // A | $false is A
    if (r.concl.size() > 1) { vector<Disjunct> k; for (auto& D : r.concl) if (!D.isFalse) k.push_back(D);
        if (k.empty()) { k.push_back(r.concl[0]); } r.concl.swap(k); }
}

// ---------------------------------------------------------------------------------------

// ---- Abstraction of argument terms: if every occurrence of the variables X1..Xn of a premise term f(X1,..,Xn)
// is inside an identical copy of that term, all copies are replaced by one variable V and the premise
// "V is some f(_,..,_)" is added. The rule then ranges over f-values (e.g. directions) instead of over argument
// tuples (e.g. pairs of points on a line), with the same conclusions.
static string termShape(const TermP& t) {
    if (t->isVar || t->args.empty()) return t->name;
    string s = t->name + "("; for (size_t i = 0; i < t->args.size(); i++) s += (i ? "," : "") + termShape(t->args[i]); return s + ")";
}

// ---------------------------------------------------------------------------------------

static void collectTermOccurrences(const TermP& t, const string& parent, map<string, set<string>>& varParents, map<string, TermP>& cands) {
    if (t->isVar) { varParents[t->name].insert(parent); return; }
    string s = termShape(t);
    bool simple = !t->args.empty(); set<string> seen;
    for (auto& a : t->args) if (!a->isVar || !seen.insert(a->name).second) simple = false;
    if (simple) cands[s] = t;
    for (auto& a : t->args) collectTermOccurrences(a, s, varParents, cands);
}

// ---------------------------------------------------------------------------------------

static void collectFormulaOccurrences(const FormP& f, map<string, set<string>>& vp, map<string, TermP>& c, set<string>& exv) {
    if (f->kind == "ex") exv.insert(f->vars.begin(), f->vars.end());
    for (auto& a : f->args) collectTermOccurrences(a, "", vp, c);
    for (auto& g : f->sub) collectFormulaOccurrences(g, vp, c, exv);
}

// ---------------------------------------------------------------------------------------

static TermP abstractTerm(const TermP& t, const map<string, string>& abs) {
    if (t->isVar) return t;
    auto it = abs.find(termShape(t));
    if (it != abs.end()) { auto v = make_shared<Term>(); v->name = it->second; v->isVar = true; return v; }
    auto u = make_shared<Term>(*t); for (auto& a : u->args) a = abstractTerm(a, abs); return u;
}

// ---------------------------------------------------------------------------------------

static FormP abstractFormula(const FormP& f, const map<string, string>& abs) {
    auto g = make_shared<Formula>(*f);
    for (auto& a : g->args) a = abstractTerm(a, abs);
    for (auto& s : g->sub) s = abstractFormula(s, abs);
    return g;
}

static bool addNormalizedRule(const string& name, const vector<FormP>& prem, const FormP& concl);

// ---------------------------------------------------------------------------------------

static bool addRule(const string& name, const vector<FormP>& prem0, const FormP& concl0) {
    COMPILER.currentAbstractions.clear();
    map<string, set<string>> vp; map<string, TermP> candP, candAll; set<string> exv;
    for (auto& p : prem0) collectFormulaOccurrences(p, vp, candP, exv);
    collectFormulaOccurrences(concl0, vp, candAll, exv);
    map<string, string> abs; vector<FormP> prem;
    for (auto& [s, t] : candP) {
        bool ok = true;
        for (auto& a : t->args) { auto& ps = vp[a->name]; if (exv.count(a->name) || ps.size() != 1 || *ps.begin() != s) { ok = false; break; } }
        if (!ok) continue;
        // no candidate may be nested in another abstracted one with the same variables (inner ones are not simple then)
        string v = "_A" + to_string(abs.size()); abs[s] = v; COMPILER.currentAbstractions[v] = t;
        auto f = make_shared<Formula>(); f->kind = "exterm"; f->pred = v; f->args = {t}; prem.push_back(f);
    }
    if (abs.empty()) return addNormalizedRule(name, prem0, concl0);
    vector<FormP> p2; for (auto& p : prem0) p2.push_back(abstractFormula(p, abs));
    p2.insert(p2.end(), prem.begin(), prem.end());
    return addNormalizedRule(name, p2, abstractFormula(concl0, abs));
}

// ---------------------------------------------------------------------------------------

static bool addNormalizedRule(const string& name, const vector<FormP>& prem, const FormP& concl) {
    Rule r; r.name = name; map<string, int> vmap; Flattener F(r, vmap);
    for (auto& p : prem) {
        if (p->kind == "true") continue;
        if (p->kind == "exterm") {   // the abstracted term exists: f(fresh..) = V
            int o = F.flat(p->args[0], r.prem); int v = F.var(p->pred);
            if (o != v) renameRuleVariable(r, o, v);
            continue;
        }
        if (p->kind == "atom") {
            vector<int> args; for (auto& t : p->args) args.push_back(F.flat(t, r.prem));
            r.prem.push_back({SIGNATURE.relationId(p->pred, (int)p->args.size(), false), args});
        } else if (p->kind == "eq") {
            int x = F.flat(p->args[0], r.prem), y = F.flat(p->args[1], r.prem);
            if (x != y) renameRuleVariable(r, y, x);
            for (auto& kv : vmap) if (kv.second == y) kv.second = x;
        } else { return false; }
    }
    addConclusion(r, vmap, concl);
    // variables of the conclusion not bound by premises, created terms or existentials: enumerate the domain
    vector<char> bound(r.nvars, 0);
    for (auto& a : r.prem) for (int x : a.a) bound[x] = 1;
    for (auto& a : r.create) bound[a.a.back()] = 1;
    for (auto& d : r.concl) for (int x : d.exvars) bound[x] = 1;
    vector<char> used(r.nvars, 0);
    for (auto& a : r.create) for (size_t i = 0; i + 1 < a.a.size(); i++) used[a.a[i]] = 1;
    for (auto& d : r.concl) { for (auto& a : d.atoms) for (int x : a.a) used[x] = 1; for (auto& e : d.eqs) used[e.first] = used[e.second] = 1; }
    for (int x = 0; x < r.nvars; x++) if (used[x] && !bound[x]) r.domainVars.push_back(x);
    vector<int> cnt(r.nvars, 0);
    for (auto& a : r.prem) for (int x : a.a) cnt[x]++;
    for (auto& a : r.create) for (int x : a.a) cnt[x]++;
    for (auto& d : r.concl) { for (auto& a : d.atoms) for (int x : a.a) cnt[x]++; for (auto& e : d.eqs) { cnt[e.first]++; cnt[e.second]++; } }
    r.singleton.assign(r.nvars, 0); for (int x = 0; x < r.nvars; x++) r.singleton[x] = (cnt[x] == 1);
    r.trigger = COMPILER.addingTrigger;
    r.axiom = COMPILER.currentAxiom;
    for (auto& kv : vmap) { auto it = COMPILER.currentAbstractions.find(kv.first); if (it != COMPILER.currentAbstractions.end()) r.abs.push_back({kv.second, it->second}); else r.vars.push_back(kv); }
    RULEBASE.rules.push_back(r);
    return true;
}

// premise-free equation s = t: choose triggers
static void addEquationRules(const string& name, const TermP& s, const TermP& t);

// ---------------------------------------------------------------------------------------

static void addEquationAxiom(const string& name, const TermP& s, const TermP& t) {
    COMPILER.addingTrigger = true; addEquationRules(name, s, t); COMPILER.addingTrigger = false; }

// ---------------------------------------------------------------------------------------

// the triggers of an equation s = t over the variables vars: the alternatives (each a list of premises "u exists"
// that bind all of vars), or none (no term binds them all)
static vector<vector<FormP>> equationTriggers(const TermP& s, const TermP& t, const set<string>& all) {
    set<string> vs, vt; varsOf(s, vs); varsOf(t, vt);
    auto existsAtom = [](const TermP& u) {   // premise "u exists": u = u
        auto f = make_shared<Formula>(); f->kind = "eq"; f->args = {u, u}; return f; };
    auto covers = [&](const set<string>& v) { for (auto& x : all) if (!v.count(x)) return false; return true; };
    bool sAll = covers(vs) && !s->isVar, tAll = covers(vt) && !t->isVar;
    if (sAll && !t->isVar && isSubterm(t, s)) return {{existsAtom(s)}};
    if (tAll && !s->isVar && isSubterm(s, t)) return {{existsAtom(t)}};
    if (sAll && tAll) return {{existsAtom(s)}, {existsAtom(t)}};
    if (!sAll && !tAll) return {};
    const TermP& big = sAll ? s : t;
    // cover the variables with maximal proper subterms of `big`
    vector<TermP> subs; for (auto& a : big->args) subterms(a, subs);
    vector<pair<set<string>, TermP>> cand;
    for (auto& u : subs) { set<string> v; varsOf(u, v); if (!v.empty()) cand.push_back({v, u}); }
    set<string> covered; vector<FormP> trig;
    while (!covers(covered)) {
        int best = -1; size_t bestGain = 0;
        for (size_t i = 0; i < cand.size(); i++) {
            size_t g = 0; for (auto& v : cand[i].first) if (all.count(v) && !covered.count(v)) g++;
            if (g > bestGain) { bestGain = g; best = (int)i; }
        }
        if (best < 0) break;
        covered.insert(cand[best].first.begin(), cand[best].first.end()); trig.push_back(existsAtom(cand[best].second));
    }
    if (covers(covered) && trig.size() >= 1) return {trig};
    return {{existsAtom(big)}};
}

static void addEquationRules(const string& name, const TermP& s, const TermP& t) {
    set<string> all; varsOf(s, all); varsOf(t, all);
    auto eqf = make_shared<Formula>(); eqf->kind = "eq"; eqf->args = {s, t};
    if (all.empty()) { addRule(name, {}, eqf); return; }
    auto alts = equationTriggers(s, t, all);
    if (alts.empty()) { addRule(name, {}, eqf); return; }   // domain enumeration
    if (alts.size() == 1) { addRule(name, alts[0], eqf); return; }
    for (size_t i = 0; i < alts.size(); i++) addRule(name + "@" + to_string(i + 1), alts[i], eqf);
}

// A conditional equation P1 & .. & Pn => s = t whose premises do not connect the variables of the equation (as
// nonzero(X) & nonzero(Y) => ...) would match every combination of their instances: it also gets the triggers of
// s = t (a term of the equation exists). As the guarded equations, it makes no templates of the term creation
// (buildPremiseTemplates): incomplete, as they are. Returns false if the rule was not added this way.
static bool addConditionalEquation(const string& name, const vector<FormP>& prem, const FormP& c) {
    if (c->kind != "eq" || prem.empty()) return false;
    set<string> all; varsOf(c->args[0], all); varsOf(c->args[1], all);
    if (all.size() < 2) return false;
    // the variables connected by the premises (union-find over the variables of each premise)
    map<string, string> up; function<string(const string&)> find = [&](const string& x) {
        if (!up.count(x)) up[x] = x; return up[x] == x ? x : up[x] = find(up[x]); };
    for (auto& p : prem) { set<string> v; for (auto& a : p->args) varsOf(a, v);
        for (auto& x : v) up[find(x)] = find(*v.begin()); }
    set<string> comps; for (auto& x : all) comps.insert(find(x));
    if (comps.size() < 2) return false;   // the premises join them: no cross product
    auto alts = equationTriggers(c->args[0], c->args[1], all);
    if (alts.empty()) return false;
    for (size_t i = 0; i < alts.size(); i++) {
        vector<FormP> p2 = prem; p2.insert(p2.end(), alts[i].begin(), alts[i].end());
        COMPILER.addingTrigger = true; addRule(alts.size() == 1 ? name : name + "@" + to_string(i + 1), p2, c); COMPILER.addingTrigger = false; }
    return true;
}

// ---------------------------------------------------------------------------------------


// One axiom: ! [..] : ( prem => concl ) or a conjunction of atoms
static void addAxiom(const string& name, FormP f) {
    AXIOMS.push_back({name, f}); COMPILER.currentAxiom = (int)AXIOMS.size() - 1;
    // ! [..] : ? [X] : (P => Q) with X not in P is P => ? [X] : Q (the domain is not empty)
    for (;;) {
        while (f->kind == "all") f = f->sub[0];
        if (f->kind != "ex" || f->sub[0]->kind != "imp") break;
        set<string> pv; function<void(const FormP&)> fv = [&](const FormP& g) { for (auto& a : g->args) varsOf(a, pv); for (auto& s : g->sub) fv(s); };
        fv(f->sub[0]->sub[0]); bool free = false; for (auto& v : f->vars) if (pv.count(v)) free = true;
        if (free) break;
        auto e = make_shared<Formula>(); e->kind = "ex"; e->vars = f->vars; e->sub = {f->sub[0]->sub[1]};
        auto i = make_shared<Formula>(); i->kind = "imp"; i->sub = {f->sub[0]->sub[0], e}; f = i;
    }
    if (f->kind == "imp") {
        vector<FormP> prem; conjuncts(f->sub[0], prem);
        FormP c = f->sub[1]; while (c->kind == "all") c = c->sub[0];
        if (c->kind == "imp") { vector<FormP> p2; conjuncts(c->sub[0], p2); prem.insert(prem.end(), p2.begin(), p2.end()); c = c->sub[1]; }
        bool ok = true; for (auto& p : prem) if (p->kind == "or" || p->kind == "ex" || p->kind == "not") ok = false;
        if (!ok) { return; }
        if (addConditionalEquation(name, prem, c)) return;
        addRule(name, prem, c); return;
    }
    if (f->kind == "eq") { addEquationAxiom(name, f->args[0], f->args[1]); return; }
    if (f->kind == "and") {   // ! [X] : (s1 = t1 & s2 = t2 & ...): each conjunct on its own (equations become guarded)
        vector<FormP> cs; conjuncts(f, cs); bool eqs = false; for (auto& c : cs) if (c->kind == "eq") eqs = true;
        if (eqs) { int k = 0; for (auto& c : cs) { string part = name + "_" + to_string(++k);
                RULEBASE.partOfAxiom[part] = RULEBASE.partOfAxiom.count(name) ? RULEBASE.partOfAxiom[name] : name;
                set<string> vs; function<void(const FormP&)> fv = [&](const FormP& g) { for (auto& a : g->args) varsOf(a, vs); for (auto& s : g->sub) fv(s); }; fv(c);
                FormP q = c; if (!vs.empty()) { q = make_shared<Formula>(); q->kind = "all"; q->vars.assign(vs.begin(), vs.end()); q->sub = {c}; }   // (its variables)
                addAxiom(part, q); } return; } }
    if (f->kind == "not") { return; }
    addRule(name, {}, f);
}

// ------------------------------------------------------------------------------------------------------------------
// The database (e-graph as relations)

struct VecHash { size_t operator()(const vector<int>& v) const { size_t h = v.size(); for (int x : v) h = h * 1000003u ^ (size_t)(unsigned)x; return h; } };

struct Table {
    int arity = 0; bool isFun = false;
    vector<int> data;                 // tuples, flattened
    vector<int> stamp;                // round in which the tuple appeared
    vector<uint64_t> lab;             // the case splits the tuple depends on (bit d: the case taken at split depth d)
    int maxStamp = -1;                // the latest stamp
    vector<int> delta;                // tuples new in the current round (built with the indexes)
    unordered_map<vector<int>, int, VecHash> key;   // predicates: tuple -> index; functions: args -> index
    vector<unordered_map<int, vector<int>>> idx;    // per column: element -> tuple indices
    size_t size() const { return arity ? data.size() / arity : stamp.size(); }
    int at(size_t t, int c) const { return data[t * arity + c]; }
};

struct Saturation {
    vector<int> parent; vector<int> depth, weight, esort;   // union-find; minimal term depth and weight, and the sort of each element
    int level = 1;                                   // all well-sorted terms of weight <= level exist; firings needing heavier terms wait
    map<int, vector<pair<int, vector<int>>>> blocked; long nblocked = 0;   // weight needed -> (rule, binding)
    vector<char> postponed;                          // rules skipped because their conclusions are too heavy for the level
    vector<int> deferLevel; vector<long> bindBound;  // rules deferred (too many bindings in a round): until this level, and their bound
    bool guardTerms = false;                         // the terms of the guards of guarded rules are made too (RULEBASE.triggerTemplates)
    vector<Table> tables;
    vector<int> domain;                              // elements that domain variables range over
    int round = 0;
    vector<pair<int, int>> pendingUnions; vector<uint64_t> pendingLab;
    // Backjumping: labels (sets of case splits, as bits) of tuples and of the unions of each class. curLab: the label of
    // what is inserted now (the premises of the firing rule and, for a case of a split, the split); anyLab: some label != 0
    vector<uint64_t> clab; uint64_t curLab = 0; bool anyLab = false;
    vector<pair<int, vector<int>>> disjPending;      // disjunctive firings not yet split (rule, binding); kept across rounds
    long nUnions = 0;
    int find(int x) { while (parent[x] != x) { parent[x] = parent[parent[x]]; x = parent[x]; } return x; }
    int fresh(int d, int w = 1, int s = -1) { parent.push_back((int)parent.size()); depth.push_back(d); weight.push_back(w); esort.push_back(s); clab.push_back(0); return (int)parent.size() - 1; }
    void unite(int a, int b, uint64_t l) { pendingUnions.push_back({a, b}); pendingLab.push_back(l); if (l) anyLab = true; }
    void unite(int a, int b) { unite(a, b, curLab); }
    bool applyUnions() {
        bool any = false;
        for (size_t u = 0; u < pendingUnions.size(); u++) { auto [a0, b0] = pendingUnions[u];
            int a = find(a0), b = find(b0); if (a == b) continue;
            if (depth[a] > depth[b] || (depth[a] == depth[b] && a > b)) swap(a, b);
            clab[a] |= clab[b] | pendingLab[u];
            parent[b] = a; depth[a] = min(depth[a], depth[b]); weight[a] = min(weight[a], weight[b]); if (esort[a] < 0) esort[a] = esort[b]; any = true; nUnions++;
        }
        pendingUnions.clear(); pendingLab.clear(); return any;
    }
    // insert a predicate tuple; returns true if new
    vector<int> lookBuf;   // a reused key buffer (no allocation per lookup)
    bool insertPred(int rel, const vector<int>& t0) {
        Table& T = tables[rel]; vector<int>& t = lookBuf; t.resize(t0.size());
        for (size_t i = 0; i < t0.size(); i++) t[i] = find(t0[i]);
        if (T.key.count(t)) return false;
        T.key[t] = (int)T.size(); T.data.insert(T.data.end(), t.begin(), t.end()); T.stamp.push_back(round); if (SEARCH.trackLabels) T.lab.push_back(curLab); T.maxStamp = round;
        if (curLab) anyLab = true;
        return true;
    }
    int lookupFun(int rel, const vector<int>& a) {
        Table& T = tables[rel]; vector<int>& args = lookBuf; args.resize(a.size());
        for (size_t i = 0; i < a.size(); i++) args[i] = find(a[i]);
        auto it = T.key.find(args); if (it == T.key.end()) return -1;
        return find(T.at(it->second, T.arity - 1));
    }
    // f(args) = out (out may be -1: create)
    int insertFun(int rel, vector<int> args, int out) {
        Table& T = tables[rel]; for (int& x : args) x = find(x);
        auto it = T.key.find(args);
        if (it != T.key.end()) { int o = find(T.at(it->second, T.arity - 1)); if (out >= 0 && find(out) != o) unite(o, out); return o; }
        if (out < 0) { int d = 0, w = 1; for (int x : args) { d = max(d, depth[x]); w += weight[x]; } out = fresh(d + 1, w, rel < (int)SIGNATURE.argumentSorts.size() ? SIGNATURE.argumentSorts[rel].back() : -1);
            if (OPT_PROOF) { ElementDefinition D; D.kind = 1; D.rel = rel; D.args = args; SIGNATURE.defineElement(out, D); } }
        T.key[args] = (int)T.size(); T.data.insert(T.data.end(), args.begin(), args.end()); T.data.push_back(find(out)); T.stamp.push_back(round); if (SEARCH.trackLabels) T.lab.push_back(curLab); T.maxStamp = round;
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
                size_t n = T.size(); vector<int> nd; vector<int> ns; vector<uint64_t> nl; nd.reserve(T.data.size()); ns.reserve(n); nl.reserve(n);
                T.key.clear();
                for (size_t t = 0; t < n; t++) {
                    vector<int> tup(T.data.begin() + t * T.arity, T.data.begin() + (t + 1) * T.arity);
                    bool changed = false;
                    for (int& x : tup) { int y = find(x); if (y != x) { changed = true; x = y; } }
                    int st = changed ? round : T.stamp[t];
                    vector<int> k = T.isFun ? vector<int>(tup.begin(), tup.end() - 1) : tup;
                    auto it = T.key.find(k);
                    if (it != T.key.end()) {
                        int j = it->second;
                        if (T.isFun) { int o = nd[(size_t)j * T.arity + T.arity - 1];
                            // (the congruence also depends on the unions that made the arguments equal: their labels)
                            if (find(o) != find(tup.back())) { uint64_t l = 0; if (SEARCH.trackLabels) { l = nl[j] | T.lab[t]; for (int x : k) l |= clab[find(x)]; } unite(o, tup.back(), l); } }
                        else if (SEARCH.trackLabels && __builtin_popcountll(T.lab[t]) < __builtin_popcountll(nl[j])) nl[j] = T.lab[t];   // either justification will do
                        ns[j] = max(ns[j], st); T.maxStamp = max(T.maxStamp, st);   // (the merged tuple is new for the delta)
                        continue;
                    }
                    T.key[k] = (int)ns.size(); nd.insert(nd.end(), tup.begin(), tup.end()); ns.push_back(st); if (SEARCH.trackLabels) nl.push_back(T.lab[t]); T.maxStamp = max(T.maxStamp, st);
                }
                T.data.swap(nd); T.stamp.swap(ns); T.lab.swap(nl);
            }
            if (!applyUnions()) break;
        }
        for (int& d : domain) d = find(d);
        sort(domain.begin(), domain.end()); domain.erase(unique(domain.begin(), domain.end()), domain.end());
    }
    void buildIndexes() {
        for (auto& T : tables) {
            T.idx.assign(T.arity, {});
            for (size_t t = 0; t < T.size(); t++) for (int c = 0; c < T.arity; c++) T.idx[c][T.at(t, c)].push_back((int)t);
            T.delta.clear(); for (size_t t = 0; t < T.size(); t++) if (T.stamp[t] >= round) T.delta.push_back((int)t);
        }
    }
};

// ------------------------------------------------------------------------------------------------------------------
// Matching

struct Matcher {
    Saturation& S; const Rule& R; vector<int> bind; vector<int> order; int deltaAtom; int deltaRound;
    vector<vector<int>>& out;   // bindings found
    Matcher(Saturation& s, const Rule& r, vector<vector<int>>& o) : S(s), R(r), out(o) {}
    void run(int di, int dr) {
        deltaAtom = di; deltaRound = dr; bind.assign(R.nvars, -1);
        // join order: the delta atom first, then greedily the atom with most bound variables
        order.clear(); order.push_back(di);
        vector<char> used(R.prem.size(), 0); used[di] = 1;
        vector<char> b(R.nvars, 0); for (int x : R.prem[di].a) b[x] = 1;
        for (size_t k = 1; k < R.prem.size(); k++) {
            int best = -1; double bestScore = -1;
            for (size_t i = 0; i < R.prem.size(); i++) if (!used[i]) {
                int nb = 0, nfree = 0; for (int x : R.prem[i].a) { nb += b[x]; if (!b[x] && !R.singleton[x]) nfree++; }
                double score = nb * 1e9 - (double)S.tables[R.prem[i].rel].size();
                if (nfree == 0 && nb > 0) score += 1e15;
                if (nb == 0) score = -1e18 - (double)S.tables[R.prem[i].rel].size();
                if (SIGNATURE.relations[R.prem[i].rel].isFun) {   // a functional lookup (all inputs bound, e.g. a constant): at most one tuple
                    bool in = true; for (size_t c = 0; c + 1 < R.prem[i].a.size(); c++) if (!b[R.prem[i].a[c]]) in = false;
                    if (in) score = max(score, 1e14); }
                if (score > bestScore || best < 0) { bestScore = score; best = (int)i; }
            }
            used[best] = 1; order.push_back(best); for (int x : R.prem[best].a) b[x] = 1;
        }
        step(0);
    }
    bool aborted = false, overBound = false; long steps = 0, bound = LIMITS.bindingsMax; vector<int> keyBuf;
    void step(size_t k) {
        if (aborted) return;
        if ((++steps & 0xFFFF) == 0 && LIMITS.elapsedSeconds() > LIMITS.timeLimit) { aborted = true; return; }
        if (k == order.size()) {
            out.push_back(bind); if ((long)out.size() > bound) aborted = overBound = true; return; }
        const Atom& A = R.prem[order[k]]; const Table& T = S.tables[A.rel];
        if (T.arity == 0) { if (T.size()) step(k + 1); return; }
        if (T.isFun) {   // all inputs bound: a direct lookup of the arguments, at most one tuple
            int n = T.arity - 1; bool in = true;
            for (int c = 0; c < n; c++) if (bind[A.a[c]] < 0) { in = false; break; }
            if (in) {
                vector<int>& key = keyBuf; key.resize(n);
                for (int c = 0; c < n; c++) key[c] = bind[A.a[c]];
                auto it = T.key.find(key); if (it == T.key.end()) return;
                size_t t = (size_t)it->second; int ai = order[k];
                if (ai == deltaAtom && T.stamp[t] < deltaRound) return;
                if (ai < deltaAtom && T.stamp[t] >= deltaRound) return;
                int v = A.a[n], o = T.at(t, n);
                if (bind[v] >= 0) { if (bind[v] == o) step(k + 1); return; }
                bind[v] = o; step(k + 1); bind[v] = -1; return;
            }
        }
        if (!T.isFun) {   // all columns bound: a direct lookup of the tuple
            bool all = true; for (int c = 0; c < T.arity; c++) if (bind[A.a[c]] < 0) { all = false; break; }
            if (all) {
                vector<int>& key = keyBuf; key.resize(T.arity);
                for (int c = 0; c < T.arity; c++) key[c] = bind[A.a[c]];
                auto it = T.key.find(key); if (it == T.key.end()) return;
                size_t t = (size_t)it->second; int ai = order[k];
                if (ai == deltaAtom && T.stamp[t] < deltaRound) return;
                if (ai < deltaAtom && T.stamp[t] >= deltaRound) return;
                step(k + 1); return;
            }
        }
        const vector<int>* cand = nullptr; int bestc = -1;
        for (int c = 0; c < T.arity; c++) if (bind[A.a[c]] >= 0) {
            auto it = T.idx[c].find(bind[A.a[c]]);
            if (it == T.idx[c].end()) return;
            if (!cand || it->second.size() < cand->size()) { cand = &it->second; bestc = c; }
        }
        int ai = order[k];   // semi-naive: atoms before the delta atom are old, the delta atom is new
        bool mustNew = (ai == deltaAtom), mustOld = (ai < deltaAtom);
        bool exist = true; for (int c = 0; c < T.arity; c++) if (bind[A.a[c]] < 0 && !R.singleton[A.a[c]]) exist = false;
        if (exist) {   // only an existence check: no enumeration of the singleton positions
            auto ok = [&](size_t t) {
                if (mustNew && T.stamp[t] < deltaRound) return false;
                if (mustOld && T.stamp[t] >= deltaRound) return false;
                for (int c = 0; c < T.arity; c++) { int v = A.a[c]; if (bind[v] >= 0 && bind[v] != T.at(t, c)) return false; }
                return true; };
            if (cand) { for (int t : *cand) if (ok((size_t)t)) { step(k + 1); return; } }
            else if (mustNew && deltaRound == S.round - 1) { for (int t : T.delta) if (ok((size_t)t)) { step(k + 1); return; } }
            else for (size_t t = 0; t < T.size(); t++) if (ok(t)) { step(k + 1); return; }
            return;
        }
        auto tryTuple = [&](size_t t) {
            if (mustNew && T.stamp[t] < deltaRound) return;
            if (mustOld && T.stamp[t] >= deltaRound) return;
            int setv[32], ns = 0;
            for (int c = 0; c < T.arity; c++) {
                int v = A.a[c], x = T.at(t, c);
                if (bind[v] >= 0) { if (bind[v] != x) { for (int i = 0; i < ns; i++) bind[setv[i]] = -1; return; } }
                else { bind[v] = x; setv[ns++] = v; }
            }
            step(k + 1);
            for (int i = 0; i < ns; i++) bind[setv[i]] = -1;
        };
        if (cand) { for (int t : *cand) tryTuple((size_t)t); }
        else if (mustNew && deltaRound == S.round - 1) { for (int t : T.delta) tryTuple((size_t)t); }
        else for (size_t t = 0; t < T.size(); t++) tryTuple(t);
        (void)bestc;
    }
};

// ------------------------------------------------------------------------------------------------------------------
// The prover

struct Goal { vector<Atom> create; vector<Atom> atoms; vector<pair<int, int>> eqs; int nvars = 0; };

enum Result { PROVED, SATURATED, TIMEOUT, RESOURCE };

// apply the conclusion of rule R under binding b; returns false if the depth bound blocked it
// returns -1 if fired; otherwise the level needed (NEVER: blocked by the absolute bounds)
static vector<int> FIRE_ARGS, FIRE_TUPLE;   // reused buffers

// ---------------------------------------------------------------------------------------

// proofs: log a firing; an abstracted term f(X1..Xn) = V gets the arguments of an f-term with value V
static void logFiringAt(Saturation& S, const Rule& R, const vector<int>& b, int disj) {   // disj: the disjunct (-1: $false)
    Firing F; F.rule = SEARCH.currentRule; F.disj = disj; F.bind = b;
    for (auto& [v, t] : R.abs) {
        int rel = SIGNATURE.relationId(t->name, (int)t->args.size(), true); Table& T = S.tables[rel]; int want = S.find(b[v]); vector<int> args;
        if (T.arity && (int)T.idx.size() == T.arity) { auto it = T.idx[T.arity - 1].find(b[v]);
            if (it != T.idx[T.arity - 1].end())
                for (int k : it->second) if (S.find(T.at(k, T.arity - 1)) == want) { for (int c = 0; c + 1 < T.arity; c++) args.push_back(T.at(k, c)); break; } }
        if (args.empty()) for (size_t k = 0; k < T.size(); k++) if (S.find(T.at(k, T.arity - 1)) == want) { for (int c = 0; c + 1 < T.arity; c++) args.push_back(T.at(k, c)); break; }
        F.absArgs.push_back(args);
    }
    SEARCH.firingLog.push_back(std::move(F));
}

// ---------------------------------------------------------------------------------------

static void logFiring(Saturation& S, const Rule& R, const vector<int>& b, const Disjunct& D) { logFiringAt(S, R, b, (int)(&D - &R.concl[0])); }

// ---------------------------------------------------------------------------------------

// the weight of the fresh witnesses of D for binding b: one more than the heaviest bound element (1 if none is needed)
static int witnessWeight(Saturation& S, const vector<int>& b, const Disjunct& D) {
    bool need = false; for (int x : D.exvars) if (b[x] < 0) need = true;
    if (!need) return 1;
    int w = 1; for (int v : b) if (v >= 0) w = max(w, S.weight[S.find(v)] + 1);
    return w;
}
// the label of a rule instance: the labels of its premise tuples and of the classes of its elements (~0: unknown)

// ---------------------------------------------------------------------------------------

static uint64_t premisesLabel(Saturation& S, const Rule& R, const vector<int>& b) {
    if (!S.anyLab) return 0;
    uint64_t l = 0; vector<int> k;
    for (auto& a : R.prem) { Table& T = S.tables[a.rel]; k.clear(); bool fun = SIGNATURE.relations[a.rel].isFun;
        for (size_t i = 0; i < a.a.size(); i++) { int x = b[a.a[i]]; if (x < 0) return ~0ULL; x = S.find(x); l |= S.clab[x]; if (!fun || i + 1 < a.a.size()) k.push_back(x); }
        auto it = T.key.find(k); if (it == T.key.end() || !SEARCH.trackLabels) return ~0ULL; l |= T.lab[it->second]; }
    for (int x : b) if (x >= 0) l |= S.clab[S.find(x)];
    return l;
}
struct LabelScope { Saturation& S; uint64_t old; LabelScope(Saturation& s, uint64_t l) : S(s), old(s.curLab) { S.curLab = l; } ~LabelScope() { S.curLab = old; } };
static int applyConclusion(Saturation& S, const Rule& R, vector<int> b, const Disjunct& D);

// ---------------------------------------------------------------------------------------

static int fireIfNew(Saturation& S, const Rule& R, vector<int> b, const Disjunct& D) {
    LabelScope g(S, premisesLabel(S, R, b) | SEARCH.caseLabel);
    return applyConclusion(S, R, b, D);
}

// ---------------------------------------------------------------------------------------

static int applyConclusion(Saturation& S, const Rule& R, vector<int> b, const Disjunct& D) {
    // a fresh witness weighs one more than the heaviest element it is made from; it waits until the level allows it,
    // so that every level is finite (as in a breadth-first search by proof depth). Witnesses come first: terms of the
    // conclusion may contain them (e.g. ? [Y] : op(X,Y) = e).
    int exw = 1;
    if (!D.exvars.empty()) { for (int v : b) if (v >= 0) exw = max(exw, S.weight[S.find(v)] + 1);
        bool need = false; for (int x : D.exvars) if (b[x] < 0) need = true;
        if (need && exw > S.level) return exw; }
    vector<int> fresh;
    for (int x : D.exvars) if (b[x] < 0) { b[x] = S.fresh(0, exw); S.domain.push_back(b[x]); fresh.push_back(b[x]);
        if (OPT_PROOF) { ElementDefinition E; E.kind = 2; E.name = "w_" + to_string(b[x]); SIGNATURE.defineElement(b[x], E); } }
    for (auto& a : R.create) {
        vector<int>& args = FIRE_ARGS; args.clear(); int d = 0, w = 1; bool unbound = false;
        for (size_t i = 0; i + 1 < a.a.size(); i++) { if (b[a.a[i]] < 0) { unbound = true; break; }
            args.push_back(S.find(b[a.a[i]])); d = max(d, S.depth[args.back()]); w += S.weight[args.back()]; }
        if (unbound) continue;   // a term of another disjunct (over its witnesses)
        int out = b[a.a.back()];
        int ex = S.lookupFun(a.rel, args);
        if (ex < 0 && out < 0) {
            if (w > S.level && fresh.empty()) return w;   // (with new witnesses, their terms are made now)
        }
        b[a.a.back()] = S.insertFun(a.rel, args, out);
    }
    for (auto& a : D.atoms) { vector<int>& t = FIRE_TUPLE; t.clear(); for (int x : a.a) t.push_back(b[x]); S.insertPred(a.rel, t); }
    for (auto& e : D.eqs) if (S.find(b[e.first]) != S.find(b[e.second])) S.unite(b[e.first], b[e.second]);
    if (OPT_PROOF && SEARCH.currentRule >= 0) logFiring(S, R, b, D);
    return -1;
}

// ---------------------------------------------------------------------------------------

// does the disjunct hold already (for existentials / disjunctions)? only checks atoms with all args bound
// is there a witness for the existential variables of D (atoms and equations, binding b), atoms from index i on?
static bool findWitness(Saturation& S, const Disjunct& D, vector<int>& b, size_t i) {
    if (i == D.atoms.size()) {
        for (auto& e : D.eqs) for (int x : {e.first, e.second}) if (b[x] < 0) {   // a variable only in equations: any element
            for (int v : S.domain) { b[x] = v; if (findWitness(S, D, b, i)) { b[x] = -1; return true; } }
            b[x] = -1; return false; }
        for (auto& e : D.eqs) if (S.find(b[e.first]) != S.find(b[e.second])) return false;
        return true;
    }
    auto& a = D.atoms[i]; const Table& T = S.tables[a.rel];
    bool allBound = true; for (int x : a.a) if (b[x] < 0) allBound = false;
    if (allBound && T.isFun) { vector<int> t; for (size_t c = 0; c + 1 < a.a.size(); c++) t.push_back(S.find(b[a.a[c]]));
        auto it = T.key.find(t); return it != T.key.end() && S.find(T.at(it->second, T.arity - 1)) == S.find(b[a.a.back()]) && findWitness(S, D, b, i + 1); }
    if (allBound) { vector<int> t; for (int x : a.a) t.push_back(S.find(b[x])); return T.key.count(t) && findWitness(S, D, b, i + 1); }
    for (size_t k = 0; k < T.size(); k++) {
        vector<int> saved = b; bool ok = true;
        for (size_t c = 0; c < a.a.size() && ok; c++) { int v = S.find(T.at(k, (int)c)); int& x = b[a.a[c]];
            if (x < 0) x = v; else if (S.find(x) != v) ok = false; }
        if (ok && findWitness(S, D, b, i + 1)) { b = saved; return true; }
        b = saved;
    }
    return false;
}
static vector<int> HOLDS_BINDING, HOLDS_ARGS, HOLDS_TUPLE;   // reused buffers

// ---------------------------------------------------------------------------------------

static bool conclusionHolds(Saturation& S, const Rule& R, const vector<int>& b0, const Disjunct& D) {
    vector<int>& b = HOLDS_BINDING; b.assign(b0.begin(), b0.end());
    if (!D.exvars.empty() && !D.isFalse) {   // terms over the witnesses (? [Y] : op(X,Y) = e): searched as relations
        bool overEx = false; set<int> ex(D.exvars.begin(), D.exvars.end());
        for (auto& a : R.create) for (size_t i = 0; i + 1 < a.a.size(); i++) if (ex.count(a.a[i])) overEx = true;
        if (overEx) { Disjunct D2 = D; D2.atoms.clear();
            for (auto& a : R.create) D2.atoms.push_back(a);
            D2.atoms.insert(D2.atoms.end(), D.atoms.begin(), D.atoms.end());
            vector<int> bb(b0.begin(), b0.end()); return findWitness(S, D2, bb, 0); }
    }
    for (auto& a : R.create) {
        vector<int>& args = HOLDS_ARGS; args.clear(); for (size_t i = 0; i + 1 < a.a.size(); i++) { if (b[a.a[i]] < 0) return false; args.push_back(b[a.a[i]]); }
        int o = S.lookupFun(a.rel, args); if (o < 0) return false;
        if (b[a.a.back()] >= 0 && S.find(b[a.a.back()]) != o) return false;
        b[a.a.back()] = o;
    }
    if (D.isFalse) return false;
    if (!D.exvars.empty()) return findWitness(S, D, b, 0);   // an existential holds if some elements witness it
    for (auto& a : D.atoms) { vector<int>& t = HOLDS_TUPLE; t.clear(); for (int x : a.a) { if (b[x] < 0) return false; t.push_back(S.find(b[x])); }
        if (!S.tables[a.rel].key.count(t)) return false; }
    for (auto& e : D.eqs) if (S.find(b[e.first]) != S.find(b[e.second])) return false;
    return true;
}

static bool goalHoldsWithLabel(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst);

// ---------------------------------------------------------------------------------------

static bool goalHolds(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst) { SEARCH.closingLabel = ~0ULL; return goalHoldsWithLabel(S, goals, gconst); }

// ---------------------------------------------------------------------------------------

static bool goalHoldsWithLabel(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst) {
    for (auto& g : goals) {   // a disjunction of goals; each a conjunction over constants
        vector<int> b(g.nvars, -1); for (size_t i = 0; i < gconst.size() && i < b.size(); i++) b[i] = gconst[i];
        bool ok = true;
        bool openTerm = false;
        for (auto& a : g.create) {
            vector<int> args; for (size_t i = 0; i + 1 < a.a.size(); i++) { if (b[a.a[i]] < 0) { openTerm = true; break; } args.push_back(b[a.a[i]]); }
            if (openTerm) break;
            int o = S.lookupFun(a.rel, args); if (o < 0) { ok = false; break; } b[a.a.back()] = o;
        }
        if (openTerm) {   // terms over existential goal variables: the function tables are searched as relations
            Disjunct D; D.atoms = g.create; D.atoms.insert(D.atoms.end(), g.atoms.begin(), g.atoms.end()); D.eqs = g.eqs;
            vector<int> b2(g.nvars, -1); for (size_t i = 0; i < gconst.size() && i < b2.size(); i++) b2[i] = gconst[i];
            if (findWitness(S, D, b2, 0)) { return true; } continue; }
        if (!ok) continue;
        bool open = false; for (auto& a : g.atoms) for (int x : a.a) if (b[x] < 0) open = true;
        for (auto& e : g.eqs) if (b[e.first] < 0 || b[e.second] < 0) open = true;
        if (open) { Disjunct D; D.atoms = g.atoms; D.eqs = g.eqs; if (findWitness(S, D, b, 0)) return true; continue; }   // ? [Y] : ...
        for (auto& a : g.atoms) { vector<int> t; for (int x : a.a) t.push_back(S.find(b[x])); if (!S.tables[a.rel].key.count(t)) { ok = false; break; } }
        if (!ok) continue;
        for (auto& e : g.eqs) if (S.find(b[e.first]) != S.find(b[e.second])) { ok = false; break; }
        if (ok) { uint64_t l = 0;   // (witness searches above keep the label unknown: no backjump)
            for (int x : b) if (x >= 0) l |= S.clab[S.find(x)];
            if (SEARCH.trackLabels) for (auto& a : g.atoms) { vector<int> t; for (int x : a.a) t.push_back(S.find(b[x])); l |= S.tables[a.rel].lab[S.tables[a.rel].key[t]]; }
            SEARCH.closingLabel = l; return true; }
    }
    return false;
}

struct Pending { int rule; vector<int> bind; };

static Result saturate(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst, int splitDepth, int cap);

// ---------------------------------------------------------------------------------------

static void postponeFiring(Saturation& S, int lvl, int ri, const vector<int>& b) {
    if (lvl < 0 || lvl >= NEVER) return;
    S.blocked[lvl].push_back({ri, b}); S.nblocked++;
}


// ---------------------------------------------------------------------------------------


// ---------------------------------------------------------------------------------------

static void buildPremiseTemplates() {
    set<pair<int, vector<int>>> seen, trigSeen;
    for (auto& cr : RULEBASE.existentialGoalTerms) {   // e.g. ? [H] : rich(father(father(H))): the terms father(_), father(father(_))
        map<int, int> prod; for (auto& a : cr) if (!prod.count(a.a.back())) prod[a.a.back()] = a.rel;
        for (auto& a : cr) { vector<int> ps;
            for (size_t i = 0; i + 1 < a.a.size(); i++) { auto it = prod.find(a.a[i]); ps.push_back(it == prod.end() ? -1 : it->second); }
            if (seen.insert({a.rel, ps}).second) RULEBASE.premiseTemplates.push_back({a.rel, ps}); } }
    // Guarded rules (e.g. an equation s = t that applies once s exists) make no terms. Without any premise template
    // (as in f(f(f(X))) = X), their trigger terms become templates too, or no term would ever be made.
    bool anyPlain = false; for (auto& R : RULEBASE.rules) if (!R.trigger) for (auto& a : R.prem) if (SIGNATURE.relations[a.rel].isFun) anyPlain = true;
    bool useTrig = !anyPlain;
    for (auto& R : RULEBASE.rules) {
        auto& into = R.trigger && !useTrig ? RULEBASE.triggerTemplates : RULEBASE.premiseTemplates;   // (made once the search has nothing else to do)
        map<int, int> prod; for (auto& a : R.prem) if (SIGNATURE.relations[a.rel].isFun && !prod.count(a.a.back())) prod[a.a.back()] = a.rel;
        for (size_t ai = 0; ai < R.prem.size(); ai++) { const Atom& a = R.prem[ai]; if (!SIGNATURE.relations[a.rel].isFun) continue;
            vector<int> ps;   // producer of each argument; -1: any element of the sort; -2-j: the same variable as argument j
            for (size_t i = 0; i + 1 < a.a.size(); i++) {
                int same = -1; for (size_t j = 0; j < i; j++) if (a.a[j] == a.a[i]) { same = (int)j; break; }
                if (same >= 0) { ps.push_back(-2 - same); continue; }
                auto it = prod.find(a.a[i]); ps.push_back(it == prod.end() ? -1 : it->second); }
            if (&into == &RULEBASE.premiseTemplates ? seen.insert({a.rel, ps}).second : !trigSeen.count({a.rel, ps}))
                { if (&into != &RULEBASE.premiseTemplates) trigSeen.insert({a.rel, ps}); into.push_back({a.rel, ps}); }
        }
    }
    vector<pair<int, vector<int>>> trig;   // the guards' own templates: those that are not templates anyway
    for (auto& t : RULEBASE.triggerTemplates) if (!seen.count(t)) trig.push_back(t);
    RULEBASE.triggerTemplates.swap(trig);
}

// ---------------------------------------------------------------------------------------

// Fairness: create every well-sorted term f(e1,..,en) over existing elements with weight 1 + w(e1) + .. + w(en) <= L.
// Every ground term is thus created at the level of its weight, so every ground rule instance is eventually matched.
static long createTermsUpToWeight(Saturation& S, int L) {
    map<int, vector<int>> bySort; vector<int> unsorted;
    for (int x = 0; x < (int)S.parent.size(); x++) if (S.find(x) == x && S.weight[x] <= L - 1) {
        if (S.esort[x] < 0) unsorted.push_back(x); else bySort[S.esort[x]].push_back(x); }
    long made = 0;
    vector<pair<int, vector<int>>> templates = RULEBASE.premiseTemplates;
    if (S.guardTerms) templates.insert(templates.end(), RULEBASE.triggerTemplates.begin(), RULEBASE.triggerTemplates.end());
    map<int, vector<int>> outputs;   // function -> its existing values (representatives) of weight <= L - 1
    for (auto& [r, ps] : templates) for (int p : ps) if (p >= 0 && !outputs.count(p)) {   // values of producing functions
        Table& T = S.tables[p]; set<int> o;
        for (size_t k = 0; k < T.size(); k++) { int y = S.find(T.at(k, T.arity - 1)); if (S.weight[y] <= L - 1) o.insert(y); }
        outputs[p] = vector<int>(o.begin(), o.end());
    }
    for (auto& tp : templates) {
        int r = tp.first; auto& ps = tp.second;   // C++17 lambdas cannot capture structured bindings
        int n = SIGNATURE.relations[r].arity - 1; vector<vector<int>> cand(n); bool ok = true;
        for (int i = 0; i < n; i++) {
            if (ps[i] >= 0) cand[i] = outputs[ps[i]];
            else if (ps[i] <= -2) { cand[i] = {-1}; continue; }   // repeated argument: filled in by rec
            else {
                int s = SIGNATURE.argumentSorts[r][i];
                if (s < 0) { for (auto& kv : bySort) cand[i].insert(cand[i].end(), kv.second.begin(), kv.second.end()); }
                else if (bySort.count(s)) cand[i] = bySort[s];
                cand[i].insert(cand[i].end(), unsorted.begin(), unsorted.end());
            }
            if (cand[i].empty()) { ok = false; break; }
            stable_sort(cand[i].begin(), cand[i].end(), [&](int a, int b) { return S.weight[a] < S.weight[b]; });
        }
        if (!ok) continue;
        vector<int> args(n);
        function<void(int, int)> rec = [&](int i, int budget) {
            if ((long)S.parent.size() > LIMITS.maxElements) return;
            if (i == n) { if (S.lookupFun(r, args) < 0) { S.insertFun(r, args, -1); made++; } return; }
            if (ps[i] <= -2) { int x = args[-2 - ps[i]], w = S.weight[x]; if (w <= budget - (n - 1 - i)) { args[i] = x; rec(i + 1, budget - w); } return; }
            for (int x : cand[i]) { int w = S.weight[x]; if (w > budget - (n - 1 - i)) break; args[i] = x; rec(i + 1, budget - w); }
        };
        rec(0, L - 1);
    }
    return made;
}

enum { OPEN = 100 };

// ---------------------------------------------------------------------------------------

// returns PROVED, TIMEOUT, RESOURCE, SATURATED (no new terms possible: a finite model), or OPEN (the level reached cap)
// One undecided instance of the excluded middle p(t) | not__p(t) (neither side holds yet): first one about an atom
// of the goal (proof by contradiction); unless goalOnly, then any, over elements of increasing weight.
static bool findCaseSplit(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst, bool goalOnly, Pending& out) {
    vector<int> emRules; for (size_t ri = 0; ri < RULEBASE.rules.size(); ri++) if (RULEBASE.excludedMiddleRules.count(RULEBASE.rules[ri].name)) emRules.push_back((int)ri);
    if (emRules.empty()) return false;
    auto undecided = [&](int ri, const vector<int>& b) { const Rule& R = RULEBASE.rules[ri];
        for (auto& D : R.concl) { if (conclusionHolds(S, R, b, D)) return false; } return true; };
    for (int ri : emRules) { const Rule& R = RULEBASE.rules[ri];
        for (auto& g : goals) { vector<int> gb(g.nvars, -1); for (size_t i = 0; i < gconst.size() && i < gb.size(); i++) gb[i] = gconst[i];
            for (auto& ga : g.atoms) for (auto& D : R.concl) for (auto& a : D.atoms) if (a.rel == ga.rel) {
                vector<int> b(R.nvars, -1); bool ok = true;
                for (size_t c = 0; c < a.a.size() && ok; c++) { int y = gb[ga.a[c]]; if (y < 0) ok = false; else b[a.a[c]] = S.find(y); }
                for (int x : R.domainVars) if (b[x] < 0) ok = false;
                if (ok && undecided(ri, b)) { out = {ri, b}; return true; } } } }
    if (goalOnly) return false;
    for (int ri : emRules) if (RULEBASE.rules[ri].domainVars.empty()) { vector<int> b(RULEBASE.rules[ri].nvars, -1); if (undecided(ri, b)) { out = {ri, b}; return true; } }
    vector<int> el; for (int e = 0; e < (int)S.parent.size(); e++) if (S.find(e) == e) el.push_back(e);
    stable_sort(el.begin(), el.end(), [&](int a, int b) { return S.weight[a] < S.weight[b]; });
    for (size_t n = 1; n <= el.size(); n++)          // tuples whose heaviest element is el[n-1]
        for (int ri : emRules) { const Rule& R = RULEBASE.rules[ri]; int k = (int)R.domainVars.size(); if (k == 0) continue;
            vector<size_t> ix(k, 0);
            for (;;) {
                bool hasLast = false; for (size_t v : ix) if (v == n - 1) hasLast = true;
                if (hasLast) { vector<int> b(R.nvars, -1); for (int j = 0; j < k; j++) b[R.domainVars[j]] = el[ix[j]];
                    if (undecided(ri, b)) { out = {ri, b}; return true; } }
                int j = 0; while (j < k && ++ix[j] == n) { ix[j] = 0; j++; }
                if (j == k) break;
                if (LIMITS.elapsedSeconds() > LIMITS.timeLimit) return false;
            } }
    return false;
}

// ---------------------------------------------------------------------------------------

// the sort of rule variable x, from its first position in a conclusion (or a created term); -1 if unknown
static int ruleVariableSort(const Rule& R, int x) {
    for (auto& D : R.concl) for (auto& a : D.atoms) for (size_t i = 0; i < a.a.size(); i++) if (a.a[i] == x && a.rel < (int)SIGNATURE.argumentSorts.size() && i < SIGNATURE.argumentSorts[a.rel].size()) return SIGNATURE.argumentSorts[a.rel][i];
    for (auto& a : R.create) for (size_t i = 0; i < a.a.size(); i++) if (a.a[i] == x && a.rel < (int)SIGNATURE.argumentSorts.size() && i < SIGNATURE.argumentSorts[a.rel].size()) return SIGNATURE.argumentSorts[a.rel][i];
    return -1;
}

// ---------------------------------------------------------------------------------------

static Result saturate(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst, int splitDepth, int cap) {
    size_t lastDomain = 0;
    for (;;) {
        if (LIMITS.elapsedSeconds() > LIMITS.timeLimit) return TIMEOUT;
        if ((long)S.parent.size() > LIMITS.maxElements) return RESOURCE;
        S.rebuild();
        if (goalHolds(S, goals, gconst)) return PROVED;
        // contradiction ($false derived)?
        int falseRel = SIGNATURE.relationIndex.count({"$false/p", 0}) ? SIGNATURE.relationIndex[{"$false/p", 0}] : -1;
        if (falseRel >= 0 && S.tables[falseRel].size()) { SEARCH.closingLabel = SEARCH.trackLabels ? S.tables[falseRel].lab[0] : ~0ULL; return PROVED; }
        S.buildIndexes();
        int deltaRound = S.round; S.round++;
        bool newDomain = S.domain.size() != lastDomain; lastDomain = S.domain.size();
        // the excluded middle ranges over all elements (also constants and terms), not only over the domain
        bool newElems = S.parent.size() != SEARCH.elementsAtLastRound; SEARCH.elementsAtLastRound = S.parent.size();
        vector<int> allElems; if (!RULEBASE.excludedMiddleRules.empty() || SIGNATURE.matchOverAllElements) for (int e = 0; e < (int)S.parent.size(); e++) if (S.find(e) == e) allElems.push_back(e);
        vector<Pending> disj;
        size_t before = 0; for (auto& T : S.tables) before += T.size();
        long unionsBefore = S.nUnions;
        for (size_t ri = 0; ri < RULEBASE.rules.size(); ri++) {
            const Rule& R = RULEBASE.rules[ri]; SEARCH.currentRule = (int)ri;
            vector<vector<int>> binds;
            if (S.postponed.size() < RULEBASE.rules.size()) S.postponed.resize(RULEBASE.rules.size(), 0);
            if (S.deferLevel.size() < RULEBASE.rules.size()) { S.deferLevel.resize(RULEBASE.rules.size(), 0); S.bindBound.resize(RULEBASE.rules.size(), LIMITS.bindingsFirstRound); }
            if (S.deferLevel[ri] > S.level) { S.postponed[ri] = 1; continue; }   // deferred: too many bindings
            int dr = deltaRound;
            if (R.minCreateW > S.level) { S.postponed[ri] = 1; continue; }
            if (S.postponed[ri]) { S.postponed[ri] = 0; dr = 0; }   // now eligible: match in full once
            bool isEM = !RULEBASE.excludedMiddleRules.empty() && RULEBASE.excludedMiddleRules.count(R.name);
            if (isEM) continue;   // excluded-middle instances are chosen lazily, one per case split (findCaseSplit)
            if (R.prem.empty()) { if (dr == 0 || newDomain || (SIGNATURE.matchOverAllElements && newElems)) binds.push_back(vector<int>(R.nvars, -1)); }
            else { Matcher M(S, R, binds); M.bound = S.bindBound[ri];
                for (size_t i = 0; i < R.prem.size(); i++) if (S.tables[R.prem[i].rel].maxStamp >= dr) M.run((int)i, dr);
                if (M.overBound && S.bindBound[ri] < LIMITS.bindingsMax && LIMITS.elapsedSeconds() <= LIMITS.timeLimit) {   // defer it, matched in full later
                    S.bindBound[ri] = min(LIMITS.bindingsMax, S.bindBound[ri] * LIMITS.bindingsGrowth); S.deferLevel[ri] = S.level + 1; S.postponed[ri] = 1; continue; }
                if (M.aborted) return LIMITS.elapsedSeconds() > LIMITS.timeLimit ? TIMEOUT : RESOURCE;
                S.deferLevel[ri] = 0; }
            vector<vector<int>> all;
            for (auto& b : binds) {
                // enumerate the domain for unbound conclusion variables
                if (!R.domainVars.empty()) {
                    all = {b};
                    for (int x : R.domainVars) {
                        vector<vector<int>> nx;
                        for (auto& bb : all) { if (bb[x] >= 0) { nx.push_back(bb); continue; }
                            if (nx.size() > 20000000) return RESOURCE;   // the product of the ranges is too large
                            if ((nx.size() & 0xFFFF) == 0xFFFF && LIMITS.elapsedSeconds() > LIMITS.timeLimit) return TIMEOUT;
                            if (SIGNATURE.matchOverAllElements) { int s = ruleVariableSort(R, x);   // every element of the variable's sort (also terms)
                                for (int e : allElems) if (s < 0 || S.esort[e] < 0 || S.esort[e] == s) { auto c = bb; c[x] = e; nx.push_back(c); } }
                            else for (int e : S.domain) { auto c = bb; c[x] = e; nx.push_back(c); } }
                        all.swap(nx);
                    }
                }
                vector<int>* first = &b; vector<int>* last = &b + 1;
                if (!R.domainVars.empty()) { first = all.data(); last = all.data() + all.size(); }
                for (vector<int>* pb = first; pb != last; ++pb) { vector<int>& bb = *pb;
                    if (((pb - first) & 0xFFF) == 0xFFF && LIMITS.elapsedSeconds() > LIMITS.timeLimit) return TIMEOUT;   // (many bindings)
                    if (R.concl.size() == 1 && R.concl[0].exvars.empty()) {
                        if (R.concl[0].isFalse) { LabelScope g(S, premisesLabel(S, R, bb)); S.insertPred(SIGNATURE.relationId("$false", 0, false), {});
                            if (OPT_PROOF && SEARCH.currentRule >= 0) { logFiringAt(S, R, bb, -1); } continue; }
                        if (conclusionHolds(S, R, bb, R.concl[0])) continue;
                        postponeFiring(S, fireIfNew(S, R, bb, R.concl[0]), (int)ri, bb);
                    } else {
                        bool any = false; for (auto& D : R.concl) if (conclusionHolds(S, R, bb, D)) { any = true; break; }
                        if (any) continue;
                        if (R.concl.size() == 1) postponeFiring(S, fireIfNew(S, R, bb, R.concl[0]), (int)ri, bb);
                        else if (R.concl.empty()) { LabelScope g(S, premisesLabel(S, R, bb)); S.insertPred(SIGNATURE.relationId("$false", 0, false), {});
                            if (OPT_PROOF && SEARCH.currentRule >= 0) logFiringAt(S, R, bb, -1); }
                        else { disj.push_back({(int)ri, bb}); S.disjPending.push_back({(int)ri, bb}); }
                    }
                }
                if (LIMITS.elapsedSeconds() > LIMITS.timeLimit) return TIMEOUT;
            }
            if (!binds.empty() && goalHolds(S, goals, gconst)) return PROVED;   // so that the rule order matters
        }
        size_t after = 0; for (auto& T : S.tables) after += T.size();
        bool progress = after != before || !S.pendingUnions.empty() || S.nUnions != unionsBefore;
        if (!progress) {
            S.rebuild();
            if (goalHolds(S, goals, gconst)) return PROVED;
            // disjunctive firings of earlier rounds count too (semi-naive matching finds each binding only once)
            { vector<pair<int, vector<int>>> keep;
              for (auto& p : S.disjPending) { const Rule& R = RULEBASE.rules[p.first]; bool any = false;
                  for (auto& D : R.concl) if (conclusionHolds(S, R, p.second, D)) { any = true; break; }
                  if (!any) keep.push_back(p); }
              // excluded middle last; among its instances, first those about the goal's atoms (proof by contradiction)
              auto aboutGoal = [&](const pair<int, vector<int>>& p) {
                  const Rule& R = RULEBASE.rules[p.first];
                  for (auto& g : goals) { vector<int> gb(g.nvars, -1); for (size_t i = 0; i < gconst.size() && i < gb.size(); i++) gb[i] = gconst[i];
                      for (auto& ga : g.atoms) for (auto& D : R.concl) {
                          for (auto& a : D.atoms) if (a.rel == ga.rel) { bool same = true;
                              for (size_t c = 0; c < a.a.size() && same; c++) { int x = p.second[a.a[c]], y = gb[ga.a[c]]; same = x >= 0 && y >= 0 && S.find(x) == S.find(y); }
                              if (same) return true; } } }
                  return false; };
              stable_partition(keep.begin(), keep.end(), [&](const pair<int, vector<int>>& p) { return !RULEBASE.excludedMiddleRules.count(RULEBASE.rules[p.first].name); });
              { auto em = find_if(keep.begin(), keep.end(), [&](const pair<int, vector<int>>& p) { return RULEBASE.excludedMiddleRules.count(RULEBASE.rules[p.first].name) > 0; });
                stable_partition(em, keep.end(), aboutGoal); }
              S.disjPending.swap(keep);
              // a split whose existential case would need a witness heavier than the level waits for the level
              // (otherwise case splits could create new elements without bound)
              disj.clear(); for (auto& p : S.disjPending) { const Rule& R = RULEBASE.rules[p.first]; bool fits = true;
                  for (auto& D : R.concl) if (witnessWeight(S, p.second, D) > S.level) fits = false;
                  // the excluded middle is the last resort: an instance about the goal at any time, the others only
                  // when the level cannot be raised any more (the proof may need only witnesses of a higher level)
                  if (fits && RULEBASE.excludedMiddleRules.count(R.name) && S.level < cap && !aboutGoal(p)) fits = false;
                  if (fits) disj.push_back({p.first, p.second}); }
              // proof by contradiction first: an undecided excluded-middle instance about the goal (one branch is the goal)
              { Pending em; if (findCaseSplit(S, goals, gconst, true, em)) disj.insert(disj.begin(), em);
                else if (disj.empty() && findCaseSplit(S, goals, gconst, S.level < cap, em)) disj.push_back(em); } }
            if (!disj.empty() && splitDepth >= 20000) return RESOURCE;   // nesting deeper than the stack (1 GB) allows
            if (!disj.empty()) {   // case split on the first unsatisfied disjunctive conclusion
                SEARCH.caseSplitUsed = true;
                const Rule& R = RULEBASE.rules[disj[0].rule]; Result res = PROVED;
                uint64_t bit = 1ULL << min(splitDepth, 63), acc = premisesLabel(S, R, disj[0].bind);
                int me = SEARCH.currentCase; if (OPT_PROOF) SEARCH.keepElementDefinitions(me, S.parent.size());
                for (auto& D : R.concl) {
                    Saturation C = S; int kid = -1;
                    if (OPT_PROOF) { CaseNode k; k.parent = me; k.begin = SEARCH.firingLog.size(); k.ebase = C.parent.size(); SEARCH.cases.push_back(k);
                        kid = (int)SEARCH.cases.size() - 1; SEARCH.cases[me].kids.push_back(kid); SEARCH.currentCase = kid; }
                    SEARCH.currentRule = disj[0].rule;   // (the firing of the case is logged with its rule)
                    SEARCH.caseLabel = bit; fireIfNew(C, R, disj[0].bind, D); SEARCH.caseLabel = 0;
                    Result r = saturate(C, goals, gconst, splitDepth + 1, cap);
                    if (OPT_PROOF) { SEARCH.cases[kid].end = SEARCH.firingLog.size(); if (SEARCH.cases[kid].kids.empty()) SEARCH.keepElementDefinitions(kid, C.parent.size()); SEARCH.currentCase = me; }
                    if (r == PROVED) {
                        if (!(SEARCH.closingLabel & bit)) { if (OPT_PROOF) SEARCH.cases[me].bj = kid; return PROVED; }   // closed without this case: so is this branch
                        acc |= SEARCH.closingLabel & ~(splitDepth >= 63 ? 0ULL : bit); }
                    if (r == PROVED) continue;
                    if (r == (Result)OPEN) { res = (Result)OPEN; continue; }   // other branches may still fail finitely
                    return r;
                }
                SEARCH.closingLabel = acc;
                return res;
            }
            // raise the level: create the terms of the new weight and replay the firings that waited for it
            if (S.level + 1 > cap) return (Result)OPEN;
            S.level++;
            long made = createTermsUpToWeight(S, S.level);
            long replay = 0;
            while (!S.blocked.empty() && S.blocked.begin()->first <= S.level) {
                vector<pair<int, vector<int>>> todo; todo.swap(S.blocked.begin()->second); S.blocked.erase(S.blocked.begin());
                S.nblocked -= (long)todo.size();
                for (auto& pd : todo) { SEARCH.currentRule = pd.first; const Rule& R = RULEBASE.rules[pd.first];
                    if ((++replay & 0xFFFF) == 0 && LIMITS.elapsedSeconds() > LIMITS.timeLimit) return TIMEOUT;
                    if (!conclusionHolds(S, R, pd.second, R.concl[0])) postponeFiring(S, fireIfNew(S, R, pd.second, R.concl[0]), pd.first, pd.second); }
            }
            if (made == 0 && replay == 0 && S.blocked.empty() && S.disjPending.empty() && S.level > 64) {
                bool deferred = false; for (int d : S.deferLevel) if (d > 0) deferred = true;
                if (deferred) continue;   // a deferred rule is matched at this level first
                if (!S.guardTerms && !RULEBASE.triggerTemplates.empty()) {   // nothing else to do: the terms of the guards too (fairness)
                    S.guardTerms = true; if (createTermsUpToWeight(S, S.level) > 0) continue; }
                return SATURATED; }
            continue;
        }
    }
}

// ------------------------------------------------------------------------------------------------------------------
// The construction of the proof: writeProof (below) replays the firings in a ProofBuilder, a congruence closure with
// a proof forest; extractProof derives the goal backwards and makes THE_PROOF.

struct GroundLiteral { bool eq = false; string p; vector<int> a; };

// Equality given as a predicate (detectEqualityPredicate): the proofs are given in terms of its axioms. Every step by a built-in
// equality axiom (reflexivity, symmetry, transitivity, substitution) is derived from the given axioms that detectEqualityPredicate
// dropped (with = for the predicate), and = is written as the predicate in the proof.
struct EqualityPredicateAxiom { string name; vector<string> vars; vector<FormP> prem; FormP concl; };
struct EqualityPredicate { bool on = false; string pred; vector<EqualityPredicateAxiom> axioms; vector<pair<string, FormP>> original; set<string> builtin; string err; };
static EqualityPredicate EQUALITY_PREDICATE;
struct LemmaInstance { int axiom = -1; string name; vector<pair<string, int>> subst; vector<GroundLiteral> prem, concl; int seqAt = 0; };
struct ProofBuilder {
    // hash-consed ground terms
    struct PNode { string f; vector<int> k; };
    vector<PNode> nodes; map<pair<string, vector<int>>, int> hc;
    vector<int> uf, pfp, pfr; vector<char> added; vector<vector<int>> uses;
    map<pair<string, vector<int>>, int> sig;
    struct Edge { int a, b, inst, seq; }; vector<Edge> edges; int seq = 0;
    struct Fact { string p; vector<int> a; int inst, seq; }; vector<Fact> facts; map<string, vector<int>> byPred;
    vector<LemmaInstance> insts; string err;
    int makeTerm(const string& f, const vector<int>& k);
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
    set<string> done; vector<string> axOrder; set<string> axSeen; map<string, string> axText;
    set<int> instBusy, instDone;
    string fmt(int n, const string& sep = ", ");
    string statementOf(const GroundLiteral& L);
    GroundLiteral eqLit(int a, int b);
    void useAxiom(const string& name, const string& text);
    struct Step { GroundLiteral lit; string stmt, ax, line; vector<string> from; vector<pair<string, int>> inst; int instId; };
    vector<Step> steps;
    void emitStep(const GroundLiteral& L, const vector<string>& from, const string& ax, const vector<pair<string, int>>& inst, int instId = -1);
    map<string, GroundLiteral> litOf;   // the statements emitted
    bool emitGiven(const GroundLiteral& L, const vector<GroundLiteral>& given, int depth);
    bool matchTerm(const TermP& t, int n, map<string, int>& b);
    // keep only the steps the goal depends on (every step is derived on demand, but this guarantees it)
    void prune(const vector<string>& goals);
    size_t pruned = 0;
    bool proveLit(const GroundLiteral& L, int limit);
    bool proveAtom(const string& p, const vector<int>& a, int limit);
    static string subName(string n);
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

int ProofBuilder::makeTerm(const string& f, const vector<int>& k) {
    auto key = make_pair(f, k); auto it = hc.find(key); if (it != hc.end()) return it->second;
    nodes.push_back({f, k}); int n = (int)nodes.size() - 1; hc[key] = n;
    uf.push_back(n); pfp.push_back(-1); pfr.push_back(-1); added.push_back(0); uses.emplace_back(); return n; }

// ---------------------------------------------------------------------------------------

int ProofBuilder::find(int x) { while (uf[x] != x) { uf[x] = uf[uf[x]]; x = uf[x]; } return x; }

// ---------------------------------------------------------------------------------------

pair<string, vector<int>> ProofBuilder::key(int n) { vector<int> k; for (int c : nodes[n].k) k.push_back(find(c)); return {nodes[n].f, k}; }

// ---------------------------------------------------------------------------------------

void ProofBuilder::addTerm(int n) {
    if (added[n]) { return; } for (int c : nodes[n].k) addTerm(c); added[n] = 1;
    auto k = key(n); auto it = sig.find(k);
    if (it != sig.end() && find(it->second) != find(n)) queue.push_back({n, it->second, -1}); else if (it == sig.end()) sig[k] = n;
    for (int c : nodes[n].k) uses[find(c)].push_back(n);
    flushPending(); }

// ---------------------------------------------------------------------------------------

void ProofBuilder::reroot(int x) { int prev = -1, pe = -1, cur = x;
    while (cur != -1) { int nx = pfp[cur], e = pfr[cur]; pfp[cur] = prev; pfr[cur] = pe; prev = cur; pe = e; cur = nx; } }

// ---------------------------------------------------------------------------------------

void ProofBuilder::merge(int a, int b, int inst) { queue.push_back({a, b, inst}); flushPending(); }

// ---------------------------------------------------------------------------------------

void ProofBuilder::flushPending() {
    while (!queue.empty()) {
        auto [a, b, inst] = queue.back(); queue.pop_back();
        int ra = find(a), rb = find(b); if (ra == rb) continue;
        reroot(a); edges.push_back({a, b, inst, seq++}); pfp[a] = b; pfr[a] = (int)edges.size() - 1;
        if (uses[ra].size() > uses[rb].size()) swap(ra, rb);
        uf[ra] = rb;
        for (int p : uses[ra]) { auto k = key(p); auto it = sig.find(k);
            if (it != sig.end()) { if (find(it->second) != find(p)) queue.push_back({p, it->second, -1}); } else sig[k] = p; }
        uses[rb].insert(uses[rb].end(), uses[ra].begin(), uses[ra].end()); uses[ra].clear();
    } }

// ---------------------------------------------------------------------------------------

// replay one instance: add its terms, then assert its conclusion
void ProofBuilder::replayFiring(int k) {
    LemmaInstance& I = insts[k];
    for (auto* v : {&I.prem, &I.concl}) for (auto& L : *v) for (int n : L.a) addTerm(n);
    I.seqAt = seq;
    for (auto& L : I.concl) {
        if (L.eq) merge(L.a[0], L.a[1], k);
        else { facts.push_back({L.p, L.a, k, seq++}); byPred[L.p].push_back((int)facts.size() - 1); } } }

// ---------------------------------------------------------------------------------------

string ProofBuilder::fmt(int n, const string& sep) { string s = nodes[n].f; if (nodes[n].k.empty()) return s; s += "(";
    for (size_t i = 0; i < nodes[n].k.size(); i++) { s += (i ? sep : "") + fmt(nodes[n].k[i], sep); } return s + ")"; }

// ---------------------------------------------------------------------------------------

string ProofBuilder::statementOf(const GroundLiteral& L) {
    if (L.eq) return esc(fmt(L.a[0]) + " = " + fmt(L.a[1]));
    if (L.p == "$false") return "\\bot";
    string s = L.p + "("; for (size_t i = 0; i < L.a.size(); i++) s += (i ? ", " : "") + fmt(L.a[i]); return esc(s + ")"); }

// ---------------------------------------------------------------------------------------

GroundLiteral ProofBuilder::eqLit(int a, int b) { GroundLiteral L; L.eq = true; L.a = {a, b}; return L; }

// ---------------------------------------------------------------------------------------

void ProofBuilder::useAxiom(const string& name, const string& text) {
    if (EQUALITY_PREDICATE.on && (name == "eq_reflx" || name == "eq_symm" || name == "eq_sub1" || EQUALITY_PREDICATE.builtin.count(name))) return;   // (the given axioms instead)
    if (axSeen.insert(name).second) { axOrder.push_back(name); axText[name] = text; } }

// ---------------------------------------------------------------------------------------

void ProofBuilder::emitStep(const GroundLiteral& L, const vector<string>& from, const string& ax, const vector<pair<string, int>>& inst, int instId) {
    string s = statementOf(L);
    if (done.count(s)) { return; }
    if (EQUALITY_PREDICATE.on && (ax == "eq_reflx" || ax == "eq_symm" || ax == "eq_sub1" || EQUALITY_PREDICATE.builtin.count(ax))) {
        vector<GroundLiteral> g; for (auto& f : from) { auto it = litOf.find(f); if (it != litOf.end()) g.push_back(it->second); }
        if (!emitGiven(L, g, 2) && EQUALITY_PREDICATE.err.empty()) EQUALITY_PREDICATE.err = "the step " + s + " (" + ax + ") is not derived from the given axioms of " + EQUALITY_PREDICATE.pred;
        return; }
    done.insert(s); litOf[s] = L;
    string l = "\\proofstep{0}{$" + s + "$ ({\\scriptsize by MP, ";
    if (!from.empty()) { l += "from "; for (size_t i = 0; i < from.size(); i++) l += (i ? ", " : "") + string("$") + from[i] + "$"; l += " "; }
    l += "using axiom " + esc(ax);
    if (!inst.empty()) { l += "; instantiation: "; for (size_t i = 0; i < inst.size(); i++) l += (i ? ",  " : "") + string("$") + inst[i].first + "$ $\\mapsto$  $" + esc(fmt(inst[i].second, ",")) + "$"; }
    steps.push_back({L, s, ax, l + "}) }", from, inst, instId}); }

// ---------------------------------------------------------------------------------------

// keep only the steps the goal depends on (every step is derived on demand, but this guarantees it)
void ProofBuilder::prune(const vector<string>& goals) {
    map<string, int> at; for (size_t i = 0; i < steps.size(); i++) at[steps[i].stmt] = (int)i;
    vector<char> need(steps.size(), 0); vector<int> st;
    for (auto& g : goals) if (at.count(g)) st.push_back(at[g]);
    while (!st.empty()) { int i = st.back(); st.pop_back(); if (need[i]) continue; need[i] = 1;
        for (auto& f : steps[i].from) if (at.count(f)) st.push_back(at[f]); }
    vector<Step> s2; for (size_t i = 0; i < steps.size(); i++) if (need[i]) s2.push_back(steps[i]);
    pruned = steps.size() - s2.size(); steps.swap(s2); }

// ---------------------------------------------------------------------------------------

bool ProofBuilder::proveLit(const GroundLiteral& L, int limit) { return L.eq ? proveEq(L.a[0], L.a[1], limit) : proveAtom(L.p, L.a, limit); }

// ---------------------------------------------------------------------------------------

bool ProofBuilder::proveAtom(const string& p, const vector<int>& a, int limit) {
    GroundLiteral G; G.p = p; G.a = a; if (done.count(statementOf(G))) return true;
    int best = -1;
    for (int fi : byPred[p]) { Fact& F = facts[fi]; if (F.seq >= limit) continue; bool ok = true;
        for (size_t i = 0; i < a.size(); i++) if (find(F.a[i]) != find(a[i])) { ok = false; break; }
        if (ok) for (size_t i = 0; i < a.size(); i++) if (pathMaxSeq(F.a[i], a[i]) >= limit) { ok = false; break; }   // equal already then
        if (ok) { best = fi; break; } }
    if (best < 0) { err = "no fact for " + statementOf(G); return false; }
    Fact F = facts[best];
    if (!proveLemmaInstance(F.inst)) return false;
    vector<int> cur = F.a;
    for (size_t i = 0; i < a.size(); i++) if (cur[i] != a[i]) {
        if (!proveEq(cur[i], a[i], limit)) return false;
        vector<int> nx = cur; nx[i] = a[i];
        GroundLiteral A; A.p = p; A.a = cur; GroundLiteral B; B.p = p; B.a = nx;
        string ax = subName(p + "_sub" + to_string(i)); subAxiom(ax, p, (int)a.size(), (int)i, false);
        vector<pair<string, int>> inst; for (size_t j = 0; j < a.size(); j++) inst.push_back({letter((int)j), cur[j]}); inst.push_back({"X", a[i]});
        emitStep(B, {statementOf(eqLit(cur[i], a[i])), statementOf(A)}, ax, inst); cur = nx; }
    return true; }

// ---------------------------------------------------------------------------------------

string ProofBuilder::subName(string n) {   // generated substitution axioms must not clash with input axioms
    for (;;) { bool clash = false; for (auto& a : AXIOMS) if (a.first == n) { clash = true; break; } if (!clash) return n; n += "x"; } }

// ---------------------------------------------------------------------------------------

string ProofBuilder::letter(int j) { string L = "ABCDEFGHIJKLMNOPQRSTUVWYZ"; return string(1, L[j % L.size()]); }

// ---------------------------------------------------------------------------------------

bool ProofBuilder::matchTerm(const TermP& t, int n, map<string, int>& b) {
    if (t->isVar) { auto it = b.find(t->name); if (it != b.end()) return it->second == n; b[t->name] = n; return true; }
    if (nodes[n].f != t->name || nodes[n].k.size() != t->args.size()) return false;
    for (size_t i = 0; i < t->args.size(); i++) if (!matchTerm(t->args[i], nodes[n].k[i], b)) return false;
    return true; }

// ---------------------------------------------------------------------------------------

// L from the facts given, by one given axiom of the equality predicate; a premise may also be a given equation reversed
// or an equation t = t, derived first (depth: how deep such derivations may go)
bool ProofBuilder::emitGiven(const GroundLiteral& L, const vector<GroundLiteral>& given, int depth) {
    string s = statementOf(L); if (done.count(s)) return true;
    for (auto& D : EQUALITY_PREDICATE.axioms) {
        const FormP& c = D.concl;
        if (L.eq != (c->kind == "eq") || (!L.eq && c->pred != L.p) || c->args.size() != L.a.size()) continue;
        map<string, int> b0; bool ok = true;
        for (size_t i = 0; ok && i < L.a.size(); i++) ok = matchTerm(c->args[i], L.a[i], b0);
        if (!ok) continue;
        // the premises, one by one: a given fact, a given equation reversed, or t = t
        struct Use { GroundLiteral lit; int how; };   // how: 0 given, 1 reversed, 2 reflexivity
        vector<Use> uses; map<string, int> bf;
        function<bool(size_t, map<string, int>)> go = [&](size_t k, map<string, int> b) -> bool {
            if (k == D.prem.size()) { for (auto& v : D.vars) if (!b.count(v)) return false; bf = b; return true; }
            const FormP& q = D.prem[k];
            for (auto& g : given) for (int how = 0; how < 2; how++) {
                if (how == 1 && (!g.eq || depth == 0)) continue;
                if (g.eq != (q->kind == "eq") || (!g.eq && q->pred != g.p) || q->args.size() != g.a.size()) continue;
                GroundLiteral h = g; if (how == 1) swap(h.a[0], h.a[1]);
                map<string, int> b2 = b; bool m = true;
                for (size_t i = 0; m && i < h.a.size(); i++) m = matchTerm(q->args[i], h.a[i], b2);
                if (!m) continue;
                uses.push_back({h, how}); if (go(k + 1, b2)) return true; uses.pop_back(); }
            if (q->kind == "eq" && depth > 0) {   // t = t, for a term t bound already (or bound by the other side)
                for (int side = 0; side < 2; side++) { map<string, int> b2 = b; int n = -1;
                    function<int(const TermP&)> inst = [&](const TermP& t) -> int {
                        if (t->isVar) { auto it = b2.find(t->name); return it == b2.end() ? -1 : it->second; }
                        vector<int> k; for (auto& a : t->args) { int x = inst(a); if (x < 0) return -1; k.push_back(x); } return makeTerm(t->name, k); };
                    n = inst(q->args[side]); if (n < 0) continue;
                    if (!matchTerm(q->args[1 - side], n, b2)) continue;
                    GroundLiteral h = eqLit(n, n); uses.push_back({h, 2}); if (go(k + 1, b2)) return true; uses.pop_back(); } }
            return false; };
        if (!go(0, b0)) continue;
        // the derivations of the premises first
        bool sub = true;
        for (auto& u : uses) {
            if (u.how == 1) { GroundLiteral r = u.lit; swap(r.a[0], r.a[1]); sub = emitGiven(u.lit, {r}, depth - 1); }
            else if (u.how == 2) sub = emitGiven(u.lit, {}, depth - 1);
            if (!sub) break; }
        if (!sub) continue;
        vector<string> from; for (auto& u : uses) from.push_back(statementOf(u.lit));
        vector<pair<string, int>> inst; for (auto& v : D.vars) inst.push_back({v, bf[v]});
        for (auto& u : uses) for (int x : u.lit.a) addTerm(x);
        // (as emit, without the interception)
        done.insert(s); litOf[s] = L;
        string l = "\\proofstep{0}{$" + s + "$ ({\\scriptsize by MP, ";
        if (!from.empty()) { l += "from "; for (size_t i = 0; i < from.size(); i++) l += (i ? ", " : "") + string("$") + from[i] + "$"; l += " "; }
        l += "using axiom " + esc(D.name);
        if (!inst.empty()) { l += "; instantiation: "; for (size_t i = 0; i < inst.size(); i++) l += (i ? ",  " : "") + string("$") + inst[i].first + "$ $\\mapsto$  $" + esc(fmt(inst[i].second, ",")) + "$"; }
        steps.push_back({L, s, D.name, l + "}) }", from, inst, -1});
        return true; }
    return false; }

// ---------------------------------------------------------------------------------------

void ProofBuilder::subAxiom(const string& name, const string& f, int n, int i, bool fun) {
    EQUALITY_PREDICATE.builtin.insert(name);
    string q, a1, a2; for (int j = 0; j < n; j++) { q += "\\forall " + letter(j) + " \\; "; a1 += (j ? ", " : "") + letter(j); a2 += (j ? ", " : "") + (j == i ? string("X") : letter(j)); }
    q += "\\forall X \\; ";
    string body = fun ? "( " + letter(i) + " = X \\Rightarrow " + esc(f + "(" + a1 + ") = " + f + "(" + a2 + ")") + "\\;)"
                      : "( " + letter(i) + " = X\\wedge " + esc(f + "(" + a1 + ")") + " \\Rightarrow " + esc(f + "(" + a2 + ")") + "\\;)";
    useAxiom(name, q + body); }

// ---------------------------------------------------------------------------------------

int ProofBuilder::pathMaxSeq(int a, int b) {   // the latest edge on the path a .. b (-1: a == b)
    if (a == b) { return -1; } if (find(a) != find(b)) return INT_MAX;
    set<int> onA; for (int x = a; x != -1; x = pfp[x]) onA.insert(x);
    int m = -1, lca = b; while (!onA.count(lca)) { m = max(m, edges[pfr[lca]].seq); lca = pfp[lca]; }
    for (int x = a; x != lca; x = pfp[x]) m = max(m, edges[pfr[x]].seq);
    return m; }

// ---------------------------------------------------------------------------------------

// a = b along the proof forest, by transitivity of the edges
bool ProofBuilder::proveEq(int a, int b, int limit) {
    string s = statementOf(eqLit(a, b)); if (done.count(s)) return true;
    if (a == b) { useAxiom("eq_reflx", "\\forall A \\; ( A = A\\;)"); emitStep(eqLit(a, b), {}, "eq_reflx", {{"A", a}}); return true; }
    if (find(a) != find(b)) { err = "not equal: " + s; return false; }
    vector<int> pa; for (int x = a; x != -1; x = pfp[x]) pa.push_back(x);
    set<int> onA(pa.begin(), pa.end()); vector<int> pb; int lca = b; while (!onA.count(lca)) { pb.push_back(lca); lca = pfp[lca]; }
    vector<array<int, 3>> path;   // edge, from, to
    for (int x = a; x != lca; x = pfp[x]) path.push_back({pfr[x], x, pfp[x]});
    for (int i = (int)pb.size() - 1; i >= 0; i--) path.push_back({pfr[pb[i]], pfp[pb[i]], pb[i]});
    for (auto& e : path) { if (edges[e[0]].seq >= limit) { err = "edge order"; }
        if (!proveUnionEdge(e[0], e[1], e[2])) return false; }
    int cur = path[0][2];
    for (size_t i = 1; i < path.size(); i++) {
        int nx = path[i][2];
        useAxiom("eq_sub1", "\\forall A \\; \\forall B \\; \\forall X \\; ( A = B\\wedge B = X \\Rightarrow A = X\\;)");
        emitStep(eqLit(a, nx), {statementOf(eqLit(a, cur)), statementOf(eqLit(cur, nx))}, "eq_sub1", {{"A", a}, {"B", cur}, {"X", nx}});
        cur = nx; }
    return true; }

// ---------------------------------------------------------------------------------------

void ProofBuilder::symm(int a, int b) {   // from a = b: b = a
    useAxiom("eq_symm", "\\forall A \\; \\forall B \\; ( A = B \\Rightarrow B = A\\;)");
    emitStep(eqLit(b, a), {statementOf(eqLit(a, b))}, "eq_symm", {{"A", a}, {"B", b}}); }

// ---------------------------------------------------------------------------------------

bool ProofBuilder::proveUnionEdge(int e, int from, int /*to*/) {
    Edge E = edges[e];
    if (!done.count(statementOf(eqLit(E.a, E.b)))) {
        if (E.inst >= 0) { if (!proveLemmaInstance(E.inst)) return false; }
        else if (!proveCong(E.a, E.b, E.seq)) return false; }
    if (from != E.a) symm(E.a, E.b);
    return true; }

// ---------------------------------------------------------------------------------------

bool ProofBuilder::proveCong(int a, int b, int limit) {   // f(x..) = f(y..): one argument at a time, then transitivity
    const string f = nodes[a].f; vector<int> cur = nodes[a].k, y = nodes[b].k; vector<int> chain = {a};
    for (size_t i = 0; i < cur.size(); i++) if (find(cur[i]) != find(y[i]) || cur[i] != y[i]) {
        if (cur[i] == y[i]) continue;
        if (!proveEq(cur[i], y[i], limit)) return false;
        vector<int> nx = cur; nx[i] = y[i]; int from = makeTerm(f, cur), to = makeTerm(f, nx);
        string ax = subName(f + "_sub" + to_string(i)); subAxiom(ax, f, (int)cur.size(), (int)i, true);
        vector<pair<string, int>> inst; for (size_t j = 0; j < cur.size(); j++) inst.push_back({letter((int)j), cur[j]}); inst.push_back({"X", y[i]});
        emitStep(eqLit(from, to), {statementOf(eqLit(cur[i], y[i]))}, ax, inst); chain.push_back(to); cur = nx; }
    for (size_t i = 2; i < chain.size(); i++) {
        useAxiom("eq_sub1", "\\forall A \\; \\forall B \\; \\forall X \\; ( A = B\\wedge B = X \\Rightarrow A = X\\;)");
        emitStep(eqLit(a, chain[i]), {statementOf(eqLit(a, chain[i - 1])), statementOf(eqLit(chain[i - 1], chain[i]))}, "eq_sub1", {{"A", a}, {"B", chain[i - 1]}, {"X", chain[i]}}); }
    return true; }

// ---------------------------------------------------------------------------------------

bool ProofBuilder::proveLemmaInstance(int k) {
    if (instDone.count(k)) return true;
    if (instBusy.count(k)) { err = "cyclic justification"; return false; }
    instBusy.insert(k); LemmaInstance& I = insts[k];
    vector<string> from;
    for (auto& L : I.prem) { if (!proveLit(L, I.seqAt)) return false; from.push_back(statementOf(L)); }
    for (auto& L : I.concl) emitStep(L, from, I.name, I.subst, k);
    instBusy.erase(k); instDone.insert(k); return true; }

// ---------------------------------------------------------------------------------------

static int groundTerm(ProofBuilder& P, const TermP& t, const map<string, int>& s, bool& ok) {
    if (t->isVar) { auto it = s.find(t->name); if (it == s.end()) { ok = false; return 0; } return it->second; }
    vector<int> k; for (auto& a : t->args) k.push_back(groundTerm(P, a, s, ok)); return P.makeTerm(t->name, k); }

// ---------------------------------------------------------------------------------------

static void groundLits(ProofBuilder& P, const FormP& f, const map<string, int>& s, vector<GroundLiteral>& out, bool& ok) {
    if (f->kind == "and") { for (auto& g : f->sub) groundLits(P, g, s, out, ok); return; }
    if (f->kind == "true") return;
    if (f->kind == "false") { GroundLiteral L; L.p = "$false"; out.push_back(L); return; }   // a contradiction (written \bot)
    if (f->kind == "ex") { groundLits(P, f->sub[0], s, out, ok); return; }
    if (f->kind == "atom") { GroundLiteral L; L.p = f->pred; for (auto& a : f->args) L.a.push_back(groundTerm(P, a, s, ok)); out.push_back(L); return; }
    if (f->kind == "eq") { GroundLiteral L; L.eq = true; L.a = {groundTerm(P, f->args[0], s, ok), groundTerm(P, f->args[1], s, ok)}; out.push_back(L); return; }
    ok = false; }

// a contrapositive made by the prover (contrapositives): the instance of its lemma (PStep::base, bPrem, bConcl)
static void contrapositiveStepInfo(ProofBuilder& P, const ProofBuilder::Step& st, PStep& s, const function<PT(int)>& pt);

// ---------------------------------------------------------------------------------------
// The proof of the goal (after the firings were replayed): extracted backwards, as THE_PROOF (ADGlibGeoProof.h), and given to
// PROOF_EXPORT, if set
// literals ps (atoms, equations) matched to the facts of P, extending s (variable -> term); found(): the next match
// (true: stop). A literal is matched once its function terms have no unbound variables; a variable bound by no
// literal is any constant.
static bool matchLits(ProofBuilder& P, const vector<FormP>& ps, map<string, int>& s, const function<bool()>& found) {
    function<void(const TermP&, bool&)> unb = [&](const TermP& u, bool& x) { if (u->isVar && !s.count(u->name)) x = true; for (auto& a : u->args) unb(a, x); };
    auto ready = [&](const TermP& u) { if (u->isVar) return true; bool x = false; unb(u, x); return !x; };
    vector<char> used(ps.size(), 0); long budget = 100000;
    function<bool(size_t)> go = [&](size_t left) -> bool {
        if (--budget < 0) return false;
        if (left == 0) {   // variables bound by no literal: a constant
            set<string> vs; function<void(const TermP&)> all = [&](const TermP& u) { if (u->isVar && !s.count(u->name)) vs.insert(u->name); for (auto& a : u->args) all(a); };
            for (auto& q : ps) for (auto& a : q->args) all(a);
            if (!vs.empty()) { int c = -1; for (size_t n = 0; n < P.nodes.size(); n++) if (P.nodes[n].k.empty() && P.added[n]) { c = (int)n; break; }
                if (c < 0) { c = P.makeTerm(DOMAIN_ELEMENT, {}); P.addTerm(c); }   // (no term yet: the element of the domain)
                map<string, int> save = s; for (auto& v : vs) s[v] = c; if (found()) return true; s = save; return false; }
            return found(); }
        for (size_t i = 0; i < ps.size(); i++) { if (used[i]) continue; const FormP& q = ps[i];
            bool ok = true; for (auto& a : q->args) if (!ready(a)) ok = false;
            if (!ok) continue;
            used[i] = 1; bool r = false;
            auto term = [&](const TermP& a, int& n) { if (a->isVar) { auto it = s.find(a->name); if (it == s.end()) return false; n = it->second; return true; }
                bool g = true; n = groundTerm(P, a, s, g); if (g) P.addTerm(n); return g; };
            if (q->kind == "eq") {
                int x, y; bool bx = term(q->args[0], x), by = term(q->args[1], y);
                if (bx && by) r = P.find(x) == P.find(y) && go(left - 1);
                else if (bx || by) { map<string, int> save = s; s[(bx ? q->args[1] : q->args[0])->name] = bx ? x : y; r = go(left - 1); if (!r) s = save; }
                else { used[i] = 0; continue; }   // both unbound: later (or a constant)
            } else if (q->kind == "atom") {
                auto it = P.byPred.find(q->pred);
                if (it != P.byPred.end()) for (int fi : vector<int>(it->second)) { auto& Fa = P.facts[fi]; if (Fa.a.size() != q->args.size()) continue;
                    map<string, int> save = s; bool m = true;
                    for (size_t j = 0; j < q->args.size() && m; j++) { auto& a = q->args[j];
                        if (a->isVar && !s.count(a->name)) s[a->name] = Fa.a[j];
                        else { int n; m = term(a, n) && P.find(n) == P.find(Fa.a[j]); } }
                    if (m && go(left - 1)) { r = true; break; }
                    s = save; }
            } else if (q->kind == "true") r = go(left - 1);
            used[i] = 0; return r; }
        // only equations between unbound variables are left: a constant for them
        return go(0); };
    return go(ps.size());
}

// a goal with disjunctions or existentials (PROOF_GOAL.alternatives: its alternatives, conjunctions of literals over the
// conjecture's constants and existential variables)
struct ProofGoal {
    vector<vector<FormP>> alternatives;   // the goal's alternatives (conjunctions of literals)
    bool hasAlternatives = false;
    map<string, int> constants;           // the constants of the goal's variables
    bool negated = false;                 // the conjecture was turned into a proof by contradiction (contrapositives)
};
static ProofGoal PROOF_GOAL;
static bool goalAlternatives(const FormP& f, vector<vector<FormP>>& out) {
    if (f->kind == "ex") return goalAlternatives(f->sub[0], out);
    if (f->kind == "or") { for (auto& g : f->sub) if (!goalAlternatives(g, out)) return false; return true; }
    if (f->kind == "and") { vector<vector<FormP>> acc = {{}};
        for (auto& g : f->sub) { vector<vector<FormP>> a; if (!goalAlternatives(g, a)) return false; vector<vector<FormP>> nx;
            for (auto& x : acc) for (auto& y : a) { auto z = x; z.insert(z.end(), y.begin(), y.end()); nx.push_back(z); if (nx.size() > 256) return false; }
            acc.swap(nx); }
        out.insert(out.end(), acc.begin(), acc.end()); return true; }
    if (f->kind == "atom" || f->kind == "eq") { out.push_back({f}); return true; }
    if (f->kind == "true") { out.push_back({}); return true; }
    if (f->kind == "false") return true;
    return false;
}
// the goal (PROOF_GOAL.alternatives) in P: the first alternative whose instance by the facts can be proved; otherwise $false and the
// goal by ex falso. goal: the facts proved (or the pseudo fact $goal after ex falso).
static string proveGoalAlternatives(ProofBuilder& P, vector<GroundLiteral>& goal) {
    goal.clear(); string err = "no alternative of the goal holds";
    for (auto& alt : PROOF_GOAL.alternatives) {
        map<string, int> s = PROOF_GOAL.constants; vector<GroundLiteral> got;
        bool ok = matchLits(P, alt, s, [&]() {
            vector<GroundLiteral> ls; bool g = true; for (auto& q : alt) groundLits(P, q, s, ls, g);
            if (!g) return false;
            for (auto& L : ls) if (!P.proveLit(L, INT_MAX)) { err = P.err; return false; }
            got = ls; return true; });
        if (ok) { goal = got; return ""; }
    }
    GroundLiteral F; F.p = "$false";
    if (P.byPred["$false"].empty() || !P.proveLit(F, INT_MAX)) return "extraction failed: " + err;
    P.useAxiom("efq", "\\bot \\Rightarrow A");
    GroundLiteral G; G.p = "$goal"; P.emitStep(G, {P.statementOf(F)}, "efq", {}); goal = {G}; return "";
}

static string extractProof(ProofBuilder& P, const vector<pair<string, GroundLiteral>>& hyps, vector<GroundLiteral> goal) {
    if (PROOF_GOAL.hasAlternatives) { string e = proveGoalAlternatives(P, goal); if (!e.empty()) return e; }
    // the proof of the goal; after a contradiction (\bot), the goal follows by ex falso quodlibet
    for (auto& L : goal) if (!P.proveLit(L, INT_MAX)) {
        string e = P.err; GroundLiteral F; F.p = "$false";
        if (P.byPred["$false"].empty() || !P.proveLit(F, INT_MAX)) return "extraction failed: " + e;
        P.useAxiom("efq", "\\bot \\Rightarrow A");
        P.emitStep(L, {P.statementOf(F)}, "efq", {}); }
    { vector<string> gs; for (auto& L : goal) gs.push_back(P.statementOf(L)); P.prune(gs); }
    // the proof as data (THE_PROOF, ADGlibGeoProof.cpp), written in LaTeX
    map<string, int> axIdx; for (size_t i = 0; i < AXIOMS.size(); i++) axIdx[AXIOMS[i].first] = (int)i;
    vector<string> used; set<string> usedSet;
    for (auto& st : P.steps) if (usedSet.insert(st.ax).second) used.push_back(st.ax);
    {
        function<PT(int)> pt = [&](int n) { PT r; r.s = P.nodes[n].f; if (!P.nodes[n].k.empty()) { r.atom = false; for (int c : P.nodes[n].k) r.a.push_back(pt(c)); } return r; };
        auto fc = [&](const GroundLiteral& L) { Fc f; f.p = L.eq ? "=" : L.p; for (int n : L.a) f.a.push_back(pt(n)); return f; };
        Proof& R = THE_PROOF; R = Proof(); R.name = CONJ.name;
        auto isH = [](const string& n) { return n.size() > 2 && n[0] == 'h' && n[1] == '_' && isdigit((unsigned char)n[2]); };
        for (int pass = 0; pass < 2; pass++)   // lemmas, then premises given as axioms h_NN (as in the input files)
            for (auto& n : used) if (axIdx.count(n) && isH(n) == (pass == 1)) {
                PItem it; it.name = n; it.latex = latex::formula(AXIOMS[axIdx[n]].second); it.premise = pass == 1; itemOf(AXIOMS[axIdx[n]].second, it);
                R.items.push_back(it); }
        for (auto& [n, L] : hyps) { PItem it; it.name = n; it.latex = P.statementOf(L) + "\\;"; it.premise = true; it.concl.push_back(fc(L)); R.items.push_back(it); }
        for (auto& n : P.axOrder) { PItem it; it.name = n; it.latex = P.axText[n]; R.items.push_back(it); }   // equality and substitution
        map<string, int> at; map<int, int> grp;   // grp: instance -> group
        for (auto& st : P.steps) {
            PStep s; s.fact = fc(st.lit); s.ax = st.ax; contrapositiveStepInfo(P, st, s, pt);
            if (st.instId >= 0) { auto g = grp.find(st.instId);
                if (g == grp.end()) { g = grp.emplace(st.instId, (int)R.groups.size()).first; R.groups.emplace_back(); for (auto& L : P.insts[st.instId].concl) R.groups.back().push_back(fc(L)); }
                s.group = g->second; }
            for (auto& f : st.from) { auto it = at.find(f); if (it == at.end()) return "a step uses a fact not derived before: " + f; s.from.push_back(it->second); }
            for (auto& [x, n] : st.inst) s.inst.push_back({x, pt(n)});
            at.emplace(st.stmt, (int)R.steps.size()); R.steps.push_back(s);
        }
        for (auto& L : goal) R.goal.push_back(fc(L));
        HAVE_PROOF = true;
    }
    if (!PROOF_EXPORT || OPT_PROOF_FILE.empty()) {   // no export set: the caller exports THE_PROOF itself
        return ""; }
    fprintf(stderr, "proof: %zu steps (%zu unneeded removed) written to %s\n", P.steps.size(), P.pruned, OPT_PROOF_FILE.c_str());
    return PROOF_EXPORT(THE_PROOF, OPT_PROOF_FILE);   // the caller's own exports
}

// ------------------------------------------------------------------------------------------------------------------
ConjInfo CONJ;

// ---------------------------------------------------------------------------------------

// the instance of the lemma of the firing F in the proof builder P (elem: the term of an element): its premises and the
// conclusion of the disjunct fired ($false for -1)
static string firingLemmaInstance(ProofBuilder& P, const function<int(int)>& elem, const Firing& F, LemmaInstance& I) {
    if (F.rule < 0 || F.rule >= (int)RULEBASE.rules.size()) return "firing without a rule";
    const Rule& R = RULEBASE.rules[F.rule]; if (R.axiom < 0) return "firing without an axiom";
    map<string, int> s;
    for (auto& [v, i] : R.vars) if (i < (int)F.bind.size() && F.bind[i] >= 0) { int n = elem(F.bind[i]); if (n >= 0) s[v] = n; }
    for (size_t j = 0; j < R.abs.size(); j++) { auto& t = R.abs[j].second;
        if (F.absArgs[j].size() != t->args.size()) return "abstracted term without arguments";
        for (size_t i = 0; i < t->args.size(); i++) s[t->args[i]->name] = elem(F.absArgs[j][i]); }
    FormP f = AXIOMS[R.axiom].second; vector<string> qv;
    // (existentials before the implication, as in ! [X] : ? [Y] : (p(X) => q(X,Y)): their witnesses are bound)
    vector<string> outerEx;   // (existentials outside a disjunction are distributed over its disjuncts: addConclusion)
    while (f->kind == "all" || f->kind == "ex") { qv.insert(qv.end(), f->vars.begin(), f->vars.end());
        if (f->kind == "ex") outerEx.insert(outerEx.end(), f->vars.begin(), f->vars.end()); f = f->sub[0]; }
    if (f->kind == "imp") {   // variables only in premises may be unlogged (e.g. => $false): matched to the facts so far
        vector<FormP> ps; conjuncts(f->sub[0], ps);
        function<void(const TermP&, bool&)> unb = [&](const TermP& u, bool& x) { if (u->isVar && !s.count(u->name)) x = true; for (auto& a : u->args) unb(a, x); };
        bool any = false; for (auto& q : ps) for (auto& a : q->args) unb(a, any);
        if (any) matchLits(P, ps, s, []() { return true; });
    }
    I = LemmaInstance(); I.axiom = R.axiom; I.name = AXIOMS[R.axiom].first; bool ok2 = true;
    FormP c = f;
    if (f->kind == "imp") { groundLits(P, f->sub[0], s, I.prem, ok2); c = f->sub[1];
        while (c->kind == "all") { qv.insert(qv.end(), c->vars.begin(), c->vars.end()); c = c->sub[0]; }
        if (c->kind == "imp") { groundLits(P, c->sub[0], s, I.prem, ok2); c = c->sub[1]; } }
    if (F.disj < 0) { GroundLiteral L; L.p = "$false"; I.concl = {L}; }   // a contradiction
    else {
        vector<string> ev = outerEx;
        while (c->kind == "ex") { ev.insert(ev.end(), c->vars.begin(), c->vars.end()); c = c->sub[0]; }
        if (c->kind == "or") {   // the rule's disjuncts: those of the axiom without $false
            vector<FormP> ds; for (auto& d : c->sub) if (d->kind != "false") ds.push_back(d);
            if (F.disj >= (int)ds.size()) { return "disjunction"; } c = ds[F.disj]; }
        // the witnesses of the disjunct fired: its own copies of the existential variables
        { FormP d = c; vector<string> names = ev; while (d->kind == "ex") { names.insert(names.end(), d->vars.begin(), d->vars.end()); d = d->sub[0]; }
          if (F.disj < (int)R.concl.size() && R.concl[F.disj].exvars.size() == names.size())
              for (size_t k = 0; k < names.size(); k++) { int x = R.concl[F.disj].exvars[k];
                  if (x < (int)F.bind.size() && F.bind[x] >= 0) { int n = elem(F.bind[x]); if (n >= 0) s[names[k]] = n; } } }
        groundLits(P, c, s, I.concl, ok2); }
    if (!ok2) return "cannot instantiate " + I.name;
    for (auto& v : qv) { auto it = s.find(v); if (it == s.end()) return "variable " + v + " of " + I.name + " not bound"; I.subst.push_back({v, it->second}); }
    return "";
}

// the proof of a search with case splits (SEARCH.cases): every node is extracted in its own copy of the proof builder, which
// has replayed the firings of the path from the root (a case's assumption as the step "$case"); a node with kids
// proves the premises of the split instance, a leaf the goal (or $false). The steps of all nodes, in this order (the
// kids after their parent), make THE_PROOF.
struct ProofTree {
    struct RStep { ProofBuilder::Step st; Fc fact; vector<pair<string, PT>> inst; vector<Fc> gconcl; string gkey; PStep extra; };
    vector<RStep> steps; vector<PNode> nodes; vector<vector<string>> splitFrom;   // splitFrom: as statements
    vector<vector<Fc>> caseOf;                                 // the assumption of each node (a case)
    map<int, vector<string>> goalStmt;                         // the goal of each leaf (statements)
    vector<string> axOrder; map<string, string> axText;       // equality and substitution axioms used
};

// ---------------------------------------------------------------------------------------

static string buildProofTree(ProofBuilder P, vector<int> enode, int n, bool skipAssumption, int out, ProofTree& T, const vector<GroundLiteral>& goal0) {
    CaseNode& N = SEARCH.cases[n];
    for (size_t i = 0; i < N.edefs.size(); i++) if (N.ebase + i < SIGNATURE.elementDefinitions.size()) SIGNATURE.elementDefinitions[N.ebase + i] = N.edefs[i];   // this path's elements
    if (enode.size() < SIGNATURE.elementDefinitions.size()) enode.resize(SIGNATURE.elementDefinitions.size(), -1);
    for (size_t e = N.ebase; e < enode.size(); e++) enode[e] = -1;   // (elements of this node: not those of a sibling)
    function<int(int)> elem = [&](int e) -> int {
        if (e < 0 || e >= (int)SIGNATURE.elementDefinitions.size()) return -1;
        if (enode[e] >= 0) return enode[e];
        const ElementDefinition& D = SIGNATURE.elementDefinitions[e]; int x = -1;
        if (D.kind == 0 || D.kind == 2) x = P.makeTerm(D.name, {});
        else if (D.kind == 1) { vector<int> k; for (int a : D.args) { int y = elem(a); if (y < 0) return -1; k.push_back(y); } x = P.makeTerm(SIGNATURE.relations[D.rel].name, k); }
        return enode[e] = x; };
    size_t base = P.steps.size();
    size_t own = N.kids.empty() ? N.end : SEARCH.cases[N.kids[0]].begin;
    function<PT(int)> pt = [&](int x) { PT r; r.s = P.nodes[x].f; if (!P.nodes[x].k.empty()) { r.atom = false; for (int c : P.nodes[x].k) r.a.push_back(pt(c)); } return r; };
    auto fc = [&](const GroundLiteral& L) { Fc f; f.p = L.eq ? "=" : L.p; for (int x : L.a) f.a.push_back(pt(x)); return f; };
    for (size_t i = N.begin; i < own; i++) {
        LemmaInstance I; string e = firingLemmaInstance(P, elem, SEARCH.firingLog[i], I); if (!e.empty()) return e;
        if (i == N.begin && N.parent >= 0) {   // the assumption of the case
            if (skipAssumption) continue;
            I.name = "$case"; I.prem.clear(); I.subst.clear();
            P.insts.push_back(I); int k = (int)P.insts.size() - 1; P.replayFiring(k);
            for (auto& L : I.concl) { P.emitStep(L, {}, "$case", {}, k); T.caseOf[out].push_back(fc(L)); }
            P.instDone.insert(k); continue; }
        P.insts.push_back(I); P.replayFiring((int)P.insts.size() - 1);
    }
    auto take = [&](size_t from) {   // the new steps, as data
        for (auto& n : P.axOrder) if (!T.axText.count(n)) { T.axOrder.push_back(n); T.axText[n] = P.axText[n]; }
        for (size_t i = from; i < P.steps.size(); i++) { auto& st = P.steps[i]; ProofTree::RStep r; r.st = st; r.fact = fc(st.lit);
            for (auto& [x, m] : st.inst) r.inst.push_back({x, pt(m)});
            if (st.instId >= 0) { r.gkey = st.ax; for (auto& [x, m] : st.inst) r.gkey += " " + x + "=" + P.fmt(m, ",");
                if (st.ax == "$case") r.gkey += " " + st.stmt;
                for (auto& L : P.insts[st.instId].concl) r.gconcl.push_back(fc(L)); }
            contrapositiveStepInfo(P, st, r.extra, pt);
            T.nodes[out].steps.push_back((int)T.steps.size()); T.steps.push_back(r); } };
    if (N.bj >= 0) {   // closed by a case that did not need its assumption: that case's proof, here
        take(base); return buildProofTree(P, enode, N.bj, true, out, T, goal0); }
    if (N.kids.empty()) {   // a leaf: the goal; after a contradiction, the goal by ex falso quodlibet
        vector<GroundLiteral> goal = goal0;
        if (PROOF_GOAL.hasAlternatives) { string e = proveGoalAlternatives(P, goal); if (!e.empty()) return e; }
        for (auto& L : goal) { T.nodes[out].goal.push_back(fc(L)); T.goalStmt[out].push_back(P.statementOf(L)); }
        for (auto& L : goal) if (!P.proveLit(L, INT_MAX)) {
            string e = P.err; GroundLiteral F; F.p = "$false";
            if (P.byPred["$false"].empty() || !P.proveLit(F, INT_MAX)) return "extraction failed: " + e;
            P.useAxiom("efq", "\\bot \\Rightarrow A");
            P.emitStep(L, {P.statementOf(F)}, "efq", {}); }
        // keep only the new steps the goal depends on
        map<string, int> at; for (size_t i = base; i < P.steps.size(); i++) at[P.steps[i].stmt] = (int)i;
        vector<char> need(P.steps.size(), 0); vector<int> stk;
        for (auto& L : goal) { auto it = at.find(P.statementOf(L)); if (it != at.end()) stk.push_back(it->second); }
        while (!stk.empty()) { int i = stk.back(); stk.pop_back(); if (need[i]) continue; need[i] = 1;
            for (auto& f : P.steps[i].from) { auto it = at.find(f); if (it != at.end()) stk.push_back(it->second); } }
        vector<ProofBuilder::Step> keep(P.steps.begin(), P.steps.begin() + base);
        for (size_t i = base; i < P.steps.size(); i++) if (need[i]) keep.push_back(P.steps[i]);
        P.steps.swap(keep);
        take(base); return ""; }
    // a case split: the premises of the instance, then the kids
    LemmaInstance I; { const Firing& F = SEARCH.firingLog[SEARCH.cases[N.kids[0]].begin]; string e = firingLemmaInstance(P, elem, F, I); if (!e.empty()) return e; }
    vector<string> from;
    for (auto& L : I.prem) { if (!P.proveLit(L, INT_MAX)) return "split premise: " + P.err; from.push_back(P.statementOf(L)); }
    {   // the witnesses in the instance (e.g. an excluded middle without premises): their introduction first, by the
        // first instance on this path that concludes something about them without having them in its premises
        set<int> seen; string err;
        function<void(int)> intro = [&](int x) { if (!seen.insert(x).second) return;
            for (int c : P.nodes[x].k) intro(c);
            if (!P.nodes[x].k.empty()) return;
            auto has = [&](const vector<GroundLiteral>& ls) { for (auto& L : ls) for (int a : L.a) { function<bool(int)> in = [&](int y) { if (y == x) return true; for (int c : P.nodes[y].k) if (in(c)) return true; return false; }; if (in(a)) return true; } return false; };
            for (size_t k = 0; k < P.insts.size(); k++) if (has(P.insts[k].concl) && !has(P.insts[k].prem) && !(P.insts[k].name.size() > 2 && P.insts[k].name[0] == 'h' && P.insts[k].name[1] == '_')) {
                if (!P.proveLemmaInstance((int)k)) err = P.err; return; } };
        for (auto& [v, x] : I.subst) intro(x);
        if (!err.empty()) return "split witness: " + err; }
    take(base);
    T.nodes[out].splitAx = I.name; for (auto& [x, m] : I.subst) T.nodes[out].splitInst.push_back({x, pt(m)});
    T.splitFrom[out] = from;
    for (int k : N.kids) {
        int o = (int)T.nodes.size(); T.nodes.emplace_back(); T.splitFrom.emplace_back(); T.caseOf.emplace_back(); T.nodes[out].kids.push_back(o);
        // the case: the conclusion of the kid's first firing
        CaseNode& K = SEARCH.cases[k]; if (K.begin >= SEARCH.firingLog.size() || SEARCH.firingLog[K.begin].rule != SEARCH.firingLog[SEARCH.cases[N.kids[0]].begin].rule) return "a case without its assumption";
        string e = buildProofTree(P, enode, k, false, o, T, goal0); if (!e.empty()) return e;
        // (restore this node's elements for the next kid)
        for (size_t i = 0; i < N.edefs.size(); i++) if (N.ebase + i < SIGNATURE.elementDefinitions.size()) SIGNATURE.elementDefinitions[N.ebase + i] = N.edefs[i];
    }
    for (int o : T.nodes[out].kids) T.nodes[out].cases.push_back(T.caseOf[o]);
    return "";
}

// ---------------------------------------------------------------------------------------

// the extracted tree, simplified bottom up: a step is kept only if a later step on its path, a split's premises, a
// leaf's goal or a kept fact naming a findWitness (its introduction) needs it; a split one of whose cases does not use its
// assumption is replaced by that case's proof. Returns the statements a node needs from its ancestors ("c:" + a witness
// whose introduction is needed); caseUsed: whether the node's own case assumption is used.
static set<string> pruneProofTree(ProofTree& T, int o, bool& caseUsed, const map<string, const Fc*>& factOf) {
    auto consts = [](const Fc& f, set<string>& out) { function<void(const PT&)> go = [&](const PT& t) {
            if (t.atom) { if (t.s.rfind("w_", 0) == 0) out.insert("c:" + t.s); } else for (auto& a : t.a) go(a); };
        for (auto& a : f.a) go(a); };
    // the steps st[0, n) of a node, from the last: only the needed ones are kept (N: what is needed after them)
    auto walk = [&](vector<int>& st, size_t n, set<string>& N) {
        vector<int> keep;
        for (int i = (int)n - 1; i >= 0; i--) { auto& r = T.steps[st[i]];
            set<string> fc, fromC; consts(r.fact, fc);
            for (auto& f : r.st.from) { auto it = factOf.find(f); if (it != factOf.end()) consts(*it->second, fromC); }
            bool intro = false; for (auto& c : fc) if (!fromC.count(c) && N.count(c)) intro = true;   // a witness introduced
            if (!N.count(r.st.stmt) && !intro) continue;
            if (r.st.ax == "$case") caseUsed = true;
            N.erase(r.st.stmt); for (auto& c : fc) if (!fromC.count(c)) N.erase(c);
            for (auto& f : r.st.from) N.insert(f);
            N.insert(fromC.begin(), fromC.end());
            keep.push_back(st[i]); }
        reverse(keep.begin(), keep.end());
        keep.insert(keep.end(), st.begin() + n, st.end()); st = keep; };
    set<string> N;
    PNode& nd = T.nodes[o];
    if (nd.kids.empty()) {
        for (auto& s : T.goalStmt[o]) N.insert(s);
        for (auto& f : nd.goal) consts(f, N);
        walk(nd.steps, nd.steps.size(), N);
        return N; }
    vector<set<string>> kn; vector<char> used;
    for (int k : nd.kids) { bool u = false; kn.push_back(pruneProofTree(T, k, u, factOf)); used.push_back(u); }
    function<size_t(int)> size = [&](int x) { size_t r = T.nodes[x].steps.size(); for (int c : T.nodes[x].kids) r += size(c); return r; };
    int best = -1;
    for (size_t i = 0; i < nd.kids.size(); i++) if (!used[i] && (best < 0 || size(nd.kids[i]) < size(nd.kids[best]))) best = (int)i;
    size_t nOwn = nd.steps.size();
    if (best >= 0) {   // a case that does not use its assumption: its proof instead of the split
        int k = nd.kids[best]; PNode kid = T.nodes[k];
        for (int s : kid.steps) if (T.steps[s].st.ax != "$case") nd.steps.push_back(s);
        nd.kids = kid.kids; nd.cases = kid.cases; nd.splitAx = kid.splitAx; nd.splitInst = kid.splitInst; nd.goal = kid.goal;
        T.splitFrom[o] = T.splitFrom[k]; T.goalStmt[o] = T.goalStmt[k];
        N = kn[best];
    } else {
        // a step derived the same way in two or more cases, from facts known before the split: derived once, before it
        auto wits = [&](const ProofTree::RStep& r) { set<string> c; consts(r.fact, c); for (auto& [x, t] : r.inst) { Fc f; f.a.push_back(t); consts(f, c); } return c; };
        auto stepKey = [&](const ProofTree::RStep& r) { string g = r.st.stmt + "|" + r.st.ax; for (auto& f : r.st.from) g += "|" + f; return g; };
        vector<map<string, vector<int>>> hoistable(nd.kids.size());   // per kid: signature -> the step, with its hoistable dependencies (in order)
        for (size_t i = 0; i < nd.kids.size(); i++) {
            const PNode& K = T.nodes[nd.kids[i]];
            set<string> inKid, introduced; map<string, vector<int>> chainOf;   // stmt -> the hoistable steps it needs (itself last)
            for (int si : K.steps) { auto& r = T.steps[si];
                bool ok = r.st.ax != "$case";
                set<string> fromC; for (auto& f : r.st.from) { auto it = factOf.find(f); if (it != factOf.end()) consts(*it->second, fromC); }
                vector<int> chain;
                for (auto& f : r.st.from) if (inKid.count(f)) { auto c = chainOf.find(f); if (c == chainOf.end()) ok = false; else for (int x : c->second) if (find(chain.begin(), chain.end(), x) == chain.end()) chain.push_back(x); }
                for (auto& c : wits(r)) if (introduced.count(c) && !fromC.count(c)) ok = false;
                inKid.insert(r.st.stmt);
                set<string> fc; consts(r.fact, fc); bool intro = false; for (auto& c : fc) if (!fromC.count(c)) intro = true;
                if (ok) { chain.push_back(si); chainOf[r.st.stmt] = chain; hoistable[i][stepKey(r)] = chain; }
                else if (intro) for (auto& c : fc) if (!fromC.count(c)) introduced.insert(c); } }
        map<string, int> count; for (auto& h : hoistable) for (auto& [g, c] : h) count[g]++;
        vector<int> up; set<string> upStmt;
        for (size_t i = 0; i < nd.kids.size(); i++) for (auto& [g, c] : hoistable[i]) if (count[g] >= 2)
            for (int si : c) if (upStmt.insert(T.steps[si].st.stmt).second) up.push_back(si);
        if (!up.empty()) {
            // (the dependencies first: in the order of the steps)
            sort(up.begin(), up.end());
            for (int si : up) nd.steps.push_back(si);
            nOwn = nd.steps.size();
            for (int k : nd.kids) { vector<int> keep; for (int si : T.nodes[k].steps) if (!upStmt.count(T.steps[si].st.stmt) || T.steps[si].st.ax == "$case") keep.push_back(si); T.nodes[k].steps = keep; }
            N.insert(upStmt.begin(), upStmt.end()); }
        for (auto& s : kn) N.insert(s.begin(), s.end());
        for (auto& f : T.splitFrom[o]) N.insert(f);
        for (auto& c : nd.cases) for (auto& f : c) consts(f, N);
        for (auto& [x, t] : nd.splitInst) { Fc f; f.a.push_back(t); consts(f, N); }
    }
    walk(nd.steps, nOwn, N);
    return N;
}

// ---------------------------------------------------------------------------------------

static string extractProofFromFirings(Saturation& S);

// returns an error message, or "" when the proof was written; with equality given as a predicate (EQUALITY_PREDICATE), in terms
// of its axioms: = (and not__eq) written as the predicate
static string writeProof(Saturation& S) {
    EQUALITY_PREDICATE.err.clear();
    if (EQUALITY_PREDICATE.on) {   // the given axioms dropped by detectEqualityPredicate: lemmas of the proof
        set<string> have; for (auto& a : AXIOMS) have.insert(a.first);
        for (auto& [n, f] : EQUALITY_PREDICATE.original) if (!have.count(n)) AXIOMS.push_back({n, f}); }
    string e = extractProofFromFirings(S);
    if (e.empty() && !EQUALITY_PREDICATE.err.empty()) { HAVE_PROOF = false; return EQUALITY_PREDICATE.err; }
    if (e.empty() && !RULEBASE.partOfAxiom.empty()) {   // a part of a conjunction of equations: the given axiom (all its conjuncts)
        Proof& R = THE_PROOF; set<string> have; vector<PItem> items;
        for (auto& s : R.steps) { auto it = RULEBASE.partOfAxiom.find(s.ax); if (it != RULEBASE.partOfAxiom.end()) s.ax = it->second; }
        for (auto& it : R.items) {
            auto pt = RULEBASE.partOfAxiom.find(it.name);
            if (pt == RULEBASE.partOfAxiom.end()) { if (have.insert(it.name).second) items.push_back(it); continue; }
            if (!have.insert(pt->second).second) continue;
            for (auto& a : AXIOMS) if (a.first == pt->second) {
                PItem b; b.name = a.first; b.latex = latex::formula(a.second); itemOf(a.second, b); items.push_back(b); break; } }
        R.items = items; }
    if (!e.empty() || !EQUALITY_PREDICATE.on) return e;
    auto fix = [](Fc& f) { if (f.p == "=") f.p = EQUALITY_PREDICATE.pred; else if (f.p == "not__eq") f.p = "not__" + EQUALITY_PREDICATE.pred; };
    auto fixAll = [&](vector<Fc>& v) { for (auto& f : v) fix(f); };
    Proof& R = THE_PROOF;
    for (auto& it : R.items) { fixAll(it.hyps); fixAll(it.concl); }
    for (auto& s : R.steps) { fix(s.fact); fixAll(s.bPrem); fixAll(s.bConcl); }
    fixAll(R.goal); for (auto& g : R.groups) fixAll(g);
    for (auto& n : R.tree) { for (auto& c : n.cases) fixAll(c); fixAll(n.goal); }
    fix(R.negHyp);
    return ""; }

// ---------------------------------------------------------------------------------------

static string extractProofFromFirings(Saturation& /*S*/) {
    bool ownExport = PROOF_EXPORT && !OPT_PROOF_FILE.empty();   // the caller's own exports: proofs without case splits only
    if (PROOF_GOAL.negated && ownExport) return "proofs by contradiction are not supported yet";
    if (SEARCH.cases[0].kids.size() && ownExport) return "case splits are not supported yet";
    ProofBuilder P; vector<int> enode(SIGNATURE.elementDefinitions.size(), -1);
    function<int(int)> elem = [&](int e) -> int {
        if (e < 0 || e >= (int)SIGNATURE.elementDefinitions.size()) return -1;
        if (enode[e] >= 0) return enode[e];
        const ElementDefinition& D = SIGNATURE.elementDefinitions[e]; int n = -1;
        if (D.kind == 0 || D.kind == 2) n = P.makeTerm(D.name, {});
        else if (D.kind == 1) { vector<int> k; for (int a : D.args) { int x = elem(a); if (x < 0) return -1; k.push_back(x); } n = P.makeTerm(SIGNATURE.relations[D.rel].name, k); }
        return enode[e] = n; };
    map<string, int> cs; for (auto& v : CONJ.vars) { string l = v; for (auto& c : l) c = (char)tolower(c); cs[v] = P.makeTerm("p_" + l, {}); }
    bool ok = true;
    // the premises (h_00, ...)
    vector<pair<string, GroundLiteral>> hyps;
    for (auto& p : CONJ.prem) { vector<GroundLiteral> ls; groundLits(P, p, cs, ls, ok);
        for (auto& L : ls) { char b[16]; snprintf(b, sizeof b, "h_%02d", (int)hyps.size()); hyps.push_back({b, L});
            LemmaInstance I; I.name = b; I.concl = {L}; P.insts.push_back(I); P.replayFiring((int)P.insts.size() - 1); } }
    // a disjunctive goal with $true or $false disjuncts: $true makes the goal trivial, $false disjuncts are dropped
    FormP g = CONJ.goal;
    if (g && g->kind == "or") {
        vector<FormP> ds; bool tr = false;
        for (auto& d : g->sub) { if (d->kind == "true") tr = true; else if (d->kind != "false") ds.push_back(d); }
        if (tr) { g = make_shared<Formula>(*g); g->kind = "true"; g->sub.clear(); }
        else if (ds.size() == 1) g = ds[0];
        else if (ds.empty()) { g = make_shared<Formula>(*g); g->kind = "false"; g->sub.clear(); } }
    if (!ok) return "unsupported premises";
    vector<GroundLiteral> goal; groundLits(P, g, cs, goal, ok);
    PROOF_GOAL.hasAlternatives = false; PROOF_GOAL.alternatives.clear();
    if (!ok) {   // disjunctions or existentials: proved by an alternative that holds
        goal.clear(); if (!g || !goalAlternatives(g, PROOF_GOAL.alternatives)) return "unsupported goal";
        PROOF_GOAL.hasAlternatives = true; PROOF_GOAL.constants = cs; }
    for (auto& L : goal) for (int n : L.a) P.addTerm(n);
    auto negGoal = [&]() {   // the negated goal: the last premise (contrapositives)
        if (!PROOF_GOAL.negated || hyps.empty()) return;
        auto& L = hyps.back().second; Fc f; f.p = L.eq ? "=" : L.p;
        function<PT(int)> pt = [&](int x) { PT r; r.s = P.nodes[x].f; if (!P.nodes[x].k.empty()) { r.atom = false; for (int c : P.nodes[x].k) r.a.push_back(pt(c)); } return r; };
        for (int x : L.a) f.a.push_back(pt(x));
        THE_PROOF.negGoal = true; THE_PROOF.negHyp = f; };
    if (SEARCH.cases[0].kids.empty()) {   // a proof without case splits: the firings in order
        for (auto& F : SEARCH.firingLog) {
            LemmaInstance I; string e = firingLemmaInstance(P, elem, F, I); if (!e.empty()) return e;
            P.insts.push_back(I); P.replayFiring((int)P.insts.size() - 1);
        }
        // the proof of the goal, written in LaTeX and Rocq
        string e = extractProof(P, hyps, goal);
        if (e.empty()) negGoal();
        return e;
    }
    // with case splits
    SEARCH.cases[0].begin = 0;
    ProofTree T; T.nodes.emplace_back(); T.splitFrom.emplace_back(); T.caseOf.emplace_back();
    vector<ElementDefinition> saved = SIGNATURE.elementDefinitions;
    string e = buildProofTree(P, enode, 0, false, 0, T, goal);
    SIGNATURE.elementDefinitions = saved;
    if (!e.empty()) return e;
    {   // simplified
        map<string, const Fc*> factOf; for (auto& r : T.steps) factOf.emplace(r.st.stmt, &r.fact);
        bool u = false; pruneProofTree(T, 0, u, factOf); }
    Proof& R = THE_PROOF; R = Proof(); R.name = CONJ.name;
    map<string, int> axIdx; for (size_t i = 0; i < AXIOMS.size(); i++) axIdx[AXIOMS[i].first] = (int)i;
    vector<string> used; set<string> usedSet;
    for (auto& r : T.steps) if (usedSet.insert(r.st.ax).second) used.push_back(r.st.ax);
    for (auto& nd : T.nodes) if (!nd.splitAx.empty() && usedSet.insert(nd.splitAx).second) used.push_back(nd.splitAx);
    for (auto& r : T.steps) if (!r.extra.base.empty() && usedSet.insert(r.extra.base).second) used.push_back(r.extra.base);
    auto isH = [](const string& n) { return n.size() > 2 && n[0] == 'h' && n[1] == '_' && isdigit((unsigned char)n[2]); };
    for (int pass = 0; pass < 2; pass++)
        for (auto& n : used) if (axIdx.count(n) && isH(n) == (pass == 1)) {
            PItem it; it.name = n; it.latex = latex::formula(AXIOMS[axIdx[n]].second); it.premise = pass == 1; itemOf(AXIOMS[axIdx[n]].second, it);
            R.items.push_back(it); }
    {   // the premises, and equality and substitution (as in extractProof)
        function<PT(int)> pt = [&](int x) { PT r; r.s = P.nodes[x].f; if (!P.nodes[x].k.empty()) { r.atom = false; for (int c : P.nodes[x].k) r.a.push_back(pt(c)); } return r; };
        for (auto& [n, L] : hyps) { PItem it; it.name = n; it.latex = P.statementOf(L) + "\\;"; it.premise = true; Fc f; f.p = L.eq ? "=" : L.p; for (int x : L.a) f.a.push_back(pt(x)); it.concl.push_back(f); R.items.push_back(it); }
        for (auto& n : T.axOrder) { PItem it; it.name = n; it.latex = T.axText[n]; R.items.push_back(it); }
        for (auto& L : goal) { Fc f; f.p = L.eq ? "=" : L.p; for (int x : L.a) f.a.push_back(pt(x)); R.goal.push_back(f); }
    }
    // the steps, in the order of the nodes (depth first): a statement refers to its latest derivation on the path
    R.tree.resize(T.nodes.size());
    map<string, int> grp;
    function<string(int, map<string, int>)> emitNode = [&](int o, map<string, int> at) -> string {
        PNode& pn = R.tree[o]; pn.cases = T.nodes[o].cases; pn.goal = T.nodes[o].goal; pn.splitAx = T.nodes[o].splitAx; pn.splitInst = T.nodes[o].splitInst; pn.kids = T.nodes[o].kids;
        for (int si : T.nodes[o].steps) { auto& r = T.steps[si];
            PStep s = r.extra; s.fact = r.fact; s.ax = r.st.ax; s.inst = r.inst;
            if (!r.gkey.empty()) { auto gi = grp.find(r.gkey);
                if (gi == grp.end()) { gi = grp.emplace(r.gkey, (int)R.groups.size()).first; R.groups.push_back(r.gconcl); }
                s.group = gi->second; }
            for (auto& f : r.st.from) { auto it = at.find(f); if (it == at.end()) return "a step uses a fact not derived before: " + f; s.from.push_back(it->second); }
            at[r.st.stmt] = (int)R.steps.size(); pn.steps.push_back((int)R.steps.size()); R.steps.push_back(s); }
        for (auto& f : T.splitFrom[o]) { auto it = at.find(f); if (it == at.end()) return "a split uses a fact not derived before: " + f; pn.splitFrom.push_back(it->second); }
        for (int k : T.nodes[o].kids) { string e = emitNode(k, at); if (!e.empty()) return e; }
        return ""; };
    e = emitNode(0, {});
    if (!e.empty()) return e;
    negGoal();
    HAVE_PROOF = true;
    return "";
}


// ---- the steps of main

// ---------------------------------------------------------------------------------------


// ---------------------------------------------------------------------------------------

// a conjecture forall vars (premises => goal)
void splitConjecture(const FormP& f0, vector<string>& vars, vector<FormP>& prem, FormP& goal) {
    FormP f = f0;
    while (f->kind == "all") { vars.insert(vars.end(), f->vars.begin(), f->vars.end()); f = f->sub[0]; }
    goal = f;
    // (! [X] : P) => Q with X free in Q (a misplaced parenthesis, read as intended): ! [X] : (P => Q)
    if (f->kind == "imp" && f->sub[0]->kind == "all") { FormP p = f->sub[0];
        while (p->kind == "all") { vars.insert(vars.end(), p->vars.begin(), p->vars.end()); p = p->sub[0]; }
        set<string> vs(vars.begin(), vars.end());   // the goal was parsed outside the quantifier: its X are constants
        function<TermP(const TermP&)> tv = [&](const TermP& u) -> TermP { auto v = make_shared<Term>(*u);
            if (!v->isVar && v->args.empty() && vs.count(v->name)) { v->isVar = true; } for (auto& a : v->args) a = tv(a); return v; };
        function<FormP(const FormP&)> fv = [&](const FormP& g) -> FormP { auto h = make_shared<Formula>(*g);
            for (auto& a : h->args) { a = tv(a); } for (auto& s : h->sub) s = fv(s); return h; };
        conjuncts(p, prem); goal = fv(f->sub[1]); return; }
    // P1 => (! [Z] : (P2 => G)): the premises P1, P2 and the goal G over the constants X.., Z..
    // ? [X] : (P => G) with X not in P: P => ? [X] : G (the domain is not empty)
    for (;;) {
        if (goal->kind == "all") { vars.insert(vars.end(), goal->vars.begin(), goal->vars.end()); goal = goal->sub[0]; continue; }
        if (goal->kind == "imp") { conjuncts(goal->sub[0], prem); goal = goal->sub[1]; continue; }
        if (goal->kind == "ex" && goal->sub[0]->kind == "imp") {
            set<string> pv; function<void(const FormP&)> fv = [&](const FormP& g) { for (auto& a : g->args) varsOf(a, pv); for (auto& s : g->sub) fv(s); };
            fv(goal->sub[0]->sub[0]); bool free = false; for (auto& v : goal->vars) if (pv.count(v)) free = true;
            if (free) break;
            conjuncts(goal->sub[0]->sub[0], prem);
            auto e = make_shared<Formula>(); e->kind = "ex"; e->vars = goal->vars; e->sub = {goal->sub[0]->sub[1]}; goal = e; continue; }
        break; }
}

// Sort inference (as in Vampire): argument and result positions linked by shared variables or by equations get the same sort.
// Positions: "V<formula>:<var>", "F:<f>/<n>:<i>" or ":out", "P:<p>/<n>:<i>".
struct Sorts {
    map<string, int> sid; vector<int> sp;
    int node(const string& k) { auto it = sid.find(k); if (it != sid.end()) return it->second; sid[k] = (int)sp.size(); sp.push_back((int)sp.size()); return (int)sp.size() - 1; }
    int find(int x) { while (sp[x] != x) x = sp[x] = sp[sp[x]]; return x; }
    void uni(int a, int b) { a = find(a); b = find(b); if (a != b) sp[b] = a; }
    int term(const TermP& u, int fi) {
        if (u->isVar) return node("V" + to_string(fi) + ":" + u->name);
        string base = "F:" + u->name + "/" + to_string(u->args.size());
        for (size_t i = 0; i < u->args.size(); i++) uni(term(u->args[i], fi), node(base + ":" + to_string(i)));
        return node(base + ":out"); }
    void formula(const FormP& f, int fi) {
        if (f->kind == "atom") for (size_t i = 0; i < f->args.size(); i++) uni(term(f->args[i], fi), node("P:" + f->pred + "/" + to_string(f->args.size()) + ":" + to_string(i)));
        if (f->kind == "eq") uni(term(f->args[0], fi), term(f->args[1], fi));
        for (auto& g : f->sub) formula(g, fi); }
    explicit Sorts(const vector<Input>& in) { for (size_t i = 0; i < in.size(); i++) formula(in[i].f, (int)i); }
    int of(const string& k) { auto it = sid.find(k); return it == sid.end() ? -1 : find(it->second); }
};

// ------------------------------------------------------------------------------------------------------------------
// Rule-shaped formulas: ! [X..] : (L1 & .. & Lk => M1 | .. | Mm), literals atoms, equations or their negations
struct RuleShape { vector<string> vars; vector<FormP> prem, concl; };

// ---------------------------------------------------------------------------------------

static bool isLiteral(const FormP& f) { return f->kind == "atom" || f->kind == "eq" || (f->kind == "not" && (f->sub[0]->kind == "atom" || f->sub[0]->kind == "eq")); }

// ---------------------------------------------------------------------------------------

static bool ruleShapeOf(const FormP& f0, RuleShape& r) {
    FormP f = f0; r = RuleShape();
    while (f->kind == "all") { r.vars.insert(r.vars.end(), f->vars.begin(), f->vars.end()); f = f->sub[0]; }
    if (f->kind == "imp") { vector<FormP> ps; conjuncts(f->sub[0], ps);
        for (auto& p : ps) { if (p->kind == "true") continue; if (!isLiteral(p)) return false; r.prem.push_back(p); }
        f = f->sub[1]; while (f->kind == "all") { r.vars.insert(r.vars.end(), f->vars.begin(), f->vars.end()); f = f->sub[0]; } }
    if (f->kind == "false") return true;
    vector<FormP> ds; if (f->kind == "or") ds = f->sub; else ds = {f};
    for (auto& d : ds) { if (d->kind == "false") continue; if (!isLiteral(d)) return false; r.concl.push_back(d); }
    return true;
}

// ---------------------------------------------------------------------------------------

static void contrapositiveStepInfo(ProofBuilder& P, const ProofBuilder::Step& st, PStep& s, const function<PT(int)>& pt) {
    size_t d = st.ax.size(); while (d > 0 && isdigit((unsigned char)st.ax[d - 1])) d--;   // <base>_cp<i>, <base>_cd<i>
    if (d == st.ax.size() || d < 4 || st.ax.compare(d - 3, 2, "_c") != 0 || (st.ax[d - 1] != 'p' && st.ax[d - 1] != 'd')) return;
    string baseName = st.ax.substr(0, d - 3);
    int b = -1; for (size_t i = 0; i < AXIOMS.size(); i++) if (AXIOMS[i].first == baseName) { b = (int)i; break; }
    RuleShape r; if (b < 0 || !ruleShapeOf(AXIOMS[b].second, r)) return;
    map<string, int> sub; for (auto& [x, n] : st.inst) sub[x] = n;
    bool ok = true; vector<GroundLiteral> ps, cs;
    for (auto& f : r.prem) groundLits(P, f, sub, ps, ok);
    for (auto& f : r.concl) groundLits(P, f, sub, cs, ok);
    if (!ok || ps.size() != r.prem.size() || cs.size() != r.concl.size()) return;
    auto fc = [&](const GroundLiteral& L) { Fc f; f.p = L.eq ? "=" : L.p; for (int x : L.a) f.a.push_back(pt(x)); return f; };
    s.base = baseName; for (auto& L : ps) s.bPrem.push_back(fc(L)); for (auto& L : cs) s.bConcl.push_back(fc(L));
}

// ---------------------------------------------------------------------------------------

static string termText(const TermP& t) { string s = t->name; if (!t->args.empty()) { s += "("; for (size_t i = 0; i < t->args.size(); i++) s += (i ? "," : "") + termText(t->args[i]); s += ")"; } return s; }

// ---------------------------------------------------------------------------------------

// Equality given as predicates (as in TPTP's SYN/CLF: p(X,X), symmetry, transitivity and substitution clauses for every
// function and predicate; in many-sorted problems one such predicate per sort): they are replaced by the built-in
// equality and their axioms (valid for =) are dropped. Done for a predicate p (on the inferred sort s of both arguments,
// at most one per sort) only if p is reflexive, symmetric and transitive by its axioms and every argument position of
// sort s of every function and predicate has a substitution axiom. Then p is a congruence on s in every model (an
// unsorted model is a sorted one with every sort the whole domain), and the quotient satisfies the same formulas.
static void detectEqualityPredicate(vector<Input>& in) {
    Sorts so(in);
    map<string, int> fsyms, psyms;   // function / predicate symbols with arities
    function<void(const TermP&)> st = [&](const TermP& t) { if (!t->isVar && !t->args.empty()) fsyms[t->name] = (int)t->args.size(); for (auto& a : t->args) st(a); };
    function<void(const FormP&)> sf = [&](const FormP& f) { if (f->kind == "atom") psyms[f->pred] = (int)f->args.size(); for (auto& a : f->args) st(a); for (auto& s : f->sub) sf(s); };
    for (auto& x : in) sf(x.f);
    vector<RuleShape> rs(in.size()); vector<char> shaped(in.size(), 0);
    for (size_t i = 0; i < in.size(); i++) if (in[i].role != "conjecture") shaped[i] = ruleShapeOf(in[i].f, rs[i]);
    // candidates: reflexive binary predicates whose two arguments have the same sort
    map<int, vector<string>> bySort;
    for (auto& [p, n] : psyms) { if (n != 2) continue; int s0 = so.of("P:" + p + "/2:0"); if (s0 < 0 || s0 != so.of("P:" + p + "/2:1")) continue;
        bool refl = false; for (size_t i = 0; i < in.size(); i++) if (shaped[i]) { auto& r = rs[i];
            if (r.prem.empty() && r.concl.size() == 1 && r.concl[0]->kind == "atom" && r.concl[0]->pred == p && r.concl[0]->args[0]->isVar && termText(r.concl[0]->args[0]) == termText(r.concl[0]->args[1])) refl = true; }
        if (refl) bySort[s0].push_back(p); }
    set<string> sel; for (auto& [s, ps] : bySort) if (ps.size() == 1) sel.insert(ps[0]);   // (two candidates on one sort: none)
    // validity of a rule for the predicates of sel as =: congruence closure over its terms, their premises as equations
    auto valid = [&](const RuleShape& r, set<string>* cov) -> bool {
        if (r.concl.size() != 1 || r.concl[0]->kind != "atom") return false;
        const FormP& c = r.concl[0]; vector<FormP> other;
        for (auto& q : r.prem) { if (q->kind != "atom") return false; if (!sel.count(q->pred)) { if (q->pred != c->pred) return false; other.push_back(q); } }
        map<string, string> par; map<string, TermP> node;
        function<void(const TermP&)> add = [&](const TermP& t) { string k = termText(t); if (!node.count(k)) { node[k] = t; par[k] = k; } for (auto& a : t->args) add(a); };
        for (auto& q : r.prem) { for (auto& a : q->args) add(a); } for (auto& a : c->args) add(a);
        function<string(const string&)> fd = [&](const string& k) -> string { return par[k] == k ? k : par[k] = fd(par[k]); };
        for (auto& q : r.prem) if (sel.count(q->pred)) par[fd(termText(q->args[0]))] = fd(termText(q->args[1]));
        for (bool ch = true; ch;) { ch = false;
            for (auto& [k1, t1] : node) for (auto& [k2, t2] : node) if (k1 < k2 && !t1->isVar && !t2->isVar && t1->name == t2->name && t1->args.size() == t2->args.size() && !t1->args.empty() && fd(k1) != fd(k2)) {
                bool eq = true; for (size_t i = 0; i < t1->args.size(); i++) if (fd(termText(t1->args[i])) != fd(termText(t2->args[i]))) eq = false;
                if (eq) { par[fd(k1)] = fd(k2); ch = true; } } }
        auto same = [&](const TermP& a, const TermP& b) { return fd(termText(a)) == fd(termText(b)); };
        if (sel.count(c->pred)) {
            if (!same(c->args[0], c->args[1])) return false;
            if (cov) { auto& a = c->args[0]; auto& b = c->args[1];   // p(f(x..), f(y..)): the positions of f
                if (!a->isVar && !b->isVar && a->name == b->name && a->args.size() == b->args.size())
                    for (size_t i = 0; i < a->args.size(); i++) if (termText(a->args[i]) != termText(b->args[i])) cov->insert("F:" + a->name + "/" + to_string(a->args.size()) + ":" + to_string(i)); }
            return true; }
        for (auto& q : other) { bool ok = q->args.size() == c->args.size();   // q(x..) & x = y .. => q(y..)
            for (size_t i = 0; ok && i < q->args.size(); i++) if (!same(q->args[i], c->args[i])) ok = false;
            if (ok) { if (cov) for (size_t i = 0; i < q->args.size(); i++) if (termText(q->args[i]) != termText(c->args[i])) cov->insert("P:" + c->pred + "/" + to_string(c->args.size()) + ":" + to_string(i)); return true; } }
        return false;
    };
    // symmetric and transitive by the rules over p alone (tried on the elements a, b, c)
    auto equivalence = [&](const string& p) {
        vector<RuleShape*> po;
        for (size_t i = 0; i < in.size(); i++) if (shaped[i]) { auto& r = rs[i]; bool ok = r.concl.size() == 1 && r.concl[0]->kind == "atom" && r.concl[0]->pred == p && r.vars.size() <= 6;
            for (auto& q : r.prem) if (q->kind != "atom" || q->pred != p) ok = false;
            if (ok) { for (auto& q : r.prem) for (auto& a : q->args) if (!a->isVar) ok = false; for (auto& a : r.concl[0]->args) if (!a->isVar) ok = false; }
            if (ok) po.push_back(&r); }
        auto closure = [&](set<pair<int, int>> facts) {
            for (int e = 0; e < 3; e++) facts.insert({e, e});
            for (bool ch = true; ch;) { ch = false;
                for (auto* r : po) { int n = (int)r->vars.size(); long tot = 1; for (int k = 0; k < n; k++) tot *= 3;
                    for (long m = 0; m < tot; m++) { map<string, int> as; long mm = m; for (auto& v : r->vars) { as[v] = (int)(mm % 3); mm /= 3; }
                        bool ok = true; for (auto& q : r->prem) if (!facts.count({as[q->args[0]->name], as[q->args[1]->name]})) { ok = false; break; }
                        if (ok && facts.insert({as[r->concl[0]->args[0]->name], as[r->concl[0]->args[1]->name]}).second) ch = true; } } }
            return facts; };
        return closure({{0, 1}}).count({1, 0}) > 0 && closure({{0, 1}, {1, 2}}).count({0, 2}) > 0; };
    for (auto it = sel.begin(); it != sel.end();) if (!equivalence(*it)) it = sel.erase(it); else ++it;
    // every position of a sort with an equality predicate needs a substitution axiom; otherwise that predicate is kept
    for (bool ch = true; ch && !sel.empty();) { ch = false;
        set<string> cov; for (size_t i = 0; i < in.size(); i++) if (shaped[i]) valid(rs[i], &cov);
        set<int> esorts; map<int, string> pOf; for (auto& p : sel) { int s = so.of("P:" + p + "/2:0"); esorts.insert(s); pOf[s] = p; }
        set<int> bad;
        for (auto& [f, n] : fsyms) for (int i = 0; i < n; i++) { string k = "F:" + f + "/" + to_string(n) + ":" + to_string(i); int s = so.of(k); if (esorts.count(s) && !cov.count(k)) bad.insert(s); }
        for (auto& [q, n] : psyms) if (!sel.count(q)) for (int i = 0; i < n; i++) { string k = "P:" + q + "/" + to_string(n) + ":" + to_string(i); int s = so.of(k); if (esorts.count(s) && !cov.count(k)) bad.insert(s); }
        for (int s : bad) { sel.erase(pOf[s]); ch = true; }
    }
    if (sel.empty()) return;
    bool nativeEq = false;
    { function<void(const FormP&)> ne = [&](const FormP& f) { if (f->kind == "eq") nativeEq = true; for (auto& s : f->sub) ne(s); };
      for (auto& x : in) ne(x.f); }
    function<FormP(const FormP&)> rp = [&](const FormP& f) -> FormP { auto g = make_shared<Formula>(*f);
        if (g->kind == "atom" && sel.count(g->pred)) { g->kind = "eq"; g->pred = ""; }
        for (auto& s : g->sub) { s = rp(s); } return g; };
    vector<Input> out; int nd = 0;
    for (size_t i = 0; i < in.size(); i++) {
        bool drop = false;
        if (shaped[i]) { auto& r = rs[i];
            if (r.prem.empty() && r.concl.size() == 1 && r.concl[0]->kind == "atom" && sel.count(r.concl[0]->pred) && termText(r.concl[0]->args[0]) == termText(r.concl[0]->args[1])) drop = true;
            else if (valid(r, nullptr)) drop = true; }
        if (drop) { nd++;
            if (shaped[i]) { EqualityPredicateAxiom A; A.name = in[i].name; A.vars = rs[i].vars; for (auto& q : rs[i].prem) A.prem.push_back(rp(q)); A.concl = rp(rs[i].concl[0]);
                EQUALITY_PREDICATE.axioms.push_back(A); EQUALITY_PREDICATE.original.push_back({in[i].name, in[i].f}); }
            continue; }
        Input x = in[i]; x.f = rp(x.f); out.push_back(x); }
    in.swap(out);
    // the proofs in terms of the given axioms: for one equality predicate, in a problem without =
    EQUALITY_PREDICATE.on = sel.size() == 1 && !nativeEq; EQUALITY_PREDICATE.pred = *sel.begin();
    if (!EQUALITY_PREDICATE.on) { EQUALITY_PREDICATE.axioms.clear(); EQUALITY_PREDICATE.original.clear(); }
}

// ---------------------------------------------------------------------------------------

// Proof by contradiction with addContrapositives (for problems without a conjecture, e.g. cnf, and for those
// with negation; disjunctions alone are split directly: shorter proofs):
// the negated goal is assumed (a conjecture P => G with an atomic G becomes P & ~G => $false), and for every rule
// L1 & .. & Lk => M1 | .. | Mm the rules "the other literals hold / are false => ~Li" and "=> Mj" are added (only if
// range-restricted). Negated literals become atoms not__p (see negations), so forward chaining also
// reasons backwards from the negated goal, as unit resolution does.
static void addContrapositives(vector<Input>& in, bool refutation) {
    bool negation = false;   // negation somewhere (not so in ADGlib, where contrapositives would only cost)
    function<void(const FormP&)> nh = [&](const FormP& f) { if (f->kind == "not") negation = true; for (auto& s : f->sub) nh(s); };
    for (auto& x : in) nh(x.f);
    if (!refutation && !negation) return;
    auto neg = [](const FormP& l) -> FormP { if (l->kind == "not") return l->sub[0]; auto n = make_shared<Formula>(); n->kind = "not"; n->sub = {l}; return n; };
    function<void(const TermP&, set<string>&)> tv = [&](const TermP& t, set<string>& s) { if (t->isVar) s.insert(t->name); for (auto& a : t->args) tv(a, s); };
    auto lv = [&](const FormP& l, set<string>& s) { const FormP& a = l->kind == "not" ? l->sub[0] : l; for (auto& t : a->args) tv(t, s); };
    for (auto& x : in) if (x.role == "conjecture" && !refutation) {   // the negated goal as an assumption
        vector<string> vars; vector<FormP> prem; FormP g; splitConjecture(x.f, vars, prem, g);
        if (!(g->kind == "atom" || g->kind == "eq")) continue;
        prem.push_back(neg(g)); auto c = make_shared<Formula>(); c->kind = "and"; c->sub = prem;
        auto fl = make_shared<Formula>(); fl->kind = "false"; auto i = make_shared<Formula>(); i->kind = "imp"; i->sub = {c, fl};
        FormP f = i; if (!vars.empty()) { auto a = make_shared<Formula>(); a->kind = "all"; a->vars = vars; a->sub = {i}; f = a; }
        x.f = f; PROOF_GOAL.negated = true; }
    vector<Input> add;
    for (auto& x : in) { if (x.role == "conjecture") continue; RuleShape r; if (!ruleShapeOf(x.f, r)) continue;
        size_t k = r.prem.size(), m = r.concl.size(); if (k + m < 2 || k + m > 8) continue;
        auto addAxiomRule = [&](vector<FormP> ps, FormP c, const string& nm) {
            set<string> pv, cv; for (auto& p : ps) lv(p, pv); lv(c, cv);
            for (auto& v : cv) if (!pv.count(v)) return;   // not range-restricted
            auto a = make_shared<Formula>(); a->kind = "and"; a->sub = ps; auto i = make_shared<Formula>(); i->kind = "imp"; i->sub = {a, c};
            set<string> all(pv); vector<string> vs(all.begin(), all.end()); FormP f = i;
            if (!vs.empty()) { auto q = make_shared<Formula>(); q->kind = "all"; q->vars = vs; q->sub = {i}; f = q; }
            add.push_back({nm, "axiom", f}); };
        for (size_t i = 0; i < k; i++) { vector<FormP> ps; for (size_t j = 0; j < k; j++) if (j != i) ps.push_back(r.prem[j]); for (auto& c : r.concl) ps.push_back(neg(c));
            if (!ps.empty()) addAxiomRule(ps, neg(r.prem[i]), x.name + "_cp" + to_string(i)); }
        if (m >= 2) for (size_t j = 0; j < m; j++) { vector<FormP> ps = r.prem; for (size_t l = 0; l < m; l++) if (l != j) ps.push_back(neg(r.concl[l]));
            addAxiomRule(ps, r.concl[j], x.name + "_cd" + to_string(j)); }
    }
    in.insert(in.end(), add.begin(), add.end());
}

// ---------------------------------------------------------------------------------------

// Negation: ~p(t..) becomes the atom not__p(t..), ~(s = t) the atom not__eq(s, t); for every negated
// predicate the axioms p & not__p => $false and the excluded middle p | not__p (split only when nothing else is left)
// are added. Any other negated formula ~F becomes F => $false.
static void encodeNegations(vector<Input>& in) {
    SIGNATURE.relationId("$false", 0, false);   // so that its table exists from the start
    map<string, int> neg;   // negated predicate -> arity
    function<FormP(const FormP&)> nf = [&](const FormP& f) -> FormP {
        if (f->kind == "not") {
            auto& g = f->sub[0];
            if (g->kind == "atom" || g->kind == "eq") {
                auto a = make_shared<Formula>(); a->kind = "atom"; a->args = g->args;
                a->pred = g->kind == "eq" ? "not__eq" : "not__" + g->pred; neg[g->kind == "eq" ? "=" : g->pred] = (int)g->args.size(); return a; }
            auto i = make_shared<Formula>(); i->kind = "imp"; auto fl = make_shared<Formula>(); fl->kind = "false";
            i->sub = {nf(g), fl}; return i;
        }
        if (f->sub.empty()) return f;
        auto c = make_shared<Formula>(*f); for (auto& s : c->sub) s = nf(s); return c;
    };
    for (auto& x : in) x.f = nf(x.f);
    // the negated predicates used: not__p in a premise (or anywhere in the conjecture). For any other p the excluded
    // middle is not needed: its case not__p can only close by p & not__p => $false, i.e. by p, derivable without the split
    set<string> usedNeg;
    function<void(const FormP&, bool)> un = [&](const FormP& f, bool prem) {
        if (f->kind == "atom" && prem && f->pred.rfind("not__", 0) == 0) usedNeg.insert(f->pred);
        if (f->kind == "imp") { un(f->sub[0], true); un(f->sub[1], prem); return; }
        for (auto& s : f->sub) un(s, prem); };
    for (auto& x : in) un(x.f, x.role == "conjecture");
    for (auto& [p, n] : neg) {
        vector<TermP> vs; vector<string> names;
        for (int i = 0; i < n; i++) { auto v = make_shared<Term>(); v->name = "X" + to_string(i); v->isVar = true; vs.push_back(v); names.push_back(v->name); }
        auto pos = make_shared<Formula>(); auto ng = make_shared<Formula>(); ng->kind = "atom"; ng->args = vs;
        if (p == "=") { pos->kind = "eq"; pos->args = vs; ng->pred = "not__eq"; } else { pos->kind = "atom"; pos->pred = p; pos->args = vs; ng->pred = "not__" + p; }
        auto wrap = [&](FormP b) { if (names.empty()) return b; auto a = make_shared<Formula>(); a->kind = "all"; a->vars = names; a->sub = {b}; return a; };
        auto conj = make_shared<Formula>(); conj->kind = "and"; conj->sub = {pos, ng};
        auto imp = make_shared<Formula>(); imp->kind = "imp"; auto fl = make_shared<Formula>(); fl->kind = "false"; imp->sub = {conj, fl};
        string base = p == "=" ? "eq" : p;
        in.push_back({"neg_elim_" + base, "axiom", wrap(imp)});
        if (usedNeg.count(ng->pred)) { auto o = make_shared<Formula>(); o->kind = "or"; o->sub = {pos, ng};   // also X = Y | not__eq(X, Y)
            in.push_back({"excluded_middle_" + base, "axiom", wrap(o)}); RULEBASE.excludedMiddleRules.insert("excluded_middle_" + base); }
    }
}

// ---------------------------------------------------------------------------------------

// Demand-driven specialization (as magic sets in Datalog), only for problems without equality and without function
// symbols (constants are allowed), where distinct constants stay distinct elements: if every premise (and goal)
// occurrence of p has a constant at some argument position where a Horn rule concluding p(..) has a variable, the rule
// is needed only for those constants and is replaced by its instances. Repeated until nothing changes.
static void specializeOnDemand(vector<Input>& in) {
    bool bad = false;
    function<void(const TermP&)> ct = [&](const TermP& u) { if (!u->isVar && !u->args.empty()) bad = true; for (auto& a : u->args) ct(a); };
    function<void(const FormP&)> cf = [&](const FormP& g) { if (g->kind == "eq") bad = true; for (auto& a : g->args) ct(a); for (auto& s : g->sub) cf(s); };
    for (auto& x : in) cf(x.f);
    if (bad) return;
    using Pat = vector<string>;   // per argument: a constant, or "" (anything)
    // a Horn rule: variables, premises, one atom as the conclusion
    auto horn = [](const FormP& f0, vector<string>& vars, vector<FormP>& prem, FormP& concl) {
        FormP f = f0; vars.clear(); prem.clear();
        while (f->kind == "all") { vars.insert(vars.end(), f->vars.begin(), f->vars.end()); f = f->sub[0]; }
        if (f->kind == "imp") { conjuncts(f->sub[0], prem); f = f->sub[1]; while (f->kind == "all") { vars.insert(vars.end(), f->vars.begin(), f->vars.end()); f = f->sub[0]; } }
        concl = f; return f->kind == "atom"; };
    for (int iter = 0; iter < 8; iter++) {
        map<string, set<Pat>> dem;   // predicate -> demanded patterns
        function<void(const FormP&)> addDem = [&](const FormP& g) {
            if (g->kind == "atom") { Pat p; for (auto& a : g->args) p.push_back(a->isVar ? "" : a->name); dem[g->pred + "/" + to_string(g->args.size())].insert(p); }
            for (auto& s : g->sub) addDem(s); };
        for (auto& x : in) {
            FormP f = x.f; while (f->kind == "all") f = f->sub[0];
            if (x.role == "conjecture") { if (f->kind == "imp") addDem(f->sub[1]); else addDem(f); continue; }   // the goal
            if (f->kind == "imp") addDem(f->sub[0]);                                                             // premises
            // a premise of a nested implication in a conclusion, or a quantified implication under ?: also demands
            function<void(const FormP&)> nested = [&](const FormP& g) { if (g->kind == "imp") addDem(g->sub[0]); for (auto& s : g->sub) nested(s); };
            if (f->kind == "imp") nested(f->sub[1]); else nested(f);
        }
        vector<Input> out; bool changed = false;
        for (auto& x : in) {
            vector<string> vars; vector<FormP> prem; FormP c;
            if (x.role == "conjecture" || !horn(x.f, vars, prem, c)) { out.push_back(x); continue; }
            string key = c->pred + "/" + to_string(c->args.size());
            auto it = dem.find(key);
            if (it == dem.end()) { out.push_back(x); continue; }
            // specialize only if every pattern fixes some position where the conclusion has a variable
            bool all = true;
            for (auto& p : it->second) { bool fixes = false;
                for (size_t i = 0; i < p.size(); i++) if (!p[i].empty() && c->args[i]->isVar) fixes = true;
                if (!fixes) all = false; }
            if (!all) { out.push_back(x); continue; }
            changed = true; int k = 0;
            for (auto& p : it->second) {
                map<string, string> sub; bool ok = true;
                for (size_t i = 0; i < p.size() && ok; i++) {
                    if (p[i].empty()) continue;
                    auto& a = c->args[i];
                    if (!a->isVar) { if (a->name != p[i]) ok = false; continue; }
                    auto s = sub.find(a->name); if (s != sub.end() && s->second != p[i]) ok = false; else sub[a->name] = p[i]; }
                if (!ok) continue;
                function<TermP(const TermP&)> st = [&](const TermP& u) -> TermP {
                    if (u->isVar) { auto s = sub.find(u->name); if (s != sub.end()) { auto v = make_shared<Term>(); v->name = s->second; return v; } return u; }
                    auto v = make_shared<Term>(*u); for (auto& a : v->args) a = st(a); return v; };
                function<FormP(const FormP&)> sf = [&](const FormP& g) -> FormP {
                    auto h = make_shared<Formula>(*g); for (auto& a : h->args) a = st(a); for (auto& s : h->sub) s = sf(s); return h; };
                vector<string> rest; for (auto& v : vars) if (!sub.count(v)) rest.push_back(v);
                FormP body;
                if (prem.empty()) body = sf(c);
                else { auto cj = make_shared<Formula>(); cj->kind = "and"; for (auto& q : prem) cj->sub.push_back(sf(q));
                       body = make_shared<Formula>(); body->kind = "imp"; body->sub = {prem.size() == 1 ? cj->sub[0] : cj, sf(c)}; }
                if (!rest.empty()) { auto a = make_shared<Formula>(); a->kind = "all"; a->vars = rest; a->sub = {body}; body = a; }
                out.push_back({x.name + "@d" + to_string(++k), x.role, body});
            }
        }
        in.swap(out);
        if (!changed) break;
    }
}

// ---------------------------------------------------------------------------------------

// the figure of the premises, before proving (its time does not count); returns "" if it was made, else the reason
static string makeFigure(const vector<Input>& in, const string& base, const FigRules& rules) {
    string dir = OPT_FIG.empty() ? "." : OPT_FIG;
    string err = "no conjecture";
    for (auto& x : in) if (x.role == "conjecture") {
        vector<string> vars; vector<FormP> prem; FormP g; splitConjecture(x.f, vars, prem, g);
        err = fig::make(x.name, vars, prem, g, rules, dir, base);
    }
    if (!err.empty()) fprintf(stderr, "figure: not made (%s)\n", err.c_str());
    printf("%% figure: %s\n", err.empty() ? "ok" : "FAILED");
    LIMITS.startTime = chrono::steady_clock::now();
    return err;
}

// ---------------------------------------------------------------------------------------

static void initTables(Saturation& S) {
    S.tables.resize(SIGNATURE.relations.size()); for (size_t i = 0; i < SIGNATURE.relations.size(); i++) { S.tables[i].arity = SIGNATURE.relations[i].arity; S.tables[i].isFun = SIGNATURE.relations[i].isFun; }
}

// ---------------------------------------------------------------------------------------

// the conjecture: its variables become fresh constants, its premises are asserted, its goal(s) recorded and their
// terms created; returns false if there is no conjecture
static bool loadConjecture(Saturation& S, const vector<Input>& in, Sorts& sorts, vector<Goal>& goals, vector<int>& gconst) {
    bool found = false;
    for (auto& x : in) {
        if (x.role != "conjecture") continue;
        found = true;
        vector<string> vars; vector<FormP> prem; FormP g; splitConjecture(x.f, vars, prem, g);
        // ground the variables: fresh domain elements
        int fi = (int)(&x - &in[0]);
        for (auto& v : vars) { int e = S.fresh(0, 1, sorts.of("V" + to_string(fi) + ":" + v)); S.domain.push_back(e); gconst.push_back(e);
            if (OPT_PROOF) { ElementDefinition D; D.kind = 0; D.name = "p_" + v; for (auto& c : D.name) c = (char)tolower(c); SIGNATURE.defineElement(e, D); } }
        CONJ.name = x.name; CONJ.vars = vars; CONJ.prem = prem; CONJ.goal = g;
        // premises: a rule without premises over the constants = a rule whose variables are pre-bound; fired now
        Rule pr; pr.name = x.name + "_premises"; map<string, int> vm; for (size_t i = 0; i < vars.size(); i++) vm[vars[i]] = (int)i;
        pr.nvars = (int)vars.size();
        auto conj = make_shared<Formula>(); conj->kind = "and"; conj->sub = prem;
        addConclusion(pr, vm, conj);
        initTables(S);
        vector<int> b(pr.nvars, -1); for (size_t i = 0; i < vars.size(); i++) b[i] = gconst[i];
        S.level = 1 << 20; fireIfNew(S, pr, b, pr.concl[0]); S.level = 1;
        if (pr.concl[0].isFalse) S.insertPred(SIGNATURE.relationId("$false", 0, false), {});   // a premise $false: a contradiction
        // goal(s)
        Rule gr; gr.nvars = (int)vars.size(); map<string, int> gm = vm; COMPILER.conclusionIgnored = false; addConclusion(gr, gm, g);
        if (COMPILER.conclusionIgnored) COMPILER.goalUnsupported = true;
        for (auto& D : gr.concl) { if (D.isFalse) continue;   // a $false goal: only a contradiction proves it
            Goal G; G.create = gr.create; G.atoms = D.atoms; G.eqs = D.eqs; G.nvars = gr.nvars; goals.push_back(G); }
        // create the goal's terms (they may trigger rules)
        vector<int> gb(gr.nvars, -1); for (size_t i = 0; i < vars.size(); i++) gb[i] = gconst[i];
        initTables(S);
        for (auto& a : gr.create) { vector<int> args; bool ok = true; for (size_t i = 0; i + 1 < a.a.size(); i++) { if (gb[a.a[i]] < 0) ok = false; args.push_back(gb[a.a[i]]); }
            if (ok) gb[a.a.back()] = S.insertFun(a.rel, args, -1); }   // (not over existential goal variables)
        for (auto& G : goals) { bool open = false; for (auto& a : G.create) for (size_t i = 0; i + 1 < a.a.size(); i++) if (gb[a.a[i]] < 0) open = true;   // (nested goal terms are not open)
            if (open) RULEBASE.existentialGoalTerms.push_back(G.create); }
    }
    return found;
}

// ---------------------------------------------------------------------------------------

// the axioms (all but the conjecture) become rules; with sine > 0, only those selected by SInE (Hoder & Voronkov):
// an axiom is triggered by its rarest symbols (occurrence count at most sine times the least count of its symbols);
// starting from the symbols of the conjecture (and of the hypotheses, always kept), the axioms triggered by a selected
// symbol are selected, and their symbols too, for sineDepth steps (0: until the fixpoint). Incomplete.
static void addAxioms(const vector<Input>& in, double sine, int sineDepth) {
    vector<char> sel(in.size(), sine <= 0);
    if (sine > 0) {
        vector<set<string>> sy(in.size()); map<string, int> occ; set<string> D;
        function<void(const TermP&, set<string>&)> ts = [&](const TermP& u, set<string>& s) {
            if (u->isVar) return; s.insert(u->name); for (auto& v : u->args) ts(v, s); };
        function<void(const FormP&, set<string>&)> fs = [&](const FormP& f, set<string>& s) {
            if (f->kind == "atom") s.insert(f->pred);
            for (auto& u : f->args) ts(u, s);
            for (auto& g : f->sub) fs(g, s); };
        for (size_t i = 0; i < in.size(); i++) {
            fs(in[i].f, sy[i]);
            if (in[i].role == "conjecture" || in[i].role == "hypothesis") { sel[i] = 1; D.insert(sy[i].begin(), sy[i].end()); }
            else for (auto& s : sy[i]) occ[s]++;
        }
        map<string, vector<int>> trig;
        for (size_t i = 0; i < in.size(); i++) if (!sel[i]) {
            if (sy[i].empty()) { sel[i] = 1; continue; }
            int mn = INT_MAX; for (auto& s : sy[i]) mn = min(mn, occ[s]);
            for (auto& s : sy[i]) if (occ[s] <= sine * mn) trig[s].push_back((int)i);
        }
        set<string> frontier = D; int depth = 0;
        while (!frontier.empty() && (sineDepth == 0 || depth < sineDepth)) {
            set<string> nf;
            for (auto& s : frontier) for (int i : trig[s]) if (!sel[i]) {
                sel[i] = 1; for (auto& u : sy[i]) if (!D.count(u)) { D.insert(u); nf.insert(u); } }
            frontier.swap(nf); depth++;
        }
        int n = 0, all = 0; for (size_t i = 0; i < in.size(); i++) if (in[i].role != "conjecture") { all++; n += sel[i]; }
        cerr << "SInE (tolerance " << sine << "): " << n << " of " << all << " axioms selected" << endl;
        if (getenv("GEO_SINE_DUMP")) for (size_t i = 0; i < in.size(); i++) if (in[i].role != "conjecture")
            cerr << "SINE " << (sel[i] ? "in " : "out ") << in[i].name << endl;
    }
    for (size_t i = 0; i < in.size(); i++) if (in[i].role != "conjecture" && sel[i]) addAxiom(in[i].name, in[i].f);
}

// ---------------------------------------------------------------------------------------

// the sorts of the argument and result positions of the relations (SIGNATURE.argumentSorts), also for terms created before they were known
static void assignSorts(Saturation& S, Sorts& sorts) {
    SIGNATURE.argumentSorts.assign(SIGNATURE.relations.size(), {});
    for (size_t r = 0; r < SIGNATURE.relations.size(); r++) {
        int n = SIGNATURE.relations[r].isFun ? SIGNATURE.relations[r].arity - 1 : SIGNATURE.relations[r].arity;
        string base = (SIGNATURE.relations[r].isFun ? "F:" : "P:") + SIGNATURE.relations[r].name + "/" + to_string(n);
        for (int i = 0; i < n; i++) SIGNATURE.argumentSorts[r].push_back(sorts.of(base + ":" + to_string(i)));
        if (SIGNATURE.relations[r].isFun) SIGNATURE.argumentSorts[r].push_back(sorts.of(base + ":out"));
    }
    for (int x = 0; x < (int)S.parent.size(); x++) if (S.esort[x] < 0) {
        for (size_t r = 0; r < SIGNATURE.relations.size(); r++) if (SIGNATURE.relations[r].isFun) { Table& T = S.tables[r];
            for (size_t k = 0; k < T.size(); k++) if (T.at(k, T.arity - 1) == x) S.esort[x] = SIGNATURE.argumentSorts[r].back(); } }
}

// ---------------------------------------------------------------------------------------

// the rules before the search: premise templates, the first level, postponement bounds
static void prepareRules(Saturation& S) {
    buildPremiseTemplates();
    createTermsUpToWeight(S, 1);
    // Postponement. A conclusion term f(..) heavier than the level cannot exist yet unless the problem itself has an
    // f-term at least as heavy; until the level reaches the lower bound of such a term, every firing of the rule would be
    // blocked, so the rule is not matched at all (and is matched in full once eligible). This only delays rules: the
    // search stays complete.
    vector<int> initW(SIGNATURE.relations.size(), 0);
    for (size_t r = 0; r < SIGNATURE.relations.size(); r++) if (SIGNATURE.relations[r].isFun) { Table& T = S.tables[r];
        for (size_t k = 0; k < T.size(); k++) { int w = 1; for (int c = 0; c + 1 < T.arity; c++) w += S.weight[S.find(T.at(k, c))]; initW[r] = max(initW[r], w); } }
    for (auto& R : RULEBASE.rules) {
        map<int, int> w; int mx = 0;   // lower bounds: premise variables weigh >= 1, created outputs as computed
        for (auto& a : R.create) { int s = 1; for (size_t i = 0; i + 1 < a.a.size(); i++) s += w.count(a.a[i]) ? w[a.a[i]] : 1;
            w[a.a.back()] = s; if (s > initW[a.rel]) mx = max(mx, s); }
        R.minCreateW = mx;
    }
}

// ---------------------------------------------------------------------------------------

// One complete strategy: the level rises without bound. Without case splits the search simply continues; with case
// splits, the search is restarted with a higher cap (iterative deepening), so no open branch starves the others.
static Result search(Saturation& S, vector<Goal>& goals, vector<int>& gconst) {
    Saturation S0 = S; Result r; int cap = LIMITS.firstLevelCap;
    size_t log0 = SEARCH.firingLog.size();   // proofs: a restart forgets the firings and the tree of the previous attempt
    char* reserve = new char[64 << 20];   // freed when memory runs out, so the result can still be reported
    try {
        for (;;) {
            SEARCH.caseSplitUsed = false;
            r = saturate(S, goals, gconst, 0, cap);
            if (r != (Result)OPEN) break;
            cap += LIMITS.levelCapStep;
            if (SEARCH.caseSplitUsed) { S = S0; if (OPT_PROOF) { SEARCH.firingLog.resize(log0); SEARCH.cases.assign(1, CaseNode()); SEARCH.currentCase = 0; } }
        }
    } catch (const bad_alloc&) { delete[] reserve; reserve = nullptr; r = RESOURCE; }
    delete[] reserve;
    return r;
}



// ---------------------------------------------------------------------------------------

// One run (the state is in global variables: resetRun before another run in the same process).
static GeoResult proveOnce(vector<Input> in, const string& base, const GeoOptions& o) {
    LIMITS.startTime = chrono::steady_clock::now();
    LIMITS.timeLimit = o.timeLimit; OPT_PROOF = o.proof || !o.proofFile.empty(); OPT_PROOF_FILE = o.proofFile;
    OPT_FIG = o.figDir; OPT_FIGONLY = o.figOnly;
    GeoResult res;
    bool refutation = true; for (auto& x : in) if (x.role == "conjecture") refutation = false;
    if (refutation) { auto fl = make_shared<Formula>(); fl->kind = "false"; in.push_back({"refutation", "conjecture", fl}); }   // no conjecture: derive $false
    detectEqualityPredicate(in); addContrapositives(in, refutation);
    encodeNegations(in); specializeOnDemand(in);
    if (!OPT_FIG.empty() || OPT_FIGONLY) { res.figureError = makeFigure(in, base, o.figRules); if (OPT_FIGONLY) return res; }
    Sorts sorts(in);
    Saturation S; vector<Goal> goals; vector<int> gconst;
    bool hasConj = loadConjecture(S, in, sorts, goals, gconst);
    if (hasConj && S.domain.empty()) {   // the domain is not empty (proofs: the element DOMAIN_ELEMENT)
        int e = S.fresh(0); S.domain.push_back(e); initTables(S);
        if (OPT_PROOF) { ElementDefinition D; D.kind = 0; D.name = DOMAIN_ELEMENT; SIGNATURE.defineElement(e, D); } }
    addAxioms(in, o.sine, o.sineDepth);
    initTables(S);   // premises may also be given as hypothesis/axiom ground facts (handled as rules without premises)
    if (!hasConj) { res.status = "Error: no conjecture"; return res; }
    if (COMPILER.goalUnsupported) {   // the goal has a part the prover cannot express (e.g. <=>): no claim at all
        res.status = "Inappropriate";
        cerr << "the conjecture's goal is not coherent (e.g. <=>, a nested quantifier or implication)" << endl; return res; }
    assignSorts(S, sorts);
    { set<int> ss; for (auto& v : SIGNATURE.argumentSorts) for (int s : v) if (s >= 0) ss.insert(s);
      SIGNATURE.matchOverAllElements = ss.size() <= 1 || refutation; }   // refutation: no conjecture constants
    prepareRules(S);
    // backjumping needs labels only if some rule can split (a disjunction or an excluded middle)
    SEARCH.trackLabels = false; for (auto& R : RULEBASE.rules) if (R.concl.size() > 1) SEARCH.trackLabels = true;
    if (SEARCH.trackLabels) for (auto& T : S.tables) T.lab.resize(T.size(), 0);   // (tuples so far: no splits yet)
    Result r;
    bool canSplit = false; for (auto& R : RULEBASE.rules) if (R.concl.size() > 1) canSplit = true;
    if (!canSplit) r = search(S, goals, gconst);   // (a thread costs about 5%: its memory allocation is slower)
    else {   // the search on a thread with a 1 GB stack: case splits may nest thousands deep (each case adds a fact)
        struct A { Saturation* S; vector<Goal>* g; vector<int>* c; Result r; } a{&S, &goals, &gconst, TIMEOUT};
        pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, (size_t)1 << 30); pthread_t th;
        auto fn = [](void* p) -> void* { A* x = (A*)p; x->r = search(*x->S, *x->g, *x->c); return nullptr; };
        if (pthread_create(&th, &at, fn, &a) == 0) { pthread_join(th, nullptr); r = a.r; } else r = search(S, goals, gconst);
        pthread_attr_destroy(&at); }
    const char* st = r == PROVED ? (refutation ? (READ_CNF ? "Unsatisfiable" : "ContradictoryAxioms") : "Theorem") : r == SATURATED ? "GaveUp" : r == TIMEOUT ? "Timeout" : "ResourceOut";
    res.status = st; res.seconds = LIMITS.elapsedSeconds();
    if (OPT_PROOF && r == PROVED) {
        string proofErr = writeProof(S);
        if (!proofErr.empty()) fprintf(stderr, "proof: not written (%s)\n", proofErr.c_str());
    }
    return res;
}

// the state of a run back to its initial values (every global variable of this file and THE_PROOF)
static void resetRun() {
    SIGNATURE = Signature(); RULEBASE = RuleBase(); COMPILER = RuleCompilerState(); SEARCH = SearchTree();
    PROOF_GOAL = ProofGoal(); EQUALITY_PREDICATE = EqualityPredicate();
    READ_CNF = false; AXIOMS.clear(); CONJ = ConjInfo(); THE_PROOF = Proof(); HAVE_PROOF = false;
}

static FormP copyOf(const FormP& f);
static TermP copyOf(const TermP& t) {
    auto u = make_shared<Term>(*t); for (auto& a : u->args) a = copyOf(a); return u; }
static FormP copyOf(const FormP& f) {
    auto g = make_shared<Formula>(*f); for (auto& a : g->args) a = copyOf(a); for (auto& h : g->sub) h = copyOf(h); return g; }

// The prover's entry point: all the axioms; after ResourceOut or GaveUp (incomplete with fewer axioms or not),
// the axioms selected by SInE with the tolerance o.sineFallback, in the remaining time (o.sine > 0: only SInE)
GeoResult prove(vector<Input> in, const string& base, const GeoOptions& o) {
    auto t0 = chrono::steady_clock::now();
    vector<Input> again; for (auto& x : in) again.push_back({x.name, x.role, copyOf(x.f)});   // (a run changes its inputs)
    GeoResult r = proveOnce(in, base, o);
    if (o.sine > 0 || o.sineFallback <= 0 || o.figOnly || (r.status != "ResourceOut" && r.status != "GaveUp")) return r;
    double left = o.timeLimit - chrono::duration<double>(chrono::steady_clock::now() - t0).count();
    if (left < 1) return r;
    cerr << r.status << " with all the axioms; SInE in the remaining " << left << " s" << endl;
    GeoOptions o2 = o; o2.sine = o.sineFallback; o2.timeLimit = left; o2.figDir = "";   // (the figure is made)
    resetRun();
    GeoResult r2 = proveOnce(again, base, o2);
    r2.seconds = chrono::duration<double>(chrono::steady_clock::now() - t0).count(); r2.figureError = r.figureError;
    return r2;
}

}   // namespace adglibgeoprover
