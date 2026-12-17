// ADGlibGeoLarusProofConversion.cpp: see ADGlibGeoLarusProofConversion.h.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include "ProvingEngine/GEO_Engine/ADGlibGeoLarusProofConversion.h"
#include "ProvingEngine/GEO_Engine/ADGlibProofCondensed.h"
#include "ProvingEngine/GEO_Engine/ADGlibProverData.h"
#include "common.h"

using namespace std;
using adglib::Proof;
using adglib::ProofFact;
using adglib::ProofLemma;
using adglib::ProofNode;
using adglib::ProofStep;
using adglib::ProofTerm;

// ~p(..) is not__p(..), ~(s = t) is not__eq(s, t)
static const string GEO_FALSE = "$false", GEO_NEG = "not__";

// ---------------------------------------------------------------------------------------

static string PointConstant(const string& var) {
    string p = "p_";
    for (char c : var) p += (char)tolower((unsigned char)c);
    return p;
}

// ---------------------------------------------------------------------------------------

string FigureDir(const string& theoremName) {
    return "FIGURE" + SkipChar(SkipChar(theoremName, '.'), '-');
}

// ---------------------------------------------------------------------------------------

static string GeoPredicate(const string& n) {
    if (n == sBOT) return GEO_FALSE;
    if (n == EQ_NATIVE_NAME) return "=";
    if (n == PREFIX_NEGATED + EQ_NATIVE_NAME) return GEO_NEG + "eq";
    if (n.compare(0, PREFIX_NEGATED.size(), PREFIX_NEGATED) == 0) return GEO_NEG + n.substr(PREFIX_NEGATED.size());
    return n;
}

// ---------------------------------------------------------------------------------------

static string LarusPredicate(const string& p) {
    if (p == "=") return EQ_NATIVE_NAME;
    if (p == GEO_FALSE) return sBOT;
    if (p == GEO_NEG + "eq") return PREFIX_NEGATED + EQ_NATIVE_NAME;
    if (p.compare(0, GEO_NEG.size(), GEO_NEG) == 0) return PREFIX_NEGATED + p.substr(GEO_NEG.size());
    return p;
}

// ---------------------------------------------------------------------------------------

// Larus's names
static const vector<pair<string, string>> EQ_AXIOMS = {
    {"eq_reflx", "eq_refl"}, {"eq_symm", "eq_sym"}, {"eq_sub1", "eq_trans"}};

// ---------------------------------------------------------------------------------------

// f_sub<i> -> fEqSub<i>
static string LarusEqName(const string& n) {
    for (auto& [geo, larus] : EQ_AXIOMS)
        if (n == geo) return larus;
    static const regex sub("^(.*)_sub([0-9]+)x*$");
    smatch m;
    if (regex_match(n, m, sub)) return m[1].str() + "EqSub" + m[2].str();
    return n;
}

// ---------------------------------------------------------------------------------------

// the condenser builds chains a = b = c from these
static string GeoEqName(const string& n) {
    for (auto& [geo, larus] : EQ_AXIOMS)
        if (n == larus) return geo;
    return n;
}

// ---------------------------------------------------------------------------------------

string GeoTPTPProblem(const Theory* T, const CLProof& proof) {
    // = and ~ printed in the original signature, restored also on exceptions
    struct OriginalSignature {
        bool eq = USING_ORIGINAL_SIGNATURE_EQ, neg = USING_ORIGINAL_SIGNATURE_NEG;
        OriginalSignature() { USING_ORIGINAL_SIGNATURE_EQ = USING_ORIGINAL_SIGNATURE_NEG = true; }
        ~OriginalSignature() {
            USING_ORIGINAL_SIGNATURE_EQ = eq;
            USING_ORIGINAL_SIGNATURE_NEG = neg;
        }
    } original;
    ostringstream s;
    if (T)
        for (auto& ax : T->mCLaxioms) s << "fof(" << ax.second << ", axiom, " << ax.first << ")." << endl;
    s << "fof(" << proof.GetTheoremName() << ", conjecture, " << proof.GetTheorem() << ")." << endl;
    return s.str();
}

// ---------------------------------------------------------------------------------------

// a term of a Larus fact (Larus keeps terms as TPTP text): the prover's term; bound: the variables in scope
static adglib::TermP GeoTerm(const string& s, size_t& i, const set<string>& bound) {
    auto t = make_shared<adglib::Term>();
    while (i < s.size() && isspace((unsigned char)s[i])) i++;
    size_t j = i;
    while (i < s.size() && (isalnum((unsigned char)s[i]) || s[i] == '_' || s[i] == '$')) i++;
    t->name = s.substr(j, i - j);
    while (i < s.size() && isspace((unsigned char)s[i])) i++;
    if (i < s.size() && s[i] == '(') {
        do {
            i++;
            t->args.push_back(GeoTerm(s, i, bound));
            while (i < s.size() && isspace((unsigned char)s[i])) i++;
        } while (i < s.size() && s[i] == ',');
        i++;   // ')'
    } else if (!t->name.empty() && isupper((unsigned char)t->name[0]) && bound.count(t->name))
        t->isVar = true;   // a free upper-case name is a constant
    return t;
}

static adglib::TermP GeoTerm(const string& s, const set<string>& bound) {
    size_t i = 0;
    return GeoTerm(s, i, bound);
}

// ---------------------------------------------------------------------------------------

