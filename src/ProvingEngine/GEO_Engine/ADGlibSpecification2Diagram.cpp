// ADGlibSpecification2Diagram.cpp (2026-12-08): the figure of the premises of a conjecture, a port of the
// geometricReasoningToolkit (state of 2026-12-06, commit 6bd38eda) into the prover.
//
// 1. Construction plan: some points are chosen as free points (subsets of the points, most free points first; a
//    triangle given by not_collinear is tried first). The premises are then turned into constructions by the rules of
//    tools/data/definitions.p and construction_rules.p (one-premise rules, each fact also in the forms of
//    symmetries.p; the first rule in file order that matches some form wins); two location constraints of a point
//    (on_line, on_circle) give an intersection; a point with one location constraint is chosen at random on it.
//    Non-degeneracy, order and orientation facts are only checked in the diagram.
// 2. Coordinates: the plan is instantiated with random free points (up to 2000 attempts) until all points are on the
//    canvas and all conditions hold.
// 3. Output: <base>_premises.gcl (GCLC figure), <base>_construction_plan.txt, <base>_statement.tex (the statement in
//    words) and <conjecture>_exists.gcl (the figure as a GCLC procedure over the points p_<x>).
// Differences to the toolkit: a fixed random seed (reproducible figures), a time limit, the NDG names of ADGlib in the
// plan, ~p read as not_p, the exact pi in the centre of an arc.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <random>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <unistd.h>
#include <sys/wait.h>
#include "ADGlibSpecification2Diagram.h"
#include "ADGlibCartesianCalculations.h"
#include "ADGlibProof.h"
#include "ADGlibProverData.h"
#include "ADGlibSignature.h"

namespace adglib {

namespace fig {

using namespace cartesian;

struct Timeout {};

// ---------------------------------------------------------------------------------------------------------------
// Facts

// ---------------------------------------------------------------------------------------

// a fact of the construction plan: a predicate (p) or an equation (p "=") with its arguments
class PlanFact {
public:
    string p;
    vector<TermP> a;