// a Larus fact as the prover's formula (= and ~ in the original signature, as GeoTPTPProblem prints them)
static adglib::FormP GeoFact(const Fact& f, const set<string>& bound) {
    using namespace adglib;
    auto g = make_shared<Formula>();
    const string& n = f.GetName();
    auto args = [&](FormP h) {
        for (size_t i = 0; i < f.GetArity(); i++) h->args.push_back(GeoTerm(f.GetArg(i).ToTPTPString(), bound));
        return h;
    };
    auto neg = [](FormP h) {
        auto k = make_shared<Formula>();
        k->kind = "not";
        k->sub.push_back(h);
        return k;
    };
    if (n == "false" || n == "$false" || n == sBOT || n == PREFIX_NEGATED + sTOP) {
        g->kind = "false";
        return g;
    }
    if (n == "true" || n == "$true" || n == sTOP || n == PREFIX_NEGATED + sBOT) {
        g->kind = "true";
        return g;
    }
    if (n == EQ_NATIVE_NAME || n == PREFIX_NEGATED + EQ_NATIVE_NAME) {
        g->kind = "eq";
        args(g);
        return n == EQ_NATIVE_NAME ? g : neg(g);
    }
    bool negated = n.compare(0, PREFIX_NEGATED.size(), PREFIX_NEGATED) == 0;
    g->kind = "atom";
    g->pred = negated ? n.substr(PREFIX_NEGATED.size()) : n;
    args(g);
    return negated ? neg(g) : g;
}

// ---------------------------------------------------------------------------------------

// a conjunction (one fact: the fact itself; none: $true)
static adglib::FormP GeoConjunction(const ConjunctionFormula& c, const set<string>& bound) {
    using namespace adglib;
    if (c.GetSize() == 1) return GeoFact(c.GetElement(0), bound);
    auto g = make_shared<Formula>();
    g->kind = c.GetSize() == 0 ? "true" : "and";
    for (auto& f : c.GetConjunction()) g->sub.push_back(GeoFact(f, bound));
    return g;
}

// ---------------------------------------------------------------------------------------

// ! [U..] : ? [E..] : (premises => disjunction of conjunctions), the shape that GeoTPTPProblem prints
static adglib::FormP GeoFormula(const CLFormula& f) {
    using namespace adglib;
    set<string> bound;
    vector<string> U, E;
    for (size_t i = 0; i < f.GetNumOfUnivVars(); i++) U.push_back(f.GetUnivVar(i)), bound.insert(U.back());
    for (size_t i = 0; i < f.GetNumOfExistVars(); i++) E.push_back(f.GetExistVar(i)), bound.insert(E.back());
    const DNFFormula& d = f.GetGoal();
    FormP goal;
    if (d.GetSize() == 1)
        goal = GeoConjunction(d.GetElement(0), bound);
    else {
        goal = make_shared<Formula>();
        goal->kind = d.GetSize() == 0 ? "false" : "or";
        for (auto& c : d.GetDNF()) goal->sub.push_back(GeoConjunction(c, bound));
    }
    FormP body = goal;
    if (f.GetPremises().GetSize() > 0) {
        body = make_shared<Formula>();
        body->kind = "imp";
        body->sub = {GeoConjunction(f.GetPremises(), bound), goal};
    }
    for (auto [kind, vars] : {pair<string, vector<string>*>{"ex", &E}, {"all", &U}})
        if (!vars->empty()) {
            auto q = make_shared<Formula>();
            q->kind = kind;
            q->vars = *vars;
            q->sub = {body};
            body = q;
        }
    return body;
}

// ---------------------------------------------------------------------------------------

vector<adglib::Input> GeoInputs(const Theory* T, const CLProof& proof) {
    vector<adglib::Input> in;
    if (T)
        for (auto& ax : T->mCLaxioms) in.push_back({ax.second, "axiom", GeoFormula(ax.first)});
    in.push_back({proof.GetTheoremName(), "conjecture", GeoFormula(proof.GetTheorem())});
    return in;
}

// ---------------------------------------------------------------------------------------

// the statements of a TPTP text (comments removed, no spaces), read by Larus's parser
static vector<adglib::Input> GeoReadRules(const string& text) {
    vector<adglib::Input> out;
    string cur;
    int depth = 0;
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        if (c == '%') {
            while (i < text.size() && text[i] != '\n') i++;
            continue;
        }
        if (c == '(') depth++;
        if (c == ')') depth--;
        if (c == '.' && depth == 0) {
            string name, ordinal;
            Fact justification;
            fofType type = eAny;
            CLFormula cl;
            if (!cur.empty() && cl.ReadTPTPStatement(cur, name, ordinal, justification, type))
                out.push_back({name, "axiom", GeoFormula(cl)});
            cur.clear();
            continue;
        }
        if (!isspace((unsigned char)c)) cur += c;
    }
    return out;
}

// ---------------------------------------------------------------------------------------

adglib::FigRules GeoFigRules() {
    adglib::FigRules R;
    const auto& files = adglib::RuleFiles();
    R.definitions = GeoReadRules(files.at("definitions.p"));
    R.construction = GeoReadRules(files.at("construction_rules.p"));
    if (files.count("pair_rules.p")) R.pairs = GeoReadRules(files.at("pair_rules.p"));
    return R;
}

// ---------------------------------------------------------------------------------------

// TPTP syntax, the constants replaced by sub
static string TermStr(const ProofTerm& t, const map<string, string>& sub) {
    if (t.args.empty()) {
        auto it = sub.find(t.symbol);
        return it == sub.end() ? t.symbol : it->second;
    }
    string s = t.symbol + "(";
    for (size_t i = 0; i < t.args.size(); i++) s += (i ? "," : "") + TermStr(t.args[i], sub);
    return s + ")";
}

// ---------------------------------------------------------------------------------------

// TPTP -> Larus's internal (SMT-lib) form
static string InstStr(const string& tptp) {
    Term t;
    t.ReadTPTPString(tptp);
    return t.ToSMTString();
}

// ---------------------------------------------------------------------------------------

static Fact LarusFact(const ProofFact& f, const map<string, string>& sub) {
    vector<string> args;
    for (auto& a : f.args) args.push_back(TermStr(a, sub));
    string name = LarusPredicate(f.predicate);
    return Fact(name, args);
}

// ---------------------------------------------------------------------------------------

static bool SameTerm(const ProofTerm& x, const ProofTerm& y) {
    if (x.symbol != y.symbol || x.args.size() != y.args.size()) return false;
    for (size_t i = 0; i < x.args.size(); i++)
        if (!SameTerm(x.args[i], y.args[i])) return false;
    return true;
}

// ---------------------------------------------------------------------------------------

// extends b
static bool MatchTerm(const ProofTerm& p, const ProofTerm& g, const set<string>& vars, map<string, ProofTerm>& b) {
    if (p.args.empty() && vars.count(p.symbol)) {
        auto it = b.find(p.symbol);
        if (it == b.end()) {
            b[p.symbol] = g;
            return true;
        }
        return SameTerm(it->second, g);
    }
    if (p.symbol != g.symbol || p.args.size() != g.args.size()) return false;
    for (size_t i = 0; i < p.args.size(); i++)
        if (!MatchTerm(p.args[i], g.args[i], vars, b)) return false;
    return true;
}

// ---------------------------------------------------------------------------------------

// extends b only if they match
static bool MatchFact(const ProofFact& p, const ProofFact& g, const set<string>& vars, map<string, ProofTerm>& b) {
    if (p.predicate != g.predicate || p.args.size() != g.args.size()) return false;
    map<string, ProofTerm> b2 = b;
    for (size_t i = 0; i < p.args.size(); i++)
        if (!MatchTerm(p.args[i], g.args[i], vars, b2)) return false;
    b = b2;
    return true;
}

// ---------------------------------------------------------------------------------------

namespace {

// the conversion of a geo proof: its steps, node by node (ADGlibProof.h); the contrapositives and the logical
// lemmas made by geo prover become case splits on Larus's excluded-middle axioms and steps by its negation-elimination
// axioms
struct Conversion {
    Theory& T;
    const Proof& gp;
    map<string, string> csub;
    map<string, const ProofLemma*> item;
    map<string, size_t> axiom;
    map<string, vector<size_t>> group;
    vector<int> mpOf;
    vector<string> used;
    set<string> usedSet;
    int nmp = 0, nwit = 0;

    Conversion(Theory& t, const Proof& p) : T(t), gp(p) {}