    static bool fromFormula(const FormP& f, PlanFact& d);   // false: not an atom or an equation
    string text(const char* sep = ",") const;
    // matching a rule premise (this) against a fact g: variables bind to points or constants
    bool match(const PlanFact& g, map<string, string>& b) const;
    string words() const;   // in words (LaTeX), for the statement

private:
    static bool matchTerm(const TermP& p, const TermP& g, map<string, string>& b);
    static string termWords(const string& t);
};

// ---------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

string PlanFact::text(const char* sep) const {
    if (p == "=" && a.size() == 2) return a[0]->text(sep) + " = " + a[1]->text(sep);
    string s = p + "(";
    for (size_t i = 0; i < a.size(); i++) s += (i ? sep : "") + a[i]->text(sep);
    return s + ")";
}

// ---------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

static bool isNotEq(const string& p) {
    return p == NEG_EQ;
}

// ---------------------------------------------------------------------------------------

static bool isNotColl(const string& p) {
    return p == NEG_COLL;
}

// ---------------------------------------------------------------------------------------

static bool isNotPerp(const string& p) {
    return p == NEG_PERP;
}

// ---------------------------------------------------------------------------------------

static bool isNegParallel(const string& p) {
    return p == NEG_PARALLEL || p == NEG_COLL4;
}

// ---------------------------------------------------------------------------------------

static bool isCheckOnly(const string& p) {
    return p == FULL_ANGLE_EQ || p == FULL_ANGLE_VAL || p == RATIO_VAL || p == SAME_ORIENTATION ||
           p == SAME_ANGLE_TYPE || p == SAME_BETWEENNESS || p == OBTUSE;
}

// ---------------------------------------------------------------------------------------

static bool isNegNDG(const string& p) {
    return isNotEq(p) || isNotColl(p) || isNotPerp(p) || isNegParallel(p) || isCheckOnly(p);
}

// ---------------------------------------------------------------------------------------

static bool isNonConstructive(const string& p) {
    return isNegNDG(p) || p == ON_OPP_SIDES || p == ON_SAME_SIDE || p == ON_SAME_POINT_SIDE;
}

// ---------------------------------------------------------------------------------------

static bool isNumericConstant(const string& s) {
    auto digits = [](const string& t) { return !t.empty() && t.find_first_not_of("0123456789") == string::npos; };
    const size_t nd = DEG_PREFIX.size(), nr = RATIO_PREFIX.size();
    if (s.rfind(DEG_PREFIX, 0) == 0) return digits(s.substr(nd));
    if (s.rfind(RATIO_PREFIX, 0) != 0) return false;
    size_t u = s.find('_', nr);
    return u != string::npos && digits(s.substr(nr, u - nr)) && digits(s.substr(u + 1));
}

// ---------------------------------------------------------------------------------------

// a literal of the input as a fact: ~p(..) is not_p(..), X != Y is not_equal(X,Y)
bool PlanFact::fromFormula(const FormP& f, PlanFact& d) {
    if (f->kind == "atom") {
        d.p = f->pred;
        d.a = f->args;
        return true;
    }
    if (f->kind == "eq") {
        d.p = "=";
        d.a = f->args;
        return true;
    }
    if (f->kind == "true") {
        d.p = "$true";
        return true;
    }
    if (f->kind == "not" && f->sub[0]->kind == "eq") {
        d.p = string(NEG_EQ);
        d.a = f->sub[0]->args;
        return true;
    }
    if (f->kind == "not" && f->sub[0]->kind == "atom") {
        d.p = string(NEG_PREFIX) + f->sub[0]->pred;
        d.a = f->sub[0]->args;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------
// Rules (ConstructionRules.cpp)

// ---------------------------------------------------------------------------------------

class ConstructionRule {
public:
    string name;
    vector<PlanFact> cons, defs, out, ndg;
    set<string> defPts, needed, consVars;

    // a rule of the rule files (premises => conclusions); false if a fact is not supported
    static bool read(const string& name, FormP f, ConstructionRule& R);
};

// ---------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

bool ConstructionRule::read(const string& name, FormP f, ConstructionRule& R) {
    R.name = name;
    while (f->kind == "all") f = f->sub[0];
    vector<FormP> prem, goal;
    FormP g = f;
    if (f->kind == "imp") {
        f->sub[0]->conjuncts(prem);
        g = f->sub[1];
    }
    if (g->kind == "or") g = g->sub[0];
    g->conjuncts(goal);
    set<string> lhs;
    for (auto& pf : prem) {
        PlanFact x;
        if (!PlanFact::fromFormula(pf, x)) return false;
        for (auto& t : x.a) lhs.insert(t->text());
        if (x.p == BETWEEN) R.ndg.push_back(x);   // processed as usual, but kept as a condition too
        if (isNonConstructive(x.p))
            R.ndg.push_back(x);
        else if (x.p == "=" && !x.a[0]->isCompound()) {   // X = f(..) defines the point X
            R.defs.push_back(x);
            R.defPts.insert(x.a[0]->name);
            for (auto& u : x.a[1]->args) R.needed.insert(u->text());
        } else {
            R.cons.push_back(x);
            for (auto& t : x.a) t->leaves(R.consVars);
        }
    }
    for (auto& gf : goal) {
        PlanFact x;
        if (!PlanFact::fromFormula(gf, x)) return false;
        if (x.p == "$true") continue;
        if (x.p == ON_LINE || x.p == ON_CIRCLE) {
            R.out.push_back(x);
            for (size_t i = 1; i < x.a.size(); i++) R.needed.insert(x.a[i]->text());
        } else if (x.p == "=") {
            for (auto& u : x.a[1]->args) R.needed.insert(u->text());
            if (!lhs.count(x.a[0]->text())) {
                R.defs.push_back(x);
                R.defPts.insert(x.a[0]->text());
            }   // a fresh point: auxiliary
            else
                R.out.push_back(x);
        } else
            R.out.push_back(x);
    }
    return true;
}

// ---------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

bool PlanFact::matchTerm(const TermP& p, const TermP& g, map<string, string>& b) {
    if (p->isVar && p->args.empty()) {
        if (g->isCompound()) return false;
        auto it = b.find(p->name);
        if (it != b.end()) return it->second == g->name;
        b[p->name] = g->name;
        return true;
    }
    if (p->name != g->name || p->args.size() != g->args.size()) return false;
    for (size_t i = 0; i < p->args.size(); i++)
        if (!matchTerm(p->args[i], g->args[i], b)) return false;
    return true;
}

// ---------------------------------------------------------------------------------------

bool PlanFact::match(const PlanFact& g, map<string, string>& b) const {
    if (p != g.p || a.size() != g.a.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
        if (!matchTerm(a[i], g.a[i], b)) return false;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// Symmetries (symmetries.p): permutations of the points of a fact kind; the group they generate

// ---------------------------------------------------------------------------------------

// the rules of the figure step: definitions, construction rules, two-premise rules and the symmetries of the facts
class FigureRules {
public:
    vector<ConstructionRule> definitions, constructions, pairs;
    map<string, vector<vector<unsigned>>> symmetries;   // fact kind -> the group of permutations of its points

    string read(const FigRules& rules, bool verbose);   // "" or the error
    vector<PlanFact> symForms(const PlanFact& f) const;   // the fact in all its symmetric forms

private:
    bool readSymmetries(const string& file);
    static string symKind(const PlanFact& f, vector<string>& pts, vector<pair<string, unsigned>>& shape);
};

// ---------------------------------------------------------------------------------------

string FigureRules::read(const FigRules& rules, bool verbose) {
    if (rules.definitions.empty() || rules.construction.empty()) return "the rule files are not given";
    for (auto [in, out] : {pair<const vector<Input>*, vector<ConstructionRule>*>{&rules.definitions, &definitions},
                           {&rules.construction, &constructions}})
        for (auto& x : *in) {
            ConstructionRule R;
            if (ConstructionRule::read(x.name, x.f, R))
                out->push_back(R);
            else if (verbose)
                cerr << "fig: rule " << x.name << " skipped" << endl;
        }
    readSymmetries("symmetries.p");
    for (auto& x : rules.pairs) {
        ConstructionRule R;
        if (ConstructionRule::read(x.name, x.f, R) && R.cons.size() == 2) pairs.push_back(R);
    }
    return "";
}

// ---------------------------------------------------------------------------------------

bool FigureRules::readSymmetries(const string& file) {
    auto f = RuleFiles().find(file);
    if (f == RuleFiles().end()) return false;
    const string& all = f->second;
    istringstream in(all);
    string text, line;
    while (getline(in, line)) {
        size_t p = line.find('%');
        text += (p == string::npos ? line : line.substr(0, p)) + "\n";
    }
    map<string, vector<vector<unsigned>>> gens;
    regex re("symmetry\\(\\s*'([^']*)'\\s*,\\s*\\[([^\\]]*)\\]\\s*\\)");
    for (sregex_iterator it(text.begin(), text.end(), re), end; it != end; ++it) {
        vector<unsigned> perm;
        stringstream ps((*it)[2].str());
        string x;
        while (getline(ps, x, ',')) perm.push_back((unsigned)stoul(x));
        gens[(*it)[1].str()].push_back(perm);
    }
    for (auto& [kind, gs] : gens) {
        size_t n = gs[0].size();
        vector<unsigned> id(n);
        for (unsigned k = 0; k < n; k++) id[k] = k;
        vector<vector<unsigned>> group = {id};
        set<vector<unsigned>> seen = {id};
        for (size_t q = 0; q < group.size(); q++)
            for (auto& g : gs) {
                if (g.size() != n) continue;
                vector<unsigned> h(n);
                for (unsigned k = 0; k < n; k++) h[k] = group[q][g[k]];
                if (seen.insert(h).second) group.push_back(h);
            }
        symmetries[kind] = group;
    }
    return !symmetries.empty();
}

// ---------------------------------------------------------------------------------------

// the kind of a fact: its name, or for an equation the function symbols of the sides ('fullAngle=_')
string FigureRules::symKind(const PlanFact& f, vector<string>& pts, vector<pair<string, unsigned>>& shape) {
    for (auto& t : f.a) {
        if (t->isCompound()) {
            for (auto& u : t->args)
                if (u->isCompound()) return "";
            shape.push_back({t->name, (unsigned)t->args.size()});
            for (auto& u : t->args) pts.push_back(u->name);
        } else {
            shape.push_back({"", 1});
            pts.push_back(t->name);
        }
    }
    if (f.p == "=" && f.a.size() == 2)
        return (shape[0].first.empty() ? "_" : shape[0].first) + "=" + (shape[1].first.empty() ? "_" : shape[1].first);
    for (auto& s : shape)
        if (!s.first.empty()) return "";
    return f.p;
}

// ---------------------------------------------------------------------------------------

vector<PlanFact> FigureRules::symForms(const PlanFact& f) const {
    vector<string> pts;
    vector<pair<string, unsigned>> shape;
    string kind = symKind(f, pts, shape);
    auto it = symmetries.find(kind);
    if (kind.empty() || it == symmetries.end() || it->second[0].size() != pts.size()) return {f};
    vector<PlanFact> forms;
    set<string> seen;
    for (auto& perm : it->second) {
        PlanFact g;
        g.p = f.p;
        size_t k = 0;
        for (auto& s : shape) {
            if (s.first.empty())
                g.a.push_back(Term::constant(pts[perm[k++]]));
            else {
                auto t = make_shared<Term>();
                t->name = s.first;
                for (unsigned a = 0; a < s.second; a++) t->args.push_back(Term::constant(pts[perm[k++]]));
                g.a.push_back(t);
            }
        }
        if (seen.insert(g.text()).second) forms.push_back(g);
    }
    return forms;
}

// ---------------------------------------------------------------------------------------------------------------
// The state of one figure

// ---------------------------------------------------------------------------------------

// the state shared by the construction plans and the diagram of one figure: the options, the rules, the time, the pass
// and the random numbers
class FigureContext {
public:
    explicit FigureContext(const FigureOptions& o) : options(o), rng(o.seed), start(chrono::steady_clock::now()) {}

    FigureOptions options;
    FigureRules rules;
    // second pass (2026-12-08): a premise whose points are all fixed by the construction ("critical") is kept as a
    // numerical check instead of rejecting the plan; the diagram is accepted only if the premise holds in its coordinates
    bool secondPass = false;
    mt19937 rng;

    bool verbose() const { return options.verbose; }
    double elapsed() const { return chrono::duration<double>(chrono::steady_clock::now() - start).count(); }
    void checkTime() const {
        if (elapsed() > options.timeLimit) throw Timeout();
    }
    void restartClock() { start = chrono::steady_clock::now(); }   // the second pass has its own time limit
    double random01() { return (double)(rng() & 0x7fffffff) / 2147483647.0; }
    int coin() { return (int)(rng() & 1); }
    double randomParam(double lo, double hi, initializer_list<double> avoid);

private:
    chrono::steady_clock::time_point start;
};

// ---------------------------------------------------------------------------------------------------------------
// Construction plan (ConstructionPlan.cpp)

enum Kind { NoNewVars, NewVars };

// ---------------------------------------------------------------------------------------

class ConstructionPlan {
public:
    FigureContext* context = nullptr;
    unsigned auxCount = 0;   // counter of the auxiliary points AUXP<n>
    vector<string> vars;
    vector<PlanFact> prem;
    vector<PlanFact> input, output;
    map<string, PlanFact> ndgs;   // NDGs keyed by their text (a set)
    vector<PlanFact> checks;   // second pass: premises with all points fixed, checked numerically
    set<string> fixed;
    bool isFixed(const string& p) const { return fixed.count(p) > 0; }
    void addNDG(const PlanFact& f) { ndgs[f.text()] = f; }
    bool allFixed(const PlanFact& f, size_t from) const {
        for (size_t i = from; i < f.a.size(); i++)
            if (!isFixed(f.a[i]->text())) return false;
        return true;
    }
    bool allFixed(const TermP& t) const {
        for (auto& u : t->args)
            if (!isFixed(u->text())) return false;
        return true;
    }
    bool fixity(const set<string>& pts) const {
        for (auto& v : pts)
            if (!isNumericConstant(v) && !isFixed(v)) return false;
        return true;
    }

    bool applyRule(bool bDefs, Kind kind, const PlanFact& form, const ConstructionRule& rule) {
        if (rule.cons.size() != 1) return false;
        if (kind == NoNewVars && !rule.defPts.empty()) return false;
        if (kind == NewVars && rule.defPts.empty()) return false;
        map<string, string> b;
        if (!rule.cons[0].match(form, b)) return false;
        map<string, string> inst;
        for (auto& [k, v] : b)
            if (rule.consVars.count(k) && !rule.defPts.count(k)) inst[k] = v;
        ConstructionRule r = instantiate(rule, inst);
        for (auto& o : r.out)
            if (o.p == "=" && isFixed(o.a[0]->text())) return false;   // would redefine a constructed point
        set<string> fixedTmp = fixed;
        unsigned objc = auxCount;
        for (auto& d : r.defPts) fixed.insert(d);
        if (bDefs || fixity(r.needed)) {
            if (context->verbose()) cerr << "fig:   " << form.text() << " by " << rule.name << endl;
            for (auto& o : r.out) {
                if (o.p == "=") {
                    output.push_back(o);
                    fixed.insert(o.a[0]->text());
                } else
                    input.push_back(o);
            }
            for (auto& d : r.defs) output.push_back(d);
            for (auto& n : r.ndg) addNDG(n);
            return true;
        }
        fixed = fixedTmp;
        auxCount = objc;
        return false;
    }
    // the fact (in some form) by a definition, then by a construction rule without, then with new points
    bool applyRules(const PlanFact& f) {
        vector<PlanFact> forms = context->rules.symForms(f);
        auto relevant = [&](const ConstructionRule& R) {
            for (auto& c : R.cons)
                if (c.p == f.p) return true;
            return false;
        };
        for (auto& R : context->rules.definitions)
            if (relevant(R))
                for (auto& g : forms)
                    if (applyRule(true, NoNewVars, g, R)) return true;
        for (Kind k : {NoNewVars, NewVars})
            for (auto& R : context->rules.constructions)
                if (relevant(R))
                    for (auto& g : forms)
                        if (applyRule(false, k, g, R)) return true;
        return false;
    }
    // a two-premise rule (pair_rules.p): both premises in the input (in some form), the points of the line placed, the
    // two points to put on it not yet placed; the premises are replaced by the rule's conclusions
    bool pairRules() {
        for (auto& R : context->rules.pairs) {
            if (R.cons.size() != 2) continue;
            for (size_t i = 0; i < input.size(); i++)
                if (input[i].p == R.cons[0].p)
                    for (size_t j = 0; j < input.size(); j++)
                        if (j != i && input[j].p == R.cons[1].p)
                            for (auto& g1 : context->rules.symForms(input[i]))
                                for (auto& g2 : context->rules.symForms(input[j])) {
                                    map<string, string> b;
                                    if (!R.cons[0].match(g1, b) || !R.cons[1].match(g2, b)) continue;
                                    map<string, string> inst;
                                    for (auto& [k, v] : b)
                                        if (R.consVars.count(k) && !R.defPts.count(k)) inst[k] = v;
                                    unsigned objc = auxCount;
                                    ConstructionRule r = instantiate(R, inst);
                                    bool ok = true;
                                    for (auto& o : r.out)
                                        if (o.p == ON_LINE && isFixed(o.a[0]->text()))
                                            ok = false;   // only points not yet placed
                                    set<string> fixedTmp = fixed;
                                    for (auto& d : r.defPts) fixed.insert(d);   // the auxiliary point O
                                    if (!ok || !fixity(r.needed)) {
                                        fixed = fixedTmp;
                                        auxCount = objc;
                                        continue;
                                    }
                                    if (context->verbose())
                                        cerr << "fig:   " << input[i].text() << ", " << input[j].text() << " by "
                                             << R.name << endl;
                                    for (auto& d : r.defs) output.push_back(d);
                                    for (auto& n : r.ndg) addNDG(n);
                                    input.erase(input.begin() + max(i, j));
                                    input.erase(input.begin() + min(i, j));
                                    for (auto& o : r.out) input.push_back(o);
                                    return true;
                                }
        }
        return false;
    }
    bool overconstrained(const PlanFact& f) {
        if (isNonConstructive(f.p)) return false;
        if (f.a.size() > 1 && f.a[1]->text(", ") == "freepoint(null, null)" && isFixed(f.a[0]->text())) return true;
        if (allFixed(f, 0)) {
            if (context->verbose()) cerr << "fig:   critical (all points fixed): " << f.text() << endl;
            return true;
        }
        return false;
    }
    enum Res { NoProgress, Progress, Over };
    Res single() {
        Res r = NoProgress;
        for (size_t i = 0; i < input.size();) {
            PlanFact f = input[i];
            if (isNonConstructive(f.p)) {
                addNDG(f);
                input.erase(input.begin() + i);
                r = Progress;
                continue;
            }
            if (f.p == CONG_ANGLES && allFixed(f, 0)) {
                // not used to construct a point: in the first pass critical (as other premises; otherwise a plan would
                // be accepted whose diagram meets the angles only by chance), in the second pass checked in the diagram
                if (!context->secondPass) {
                    if (context->verbose()) cerr << "fig:   critical (all points fixed): " << f.text() << endl;
                    return Over;
                }
                addNDG(f);
                input.erase(input.begin() + i);
                r = Progress;
                continue;
            }
            bool eqFun = f.p == "=" && !f.a[0]->isCompound() && f.a[1]->isCompound() &&
                         (f.a[1]->text(", ") == "freepoint(null, null)" || allFixed(f.a[1]));
            bool interFun = (f.p == INTER_L_L || f.p == INTER_C_L || f.p == INTER_C_C) && allFixed(f, 1);
            if (eqFun || interFun) {
                fixed.insert(f.a[0]->text());
                output.push_back(f);
                input.erase(input.begin() + i);
                return Progress;
            }
            if (overconstrained(f)) {
                bool redefined = f.a.size() > 1 && f.a[1]->text(", ") == "freepoint(null, null)";
                if (!context->secondPass || redefined || !isCheckable(f.p)) return Over;
                if (context->verbose()) cerr << "fig:   checked numerically: " << f.text() << endl;
                checks.push_back(f);
                input.erase(input.begin() + i);
                return Progress;
            }
            if (applyRules(f)) {
                input.erase(input.begin() + i);
                return Progress;
            }
            ++i;
        }
        return r;
    }
    static bool isLoc(const PlanFact& f) { return f.p == ON_LINE || f.p == ON_CIRCLE; }
    bool combine(const string& P, const PlanFact& fa, const PlanFact& fb, PlanFact& res) {
        PlanFact f1 = fa, f2 = fb;
        if (fa.p == ON_CIRCLE && fb.p != ON_CIRCLE) {
            f1 = fb;
            f2 = fa;
        }
        auto s = [](const PlanFact& f, int i) { return f.a[i]->text(); };
        if (f1.p == ON_LINE) {
            if (f2.p == ON_LINE) {
                res.p = string(INTER_L_L);
                res.a = {Term::constant(P), f2.a[1], f2.a[2], f1.a[1], f1.a[2]};
                return true;
            }
            string P2 = "AUXP" + to_string(auxCount++);
            res.p = string(INTER_C_L);
            res.a = {Term::constant(P), Term::constant(P2), f2.a[1], f2.a[2], f1.a[1], f1.a[2]};
            if (s(f2, 2) == s(f1, 1) || s(f2, 2) == s(f1, 2)) {
                PlanFact n;
                n.p = string(NEG_EQ);
                n.a = {Term::constant(P), f2.a[2]};
                addNDG(n);
            }
            return true;
        }
        string P2 = "AUXP" + to_string(auxCount++);
        res.p = string(INTER_C_C);
        res.a = {Term::constant(P), Term::constant(P2), f1.a[1], f1.a[2], f2.a[1], f2.a[2]};
        if (s(f2, 2) == s(f1, 2)) {
            PlanFact n;
            n.p = string(NEG_EQ);
            n.a = {Term::constant(P), f1.a[2]};
            addNDG(n);
        }
        return true;
    }
    bool compress() {
        for (size_t i = 0; i < input.size(); i++) {
            PlanFact f1 = input[i];
            if (!isLoc(f1) || isFixed(f1.a[0]->text()) || !isFixed(f1.a[1]->text()) || !isFixed(f1.a[2]->text()))
                continue;
            string P = f1.a[0]->text();
            for (size_t j = 0; j < input.size(); j++) {
                if (i == j) continue;
                PlanFact f2 = input[j];
                if (!isLoc(f2) || f2.a[0]->text() != P || !isFixed(f2.a[1]->text()) || !isFixed(f2.a[2]->text()))
                    continue;
                PlanFact res;
                if (combine(P, f1, f2, res)) {
                    fixed.insert(P);
                    output.push_back(res);
                    input.erase(input.begin() + max(i, j));
                    input.erase(input.begin() + min(i, j));
                    return true;
                }
            }
        }
        return false;
    }
    bool inOther(const PlanFact& f, const string& P) {
        string fs = f.text();
        for (auto& c : input)
            if (c.text() != fs)
                for (auto& t : c.a)
                    if (t->text() == P) return true;
        return false;
    }
    bool pickPartial(bool notInOther) {
        for (size_t i = 0; i < input.size(); i++) {
            PlanFact f = input[i];
            string P = (f.a.empty() ? Term::constant("") : f.a[0])->text();
            if (isLoc(f) && isFixed(f.a[1]->text()) && isFixed(f.a[2]->text()) && !isFixed(P) &&
                (!notInOther || !inOther(f, P))) {
                PlanFact o;
                o.p = "=";
                auto t = make_shared<Term>();
                t->name = f.p == ON_LINE ? string(FUN_RAND_ON_LINE) : string(FUN_RAND_ON_CIRCLE);
                t->args = {f.a[1], f.a[2]};
                o.a = {f.a[0], t};
                input.erase(input.begin() + i);
                fixed.insert(P);
                output.push_back(o);
                return true;
            }
        }
        return false;
    }
    bool d2p() {
        for (int steps = 0; steps < 100000; steps++) {
            context->checkTime();
            if (input.empty()) break;
            if (compress()) continue;
            Res r = single();
            if (r == Over) return false;
            if (r == Progress) continue;
            if (pairRules()) continue;
            if (pickPartial(true)) continue;
            if (pickPartial(false)) continue;
            break;
        }
        if (!input.empty()) {
            if (context->verbose()) cerr << "fig:   don't know how to handle " << input[0].text() << endl;
            return false;
        }
        for (auto& v : vars)
            if (!isFixed(v)) {
                if (context->verbose()) cerr << "fig:   underconstrained (" << v << ")" << endl;
                return false;
            }
        return true;
    }

    // a rule instantiated: the variables bound by m, the others new auxiliary points
    ConstructionRule instantiate(const ConstructionRule& R, map<string, string>& m);
    PlanFact instantiate(const PlanFact& f, map<string, string>& m);

private:
    static bool isCheckable(const string& p);   // a premise that can be checked numerically in the diagram
};

// ---------------------------------------------------------------------------------------

bool ConstructionPlan::isCheckable(const string& p) {
    static const set<string> C = {string(COLLINEAR),    string(ON_LINE),   string(ON_CIRCLE), string(CONG),
                                  string(PERP),         string(PARALLEL),  string(MIDPOINT),  string(FOOT),
                                  string(CIRCUMCENTER), string(CONCYCLIC), string(ISOSCELES), string(RIGHT_ANGLE),
                                  string(BETWEEN)};
    return C.count(p) > 0;
}

// ---------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

PlanFact ConstructionPlan::instantiate(const PlanFact& f, map<string, string>& m) {
    PlanFact o;
    o.p = f.p;
    for (auto& t : f.a) {
        if (t->isCompound())
            o.a.push_back(t->substitute(m));
        else if (m.count(t->name))
            o.a.push_back(Term::constant(m[t->name]));
        else if (t->isVar) {
            string O = "AUXP" + to_string(auxCount++);
            m[t->name] = O;
            o.a.push_back(Term::constant(O));
        }   // a new auxiliary point
        else
            o.a.push_back(t);
    }
    return o;
}

// ---------------------------------------------------------------------------------------

ConstructionRule ConstructionPlan::instantiate(const ConstructionRule& R, map<string, string>& m) {
    ConstructionRule r;
    for (auto& f : R.out) r.out.push_back(instantiate(f, m));
    for (auto& f : R.ndg) r.ndg.push_back(instantiate(f, m));
    for (auto& f : R.cons) r.cons.push_back(instantiate(f, m));
    for (auto& f : R.defs) r.defs.push_back(instantiate(f, m));
    for (auto& v : R.defPts)
        if (m.count(v)) r.defPts.insert(m[v]);
    for (auto& v : R.needed)
        if (m.count(v)) r.needed.insert(m[v]);
    return r;
}

// ---------------------------------------------------------------------------------------------------------------
// Coordinates: the points, lines and circles are in ADGlibCartesianCalculations; the random parameters and the
// numbers of the GCLC text here

// ---------------------------------------------------------------------------------------

// a random parameter in [lo,hi] at least 0.1 away from each value in avoid, with the 5 decimals GCLC gets
// p/16 with p odd (exact in binary: GCLC's algebraic provers compute with these ratios as floating-point
// coefficients, and a ratio such as 0.61323 leaves a nonzero remainder in a linear system, read as "disproved"),
// p not 1, 3, 9 (p/16 is then no ratio constant of ADGlib, which would put the point in a special position),
// strictly between lo and hi, not within 0.1 of the values to avoid
double FigureContext::randomParam(double lo, double hi, initializer_list<double> avoid) {
    for (int tries = 0; tries < 1000; tries++) {
        long p = lround((lo + (hi - lo) * random01()) * 16);
        if (p % 2 == 0 || labs(p) == 1 || labs(p) == 3 || labs(p) == 9) continue;
        double r = p / 16.0;
        bool ok = r > lo && r < hi;
        for (double a : avoid)
            if (fabs(r - a) < 0.1) ok = false;
        if (ok) return r;
    }
    throw runtime_error("no ratio in the range");   // a range too narrow: another attempt of the figure
}

// ---------------------------------------------------------------------------------------

static string d2s(double v, int prec) {
    char b[64];
    snprintf(b, sizeof b, "%.*f", prec, v);
    return b;
}

// ---------------------------------------------------------------------------------------------------------------
// The diagram (Diagram.cpp)

static const map<string, double> RATIOS = {{string(FUN_RATIO2_m1), -2.0},    {string(FUN_RATIO1_m2), -0.5},
                                           {string(FUN_RATIO1_2), 0.5},      {string(FUN_RATIO2_1), 2.0},
                                           {string(FUN_RATIO3_2), 1.5},      {string(FUN_RATIO2_3), 2.0 / 3},
                                           {string(FUN_RATIO2_m3), -2.0 / 3}};

// ---------------------------------------------------------------------------------------

struct Text {   // the GCLC text; built only for the successful attempt (computed again with the same random numbers)
    string s;
    bool on = true;
    Text& operator+=(const string& x) {
        if (on) s += x;
        return *this;
    }
    Text& operator=(const string& x) {
        s = on ? x : "";
        return *this;
    }
};

// ---------------------------------------------------------------------------------------

// an auxiliary point that only serves as the second point of a line: the line, as a GCLC line command
struct AuxLine {
    string kind, a, b, c;
    Pt anchor;
};   // med a b; perp/parallel through a to bc; bis a b c

// ---------------------------------------------------------------------------------------

class Diagram {
public:
    FigureContext* context = nullptr;
    map<string, Pt> pts;
    vector<Pt> freePts;
    set<string> freeNames;   // free points: marked in red (2026-12-22)
    Text g;
    // auxiliary points (AUXP<n>) on a perpendicular bisector, perpendicular, parallel or angle bisector: their GCLC
    // text is kept back, and written only if they are used other than for their line; a line through such a point
    // and a point on its line is written with GCLC's med, perp, parallel or bis (2026-12-08)
    map<string, string> pending;
    map<string, AuxLine> auxLine;
    int lineNo = 0;
    // a fresh name for an auxiliary GCLC object (GCLC's provers do not handle a name defined twice)
    int freshNo = 0;
    string fresh(const string& base) { return base + to_string(freshNo++); }
    // the arguments of the plan's function that defines n, if it is fn (else none)
    static vector<string> definedAs(const vector<PlanFact>& plan, const string& n, string_view fn) {
        for (auto& f : plan)
            if (f.p == "=" && f.a[0]->text() == n && f.a[1]->name == fn) {
                vector<string> r;
                for (auto& t : f.a[1]->args) r.push_back(t->text());
                return r;
            }
        return {};
    }
    // a point used by a step of the plan after step i
    static bool usedLater(const vector<PlanFact>& plan, size_t i, const string& n) {
        for (size_t j = i + 1; j < plan.size(); j++)
            for (auto& t : plan[j].a) {
                string w, all = t->text(" ") + " ";
                for (char ch : all) {
                    if (isalnum((unsigned char)ch) || ch == '_') {
                        w += ch;
                        continue;
                    }
                    if (w == n) return true;
                    w.clear();
                }
            }
        return false;
    }
    set<string> unwritten;   // points with coordinates (for the checks) that are not in the GCLC text
    set<string> statement;   // the points of the statement (always written: the goal and the drawing use them)
    bool angleGoal = false;   // the goal is about angles (full-angle equality or value, congruent angles)
    void flush(const string& n) {
        auto it = pending.find(n);
        if (it != pending.end()) {
            string s = it->second;
            pending.erase(it);
            g += s;
        }
    }
    // an auxiliary point kept back that a GCLC line replaces: only its step of the plan, as a comment, so that the
    // comments give the whole plan in terms of points (its text stays pending: written if it is used later)
    set<string> commented;
    void notDrawn(const string& n, const string& why) {
        auto it = pending.find(n);
        if (it == pending.end() || commented.count(n)) return;
        commented.insert(n);
        string first = it->second.substr(0, it->second.find('\n'));
        g += first + "   (not drawn here" + why + ")\n";
    }
    // the GCLC commands defining line <name> through points p, q; plain "line" unless one of them is an auxiliary point
    // of a line on which the other lies
    string lineCmd(const string& name, const string& p, const string& q, string& draw) {
        for (int k = 0; k < 2; k++) {
            const string& x = k ? q : p;
            const string& aux = k ? p : q;
            auto it = auxLine.find(aux);
            if (it == auxLine.end() || !pts.count(x) || !pts.count(aux)) continue;
            const AuxLine& L = it->second;
            Pt X = pts[x], Q = pts[aux], O = L.anchor;
            double sc = max(1.0, hypot(Q.x - O.x, Q.y - O.y));
            if (fabs((Q.x - O.x) * (X.y - O.y) - (Q.y - O.y) * (X.x - O.x)) >
                1e-6 * sc * max(1.0, hypot(X.x - O.x, X.y - O.y)))
                continue;
            flush(L.a);
            flush(L.b);
            if (!L.c.empty()) flush(L.c);   // the line needs these, not x or the auxiliary point
            notDrawn(x, "");
            notDrawn(aux, "; the line through " + p + " and " + q + " is " + name);
            draw = "drawline " + name + "\n";
            if (L.kind == "med") return "med " + name + " " + L.a + " " + L.b + "\n";
            if (L.kind == "bis") return "bis " + name + " " + L.a + " " + L.b + " " + L.c + "\n";
            string m = "__l" + to_string(lineNo++);
            return "line " + m + " " + L.b + " " + L.c + "\n" + L.kind + " " + name + " " + L.a + " " + m + "\n";
        }
        flush(p);
        flush(q);
        draw = "drawline " + p + " " + q + "\n";
        return "line " + name + " " + p + " " + q + "\n";
    }
    // the colour of the mark (2026-12-22): free points red (set before), auxiliary points AUXP<n> pale grey, the other
    // points black; before, a constructed point kept the pale grey in which its locus had just been drawn
    void add(const string& n, const Pt& p) {
        pts[n] = p;
        if (!freeNames.count(n)) g += n.rfind("AUXP", 0) == 0 ? "color 220 220 220\n" : "color 0 0 0\n";
        g += "cmark_lb " + n + "\ncolor 0 0 0\n% value2: " + d2s(p.x, 2) + "," + d2s(p.y, 2) + "\n\n";
    }
    Pt P(const string& n) {
        auto it = pts.find(n);
        return it == pts.end() ? Pt() : it->second;
    }

    void once(const vector<PlanFact>& plan) {
        pts.clear();
        freePts.clear();
        freeNames.clear();
        pending.clear();
        auxLine.clear();
        commented.clear();
        lineNo = 0;
        freshNo = 0;
        unwritten.clear();
        g = "dim 100 100\ncolor 220 220 220\nnormal\n";
        for (auto& f : plan) {
            string s[10];
            Pt A[10];
            if (f.p == "=") {
                const TermP& t = f.a[1];
                s[0] = f.a[0]->text();
                for (size_t i = 0; i < t->args.size() && i < 9; i++)
                    if (t->args[i]->text() != "null") {
                        s[i + 1] = t->args[i]->text();
                        A[i + 1] = P(s[i + 1]);
                    }
                for (int i = 1; i < 10; i++)
                    if (!s[i].empty()) flush(s[i]);
                size_t from = g.s.size();
                g += "% ----- Point " + s[0] + " := " + t->text(", ") + "\n";
                const string& fn = t->name;
                if (fn == FREEPOINT) {
                    // generic: away from the points placed so far, not on a line through two earlier free points
                    for (int tries = 0; tries < 1000; tries++) {
                        A[0].x = 25 + 2 * (int)(25 * context->random01());
                        A[0].y = 25 + 2 * (int)(25 * context->random01());
                        bool generic = true;
                        for (auto& q : pts)
                            if (hypot(A[0].x - q.second.x, A[0].y - q.second.y) < 8) {
                                generic = false;
                                break;
                            }
                        for (size_t i = 0; generic && i < freePts.size(); i++)
                            for (size_t j = i + 1; generic && j < freePts.size(); j++) {
                                const Pt &U = freePts[i], &V = freePts[j];
                                if (fabs((V.x - U.x) * (A[0].y - U.y) - (V.y - U.y) * (A[0].x - U.x)) < 1e-9)
                                    generic = false;
                            }
                        if (generic) break;
                    }
                    freePts.push_back(A[0]);
                    freeNames.insert(s[0]);
                    g += "color 200 0 0\npoint " + s[0] + " " + d2s(A[0].x, 2) + " " + d2s(A[0].y, 2) + "\n";
                } else if (fn == FOURTH_VERTEX_OF_PARALLELOGRAM) {
                    A[0] = {A[3].x + A[1].x - A[2].x, A[3].y + A[1].y - A[2].y};
                    g += "translate " + s[0] + " " + s[2] + " " + s[1] + " " + s[3] + "\ndouble\n";
                    g += "drawsegment " + s[0] + " " + s[1] + "\ndrawsegment " + s[1] + " " + s[2] + "\ndrawsegment " +
                         s[2] + " " + s[3] + "\ndrawsegment " + s[3] + " " + s[0] + "\nnormal\n";
                } else if (fn == FUN_MIDPOINT) {
                    A[0] = {(A[1].x + A[2].x) / 2, (A[1].y + A[2].y) / 2};
                    g += "midpoint " + s[0] + " " + s[1] + " " + s[2] + "\ndrawsegment " + s[1] + " " + s[2] + "\n";
                } else if (fn == FUN_TRANSLATE) {
                    A[0] = {A[3].x + A[2].x - A[1].x, A[3].y + A[2].y - A[1].y};
                    g += "translate " + s[0] + " " + s[1] + " " + s[2] + " " + s[3] + "\ndrawsegment " + s[3] + " " +
                         s[0] + "\n";
                } else if (fn == FUN_SYMMETRIC) {
                    A[0] = {2 * A[2].x - A[1].x, 2 * A[2].y - A[1].y};
                    g += "symmetrical " + s[0] + " " + s[2] + " " + s[1] + "\ndrawsegment " + s[1] + " " + s[2] + "\n";
                } else if (fn == FUN_FOOT) {
                    footOf(A[1], A[2], A[3], A[0]);
                    g += "line l " + s[2] + " " + s[3] + "\nfoot " + s[0] + " " + s[1] + " l\ndrawline " + s[2] + " " +
                         s[3] + "\ndrawsegment " + s[0] + " " + s[1] + "\n";
                } else if (fn == FUN_RAND_ON_LINE) {
                    double r = context->randomParam(-2, 1, {0, 1});
                    A[0] = along(A[1], A[2], r);
                    g += "color 220 220 220\ntowards " + s[0] + " " + s[1] + " " + s[2] + " " + d2s(r, 5) +
                         "\ndrawline " + s[1] + " " + s[2] + "\n";
                } else if (fn == FUN_RAND_ON_PARALLEL) {
                    double r = context->randomParam(0, 2, {0});
                    A[0] = {A[1].x + r * (A[3].x - A[2].x), A[1].y + r * (A[3].y - A[2].y)};
                    g += "color 220 220 220\ntowards __P " + s[2] + " " + s[3] + " " + d2s(r, 5) + "\ntranslate " +
                         s[0] + " " + s[2] + " __P " + s[1] + "\n";
                    g += "drawline " + s[2] + " " + s[3] + "\ndrawline " + s[0] + " " + s[1] + "\n";
                } else if (fn == FUN_RAND_ON_SEG_BIS) {
                    double r = context->randomParam(0, 2, {0});
                    A[0] = {(A[1].x + A[2].x) / 2 + r * (-(A[1].y - A[2].y)),
                            (A[1].y + A[2].y) / 2 + r * (A[1].x - A[2].x)};
                    // (GCLC's provers do not support rotate: the bisector by med, the point on it by footOnLine)
                    string m = fresh("__m"), M = fresh("__M");
                    g += "color 220 220 220\nmed " + m + " " + s[1] + " " + s[2] + "\n" +
                         footOnLine(s[0], m, A[0], A[1], A[2], fresh("__Q"));
                    g += "midpoint " + M + " " + s[1] + " " + s[2] + "\ndrawline " + M + " " + s[0] + "\ndrawsegment " +
                         s[0] + " " + s[1] + "\ndrawsegment " + s[0] + " " + s[2] + "\n";
                } else if (fn == FUN_RAND_ON_ANG_BIS) {
                    double AB = distance(A[1], A[2]), CB = distance(A[3], A[2]), q = AB / (AB + CB);
                    Pt E = {A[1].x + q * (A[3].x - A[1].x), A[1].y + q * (A[3].y - A[1].y)};
                    double r = context->randomParam(0, 1, {0});
                    A[0] = {A[2].x + r * (E.x - A[2].x), A[2].y + r * (E.y - A[2].y)};
                    g += "color 220 220 220\nbis __b " + s[1] + " " + s[2] + " " + s[3] + " \nline __l " + s[1] + " " +
                         s[3] + " \nintersec __E __b __l \n";
                    g += "towards " + s[0] + " " + s[2] + " __E " + d2s(r, 5) + "\ndrawline " + s[2] + " " + s[0] +
                         "\ndrawsegment " + s[1] + " " + s[2] + "\ndrawsegment " + s[3] + " " + s[2] + "\n";
                } else if (fn == FUN_RAND_ON_SYM_RAY) {
                    Pt X = rotatePoint(A[3], A[2], angleABC(A[1], A[2], A[3]));
                    double r = context->randomParam(0, 1, {0});
                    A[0] = {A[2].x + r * (X.x - A[2].x), A[2].y + r * (X.y - A[2].y)};
                    g += "color 220 220 220\nangle_o __phi " + s[1] + " " + s[2] + " " + s[3] + "\nrotate __P " + s[2] +
                         " __phi " + s[3] + "\n";
                    g +=
                        "towards " + s[0] + " " + s[2] + " __P " + d2s(r, 5) + "\ndrawline " + s[1] + " " + s[0] + "\n";
                } else if (fn == FUN_RAND_ON_PERP_FROM) {
                    double r = context->randomParam(0, 2, {0});
                    A[0] = {A[1].x + r * (-(A[3].y - A[2].y)), A[1].y + r * (A[3].x - A[2].x)};
                    // the same point, through the foot F of the perpendicular from s[1] to s[2]s[3] (a GCLC prover
                    // reads off foot and collinear, not a rotation); when s[1] is on s[2]s[3], F = s[1]: rotation
                    Pt F;
                    footOf(A[1], A[2], A[3], F);
                    double CF = distance(A[1], F), AB = distance(A[2], A[3]);
                    if (CF > 1e-6 * (AB > 0 ? AB : 1)) {
                        // X = s1 + k (F - s1), k a multiple of 1/16 (see randomParam), about as far as with r
                        double k0 = r * AB / CF, k = context->randomParam(-2 * max(k0, 0.5), 2 * max(k0, 0.5), {0, 1});
                        A[0] = along(A[1], F, k);
                        g += "color 220 220 220\nline __l " + s[2] + " " + s[3] + "\nfoot __F " + s[1] + " __l\n";
                        g += "towards " + s[0] + " " + s[1] + " __F " + d2s(k, 5) + "\ndrawline " + s[1] + " " + s[0] +
                             "\n";
                    } else {   // s[1] on s[2]s[3]: the perpendicular by perp, the point on it by footOnLine
                        string l = fresh("__l"), m = fresh("__m");
                        g += "color 220 220 220\nline " + l + " " + s[2] + " " + s[3] + "\nperp " + m + " " + s[1] +
                             " " + l + "\n" + footOnLine(s[0], m, A[0], A[2], A[3], fresh("__Q"));
                        g += "drawline " + s[1] + " " + s[0] + "\n";
                    }
                } else if (fn == FUN_RAND_ON_RAY_COMPL) {
                    double r = context->randomParam(0, 1, {0});
                    Pt Z = {2 * A[1].x - A[2].x, 2 * A[1].y - A[2].y};
                    A[0] = along(A[1], Z, r);
                    g += "color 220 220 220\nsim __P " + s[1] + " " + s[2] + "\ntowards " + s[0] + " " + s[1] +
                         " __P " + d2s(r, 5) + "\ndrawline " + s[1] + " " + s[0] + "\n";
                } else if (fn == FUN_RAND_ON_ANG_RAY && s[4] == s[1] && (s[3] == s[2] || s[5] == s[2])) {
                    // the angle has the vertex of the ray and shares a side with it (the ray starts from s[1]s[2]): the
                    // ray is the reflection of the angle's other side s[1]q in the line s[1]s[2] (rotated the other way,
                    // it would be s[1]q itself); in GCLC commands its provers support: the reflection of q is q + 2(F - q),
                    // F the foot of q on s[1]s[2]
                    const string& q = s[3] == s[2] ? s[5] : s[3];
                    Pt X = reflectIn(s[3] == s[2] ? A[5] : A[3], A[1], A[2]);
                    double r = context->randomParam(0, 1, {0});
                    A[0] = along(A[1], X, r);
                    string l = fresh("__l"), f = fresh("__F"), p = fresh("__P");
                    g += "color 220 220 220\nline " + l + " " + s[1] + " " + s[2] + "\nfoot " + f + " " + q + " " + l +
                         "\ntowards " + p + " " + q + " " + f + " 2\n";
                    g += "towards " + s[0] + " " + s[1] + " " + p + " " + d2s(r, 5) + "\ndrawline " + s[1] + " " +
                         s[0] + "\n";
                } else if (fn == FUN_RAND_ON_ANG_RAY && angleGoal) {
                    // the goal is about angles (GCLC's algebraic provers do not take it): the rotation by the angle
                    // (angle_o), which the synthetic prover reads as the equality of the angles
                    int sign = context->coin() ? 1 : -1;   // the ray on either side, at random
                    Pt X = rotatePoint(A[2], A[1], sign * angleABC(A[5], A[4], A[3]));
                    double r = context->randomParam(0, 1, {0});
                    A[0] = along(A[1], X, r);
                    string phi = fresh("__phi"), p = fresh("__P");
                    g += "color 220 220 220\n";
                    if (sign > 0)
                        g += "angle_o " + phi + " " + s[5] + " " + s[4] + " " + s[3] + "\nrotate " + p + " " + s[1] +
                             " " + phi + " " + s[2] + "\n";
                    else
                        g += "angle_o " + phi + " " + s[3] + " " + s[4] + " " + s[5] + "\nrotate " + p + " " + s[1] +
                             " " + phi + " " + s[2] + "\n";
                    g += "towards " + s[0] + " " + s[1] + " " + p + " " + d2s(r, 5) + "\ndrawline " + s[1] + " " +
                         s[0] + "\n";
                } else if (fn == FUN_RAND_ON_ANG_RAY) {
                    // the angle s3 s4 s5 copied at s1 from the side s1s2 (to either side, at random): the rotation of s2
                    // about s1 by the angle is the composition of the reflections in a, the parallel through s1 to
                    // s4s3, and b, the parallel through s1 to the bisector s4E of the angle (E on s3s5), or the other
                    // way round (the other side); GCLC's provers do not support rotate
                    Pt E;
                    {
                        double d3 = distance(A[4], A[3]), d5 = distance(A[4], A[5]), q = d3 / (d3 + d5);
                        E = {A[3].x + q * (A[5].x - A[3].x), A[3].y + q * (A[5].y - A[3].y)};
                    }
                    Pt a2 = {A[1].x + A[3].x - A[4].x, A[1].y + A[3].y - A[4].y},
                       b2 = {A[1].x + E.x - A[4].x, A[1].y + E.y - A[4].y};
                    bool ab = context->coin();
                    Pt B1 = reflectIn(A[2], A[1], ab ? a2 : b2), X = reflectIn(B1, A[1], ab ? b2 : a2);
                    double r = context->randomParam(0, 1, {0});
                    A[0] = along(A[1], X, r);
                    string la = fresh("__l"), pa = fresh("__l"), lb = fresh("__l"), le = fresh("__l"), e = fresh("__E"),
                           lc = fresh("__l"), pb = fresh("__l"), f1 = fresh("__F"), b1 = fresh("__P"),
                           f2 = fresh("__F"), x = fresh("__P");
                    g += "color 220 220 220\nline " + la + " " + s[4] + " " + s[3] + "\nparallel " + pa + " " + s[1] +
                         " " + la + "\n";
                    g += "bis " + lb + " " + s[3] + " " + s[4] + " " + s[5] + "\nline " + le + " " + s[3] + " " + s[5] +
                         "\nintersec " + e + " " + lb + " " + le + "\n";
                    g += "line " + lc + " " + s[4] + " " + e + "\nparallel " + pb + " " + s[1] + " " + lc + "\n";
                    string first = ab ? pa : pb, second = ab ? pb : pa;
                    g += "foot " + f1 + " " + s[2] + " " + first + "\ntowards " + b1 + " " + s[2] + " " + f1 + " 2\n";
                    g += "foot " + f2 + " " + b1 + " " + second + "\ntowards " + x + " " + b1 + " " + f2 + " 2\n";
                    g += "towards " + s[0] + " " + s[1] + " " + x + " " + d2s(r, 5) + "\ndrawline " + s[1] + " " +
                         s[0] + "\n";
                } else if (fn == FUN_CENTER_OF_ARC_ANG) {
                    centerOfArcAngle(A[1], A[2], A[3], A[4], A[5], A[0]);
                    g += "color 220 220 220\nangle_o phi " + s[3] + " " + s[4] + " " + s[5] +
                         "\nexpression phi' { phi-90 }\nrotate __P " + s[1] + " phi' " + s[2] + "\n";
                    g += "line __l1 " + s[1] + "  __P \nmed __l2 " + s[1] + " " + s[2] + "\nintersec " + s[0] +
                         " __l1 __l2\n";
                    g += "drawsegment " + s[3] + " " + s[4] + "\ndrawsegment " + s[4] + " " + s[5] + "\n";
                } else if (fn == FUN_RAND_ON_CIRCLE) {
                    // X on the circle with centre O = s1 through A = s2: the reflection of A in the foot F of O on the
                    // line through A and a hidden point Q (GCLC's provers do not support rotate)
                    double deg = round((20 + 320 * context->random01()) * 1e5) / 1e5, an = deg * M_PI / 180;
                    A[0] = {A[1].x + (A[2].x - A[1].x) * cos(an) - (A[2].y - A[1].y) * sin(an),
                            A[1].y + (A[2].x - A[1].x) * sin(an) + (A[2].y - A[1].y) * cos(an)};
                    Pt Q = {stod(d2s((A[0].x + A[2].x) / 2, 5)), stod(d2s((A[0].y + A[2].y) / 2, 5))};   // as written
                    Pt Fp;
                    footOf(A[1], A[2], Q, Fp);   // A reflected in the foot of O on AQ
                    A[0] = {2 * Fp.x - A[2].x, 2 * Fp.y - A[2].y};
                    string q = fresh("__Q"), m = fresh("__l"), F = fresh("__F");
                    g += "color 220 220 220\npoint " + q + " " + d2s(Q.x, 5) + " " + d2s(Q.y, 5) + "\nline " + m + " " +
                         s[2] + " " + q + "\n";
                    g += "foot " + F + " " + s[1] + " " + m + "\ntowards " + s[0] + " " + s[2] + " " + F +
                         " 2\ndrawcircle " + s[1] + " " + s[2] + "\n";
                } else if (fn == FUN_SCALED || fn == FUN_SCALED_INV) {
                    double k = ratioConstant(s[4]);
                    if (fn == FUN_SCALED_INV) k = 1 / k;
                    A[0] = {A[3].x + k * (A[2].x - A[1].x), A[3].y + k * (A[2].y - A[1].y)};
                    g += "color 220 220 220\ntranslate __T " + s[1] + " " + s[2] + " " + s[3] + "\ntowards " + s[0] +
                         " " + s[3] + " __T " + d2s(k, 5) + "\ndrawcircle " + s[3] + " " + s[0] + "\n";
                } else if (fn == FUN_ROT_DIR || fn == FUN_ROT_DIR_BACK) {
                    double deg = angleConstant(s[4]) * (fn == FUN_ROT_DIR ? 1 : -1), t2 = deg * M_PI / 180;
                    double ux = A[2].x - A[1].x, uy = A[2].y - A[1].y;
                    A[0] = {A[3].x + ux * cos(t2) - uy * sin(t2), A[3].y + ux * sin(t2) + uy * cos(t2)};
                    g += "color 220 220 220\ntranslate __T " + s[1] + " " + s[2] + " " + s[3] + "\nrotate " + s[0] +
                         " " + s[3] + " " + d2s(deg, 5) + " __T\ndrawline " + s[3] + " " + s[0] + "\n";
                } else if (RATIOS.count(fn)) {
                    double r = RATIOS.at(fn);
                    A[0] = along(A[1], A[2], r);
                    g += "towards " + s[0] + " " + s[1] + " " + s[2] + " " + d2s(r, 5) + "\ndrawsegment " + s[1] + " " +
                         s[2] + "\n";
                } else if (fn == FUN_RAND_INTER_C_L) {
                    Ln l;
                    lineOf(A[3], A[4], l);
                    Cr c = {A[1].x, A[1].y, distance(A[1], A[2])};
                    Pt X;
                    bool first = context->coin();
                    if (first)
                        lineCircleIntersection(l, c, A[0], X);
                    else
                        lineCircleIntersection(l, c, X, A[0]);
                    g += "line l " + s[3] + " " + s[4] + "\ncircle c " + s[1] + " " + s[2] + "\n";
                    g += first ? "intersec2 " + s[0] + " __P l c\n" : "intersec2 __P " + s[0] + " l c\n";
                    g += "drawline " + s[3] + " " + s[4] + "\ndrawcircle c \n";
                } else if (fn == FUN_RAND_INTER_C_C) {
                    Cr c1 = {A[1].x, A[1].y, distance(A[1], A[2])}, c2 = {A[3].x, A[3].y, distance(A[3], A[4])};
                    Pt X;
                    bool first = context->coin();
                    if (first)
                        circleCircleIntersection(c1, c2, A[0], X);
                    else
                        circleCircleIntersection(c1, c2, X, A[0]);
                    g +=
                        "color 220 220 220\ncircle c1 " + s[1] + " " + s[2] + "\ncircle c2 " + s[3] + " " + s[4] + "\n";
                    g += first ? "intersec2 " + s[0] + " __P c1 c2\n" : "intersec2 __P " + s[0] + " c1 c2\n";
                    g += "drawcircle c1 \ndrawcircle c2 \n";
                } else
                    throw runtime_error(fn + " not supported");
                add(s[0], A[0]);
                if (s[0].rfind("AUXP", 0) == 0 && g.on) {   // an auxiliary point
                    AuxLine L;
                    bool line = true;
                    if (fn == FUN_RAND_ON_SEG_BIS)
                        L = {"med", s[1], s[2], "", {(A[1].x + A[2].x) / 2, (A[1].y + A[2].y) / 2}};
                    else if (fn == FUN_RAND_ON_PERP_FROM)
                        L = {"perp", s[1], s[2], s[3], A[1]};
                    else if (fn == FUN_RAND_ON_PARALLEL)
                        L = {"parallel", s[1], s[2], s[3], A[1]};
                    else if (fn == FUN_RAND_ON_ANG_BIS)
                        L = {"bis", s[1], s[2], s[3], A[2]};
                    else
                        line = false;
                    if (line) auxLine[s[0]] = L;
                    pending[s[0]] = g.s.substr(from);
                    g.s.resize(from);   // written when used
                }
            } else {
                for (size_t i = 0; i < f.a.size() && i < 10; i++) {
                    s[i] = f.a[i]->text();
                    A[i] = P(s[i]);
                }
                if (f.p == INTER_C_C)
                    for (int i = 1; i < 10; i++)
                        if (!s[i].empty()) flush(s[i]);
                if (f.p == INTER_L_L) {
                    linesIntersection(A[1], A[2], A[3], A[4], A[0]);
                    string d1, d2, l1 = lineCmd("_m1", s[1], s[2], d1), l2 = lineCmd("_m2", s[3], s[4], d2);
                    g += "% ----- Point " + s[0] + " : " + f.text() + "\n";
                    g += l1 + l2 + "intersec " + s[0] + " _m1 _m2 \n" + d1 + d2;
                    add(s[0], A[0]);
                } else if ((g += "% ----- Point " + s[0] + " : " + f.text() + "\n", false)) {
                } else if (f.p == INTER_C_L) {   // two points: s[0] and the second intersection s[1]
                    Ln l;
                    lineOf(A[4], A[5], l);
                    Cr c = {A[2].x, A[2].y, distance(A[2], A[3])};
                    bool swp = context->coin();
                    if (swp)
                        lineCircleIntersection(l, c, A[0], A[1]);
                    else
                        lineCircleIntersection(l, c, A[1], A[0]);
                    string dl, lc = lineCmd("l", s[4], s[5], dl);
                    // a point K of the line on the circle: the other intersection is K + 2(F - K), F the foot of the
                    // centre on the line (GCLC's algebraic provers fail on intersec2 through a known point); s[1] is K
                    int k = -1;
                    for (int i : {4, 5})
                        if (pts.count(s[i]) && fabs(distance(A[2], A[i]) - c.r) < 1e-6 * max(1.0, c.r)) k = i;
                    if (k > 0 && !isEqual(A[0], A[k]) && !isEqual(A[1], A[k]))
                        k = -1;   // K must be one of the intersections
                    // an angle bisector bis l a b c through the vertex K = b: the line through b and the point where it
                    // meets ac (the synthetic prover has no foot on a bisector, and the order of intersec2 on a
                    // bisector is not the planner's); the foot is taken on that line
                    string ln = "l";
                    if (k > 0 && lc.rfind("bis ", 0) == 0) {
                        istringstream bs(lc);
                        string cmd, nm, ba, bb, bc;
                        bs >> cmd >> nm >> ba >> bb >> bc;
                        if (bb == s[k]) {
                            string e = fresh("__l"), x = fresh("__X");
                            ln = fresh("__l");
                            lc += "line " + e + " " + ba + " " + bc + "\nintersec " + x + " l " + e + "\nline " + ln +
                                  " " + bb + " " + x + "\n";
                        } else
                            k = -1;
                    } else if (lc.rfind("bis ", 0) == 0)
                        k = -1;
                    if (k > 0) {   // X = K + 2 (F - K), F the foot of the centre on the line
                        Pt F;
                        footOf(A[2], A[4], A[5], F);
                        A[1] = A[k];
                        A[0] = along(A[k], F, 2);
                    }
                    // the second point is written only if a later step uses it
                    bool second = statement.count(s[1]) || usedLater(plan, &f - plan.data(), s[1]);
                    auto both = [&](bool written) {   // the two points computed, the second written or not
                        add(s[0], A[0]);
                        pts[s[1]] = A[1];
                        if (written)
                            g += "% value2: " + d2s(A[1].x, 2) + "," + d2s(A[1].y, 2) + "\n\n";
                        else
                            unwritten.insert(s[1]);
                    };
                    if (k > 0 && !second) {
                        string
                            Q;   // the centre defined as the midpoint of K and Q: X is the foot of Q on the line (Thales)
                        vector<string> mid = definedAs(plan, s[2], FUN_MIDPOINT);
                        if (mid.size() == 2 && (mid[0] == s[k] || mid[1] == s[k])) Q = mid[0] == s[k] ? mid[1] : mid[0];
                        if (Q == s[0] || Q == s[1] || unwritten.count(Q)) Q.clear();
                        if (s[4] == s[2] || s[5] == s[2]) {   // the line through the centre O: X = K + 2(O - K)
                            flush(s[2]);
                            flush(s[3]);
                            g += "color 220 220 220\n" + lc + "towards " + s[0] + " " + s[k] + " " + s[2] + " 2\n" + dl;
                            g += "drawcircle " + s[2] + " " + s[3] + "\n";   // only drawn
                            both(false);
                            continue;
                        }
                        if (!Q.empty()) {   // the centre (only drawn, if not used later) is not needed
                            flush(Q);
                            notDrawn(s[2], "; " + s[0] + " is the foot of " + Q + " on the line");
                            g += "color 220 220 220\n" + lc + "foot " + s[0] + " " + Q + " " + ln + "\n" + dl +
                                 "drawsegment " + Q + " " + s[0] + "\n";
                            both(false);
                            continue;
                        }
                    }
                    flush(s[2]);
                    flush(s[3]);
                    if (k > 0) {
                        string fF = fresh("__F");
                        g += "color 220 220 220\n" + lc + "foot " + fF + " " + s[2] + " " + ln + "\ntowards " + s[0] +
                             " " + s[k] + " " + fF + " 2\n";
                        if (second) g += "towards " + s[1] + " " + s[k] + " " + fF + " 0\n";
                        g += dl + "drawcircle " + s[2] + " " + s[3] + "\n";   // only drawn
                        both(second);
                        continue;
                    }
                    // the centre O on the line and the radius |UV| for earlier points U, V, the line parallel to UV: the
                    // intersections are O + (V - U) and O - (V - U), so translations (sratio U V O X = 1, or V U O X)
                    // and no intersec2 (e.g. the line through D parallel to BC and the circle with centre D through
                    // the translation of D by BC); with the centre off the line only X = O + (V - U) is known (the
                    // other intersection is not a translation), so only if the second point is not used
                    // (by the plan: the radius point is the translation of the centre by UV, the line goes through the
                    // centre and its other point is on the parallel to UV through it)
                    bool centreOn = s[4] == s[2] || s[5] == s[2];
                    vector<string> tr = definedAs(plan, s[3], FUN_TRANSLATE);
                    vector<string> par = definedAs(plan, s[4] == s[2] ? s[5] : s[4], FUN_RAND_ON_PARALLEL);
                    bool byPlan = tr.size() == 3 && tr[2] == s[2] && par.size() == 3 && par[0] == s[2] &&
                                  set<string>{par[1], par[2]} == set<string>{tr[0], tr[1]};
                    const string tu = byPlan ? tr[0] : "", tv = byPlan ? tr[1] : "";
                    bool usable = byPlan && tu != tv && pts.count(tu) && pts.count(tv);
                    for (const string& U : {tu, tv})
                        if (usable && (unwritten.count(U) || pending.count(U) || U == s[0] || U == s[1] || U == s[2] ||
                                       U == s[3]))
                            usable = false;
                    Pt X;
                    if (usable) {
                        X = {A[2].x + P(tv).x - P(tu).x, A[2].y + P(tv).y - P(tu).y};
                        usable = centreOn ? isEqual(X, A[0]) || isEqual(X, A[1]) : !second && isEqual(X, A[0]);
                    }
                    if (usable) {
                        flush(tu);
                        flush(tv);
                        g += "color 220 220 220\n" + lc;
                        for (int i : {0, 1})
                            if (i == 0 || second)
                                g += "translate " + s[i] + " " + (isEqual(X, A[i]) ? tu + " " + tv : tv + " " + tu) +
                                     " " + s[2] + "\n";
                        g += dl + "drawcircle " + s[2] + " " + s[3] + "\n";
                        both(second);
                        continue;
                    }
                    g += "color 220 220 220\n" + lc + "circle c " + s[2] + " " + s[3] + "\n";
                    g +=
                        swp ? "intersec2 " + s[0] + " " + s[1] + " l c\n" : "intersec2 " + s[1] + " " + s[0] + " l c\n";
                    g += dl + "drawcircle c \n";
                    both(true);
                } else if (f.p == INTER_C_C) {
                    Cr c1 = {A[2].x, A[2].y, distance(A[2], A[3])}, c2 = {A[4].x, A[4].y, distance(A[4], A[5])};
                    bool swp = context->coin();
                    if (swp)
                        circleCircleIntersection(c1, c2, A[1], A[0]);
                    else
                        circleCircleIntersection(c1, c2, A[0], A[1]);
                    g +=
                        "color 220 220 220\ncircle c1 " + s[4] + " " + s[5] + "\ncircle c2 " + s[2] + " " + s[3] + "\n";
                    g += swp ? "intersec2 " + s[1] + " " + s[0] + " c1 c2\n"
                             : "intersec2 " + s[0] + " " + s[1] + " c1 c2\n";
                    g += "drawcircle c1 \ndrawcircle c2 \n";
                    add(s[0], A[0]);
                    pts[s[1]] = A[1];
                    g += "% value2: " + d2s(A[1].x, 2) + "," + d2s(A[1].y, 2) + "\n\n";
                } else
                    throw runtime_error(f.p + " not supported");
            }
        }
        g.s = uniqueObjectNames(g.s);
    }
    // a line or circle defined again under a name used before (l, _m1, c, ...), or a helper point or number (a name
    // that starts with _) defined again, gets a new name (name_2, name_3, ...), and the commands after it use the
    // new name: GCLC's provers do not handle a name defined twice
    static string uniqueObjectNames(const string& text) {
        static const set<string> lines = {"line", "perp", "parallel", "med", "bis", "circle"};
        static const set<string> defining = {"line",      "perp",    "parallel",    "med",       "bis",
                                             "circle",    "point",   "towards",     "translate", "foot",
                                             "rotate",    "sim",     "symmetrical", "midpoint",  "intersec",
                                             "intersec2", "angle_o", "angle",       "expression"};
        map<string, int> defined;
        map<string, string> current;
        istringstream in(text);
        string line, out;
        while (getline(in, line)) {
            if (line.empty() || line[0] == '%') {
                out += line + "\n";
                continue;
            }
            istringstream ws(line);
            vector<string> w;
            for (string x; ws >> x;) w.push_back(x);
            size_t defs = w.size() > 1 && defining.count(w[0]) ? (w[0] == "intersec2" ? 2 : 1) : 0;
            for (size_t i = defs ? 1 + defs : 0; i < w.size(); i++)
                if (current.count(w[i])) w[i] = current[w[i]];
            for (size_t i = 1; i <= defs && i < w.size(); i++) {
                if (!lines.count(w[0]) && w[i][0] != '_') continue;   // a point of the statement: never defined twice
                int k = ++defined[w[i]];
                string name = k == 1 ? w[i] : w[i] + "_" + to_string(k);
                current[w[i]] = name;
                w[i] = name;
            }
            string r;
            for (size_t i = 0; i < w.size(); i++) r += (i ? " " : "") + w[i];
            out += r + "\n";
        }
        return out;
    }

    void verify(const map<string, PlanFact>& ndgs) {
        for (auto& [key, f] : ndgs) {
            string s[10];
            Pt A[10];
            for (size_t i = 0; i < f.a.size() && i < 10; i++) {
                s[i] = f.a[i]->text();
                A[i] = P(s[i]);
            }
            const string& p = f.p;
            if (p == TRIANGLE || isNotColl(p)) {
                if (isCol(A[0], A[1], A[2])) throw runtime_error("~col not met");
                if (area(A[0], A[1], A[2]) < 100) throw runtime_error("~col/area not nice");
            } else if (isNotEq(p)) {
                if (isEqual(A[0], A[1])) throw runtime_error("~eq not met");
                if (distance(A[0], A[1]) < 3) throw runtime_error("~eq not nice");
            } else if (p == BETWEEN || p == BETWEEN_STRICT) {
                if (!isBetween(A[0], A[1], A[2])) throw runtime_error("between not met");
            } else if (p == BETWEEN4 || p == BETWEEN_STRICT4) {
                if (!isBetween(A[0], A[1], A[2]) || !isBetween(A[0], A[1], A[3]) || !isBetween(A[1], A[2], A[3]))
                    throw runtime_error("between not met");
            } else if (p == ON_OPP_SIDES) {
                if (!onOppositeSides(A[0], A[1], A[2], A[3])) throw runtime_error("opp-sides not met");
            } else if (p == ON_SAME_SIDE) {
                if (onOppositeSides(A[0], A[1], A[2], A[3])) throw runtime_error("same side not met");
            } else if (p == ON_SAME_POINT_SIDE) {
                if (isBetween(A[1], A[0], A[2])) throw runtime_error("same point side not met");
            } else if (p == FULL_ANGLE_EQ) {
                double ux = A[1].x - A[0].x, uy = A[1].y - A[0].y, vx = A[3].x - A[2].x, vy = A[3].y - A[2].y;
                double px = A[5].x - A[4].x, py = A[5].y - A[4].y, qx = A[7].x - A[6].x, qy = A[7].y - A[6].y;
                double lhs = (ux * vy - uy * vx) * (px * qx + py * qy), rhs = (ux * vx + uy * vy) * (px * qy - py * qx);
                double scale =
                    sqrt((ux * ux + uy * uy) * (vx * vx + vy * vy) * (px * px + py * py) * (qx * qx + qy * qy));
                if (fabs(lhs - rhs) > 1e-6 * scale) throw runtime_error("full angle equality not met");
            } else if (p == RATIO_VAL) {
                double cd = distance(A[2], A[3]), k = ratioConstant(s[4]);
                if (cd < 1e-12 || fabs(distance(A[0], A[1]) / cd - k) > 1e-6 * k)
                    throw runtime_error("ratio value not met");
            } else if (p == FULL_ANGLE_VAL) {
                double d = fabs(fullAngleDegrees(A[0], A[1], A[2], A[3]) - fmod(angleConstant(s[4]), 180.0));
                if (min(d, 180 - d) > 1e-6) throw runtime_error("full angle value not met");
            } else if (p == SAME_BETWEENNESS) {
                double d1 = (A[0].x - A[1].x) * (A[2].x - A[1].x) + (A[0].y - A[1].y) * (A[2].y - A[1].y);
                double d2 = (A[3].x - A[4].x) * (A[5].x - A[4].x) + (A[3].y - A[4].y) * (A[5].y - A[4].y);
                if (!(d1 * d2 > 0)) throw runtime_error("sameBetweenness not met");
            } else if (p == SAME_ORIENTATION) {
                double s1 = (A[1].x - A[0].x) * (A[2].y - A[0].y) - (A[1].y - A[0].y) * (A[2].x - A[0].x);
                double s2 = (A[4].x - A[3].x) * (A[5].y - A[3].y) - (A[4].y - A[3].y) * (A[5].x - A[3].x);
                if (!(s1 * s2 > 0)) throw runtime_error("sameOrientation not met");
            } else if (p == SAME_ANGLE_TYPE) {
                double d1 = (A[1].x - A[0].x) * (A[2].x - A[0].x) + (A[1].y - A[0].y) * (A[2].y - A[0].y);
                double d2 = (A[4].x - A[3].x) * (A[5].x - A[3].x) + (A[4].y - A[3].y) * (A[5].y - A[3].y);
                if (!(d1 * d2 > 0)) throw runtime_error("sameAngleType not met");
            } else if (p == OBTUSE) {
                // the angle A0A1A2 (vertex A1) is obtuse: a negative dot product (not nearly a right angle)
                double d = (A[0].x - A[1].x) * (A[2].x - A[1].x) + (A[0].y - A[1].y) * (A[2].y - A[1].y);
                if (!(d < -1e-3 * distance(A[0], A[1]) * distance(A[2], A[1]))) throw runtime_error("obtuse not met");
            } else if (p == CONG_ANGLES) {
                if (fabs(cosine(A[0], A[1], A[2]) - cosine(A[3], A[4], A[5])) >= EPS)
                    throw runtime_error("congruent angles not met");
            } else if (p == NEG_COLL4) {
                if (isCol(A[0], A[1], A[2]) && isCol(A[0], A[1], A[3]) && isCol(A[0], A[2], A[3]))
                    throw runtime_error("not_collinear4 not met");
            } else if (isNotPerp(p) || p == NEG_PARALLEL) {
                double ux = A[1].x - A[0].x, uy = A[1].y - A[0].y, vx = A[3].x - A[2].x, vy = A[3].y - A[2].y,
                       n = distance(A[0], A[1]) * distance(A[2], A[3]);
                if (n < 1e-12) throw runtime_error(p + " on a degenerate segment");
                if (p == NEG_PARALLEL && fabs(ux * vy - uy * vx) / n < 1e-3)
                    throw runtime_error("not_parallel not met (or not nice)");
                if (isNotPerp(p) && fabs(ux * vx + uy * vy) / n < 1e-3)
                    throw runtime_error("not_perpendicular not met (or not nice)");
            } else
                throw runtime_error(p + " not supported");
        }
    }

    // a checked premise in the coordinates (relative tolerance 1e-6)
    bool holds(const PlanFact& f) {
        vector<Pt> A;
        for (auto& t : f.a) A.push_back(P(t->text()));
        auto need = [&](size_t n) {
            if (A.size() < n) throw runtime_error("check " + f.text() + ": arity");
        };
        auto eqd = [](double a, double b) { return fabs(a - b) <= 1e-6 * max(1.0, max(fabs(a), fabs(b))); };
        auto cross = [](const Pt& a, const Pt& b, const Pt& c, const Pt& d) {
            double ux = b.x - a.x, uy = b.y - a.y, vx = d.x - c.x, vy = d.y - c.y, n = hypot(ux, uy) * hypot(vx, vy);
            return n < 1e-12 ? 0.0 : (ux * vy - uy * vx) / n;
        };
        auto dot = [](const Pt& a, const Pt& b, const Pt& c, const Pt& d) {
            double ux = b.x - a.x, uy = b.y - a.y, vx = d.x - c.x, vy = d.y - c.y, n = hypot(ux, uy) * hypot(vx, vy);
            return n < 1e-12 ? 0.0 : (ux * vx + uy * vy) / n;
        };
        const string& p = f.p;
        if (p == COLLINEAR || p == ON_LINE) {
            need(3);
            return fabs(cross(A[0], A[1], A[0], A[2])) <= 1e-6 || isEqual(A[0], A[1]) || isEqual(A[0], A[2]);
        }
        if (p == ON_CIRCLE) {
            need(3);
            return eqd(distance(A[1], A[0]), distance(A[1], A[2]));
        }
        if (p == CONG) {
            need(4);
            return eqd(distance(A[0], A[1]), distance(A[2], A[3]));
        }
        if (p == PERP) {
            need(4);
            return fabs(dot(A[0], A[1], A[2], A[3])) <= 1e-6;
        }
        if (p == PARALLEL) {
            need(4);
            return fabs(cross(A[0], A[1], A[2], A[3])) <= 1e-6;
        }
        if (p == MIDPOINT) {
            need(3);
            return eqd(A[0].x, (A[1].x + A[2].x) / 2) && eqd(A[0].y, (A[1].y + A[2].y) / 2);
        }
        if (p == FOOT) {
            need(4);
            return fabs(cross(A[0], A[2], A[0], A[3])) <= 1e-6 && fabs(dot(A[0], A[1], A[2], A[3])) <= 1e-6;
        }
        if (p == CIRCUMCENTER) {
            need(4);
            return eqd(distance(A[0], A[1]), distance(A[0], A[2])) && eqd(distance(A[0], A[1]), distance(A[0], A[3]));
        }
        if (p == CONCYCLIC) {
            need(4);   // the circle through the first three contains the fourth (or they are collinear)
            double ax = A[0].x - A[3].x, ay = A[0].y - A[3].y, bx = A[1].x - A[3].x, by = A[1].y - A[3].y,
                   cx = A[2].x - A[3].x, cy = A[2].y - A[3].y;
            double d = (ax * ax + ay * ay) * (bx * cy - cx * by) - (bx * bx + by * by) * (ax * cy - cx * ay) +
                       (cx * cx + cy * cy) * (ax * by - bx * ay);
            double s = (ax * ax + ay * ay + 1) * (bx * bx + by * by + 1) * sqrt(cx * cx + cy * cy + 1);
            return fabs(d) <= 1e-6 * s;
        }
        if (p == ISOSCELES) {
            need(3);
            return eqd(distance(A[0], A[1]), distance(A[1], A[2]));
        }
        if (p == RIGHT_ANGLE) {
            need(3);
            return fabs(dot(A[1], A[0], A[1], A[2])) <= 1e-6;
        }
        if (p == BETWEEN) {
            need(3);
            return isBetween(A[0], A[1], A[2]);
        }
        throw runtime_error("cannot check " + f.text());
    }
    vector<int> checkHeld, checkTried;   // per checked premise of the last plan: attempts it held / was tested
    bool instantiate(const vector<PlanFact>& plan, const map<string, PlanFact>& ndgs, const vector<PlanFact>& prem,
                     int& attempts, const vector<PlanFact>& checks = {}) {
        checkHeld.assign(checks.size(), 0);
        checkTried.assign(checks.size(), 0);
        int built = 0;   // attempts whose construction succeeded
        for (attempts = 1; attempts <= 2000; attempts++) {
            context->checkTime();
            if (context->secondPass && attempts == 101 && built == 0) {
                if (context->verbose()) cerr << "fig:   degenerate plan (no construction in 100 attempts)" << endl;
                return false;
            }
            try {
                mt19937 st = context->rng;
                g.on = false;
                once(plan);
                built++;
                bool out = false;
                for (auto& [n, p] : pts)
                    if (p.x < 0 || p.y < 0 || p.x > 100 || p.y > 100) out = true;
                if (out) continue;
                verify(ndgs);
                if (!checks.empty()) {
                    bool all = true;
                    for (size_t k = 0; k < checks.size(); k++) {
                        checkTried[k]++;
                        if (holds(checks[k]))
                            checkHeld[k]++;
                        else
                            all = false;
                    }
                    if (!all) {   // a premise that never holds in 100 tests is a real restriction for this plan: give up the plan
                        for (size_t k = 0; k < checks.size(); k++)
                            if (checkTried[k] >= 100 && checkHeld[k] == 0) return false;
                        throw runtime_error("a checked premise does not hold");
                    }
                }
                verifyDrawing(prem);
                context->rng = st;
                g.on = true;
                once(plan);
                return true;
            } catch (const runtime_error& e) {
                if (context->verbose() && attempts == 1) cerr << "fig:   attempt 1: " << e.what() << endl;
            }
        }
        return false;
    }

    void verifyDrawing(const vector<PlanFact>& prem) {
        Text keep = g;
        g.on = true;
        g.s.clear();
        drawPremises(prem);
        string d = g.s;
        g = keep;
        istringstream in(d);
        string line;
        while (getline(in, line)) {
            istringstream w(line);
            string c, a, b;
            w >> c >> a >> b;
            if (c == "drawline" && pts.count(a) && pts.count(b) && isEqual(pts[a], pts[b]))
                throw runtime_error("line " + a + b + " of a premise not determined");
        }
    }
    void drawPremises(const vector<PlanFact>& prem) {
        g += "color 0 0 0 \n";
        for (auto& f : prem) {
            vector<string> A(max<size_t>(f.a.size(), 6));
            for (size_t i = 0; i < f.a.size(); i++) A[i] = f.a[i]->text();
            const string& p = f.p;
            auto seg = [&](int i, int j) { g += "drawsegment " + A[i] + " " + A[j] + "\n"; };
            auto lin = [&](int i, int j) { g += "drawline " + A[i] + " " + A[j] + "\n"; };
            if (p == TRIANGLE || p == ISOSCELES) {
                g += "linethickness -3\n";
                seg(0, 1);
                seg(1, 2);
                seg(2, 0);
                g += "normal\n";
            } else if (p == QUADRILATERAL || p == PARALLELOGRAM || p == RECTANGLE || p == SQUARE) {
                g += "linethickness -3\n";
                seg(0, 1);
                seg(1, 2);
                seg(2, 3);
                seg(3, 0);
                g += "normal\n";
            } else if (p == COLLINEAR)
                lin(0, 1);
            else if (p == MIDPOINT)
                seg(1, 2);
            else if (p == BETWEEN || p == BETWEEN_STRICT)
                seg(0, 2);
            else if (p == BETWEEN4 || p == BETWEEN_STRICT4 || p == BETWEEN_4)
                lin(0, 3);
            else if (p == PERP || p == CONG || p == FOOT) {
                seg(0, 1);
                seg(2, 3);
            } else if (p == RIGHT_ANGLE) {
                seg(0, 1);
                seg(1, 2);
            } else if (p == PERP_AT) {
                seg(1, 2);
                seg(3, 4);
            } else if (p == PARALLEL) {
                lin(0, 1);
                lin(2, 3);
            } else if (p == CONG_ANGLES) {
                seg(0, 1);
                seg(1, 2);
                seg(3, 4);
                seg(4, 5);
            } else if (p == CIRCUMCENTER)
                g += "drawcircle " + A[0] + " " + A[1] + "\n";
            else if (p == INCENTER)
                g += "line __p " + A[1] + " " + A[2] + "\nfoot __P " + A[0] + " __p \ndrawcircle " + A[0] + " __P\n";
            else if (p == BARYCENTER) {
                seg(0, 1);
                seg(0, 2);
                seg(0, 3);
            } else if (p == ORTHOCENTER) {
                lin(0, 1);
                lin(0, 2);
                lin(0, 3);
            } else if (p == SYMMETRIC || p == N_POINT)
                seg(0, 1);
            else if (p == ANGLE_BISECTOR_FOOT)
                seg(0, 2);
            else if (p == FULL_ANGLE_EQ && f.a.size() == 8) {
                seg(0, 1);
                seg(2, 3);
                seg(4, 5);
                seg(6, 7);
            }
        }
        g += "normal\n";
    }

private:
    static string footOnLine(const string& X, const string& m, const Pt& P, const Pt& U, const Pt& V, const string& q);
};

// ---------------------------------------------------------------------------------------

// the GCLC text of a point X on the line named m, perpendicular to the direction UV, at the coordinates P: the foot of a
// hidden free point __Q (P moved along UV); GCLC's provers have no other random point on a line given as a line
string Diagram::footOnLine(const string& X, const string& m, const Pt& P, const Pt& U, const Pt& V, const string& q) {
    double d = distance(U, V), k = 10 / (d > 0 ? d : 1);
    return "point " + q + " " + d2s(P.x + k * (V.x - U.x), 5) + " " + d2s(P.y + k * (V.y - U.y), 5) + "\nfoot " + X +
           " " + q + " " + m + "\n";
}

// ---------------------------------------------------------------------------------------------------------------
// The statement in words

// ---------------------------------------------------------------------------------------

string PlanFact::termWords(const string& t) {
    smatch m;
    if (regex_match(t, m, regex(R"(fullAngle\(\s*(\w+)\s*,\s*(\w+)\s*,\s*(\w+)\s*,\s*(\w+)\s*\))")))
        return "\\angle[" + m[1].str() + m[2].str() + "," + m[3].str() + m[4].str() + "]";
    if (regex_match(t, m, regex(R"(deg_(\d+))"))) return m[1].str() + "^\\circ";
    if (regex_match(
            t, m, regex(R"(ratio\(\s*length\(\s*(\w+)\s*,\s*(\w+)\s*\)\s*,\s*length\(\s*(\w+)\s*,\s*(\w+)\s*\)\s*\))")))
        return "\\frac{" + m[1].str() + m[2].str() + "}{" + m[3].str() + m[4].str() + "}";
    if (regex_match(t, m, regex(R"(r_(\d+)_(\d+))"))) return "\\frac{" + m[1].str() + "}{" + m[2].str() + "}";
    return "\\mathit{" + regex_replace(t, regex("_"), "\\_") + "}";
}

// ---------------------------------------------------------------------------------------

string PlanFact::words() const {
    vector<string> x;
    for (auto& t : a) x.push_back(t->text());
    auto m = [](const string& s) { return "$" + s + "$"; };
    size_t n = x.size();
    if (p == COLLINEAR && n == 3) return m(x[0]) + ", " + m(x[1]) + ", " + m(x[2]) + " are collinear";
    if (isNotColl(p) && n == 3) return m(x[0]) + ", " + m(x[1]) + ", " + m(x[2]) + " are not collinear";
    if (p == NEG_COLL4 && n == 4)
        return m(x[0]) + ", " + m(x[1]) + ", " + m(x[2]) + ", " + m(x[3]) + " are not all collinear";
    if (isNotEq(p) && n == 2) return m(x[0] + " \\neq " + x[1]);
    if (p == CONG && n == 4) return m(x[0] + x[1] + " = " + x[2] + x[3]);
    if (p == PERP && n == 4) return m(x[0] + x[1] + " \\perp " + x[2] + x[3]);
    if (p == PARALLEL && n == 4) return m(x[0] + x[1] + " \\parallel " + x[2] + x[3]);
    if (p == NEG_PARALLEL && n == 4) return m(x[0] + x[1] + " \\nparallel " + x[2] + x[3]);
    if (p == NEG_PERP && n == 4) return m(x[0] + x[1]) + " is not perpendicular to " + m(x[2] + x[3]);
    if (p == MIDPOINT && n == 3) return m(x[0]) + " is the midpoint of " + m(x[1] + x[2]);
    if (p == FOOT && n == 4)
        return m(x[0]) + " is the foot of the perpendicular from " + m(x[1]) + " to " + m(x[2] + x[3]);
    if (p == CIRCUMCENTER && n == 4) return m(x[0]) + " is the circumcenter of " + m(x[1] + x[2] + x[3]);
    if (p == CONCYCLIC && n == 4)
        return m(x[0]) + " lies on the circle through " + m(x[1]) + ", " + m(x[2]) + ", " + m(x[3]);
    if (p == SAME_ORIENTATION && n == 6)
        return m(x[0] + x[1] + x[2]) + " and " + m(x[3] + x[4] + x[5]) + " have the same orientation";
    if (p == SAME_ANGLE_TYPE && n == 6)
        return "the angles " + m(x[1] + x[0] + x[2]) + " and " + m(x[4] + x[3] + x[5]) +
               " are both acute, both right or both obtuse";
    if (p == OBTUSE && n == 3) return "the angle " + m(x[0] + x[1] + x[2]) + " is obtuse";
    if (p == SAME_BETWEENNESS && n == 6)
        return m(x[1]) + " lies between " + m(x[0]) + " and " + m(x[2]) + " exactly when " + m(x[4]) +
               " lies between " + m(x[3]) + " and " + m(x[5]);
    if (p == BETWEEN && n == 3) return m(x[1]) + " lies strictly between " + m(x[0]) + " and " + m(x[2]);
    if (p == BETWEEN_NON_STRICT && n == 3) return m(x[1]) + " lies between " + m(x[0]) + " and " + m(x[2]);
    if (p == BETWEEN_4 && n == 4)
        return m(x[0]) + ", " + m(x[1]) + ", " + m(x[2]) + ", " + m(x[3]) + " lie on a line in this order";
    if (p == CONGRUENT_TRIANGLES && n == 6)
        return "triangles " + m(x[0] + x[1] + x[2]) + " and " + m(x[3] + x[4] + x[5]) + " are congruent";
    if (p == ISOSCELES && n == 3) return m(x[0] + x[1] + " = " + x[1] + x[2]);
    if (p == TRIANGLE && n == 3) return m(x[0] + x[1] + x[2]) + " is a triangle";
    if (p == PARALLELOGRAM && n == 4) return m(x[0] + x[1] + x[2] + x[3]) + " is a parallelogram";
    if (p == RECTANGLE && n == 4) return m(x[0] + x[1] + x[2] + x[3]) + " is a rectangle";
    if (p == SQUARE && n == 4) return m(x[0] + x[1] + x[2] + x[3]) + " is a square";
    if (p == ON_OPP_SIDES && n == 4) return m(x[2]) + " and " + m(x[3]) + " lie on opposite sides of " + m(x[0] + x[1]);
    if (p == ON_SAME_SIDE && n == 4) return m(x[2]) + " and " + m(x[3]) + " lie on the same side of " + m(x[0] + x[1]);
    if (p == "=" && n == 2) return m(termWords(x[0]) + " = " + termWords(x[1]));
    return "\\texttt{" + regex_replace(text(), regex("_"), "\\_") + "}";
}

// ---------------------------------------------------------------------------------------------------------------
// The figure of a conjecture

// ---------------------------------------------------------------------------------------

// one run of the figure step: the construction plans of the sets of free points, the diagram of the first plan whose
// coordinates satisfy all the conditions, and the files
class FigureRun {
public:
    explicit FigureRun(const FigureOptions& options) : context(options) { diagram.context = &context; }
    // returns "" on success, else the reason; writes the files into dir
    string make(const string& conjName, const vector<string>& vars, const vector<FormP>& premF, const FormP& goalF,
                const FigRules& rules, const string& dir, const string& base);

private:
    FigureContext context;
    vector<string> vars;
    vector<PlanFact> prem, goal;
    ConstructionPlan plan;   // the plan of the diagram
    Diagram diagram;
    int tried = 0, plans = 0, attempts = 0;   // sets of free points tried, plans found, attempts of the diagram
    map<string, string> auxName;   // the auxiliary points AUXP<n> -> P1, P2, ...
    set<string> auxNew;   // the names P1, P2, ...

    string readConjecture(const vector<FormP>& premF, const FormP& goalF);
    vector<string> freePointSets() const;
    static void choose(int n, int idx, int left, string& cur, vector<string>& res);
    ConstructionPlan newPlan(const string& freePoints, int order);
    string findDiagram();
    void nameAuxiliaryPoints();
    string renameAux(const string& s) const;
    void writeConstructionPlan(const string& file) const;
    void writeStatement(const string& file) const;
    static bool isNDGWords(const string& p);   // a non-degeneracy condition (listed apart in the statement)
    void writeExistsProcedure(const string& file, const string& conjName) const;
};

// ---------------------------------------------------------------------------------------

bool FigureRun::isNDGWords(const string& p) {
    return isNotEq(p) || isNotColl(p) || p == NEG_COLL4 || p == NEG_PARALLEL || p == NEG_PERP;
}

// ---------------------------------------------------------------------------------------

string FigureRun::make(const string& conjName, const vector<string>& vars0, const vector<FormP>& premF,
                       const FormP& goalF, const FigRules& rules, const string& dir, const string& base) {
    vars = vars0;
    string err = context.rules.read(rules, context.verbose());
    if (err.empty()) err = readConjecture(premF, goalF);
    if (err.empty()) err = findDiagram();
    if (!err.empty()) return err;
    diagram.drawPremises(prem);
    nameAuxiliaryPoints();
    diagram.g.s = renameAux(diagram.g.s);
    string pre = dir + "/" + base;
    {
        ofstream o(pre + "_premises.gcl");
        if (!o) return "cannot write " + pre + "_premises.gcl";
        o << diagram.g.s << "\n";
    }
    writeConstructionPlan(pre + "_construction_plan.txt");
    writeStatement(pre + "_statement.tex");
    writeExistsProcedure(dir + "/" + conjName + "_exists.gcl", conjName);
    string fp;
    for (auto& f : plan.output)
        if (f.p == "=" && f.a[1]->name == FREEPOINT) fp += " " + f.a[0]->text();
    fprintf(
        stderr,
        "figure: free points%s, %zu construction steps, %d sets of free points tried, attempt %d, %.2f s; files %s_*\n",
        fp.c_str(), plan.output.size(), tried, attempts, context.elapsed(), pre.c_str());
    if (!plan.checks.empty()) {
        string r;
        for (auto& c : plan.checks) r += " " + c.text();
        fprintf(stderr, "figure: overconstrained statement; redundant premises (hold numerically):%s\n", r.c_str());
    }
    return "";
}

// ---------------------------------------------------------------------------------------

// the premises and the goal as facts of the plan
string FigureRun::readConjecture(const vector<FormP>& premF, const FormP& goalF) {
    for (auto& f : premF) {
        PlanFact d;
        if (!PlanFact::fromFormula(f, d)) return "unsupported premise";
        if (d.p != "$true") prem.push_back(d);
    }
    vector<FormP> gs;
    FormP g = goalF;
    if (g->kind == "or") g = g->sub[0];
    g->conjuncts(gs);
    for (auto& f : gs) {
        PlanFact d;
        if (PlanFact::fromFormula(f, d) && d.p != "$true") goal.push_back(d);
    }
    return "";
}

// ---------------------------------------------------------------------------------------

// the strings of n characters 0/1 with k ones (as in the toolkit: built from the end, then reversed)
void FigureRun::choose(int n, int idx, int left, string& cur, vector<string>& res) {
    if (idx == n) {
        if (left == 0) {
            string s = cur;
            reverse(s.begin(), s.end());
            res.push_back(s);
        }
        return;
    }
    if (n - idx < left) return;
    cur[idx] = '0';
    choose(n, idx + 1, left, cur, res);
    if (left > 0) {
        cur[idx] = '1';
        choose(n, idx + 1, left - 1, cur, res);
    }
}

// ---------------------------------------------------------------------------------------

// the sets of free points ('0': free): most free points first, a triangle given by not_collinear first of all
vector<string> FigureRun::freePointSets() const {
    size_t n = vars.size();
    vector<string> variations;
    for (size_t k = 0; k <= n; k++) {
        string cur(n, '0');
        choose((int)n, 0, (int)k, cur, variations);
    }
    for (auto& f : prem) {
        if (!isNotColl(f.p) || f.a.size() != 3) continue;
        string pref(n, '1');
        for (size_t j = 0; j < n; j++)
            for (auto& t : f.a)
                if (t->text() == vars[j]) pref[j] = '0';
        auto it = find(variations.begin(), variations.end(), pref);
        if (it != variations.end()) {
            variations.erase(it);
            variations.insert(variations.begin(), pref);
        }
        break;
    }
    return variations;
}

// ---------------------------------------------------------------------------------------

// a plan with the given free points; order > 0: the premises in a shuffled order
ConstructionPlan FigureRun::newPlan(const string& freePoints, int order) {
    ConstructionPlan p;
    p.context = &context;
    p.vars = vars;
    p.prem = prem;
    p.input = prem;
    if (order > 0) {
        mt19937 shuffler((unsigned)(tried * 7919 + order));
        shuffle(p.input.begin(), p.input.end(), shuffler);
    }
    size_t n = vars.size();
    for (size_t j = 0; j < n; j++)
        if (freePoints[j] == '0') {
            p.fixed.insert(vars[j]);
            PlanFact o;
            o.p = "=";
            auto t = make_shared<Term>();
            t->name = string(FREEPOINT);
            t->args = {Term::constant("null"), Term::constant("null")};
            o.a = {Term::constant(vars[j]), t};
            p.output.push_back(o);
        }
    if (context.verbose()) {
        cerr << "fig: free points";
        for (size_t j = 0; j < n; j++)
            if (freePoints[j] == '0') cerr << " " << vars[j];
        if (order) cerr << " (order " << order << ")";
        cerr << endl;
    }
    return p;
}

// ---------------------------------------------------------------------------------------

// the plan and its diagram: the first pass instantiates each plan as it is found; the second pass first collects the
// plans of all sets of free points, then tries them with the fewest checked premises first (most premises used to
// construct); returns "" or the reason
string FigureRun::findDiagram() {
    vector<string> sets = freePointSets();
    diagram.statement.insert(vars.begin(), vars.end());
    for (auto& f : goal)
        if (f.p == FULL_ANGLE_EQ || f.p == FULL_ANGLE_VAL || f.p == CONG_ANGLES ||
            (f.p == "=" &&
             any_of(f.a.begin(), f.a.end(), [](const TermP& t) { return t && t->name.find("angle") != string::npos; })))
            diagram.angleGoal = true;
    map<string, pair<int, int>> never;   // second pass: checked premises that never held (held, tested) over all plans
    bool ok = false;
    try {
        for (int pass = 0; pass < 2 && !ok; pass++) {
            context.secondPass = pass == 1;
            if (context.secondPass) context.restartClock();
            if (context.secondPass && context.verbose())
                cerr << "fig: second pass: premises with all points fixed are checked numerically" << endl;
            vector<ConstructionPlan> queue;
            set<string> seen;
            for (auto& v : sets) {
                if (context.secondPass && context.elapsed() > context.options.timeLimit / 2)
                    break;   // the second pass: at most half of its time for planning
                tried++;
                for (int order = 0; order < (context.secondPass ? 4 : 1);
                     order++) {   // the second pass: the premises also in 3 shuffled orders
                    plan = newPlan(v, order);
                    if (!plan.d2p()) continue;
                    if (context.secondPass) {
                        string key;
                        for (auto& f : plan.output) key += f.text() + ";";
                        for (auto& c : plan.checks) key += "|" + c.text();
                        if (seen.insert(key).second) {
                            plans++;
                            queue.push_back(plan);
                        }
                        continue;
                    }
                    plans++;
                    if (diagram.instantiate(plan.output, plan.ndgs, prem, attempts, plan.checks)) {
                        ok = true;
                        break;
                    }
                    if (context.verbose()) cerr << "fig:   no diagram after 2000 attempts" << endl;
                }
                if (ok) break;
            }
            stable_sort(queue.begin(), queue.end(), [](const ConstructionPlan& a, const ConstructionPlan& b) {
                return a.checks.size() < b.checks.size();
            });
            for (auto& q : queue) {
                plan = q;
                if (context.verbose()) {
                    cerr << "fig: plan with " << plan.checks.size() << " checked premises:";
                    for (auto& c : plan.checks) cerr << " " << c.text();
                    cerr << "; free points";
                    for (auto& f : plan.output)
                        if (f.p == "=" && f.a[1]->name == FREEPOINT) cerr << " " << f.a[0]->text();
                    cerr << "; plan:";
                    for (auto& f : plan.output)
                        if (!(f.p == "=" && f.a[1]->name == FREEPOINT))
                            cerr << " " << (f.p == "=" ? f.a[0]->text() + ":=" + f.a[1]->text(",") : f.text());
                    cerr << endl;
                }
                if (diagram.instantiate(plan.output, plan.ndgs, prem, attempts, plan.checks)) {
                    ok = true;
                    break;
                }
                for (size_t k = 0; k < plan.checks.size(); k++)
                    if (diagram.checkTried[k] > 0) {
                        auto& c = never[plan.checks[k].text()];
                        c.first += diagram.checkHeld[k];
                        c.second += diagram.checkTried[k];
                    }
            }
        }
    } catch (const Timeout&) {
        return string(context.secondPass ? "second pass: " : "") + "time limit (" + to_string(tried) +
               " sets of free points, " + to_string(plans) + " plans)";
    }
    if (!ok) {
        string r = plans ? "no diagram for any of " + to_string(plans) + " plans" : "no construction plan";
        string nv;
        for (auto& [k, c] : never)
            if (c.first == 0) nv += (nv.empty() ? "" : ", ") + k;
        if (!nv.empty()) r += "; overconstrained or inconsistent: never held numerically: " + nv;
        return r;
    }
    return "";
}

// ---------------------------------------------------------------------------------------

// the auxiliary points AUXP<n> get the names P1, P2, ... in the order in which they appear in the figure (names in use
// skipped); the counter n also counts the auxiliary points of the rules tried and given up
void FigureRun::nameAuxiliaryPoints() {
    const string& text = diagram.g.s;
    set<string> used(vars.begin(), vars.end());
    regex id("[A-Za-z_][A-Za-z0-9_]*"), aux("\\bAUXP[0-9]+\\b");
    for (sregex_iterator i(text.begin(), text.end(), id), e; i != e; ++i) used.insert(i->str());
    int k = 1;
    for (sregex_iterator i(text.begin(), text.end(), aux), e; i != e; ++i) {
        if (auxName.count(i->str())) continue;
        string p;
        do p = "P" + to_string(k++);
        while (used.count(p));
        auxName[i->str()] = p;
        auxNew.insert(p);
    }
}

// ---------------------------------------------------------------------------------------

string FigureRun::renameAux(const string& s) const {
    string r;
    size_t last = 0;
    regex aux("\\bAUXP[0-9]+\\b");
    for (sregex_iterator i(s.begin(), s.end(), aux), e; i != e; ++i) {
        r += s.substr(last, i->position() - last);
        auto it = auxName.find(i->str());
        r += it == auxName.end() ? i->str() : it->second;
        last = i->position() + i->length();
    }
    return r + s.substr(last);
}

// ---------------------------------------------------------------------------------------

void FigureRun::writeConstructionPlan(const string& file) const {
    ofstream o(file);
    for (auto& f : plan.output)
        o << renameAux(f.p == "=" ? f.a[0]->text() + " := " + f.a[1]->text(", ") : f.text()) << "\n";
    o << "-- NDGs:\n";
    for (auto& [k, f] : plan.ndgs) o << renameAux(k) << "\n";
    if (!plan.checks.empty()) {
        o << "-- Premises not used in the construction (all their points are fixed by the other premises); they hold "
             "in the\n"
             "-- coordinates, so they are numerically implied by the other premises (redundant):\n";
        for (size_t k = 0; k < plan.checks.size(); k++)
            o << renameAux(plan.checks[k].text()) << "   (held in " << diagram.checkHeld[k] << " of "
              << diagram.checkTried[k] << " attempts)\n";
    }
}

// ---------------------------------------------------------------------------------------

// the statement in words
void FigureRun::writeStatement(const string& file) const {
    vector<string> mainW, nd, gw;
    for (auto& f : prem) (isNDGWords(f.p) ? nd : mainW).push_back(f.words());
    for (auto& f : goal) gw.push_back(f.words());
    auto join = [](const vector<string>& v, const string& sep) {
        string r;
        for (size_t i = 0; i < v.size(); i++) r += (i ? sep : "") + v[i];
        return r;
    };
    ofstream o(file);
    o << "\\noindent\\textbf{Statement in natural language.} Assume that " << join(mainW, "; ");
    if (!nd.empty()) o << ".\n\\emph{Non-degeneracy:} " << join(nd, ", ");
    o << ".\nThen " << join(gw, ", ") << ".\n";
}

// ---------------------------------------------------------------------------------------

// the figure as the procedure <conjecture>_exists over the points p_<x> (labels show the original names)
void FigureRun::writeExistsProcedure(const string& file, const string& conjName) const {
    auto helper = [&](const string& s) { return auxNew.count(s) || s.rfind("_", 0) == 0; };
    auto rename = [&](const string& s) -> string {
        if (helper(s) || !diagram.pts.count(s)) return s;
        string r = "p_";
        for (char c : s) r += (char)tolower(c);
        return r;
    };
    ofstream o(file);
    o << "procedure " << conjName << "_exists { ";
    for (auto& v : vars)
        if (!helper(v) && diagram.pts.count(v)) o << rename(v) << " ";
    o << "}\n{\n";
    istringstream in(diagram.g.s);
    string line;
    while (getline(in, line)) {
        if (line.rfind("dim ", 0) == 0) continue;
        if (line.rfind("%", 0) == 0) {
            o << line << "\n";
            continue;
        }
        istringstream w(line);
        vector<string> tok;
        string x;
        while (w >> x) tok.push_back(x);
        if (tok.size() == 2 && tok[0].rfind("cmark_", 0) == 0 && !helper(tok[1])) {
            o << "cmark " << rename(tok[1]) << "\nprintat_" << tok[0].substr(6) << " " << rename(tok[1]) << " {"
              << tok[1] << "}\n";
            continue;
        }
        for (size_t k = 0; k < tok.size(); k++) o << (k ? " " : "") << (k ? rename(tok[k]) : tok[k]);
        o << "\n";
    }
    o << "}\n\n";
}

// ---------------------------------------------------------------------------------------

string FigureMaker::make(const string& conjName, const vector<string>& vars, const vector<FormP>& premF,
                         const FormP& goalF, const FigRules& rules, const string& dir, const string& base) const {
    return FigureRun(options).make(conjName, vars, premF, goalF, rules, dir, base);
}

// ---------------------------------------------------------------------------------------
// File and shell helpers (also used by the pipeline)
string shellQuoted(const string& s) {
    string r = "'";
    for (char c : s) {
        if (c == '\'')
            r += "'\\''";
        else
            r += c;
    }
    return r + "'";
}

// ---------------------------------------------------------------------------------------

long fileSize(const string& f) {
    ifstream i(f, ios::ate | ios::binary);
    return i ? (long)i.tellg() : -1;
}

// ---------------------------------------------------------------------------------------

string readFile(const string& f) {
    ifstream i(f);
    stringstream s;
    s << i.rdbuf();
    return s.str();
}

// ---------------------------------------------------------------------------------------

int runShell(const string& cmd) {
    int r = system(cmd.c_str());
    return WIFEXITED(r) ? WEXITSTATUS(r) : -1;
}

// ---------------------------------------------------------------------------------------

string shellOutput(const string& cmd) {
    string r;
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) return r;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof b, p)) > 0) r.append(b, n);
    pclose(p);
    return r;
}

// ---------------------------------------------------------------------------------------
// The proof illustration

// ---------------------------------------------------------------------------------------

// <conj>_exists.gcl: the procedure and its points; false if there is none
bool ProofIllustration::readFigure() {
    string ls = shellOutput("cd " + shellQuoted(dir) + " && ls *_exists.gcl 2>/dev/null");
    size_t e = ls.find("_exists.gcl");
    if (e == string::npos) return false;
    conj = ls.substr(0, e);
    string E = readFile(dir + "/" + conj + "_exists.gcl");
    size_t a = E.find('{'), b = E.find('}');
    if (a == string::npos || b == string::npos || b < a) return false;
    args = E.substr(a + 1, b - a - 1);
    istringstream w(args);
    string x;
    while (w >> x) pts.insert(x);
    return true;
}

// ---------------------------------------------------------------------------------------

// the procedures of predicates.gcl: draw_<pred> -> number of parameters (with the style S)
void ProofIllustration::readProcedures() {
    string P = readFile(dir + "/predicates.gcl");
    size_t p = 0;
    while ((p = P.find("procedure ", p)) != string::npos) {
        p += 10;
        size_t a = P.find('{', p), b = P.find('}', a);
        if (a == string::npos || b == string::npos) break;
        string name = P.substr(p, a - p);
        while (!name.empty() && isspace((unsigned char)name.back())) name.pop_back();
        istringstream w(P.substr(a + 1, b - a - 1));
        string x;
        int k = 0;
        while (w >> x) k++;
        procedures[name] = k;
        p = b;
    }
}

// ---------------------------------------------------------------------------------------

// the segments of the point arguments of the terms in t (two points: their segment; three: the two sides of the angle;
// four: the two segments); ok false if a point is not in the figure
void ProofIllustration::segments(const ProofTerm& t, set<pair<string, string>>& S, bool& ok) const {
    if (t.isAtom) return;
    vector<string> P;
    bool allPts = true;
    for (auto& x : t.args) {
        if (x.isAtom && pts.count(x.symbol))
            P.push_back(x.symbol);
        else
            allPts = false;
        segments(x, S, ok);
    }
    if (!allPts) {
        for (auto& x : t.args)
            if (x.isAtom && !pts.count(x.symbol) && x.symbol.rfind("p_", 0) == 0) ok = false;
        return;
    }
    auto add = [&](const string& a, const string& b) {
        if (a != b) S.insert(minmax(a, b));
    };
    if (P.size() == 2)
        add(P[0], P[1]);
    else if (P.size() == 3) {
        add(P[0], P[1]);
        add(P[1], P[2]);
    } else if (P.size() == 4) {
        add(P[0], P[1]);
        add(P[2], P[3]);
    }
}

// ---------------------------------------------------------------------------------------

// the GCLC commands that draw a fact ("" if it cannot be drawn)
string ProofIllustration::draw(const ProofFact& f, int style) const {
    if (f.predicate == "=") {
        set<pair<string, string>> S;
        bool ok = true;
        for (auto& t : f.args) segments(t, S, ok);
        if (!ok || S.empty()) return "";
        string r;
        for (auto& [a, b] : S) r += "drawsegment " + a + " " + b + "\n";
        return r;
    }
    auto it = procedures.find("draw_" + f.predicate);
    if (it == procedures.end() || it->second != (int)f.args.size() + 1) return "";
    string r = "call draw_" + f.predicate + " {";
    set<string> seen;
    for (auto& x : f.args) {
        if (!x.isAtom || !pts.count(x.symbol) || !seen.insert(x.symbol).second) return "";
        r += " " + x.symbol;
    }   // repeated points: GCLC cannot draw a line through two equal points
    return r + " " + to_string(style) + " }\n";
}

// ---------------------------------------------------------------------------------------

string ProofIllustration::head() const {
    return "dim 100 100\ninclude predicates.gcl\ninclude " + conj + "_exists.gcl\ncall " + conj + "_exists {" + args +
           "}\n";
}

// ---------------------------------------------------------------------------------------

// the construction, the premises (grey) and the goal (red)
void ProofIllustration::writeFigure(const string& file) const {
    ostringstream o;
    o << head() << "% premises\ncolor 150 150 150\n";
    for (auto& f : proof.premiseFacts()) o << draw(f, 2);
    o << "% goal\ncolor 200 0 0\n";
    for (auto& f : proof.goal) o << draw(f, 1);
    o << "color 0 0 0\n";
    ofstream(file) << o.str();
}

// ---------------------------------------------------------------------------------------

// the proof step by step (GCLC layers and animation_frames): for each step its premises (blue), then its conclusion
// (red), then the conclusion as established (black)
void ProofIllustration::writeAnimation(const string& file) const {
    ostringstream o;
    o << head();
    int layer = 0;
    for (auto& s : proof.steps) {
        string c = draw(s.fact, 1);
        if (c.empty()) continue;
        o << "% step: " << s.fact.key() << " by " << s.lemma << "\nlayer " << layer++ << "\ncolor 0 0 200\n";
        for (int k : s.from)
            if (k >= 0 && k < (int)proof.steps.size()) o << draw(proof.steps[k].fact, 0);
        o << "color 200 0 0\n" << c << "layer " << layer++ << "\ncolor 0 0 0\n" << draw(s.fact, 2);
    }
    o << "color 0 0 0\n";
    if (layer > 0)
        o << "animation_frames " << layer + 1 << " 1\npoint A0 0 0\npoint A1 1 0 " << layer + 1
          << " 0\ndistance dA A0 A1\nhide_layers_from dA\n";
    ofstream(file) << o.str();
}

// ---------------------------------------------------------------------------------------

bool ProofIllustration::write(const string& name) {
    if (!readFigure()) return false;
    readProcedures();
    writeFigure(dir + "/" + name + "_proof.gcl");
    writeAnimation(dir + "/" + name + "_proof_animation.gcl");
    return true;
}

}   // namespace fig

}   // namespace adglib