    string Key(const ProofStep& s) const {
        string k = s.lemma;
        for (auto& [v, t] : s.instance) k += " " + v + "=" + t.text();
        return k;
    }
    void Use(const string& name) {
        if (axiom.count(name) && usedSet.insert(name).second) used.push_back(name);
    }
    Fact F(const ProofFact& f) const { return LarusFact(f, csub); }
    // a new witness, named uniquely in the proof (t: geo prover's element, then renamed on this path)
    string Witness(const ProofTerm* t) {
        string w = "w_" + to_string(nwit++);
        if (t && t->isAtom)
            csub[t->symbol] = w;
        else if (t)
            w = TermStr(*t, csub);
        return w;
    }
    static bool Negative(const ProofFact& f) { return f.predicate.compare(0, GEO_NEG.size(), GEO_NEG) == 0; }
    // the positive atom of a literal
    static ProofFact Atom(const ProofFact& f) {
        if (!Negative(f)) return f;
        ProofFact a = f;
        a.predicate = f.predicate == GEO_NEG + "eq" ? "=" : f.predicate.substr(GEO_NEG.size());
        return a;
    }
    static ProofFact Neg(const ProofFact& a) {
        ProofFact n = a;
        n.predicate = a.predicate == "=" ? GEO_NEG + "eq" : GEO_NEG + a.predicate;
        return n;
    }
    static ProofFact Complement(const ProofFact& f) { return Negative(f) ? Atom(f) : Neg(f); }
    static DNFFormula Disj(const vector<ConjunctionFormula>& ds) {
        DNFFormula d;
        for (auto& c : ds) d.Add(c);
        return d;
    }
    static ConjunctionFormula Conj(const vector<Fact>& fs) {
        ConjunctionFormula c;
        for (auto& f : fs) c.Add(f);
        return c;
    }
    vector<pair<string, string>> ArgInst(const ProofFact& a) const {   // A, B, .. := the arguments
        vector<pair<string, string>> inst;
        for (size_t j = 0; j < a.args.size(); j++)
            inst.push_back({string(1, 'A' + j), InstStr(TermStr(a.args[j], csub))});
        return inst;
    }
    // Larus's names of the logical axioms
    static string LowerFirst(string s) {
        if (!s.empty()) s[0] = (char)tolower((unsigned char)s[0]);
        return s;
    }
    static string NegElimName(const ProofFact& a) {
        return a.predicate == "=" ? "eq_neg_elim"
                                  : PREFIX_NEGATED + LowerFirst(LarusPredicate(a.predicate)) + "NegElim";
    }
    static string ExcludedMiddleName(const ProofFact& a) {
        return a.predicate == "=" ? "eq_excluded_middle" : LarusPredicate(a.predicate) + "ExcludedMiddle";
    }
    Fact Bot() const {
        Fact f;
        f.SetName(sBOT);
        return f;
    }
    // a, ~a |- $false
    void NegElim(CLProof& cur, const ProofFact& lit) {
        ProofFact a = Atom(lit);
        string n = NegElimName(a);
        Use(n);
        ConjunctionFormula from = Conj({F(a), F(Neg(a))});
        cur.AddMPstep(from, Disj({Conj({Bot()})}), n, {}, ArgInst(a), {});
        nmp++;
    }
    // a | ~a
    void ExcludedMiddle(CLProof& cur, const ProofFact& lit) {
        ProofFact a = Atom(lit);
        string n = ExcludedMiddleName(a);
        Use(n);
        cur.AddMPstep(ConjunctionFormula(), Disj({Conj({F(a)}), Conj({F(Neg(a))})}), n, {}, ArgInst(a), {});
        nmp++;
    }
    CLProof Sub(const ProofFact& assumption) {
        CLProof s;
        s.SetTheory(&T);
        s.AddAssumption(F(assumption));
        return s;
    }
    // a subproof from the assumption lit, closed by its complement (known)
    CLProof Refuted(const ProofFact& lit) {
        CLProof s = Sub(lit);
        NegElim(s, lit);
        s.SetProofEnd(new EFQ());
        return s;
    }
    // the instance of the lemma base of a contrapositive step: from its premises, its disjuncts
    string BaseStep(CLProof& cur, const ProofStep& s) {
        auto ita = axiom.find(s.baseLemma);
        if (ita == axiom.end()) return "the lemma " + s.baseLemma + " is not in the theory";
        const CLFormula& ax = T.mCLaxioms[ita->second].first;
        if (ax.GetNumOfExistVars()) return "a contrapositive of a lemma with existential conclusions";
        map<string, ProofTerm> b;
        for (auto& [v, t] : s.instance) b[v] = t;
        vector<pair<string, string>> inst;
        for (size_t u = 0; u < ax.GetNumOfUnivVars(); u++) {
            auto bt = b.find(ax.GetUnivVar(u));
            if (bt == b.end()) return "variable " + ax.GetUnivVar(u) + " of " + s.baseLemma + " not instantiated";
            inst.push_back({ax.GetUnivVar(u), InstStr(TermStr(bt->second, csub))});
        }
        ConjunctionFormula from;
        for (auto& f : s.basePremises) from.Add(F(f));
        vector<ConjunctionFormula> ds;
        for (auto& f : s.baseDisjuncts) ds.push_back(Conj({F(f)}));
        if (ds.empty()) ds.push_back(Conj({Bot()}));
        cur.AddMPstep(from, Disj(ds), s.baseLemma, {}, inst, {});
        nmp++;
        Use(s.baseLemma);
        return "";
    }
    // the lemma's conclusions: each disjunct refuted (by its complement, known), except the one kept (-1: none)
    string Disjuncts(CLProof& cur, const ProofStep& s, int keep, CLProof* kept) {
        size_t m = s.baseDisjuncts.size();
        if (m == 0) {
            cur.SetProofEnd(new EFQ());
            return "";
        }
        if (m == 1 && keep < 0) {
            NegElim(cur, s.baseDisjuncts[0]);
            cur.SetProofEnd(new EFQ());
            return "";
        }
        CaseSplit* cs = new CaseSplit;
        vector<DNFFormula> cases;
        for (auto& f : s.baseDisjuncts) cases.push_back(Disj({Conj({F(f)})}));
        cs->SetCases(cases);
        for (size_t j = 0; j < m; j++) cs->AddSubproof((int)j == keep ? *kept : Refuted(s.baseDisjuncts[j]));
        cur.SetProofEnd(cs);
        return "";
    }

    // the steps idx[pos..] of a node, then its end
    // done: the instances (Key) used on the path; the facts known there are in done as "=" + their key
    string Steps(CLProof& cur, const vector<int>& idx, size_t pos, set<string> done, int node);
    string End(CLProof& cur, bool efq, int node, const set<string>& done);
    static string Known(const ProofFact& f) { return "=" + f.key(); }
};

// ---------------------------------------------------------------------------------------

string Conversion::Steps(CLProof& cur, const vector<int>& idx, size_t pos, set<string> done, int node) {
    // the witnesses named on this path are forgotten at its end (sibling cases reuse geo prover's names)
    struct Restore {
        map<string, string>&m, saved;
        ~Restore() { m = saved; }
    } restore{csub, csub};
    bool efq = false;
    for (size_t k = pos; k < idx.size(); k++) {
        size_t i = idx[k];
        const ProofStep& s = gp.steps[i];
        auto iti = item.find(s.lemma);
        bool known = done.count(Known(s.fact)) > 0;
        done.insert(Known(s.fact));
        if (iti != item.end() && iti->second->isPremise) continue;   // a premise: an assumption
        if (s.lemma == "$case") continue;   // the assumption of a case
        if (s.lemma == "efq") {
            efq = true;
            continue;
        }   // the goal from a contradiction: the proof ends by EFQ
        string k0 = Key(s);
        if (done.count(k0)) {
            mpOf[i] = mpOf[group[k0][0]];
            continue;
        }
        done.insert(k0);
        if (!s.baseLemma.empty() && known) continue;   // (a contrapositive of a fact known on this path)
        if (!s.baseLemma.empty()) {   // a contrapositive: a case split
            size_t d = s.lemma.size();
            while (d > 0 && isdigit((unsigned char)s.lemma[d - 1])) d--;
            int ci = atoi(s.lemma.c_str() + d);
            bool cp = s.lemma[d - 1] == 'p';
            if (cp) {   // the other premises, ~(conclusions) => ~L_ci: L_ci | ~L_ci
                if (ci >= (int)s.basePremises.size()) return "a contrapositive without its premise";
                const ProofFact& L = s.basePremises[ci];
                if (done.count(
                        Known(L))) {   // L is known: the lemma contradicts the other facts, this branch is closed
                    string e = BaseStep(cur, s);
                    return e.empty() ? Disjuncts(cur, s, -1, nullptr) : e;
                }
                ExcludedMiddle(cur, L);
                CLProof yes = Sub(L);   // L: the lemma, and each of its conclusions contradicts a premise
                string e = BaseStep(yes, s);
                if (e.empty()) e = Disjuncts(yes, s, -1, nullptr);
                if (!e.empty()) return e;
                CLProof no = Sub(Complement(L));   // ~L: the rest of the proof
                mpOf[i] = -1;
                set<string> d2 = done;
                d2.insert(Known(Complement(L)));
                e = Steps(no, idx, k + 1, d2, node);
                if (!e.empty()) return e;
                CaseSplit* cs = new CaseSplit;
                ProofFact a = Atom(L);
                cs->SetCases({Disj({Conj({F(a)})}), Disj({Conj({F(Neg(a))})})});
                cs->AddSubproof(Negative(L) ? no : yes);
                cs->AddSubproof(Negative(L) ? yes : no);
                cur.SetProofEnd(cs);
                return "";
            }
            // the premises, ~(the other conclusions) => M_ci: the lemma, then its disjuncts
            if (ci >= (int)s.baseDisjuncts.size()) return "a contrapositive without its conclusion";
            string e = BaseStep(cur, s);
            if (!e.empty()) return e;
            CLProof rest = Sub(s.baseDisjuncts[ci]);
            mpOf[i] = -1;
            e = Steps(rest, idx, k + 1, done, node);   // (done has M_ci: this step's fact)
            if (!e.empty()) return e;
            return Disjuncts(cur, s, ci, &rest);
        }
        if (s.lemma.compare(0, 9, "neg_elim_") == 0 && !axiom.count(s.lemma)) {   // p, ~p => $false
            const ProofFact* pos = nullptr;
            for (int j : s.from)
                if (!Negative(gp.steps[j].fact)) pos = &gp.steps[j].fact;
            if (!pos) return "negation elimination without its atom";
            NegElim(cur, *pos);
            mpOf[i] = nmp - 1;
            for (size_t j : group[k0]) mpOf[j] = mpOf[i];
            continue;
        }
        ConjunctionFormula from;
        vector<unsigned> fromSteps;
        for (int j : s.from) {
            from.Add(F(gp.steps[j].fact));
            if (mpOf[j] >= 0) fromSteps.push_back(mpOf[j]);
        }
        ConjunctionFormula concl;
        vector<pair<string, string>> inst, witnesses;
        string name;
        auto ita = axiom.find(s.lemma);
        if (ita != axiom.end()) {   // an axiom of the theory
            const CLFormula& ax = T.mCLaxioms[ita->second].first;
            if (iti == item.end()) return "no statement of the axiom " + s.lemma;
            const ProofLemma& it = *iti->second;
            size_t nonBot = 0;
            for (size_t d = 0; d < ax.GetGoal().GetSize(); d++) {
                const ConjunctionFormula& c = ax.GetGoal().GetElement(d);
                if (!(c.GetSize() == 1 && c.GetElement(0).GetName() == sBOT)) nonBot++;
            }
            // one disjunct, or one besides $false disjuncts (A => C | $false: below)
            if (ax.GetGoal().GetSize() != 1 && (nonBot != 1 || it.conclusions.size() > 1))
                return "a disjunctive axiom (" + s.lemma + ")";
            name = s.lemma;
            map<string, ProofTerm> b;
            for (auto& [v, t] : s.instance) b[v] = t;
            set<string> exv;
            for (size_t e = 0; e < ax.GetNumOfExistVars(); e++) exv.insert(ax.GetExistVar(e));
            for (size_t j : group[k0])
                for (auto& c : it.conclusions)
                    if (MatchFact(c, gp.steps[j].fact, exv, b)) break;
            map<string, string> sub = csub;
            for (size_t u = 0; u < ax.GetNumOfUnivVars(); u++) {
                auto bt = b.find(ax.GetUnivVar(u));
                if (bt == b.end()) return "variable " + ax.GetUnivVar(u) + " of " + s.lemma + " not instantiated";
                inst.push_back({ax.GetUnivVar(u), InstStr(TermStr(bt->second, csub))});
            }
            for (size_t e = 0; e < ax.GetNumOfExistVars(); e++) {
                const string& v = ax.GetExistVar(e);
                string w = Witness(b.count(v) ? &b[v] : nullptr);
                witnesses.push_back({v, w});
                inst.push_back({v, InstStr(w)});
            }
            for (size_t u = 0; u < ax.GetNumOfUnivVars(); u++)
                sub[ax.GetUnivVar(u)] = TermStr(b[ax.GetUnivVar(u)], csub);
            for (auto& [v, w] : witnesses) sub[v] = w;
            for (auto& c : it.conclusions) concl.Add(LarusFact(c, sub));
            if (it.conclusions.empty()) concl.Add(F(s.fact));   // the conclusion $false
            Use(name);
        } else {   // equality reasoning: reflexivity, symmetry, transitivity, substitution
            name = LarusEqName(s.lemma);
            if (name == s.lemma)   // a lemma made by geo prover, not in Larus's theory
                return "the lemma " + s.lemma + " is not in the theory";
            for (auto& [v, t] : s.instance) inst.push_back({v, InstStr(TermStr(t, csub))});
            concl.Add(F(s.fact));
        }
        DNFFormula mp;
        size_t nd = ita != axiom.end() ? T.mCLaxioms[ita->second].first.GetGoal().GetSize() : 1;
        if (nd > 1) {   // A => C | $false (in the axiom's order): a case split, the case $false is closed by EFQ
            const DNFFormula& g = T.mCLaxioms[ita->second].first.GetGoal();
            vector<DNFFormula> cases;
            int keep = -1;
            for (size_t d = 0; d < nd; d++) {
                const ConjunctionFormula& c = g.GetElement(d);
                bool bot = c.GetSize() == 1 && c.GetElement(0).GetName() == sBOT;
                ConjunctionFormula cc = bot ? Conj({Bot()}) : concl;
                if (!bot) keep = (int)d;
                mp.Add(cc);
                cases.push_back(Disj({cc}));
            }
            cur.AddMPstep(from, mp, name, fromSteps, inst, witnesses);
            mpOf[i] = nmp++;
            for (size_t j : group[k0]) mpOf[j] = mpOf[i];
            CaseSplit* cs = new CaseSplit;
            cs->SetCases(cases);
            for (size_t d = 0; d < nd; d++) {
                CLProof sub;
                sub.SetTheory(&T);
                if ((int)d != keep) {
                    sub.AddAssumption(Bot());
                    sub.SetProofEnd(new EFQ());
                } else {
                    for (size_t c = 0; c < concl.GetSize(); c++) sub.AddAssumption(concl.GetElement(c));
                    string e = Steps(sub, idx, k + 1, done, node);
                    if (!e.empty()) {
                        delete cs;
                        return e;
                    }
                }
                cs->AddSubproof(sub);
            }
            cur.SetProofEnd(cs);
            return "";
        }
        mp.Add(concl);
        cur.AddMPstep(from, mp, name, fromSteps, inst, witnesses);
        mpOf[i] = nmp++;
        for (size_t j : group[k0]) mpOf[j] = mpOf[i];
    }
    return End(cur, efq, node, done);
}

// ---------------------------------------------------------------------------------------

string Conversion::End(CLProof& cur, bool efq, int node, const set<string>& done) {
    if (node < 0 || gp.nodes[node].children.empty()) {   // the goal
        ConjunctionFormula goal;
        bool bot = false;   // the goal $false, or a contradiction
        const vector<ProofFact>& facts = node >= 0 && !gp.nodes[node].goal.empty() ? gp.nodes[node].goal : gp.goal;
        for (auto& g : facts) {
            if (g.predicate == "$goal") {
                efq = true;
                continue;
            }   // (by ex falso)
            goal.Add(F(g));
            bot = bot || g.predicate == GEO_FALSE;
        }
        if (efq || bot)
            cur.SetProofEnd(new EFQ());
        else
            cur.SetProofEnd(new ByAssumption(goal));
        return "";
    }
    // a case split on the instance of a disjunctive lemma
    const ProofNode& n = gp.nodes[node];
    vector<ConjunctionFormula> ds;
    for (auto& c : n.cases) {
        vector<Fact> fs;
        for (auto& f : c) fs.push_back(F(f));
        ds.push_back(Conj(fs));
    }
    if (n.splitLemma.compare(0, 16, "excluded_middle_") == 0 && !axiom.count(n.splitLemma)) {
        if (n.cases.size() != 2 || n.cases[0].size() != 1) return "an excluded middle with other cases";
        ExcludedMiddle(cur, n.cases[0][0]);
        ds = {Conj({F(Atom(n.cases[0][0]))}), Conj({F(Neg(Atom(n.cases[0][0])))})};
    } else {
        auto ita = axiom.find(n.splitLemma);
        if (ita == axiom.end()) return "the lemma " + n.splitLemma + " is not in the theory";
        const CLFormula& ax = T.mCLaxioms[ita->second].first;
        map<string, ProofTerm> b;
        for (auto& [v, t] : n.splitInstance) b[v] = t;
        vector<pair<string, string>> inst, witnesses;
        for (size_t u = 0; u < ax.GetNumOfUnivVars(); u++) {
            auto bt = b.find(ax.GetUnivVar(u));
            if (bt == b.end()) return "variable " + ax.GetUnivVar(u) + " of " + n.splitLemma + " not instantiated";
            inst.push_back({ax.GetUnivVar(u), InstStr(TermStr(bt->second, csub))});
        }
        for (size_t e = 0; e < ax.GetNumOfExistVars(); e++) {   // a witness common to the cases
            const string& v = ax.GetExistVar(e);
            auto bt = b.find(v);
            if (bt == b.end()) return "witness " + v + " of " + n.splitLemma + " not known";
            string w = Witness(&bt->second);
            witnesses.push_back({v, w});
            inst.push_back({v, InstStr(w)});
        }
        ConjunctionFormula from;
        vector<unsigned> fromSteps;
        for (int j : n.splitFrom) {
            from.Add(F(gp.steps[j].fact));
            if (mpOf[j] >= 0) fromSteps.push_back(mpOf[j]);
        }
        ds.clear();   // the cases with the witnesses' names
        for (auto& c : n.cases) {
            vector<Fact> fs;
            for (auto& f : c) fs.push_back(F(f));
            ds.push_back(Conj(fs));
        }
        cur.AddMPstep(from, Disj(ds), n.splitLemma, fromSteps, inst, witnesses);
        nmp++;
        Use(n.splitLemma);
    }
    CaseSplit* cs = new CaseSplit;
    vector<DNFFormula> cases;
    for (auto& c : ds) cases.push_back(Disj({c}));
    cs->SetCases(cases);
    for (size_t k = 0; k < n.children.size(); k++) {
        CLProof sub;
        sub.SetTheory(&T);
        set<string> d2 = done;
        for (auto& f : n.cases[k]) {
            sub.AddAssumption(F(f));
            d2.insert(Known(f));
        }
        string e = Steps(sub, gp.nodes[n.children[k]].steps, 0, d2, n.children[k]);
        if (!e.empty()) {
            delete cs;
            return e;
        }
        cs->AddSubproof(sub);
    }
    cur.SetProofEnd(cs);
    return "";
}

}   // namespace

// ---------------------------------------------------------------------------------------

string GeoProofToCLProof(Theory& T, const vector<Fact>& premises, const Proof& gp, CLProof& proof) {
    Conversion C(T, gp);
    for (auto& [var, c] : proof.GetInstantiation()) C.csub[PointConstant(var)] = c;
    // the element of the domain made by the prover (for a problem without constants): the constant Larus made for such a
    // problem (ProveTheorem: a), so that the proof is in Larus's terms (e.g. as its hints); otherwise a constant of its own
    bool dom = false;
    for (auto& s : gp.steps)
        if (s.fact.key().find(adglib::DOMAIN_ELEMENT) != string::npos) dom = true;
    for (auto& n : gp.nodes)
        for (auto& c : n.cases)
            for (auto& f : c)
                if (f.key().find(adglib::DOMAIN_ELEMENT) != string::npos) dom = true;
    if (dom && T.mConstants.size() == 1 && T.mConstantsPermissible.empty() && proof.GetInstantiation().empty())
        C.csub[adglib::DOMAIN_ELEMENT] = T.mConstants[0];   // Larus's constant (already declared)
    else if (dom) {
        set<string> taken(T.mInitialConstants.begin(), T.mInitialConstants.end());
        for (auto& c : T.mConstants) taken.insert(c);
        for (auto& c : T.mConstantsPermissible) taken.insert(c);
        for (auto& f : T.mSignatureF) taken.insert(f.first);
        for (auto& p : T.mSignatureP) taken.insert(p.first);
        for (auto& [v, c] : proof.GetInstantiation()) taken.insert(c);
        string d = "d";
        for (int i = 0; taken.count(d); i++) d = "d" + to_string(i);
        C.csub[adglib::DOMAIN_ELEMENT] = d;
        T.mInitialConstants.push_back(d);
    }
    for (auto& it : gp.lemmas) C.item[it.name] = &it;
    for (size_t i = 0; i < T.mCLaxioms.size(); i++) C.axiom[T.mCLaxioms[i].second] = i;

    for (auto& f : premises) proof.AddAssumption(f);

    // the steps of one firing are one modus ponens step
    for (size_t i = 0; i < gp.steps.size(); i++) C.group[C.Key(gp.steps[i])].push_back(i);
    C.mpOf.assign(gp.steps.size(), -1);   // the Larus MP step of each geo prover (-1: a premise)

    vector<int> all;
    for (size_t i = 0; i < gp.steps.size(); i++) all.push_back((int)i);
    const vector<int>& rootSteps = gp.nodes.empty() ? all : gp.nodes[0].steps;
    int root = gp.nodes.empty() ? -1 : 0;
    string e;
    if (gp.byContradiction) {   // by contradiction: g | ~g; g is the goal, from ~g follows $false
        const ProofFact& h = gp.negatedGoal;   // the negated goal, a premise
        ProofFact g = Conversion::Complement(h);
        C.ExcludedMiddle(proof, h);
        CLProof yes = C.Sub(g);
        yes.SetProofEnd(new ByAssumption(C.Conj({C.F(g)})));
        CLProof no = C.Sub(h);
        e = C.Steps(no, rootSteps, 0, {}, root);
        if (!e.empty()) return e;
        CaseSplit* cs = new CaseSplit;
        ProofFact a = Conversion::Atom(h);
        cs->SetCases({C.Disj({C.Conj({C.F(a)})}), C.Disj({C.Conj({C.F(Conversion::Neg(a))})})});
        cs->AddSubproof(Conversion::Negative(h) ? yes : no);
        cs->AddSubproof(Conversion::Negative(h) ? no : yes);
        proof.SetProofEnd(cs);
    } else {
        e = C.Steps(proof, rootSteps, 0, {}, root);
        if (!e.empty()) return e;
    }
    // the exports list the axioms the proof uses
    T.mCLOriginalAxioms.clear();
    for (auto& n : C.used) T.mCLOriginalAxioms.push_back(T.mCLaxioms[C.axiom[n]]);
    return "";
}

// ---------------------------------------------------------------------------------------

// "(f a (g b))"; symbols renamed by ren
static ProofTerm ParseTerm(const vector<string>& tok, size_t& i, const map<string, string>& ren) {
    ProofTerm t;
    if (tok[i] == "(") {
        i++;
        t.symbol = tok[i++];
        while (i < tok.size() && tok[i] != ")") t.args.push_back(ParseTerm(tok, i, ren));
        i++;   // ")"
    } else
        t.symbol = tok[i++];
    t.isAtom = t.args.empty();
    auto it = ren.find(t.symbol);
    if (t.isAtom && it != ren.end()) t.symbol = it->second;
    return t;
}

// ---------------------------------------------------------------------------------------

static ProofTerm ConvTerm(const Term& term, const map<string, string>& ren) {
    vector<string> tok;
    string cur;
    for (char c : term.ToSMTString()) {
        if (c == '(' || c == ')' || c == ' ') {
            if (!cur.empty()) tok.push_back(cur);
            cur.clear();
            if (c != ' ') tok.push_back(string(1, c));
        } else
            cur += c;
    }
    if (!cur.empty()) tok.push_back(cur);
    size_t i = 0;
    return ParseTerm(tok, i, ren);
}

// ---------------------------------------------------------------------------------------

// false for $true
static bool ConvFact(const Fact& f, const map<string, string>& ren, ProofFact& g) {
    if (f.GetName() == sTOP) return false;
    g.predicate = GeoPredicate(f.GetName());
    for (size_t i = 0; i < f.GetArity(); i++) g.args.push_back(ConvTerm(f.GetArg(i), ren));
    return true;
}

// ---------------------------------------------------------------------------------------

map<string, string> GeoPointConstants(const CLProof& proof) {
    const CLFormula& th = proof.GetTheorem();
    map<string, string> inst = proof.GetInstantiation(), ren;
    for (size_t i = 0; i < th.GetNumOfUnivVars(); i++) {
        auto it = inst.find(th.GetUnivVar(i));
        if (it != inst.end()) ren[it->second] = PointConstant(th.GetUnivVar(i));
    }
    return ren;
}

// ---------------------------------------------------------------------------------------

string CLProofToGeoProof(Theory& T, const CLProof& proof, Proof& gp) {
    const CLProofEnd* end = proof.GetProofEnd();
    if (dynamic_cast<const CaseSplit*>(end) || dynamic_cast<const ByNegIntro*>(end) || proof.GetByRefutation())
        return "proofs with case splits or by contradiction are not condensed";

    const CLFormula& th = proof.GetTheorem();
    map<string, string> inst = proof.GetInstantiation(), ren, varRen;
    for (size_t i = 0; i < th.GetNumOfUnivVars(); i++) {
        string v = th.GetUnivVar(i), p = PointConstant(v);
        varRen[v] = p;
        auto it = inst.find(v);
        if (it != inst.end()) ren[it->second] = p;
    }

    map<string, int> stepOf;   // a fact -> the step that proves it
    for (size_t i = 0; i < th.GetPremises().GetSize(); i++) {
        ProofFact f;
        if (!ConvFact(th.GetPremises().GetElement(i), varRen, f)) continue;
        char name[16];
        snprintf(name, sizeof name, "h_%02d", (int)i);
        ProofLemma it;
        it.name = name;
        it.isPremise = true;
        it.conclusions.push_back(f);
        gp.lemmas.push_back(it);
        ProofStep s;
        s.fact = f;
        s.lemma = name;
        if (!stepOf.count(f.key())) stepOf[f.key()] = (int)gp.steps.size();
        gp.steps.push_back(s);
    }

    // one step for each fact of a conclusion
    vector<string> used;
    set<string> usedSet;
    for (int i = 0; i < proof.NumOfMPs(); i++) {
        const MP_Step mp = proof.GetMP(i);
        if (mp.conclusion.GetSize() != 1) return "proofs with case splits are not condensed";
        vector<int> from;
        for (size_t j = 0; j < mp.from.GetSize(); j++) {
            ProofFact f;
            if (!ConvFact(mp.from.GetElement(j), ren, f)) continue;
            auto it = stepOf.find(f.key());
            if (it != stepOf.end() && find(from.begin(), from.end(), it->second) == from.end())
                from.push_back(it->second);
        }
        string ax = GeoEqName(mp.axiomName);
        vector<pair<string, ProofTerm>> in;
        for (auto& [v, val] : mp.instantiation) {
            Term t;
            t.ReadSMTlibString(val);
            in.push_back({v, ConvTerm(t, ren)});
        }
        const ConjunctionFormula& c = mp.conclusion.GetElement(0);
        for (size_t j = 0; j < c.GetSize(); j++) {
            ProofFact f;
            if (!ConvFact(c.GetElement(j), ren, f)) continue;
            if (mp.axiomName == "trivial" && stepOf.count(f.key())) continue;   // a known fact restated
            ProofStep s;
            s.fact = f;
            s.from = from;
            s.lemma = ax;
            s.instance = in;
            if (!stepOf.count(f.key())) stepOf[f.key()] = (int)gp.steps.size();
            gp.steps.push_back(s);
        }
        if (usedSet.insert(mp.axiomName).second) used.push_back(mp.axiomName);
    }

    for (auto& n : used) {
        ProofLemma it;
        it.name = GeoEqName(n);
        for (size_t i = 0; i < T.NumberOfOriginalAxioms(); i++) {
            if (get<1>(T.OriginalAxiom(i)) != n) continue;
            const CLFormula& ax = get<0>(T.OriginalAxiom(i));
            map<string, string> none;
            for (size_t j = 0; j < ax.GetPremises().GetSize(); j++) {
                ProofFact f;
                if (ConvFact(ax.GetPremises().GetElement(j), none, f)) it.premises.push_back(f);
            }
            if (ax.GetGoal().GetSize() > 0)
                for (size_t j = 0; j < ax.GetGoal().GetElement(0).GetSize(); j++) {
                    ProofFact f;
                    if (ConvFact(ax.GetGoal().GetElement(0).GetElement(j), none, f)) it.conclusions.push_back(f);
                }
            it.isDisjunctive = ax.GetGoal().GetSize() > 1;
            it.isImplication = !it.premises.empty();
            break;
        }
        gp.lemmas.push_back(it);
    }

    // the theorem's goal, or the disjunct proved
    const ConjunctionFormula* goal = nullptr;
    map<string, string> goalRen = varRen;
    if (th.GetGoal().GetSize() == 1)
        goal = &th.GetGoal().GetElement(0);
    else if (auto ba = dynamic_cast<const ByAssumption*>(end)) {
        goal = &ba->GetConjunctionFormula();
        goalRen = ren;
    }
    if (goal)
        for (size_t j = 0; j < goal->GetSize(); j++) {
            ProofFact f;
            if (ConvFact(goal->GetElement(j), goalRen, f)) gp.goal.push_back(f);
        }

    return "";
}
