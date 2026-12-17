// ADGlibRuleCompiler.cpp: the axioms as rules: flattening, abstraction of argument terms, triggers of equations (the prover's core, see ADGlibProver.cpp).
#include "ADGlibProverInternal.h"

namespace adglib {
// proof recording: the axioms, element definitions and the log of firings

// ---------------------------------------------------------------------------------------

// Flattening of terms into function atoms. In premises, the term must exist (atom joins); in conclusions, it is
// created if missing (atom goes to `create`).
class Flattener {
public:
    Signature& signature;
    Rule& r;
    map<string, int>& vmap;
    Flattener(Signature& sg, Rule& rr, map<string, int>& vm) : signature(sg), r(rr), vmap(vm) {}
    int var(const string& n) {
        auto it = vmap.find(n);
        if (it != vmap.end()) return it->second;
        vmap[n] = r.nvars;
        return r.nvars++;
    }
    int flat(const TermP& t, vector<Atom>& sink) {
        if (t->isVar) return var(t->name);
        vector<int> a;
        for (auto& s : t->args) a.push_back(flat(s, sink));
        int rel = signature.relationId(t->name, (int)t->args.size(), true);
        for (auto& b : sink)
            if (b.rel == rel && equal(a.begin(), a.end(), b.a.begin())) return b.a.back();   // shared subterm
        int out = r.nvars++;
        a.push_back(out);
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
        if (!IsADGlibSymbol(u->name)) {
            bad = u->name;
            return;
        }
        for (auto& a : u->args) term(a);
    };
    function<void(const FormP&)> form = [&](const FormP& f) {
        if (!bad.empty() || !f) return;
        if (f->kind == "atom" && !IsADGlibSymbol(f->pred)) {
            bad = f->pred;
            return;
        }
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

// ---------------------------------------------------------------------------------------

// variable renaming (premise equalities t1 = t2 merge their output variables)
void Rule::renameVariable(int from, int to) {
    auto fix = [&](vector<Atom>& v) {
        for (auto& a : v)
            for (auto& x : a.a)
                if (x == from) x = to;
    };
    fix(prem);
    fix(create);
    for (auto& d : concl) {
        fix(d.atoms);
        for (auto& e : d.eqs) {
            if (e.first == from) e.first = to;
            if (e.second == from) e.second = to;
        }
        for (auto& x : d.exvars)
            if (x == from) x = to;
    }
}

// ---------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

// Build a rule from premises (formulas: atoms / eqs) and a conclusion (disjunction of ex-conjunctions)
// An unsupported part of a conclusion (<=>, a nested quantifier or implication) is ignored: sound for axioms (a weaker
// axiom), not for a goal (a weaker goal): then compiler.conclusionIgnored, and the conjecture is refused (Inappropriate).

// ---------------------------------------------------------------------------------------

void ProverRun::addConclusion(Rule& r, map<string, int>& vmap, const FormP& c) {
    // disjuncts; an existential over a disjunction is distributed: ?[Z]: (A | B) becomes (?[Z]: A) | (?[Z]: B)
    vector<FormP> disj;
    function<void(const FormP&, const vector<string>&)> split = [&](const FormP& f, const vector<string>& ev) {
        if (f->kind == "or") {
            for (auto& s : f->sub) split(s, ev);
            return;
        }
        if (f->kind == "ex") {
            auto ev2 = ev;
            ev2.insert(ev2.end(), f->vars.begin(), f->vars.end());
            split(f->sub[0], ev2);
            return;
        }
        if (ev.empty()) {
            disj.push_back(f);
            return;
        }
        auto e = make_shared<Formula>();
        e->kind = "ex";
        e->vars = ev;
        e->sub = {f};
        disj.push_back(e);
    };
    split(c, {});
    for (auto& d0 : disj) {
        Disjunct D;
        FormP d = d0;
        map<string, int> vm = vmap;
        Flattener F(signature, r, vm);
        while (d->kind == "ex") {
            for (auto& v : d->vars) {
                int x = r.nvars++;
                vm[v] = x;
                D.exvars.push_back(x);
            }
            d = d->sub[0];
        }
        vector<FormP> cs;
        d->conjuncts(cs);
        for (auto& a : cs) {
            if (a->kind == "true") continue;
            if (a->kind == "false") {
                D.isFalse = true;
                continue;
            }
            if (a->kind == "atom") {
                vector<int> args;
                for (auto& t : a->args) args.push_back(F.flat(t, r.create));
                D.atoms.push_back({signature.relationId(a->pred, (int)a->args.size(), false), args});
            } else if (a->kind == "eq") {
                int x = F.flat(a->args[0], r.create), y = F.flat(a->args[1], r.create);
                D.eqs.push_back({x, y});
            } else {
                compiler.conclusionIgnored = true;
            }
        }
        for (auto& kv : vm)
            if (!vmap.count(kv.first)) vmap[kv.first] = kv.second;   // keep ex-vars known for bookkeeping
        r.concl.push_back(D);
    }
    // A | $false is A
    if (r.concl.size() > 1) {
        vector<Disjunct> k;
        for (auto& D : r.concl)
            if (!D.isFalse) k.push_back(D);
        if (k.empty()) {
            k.push_back(r.concl[0]);
        }
        r.concl.swap(k);
    }
}

// ---------------------------------------------------------------------------------------

// ---- Abstraction of argument terms: if every occurrence of the variables X1..Xn of a premise term f(X1,..,Xn)
// is inside an identical copy of that term, all copies are replaced by one variable V and the premise
// "V is some f(_,..,_)" is added. The rule then ranges over f-values (e.g. directions) instead of over argument
// tuples (e.g. pairs of points on a line), with the same conclusions.

// ---------------------------------------------------------------------------------------

class ArgumentAbstraction {
public:
    map<string, set<string>> varParents;   // a variable -> the texts of the terms it is an argument of ("": a formula)
    set<string> existentialVars;

    // the occurrences of the variables in f; candidates: its terms f(X1,..,Xn) with distinct variables, by their text
    void collect(const FormP& f, map<string, TermP>& candidates);
    // f with the terms of abs (by their text) replaced by their variables
    static FormP apply(const FormP& f, const map<string, string>& abs);

private:
    void collect(const TermP& t, const string& parent, map<string, TermP>& candidates);
    static TermP apply(const TermP& t, const map<string, string>& abs);
};

// ---------------------------------------------------------------------------------------

void ArgumentAbstraction::collect(const TermP& t, const string& parent, map<string, TermP>& cands) {
    if (t->isVar) {
        varParents[t->name].insert(parent);
        return;
    }
    string s = t->text();
    bool simple = !t->args.empty();
    set<string> seen;
    for (auto& a : t->args)
        if (!a->isVar || !seen.insert(a->name).second) simple = false;
    if (simple) cands[s] = t;
    for (auto& a : t->args) collect(a, s, cands);
}

// ---------------------------------------------------------------------------------------

void ArgumentAbstraction::collect(const FormP& f, map<string, TermP>& c) {
    if (f->kind == "ex") existentialVars.insert(f->vars.begin(), f->vars.end());
    for (auto& a : f->args) collect(a, "", c);
    for (auto& g : f->sub) collect(g, c);
}

// ---------------------------------------------------------------------------------------

TermP ArgumentAbstraction::apply(const TermP& t, const map<string, string>& abs) {
    if (t->isVar) return t;
    auto it = abs.find(t->text());
    if (it != abs.end()) {
        auto v = make_shared<Term>();
        v->name = it->second;
        v->isVar = true;
        return v;
    }
    auto u = make_shared<Term>(*t);
    for (auto& a : u->args) a = apply(a, abs);
    return u;
}

// ---------------------------------------------------------------------------------------

FormP ArgumentAbstraction::apply(const FormP& f, const map<string, string>& abs) {
    auto g = make_shared<Formula>(*f);
    for (auto& a : g->args) a = apply(a, abs);
    for (auto& s : g->sub) s = apply(s, abs);
    return g;
}

// ---------------------------------------------------------------------------------------

bool ProverRun::addRule(const string& name, const vector<FormP>& prem0, const FormP& concl0) {
    compiler.currentAbstractions.clear();
    ArgumentAbstraction A;
    map<string, TermP> candP, candAll;
    for (auto& p : prem0) A.collect(p, candP);
    A.collect(concl0, candAll);
    map<string, string> abs;
    vector<FormP> prem;
    for (auto& [s, t] : candP) {
        bool ok = true;
        for (auto& a : t->args) {
            auto& ps = A.varParents[a->name];
            if (A.existentialVars.count(a->name) || ps.size() != 1 || *ps.begin() != s) {
                ok = false;
                break;
            }
        }
        if (!ok) continue;
        // no candidate may be nested in another abstracted one with the same variables (inner ones are not simple then)
        string v = "_A" + to_string(abs.size());
        abs[s] = v;
        compiler.currentAbstractions[v] = t;
        auto f = make_shared<Formula>();
        f->kind = "exterm";
        f->pred = v;
        f->args = {t};
        prem.push_back(f);
    }
    if (abs.empty()) return addNormalizedRule(name, prem0, concl0);
    vector<FormP> p2;
    for (auto& p : prem0) p2.push_back(ArgumentAbstraction::apply(p, abs));
    p2.insert(p2.end(), prem.begin(), prem.end());
    return addNormalizedRule(name, p2, ArgumentAbstraction::apply(concl0, abs));
}

// ---------------------------------------------------------------------------------------

bool ProverRun::addNormalizedRule(const string& name, const vector<FormP>& prem, const FormP& concl) {
    Rule r;
    r.name = name;
    map<string, int> vmap;
    Flattener F(signature, r, vmap);
    for (auto& p : prem) {
        if (p->kind == "true") continue;
        if (p->kind == "exterm") {   // the abstracted term exists: f(fresh..) = V
            int o = F.flat(p->args[0], r.prem);
            int v = F.var(p->pred);
            if (o != v) r.renameVariable(o, v);
            continue;
        }
        if (p->kind == "atom") {
            vector<int> args;
            for (auto& t : p->args) args.push_back(F.flat(t, r.prem));
            r.prem.push_back({signature.relationId(p->pred, (int)p->args.size(), false), args});
        } else if (p->kind == "eq") {
            int x = F.flat(p->args[0], r.prem), y = F.flat(p->args[1], r.prem);
            if (x != y) r.renameVariable(y, x);
            for (auto& kv : vmap)
                if (kv.second == y) kv.second = x;
        } else {
            return false;
        }
    }
    addConclusion(r, vmap, concl);
    // variables of the conclusion not bound by premises, created terms or existentials: enumerate the domain
    vector<char> bound(r.nvars, 0);
    for (auto& a : r.prem)
        for (int x : a.a) bound[x] = 1;
    for (auto& a : r.create) bound[a.a.back()] = 1;
    for (auto& d : r.concl)
        for (int x : d.exvars) bound[x] = 1;
    vector<char> used(r.nvars, 0);
    for (auto& a : r.create)
        for (size_t i = 0; i + 1 < a.a.size(); i++) used[a.a[i]] = 1;
    for (auto& d : r.concl) {
        for (auto& a : d.atoms)
            for (int x : a.a) used[x] = 1;
        for (auto& e : d.eqs) used[e.first] = used[e.second] = 1;
    }
    for (int x = 0; x < r.nvars; x++)
        if (used[x] && !bound[x]) r.domainVars.push_back(x);
    vector<int> cnt(r.nvars, 0);
    for (auto& a : r.prem)
        for (int x : a.a) cnt[x]++;
    for (auto& a : r.create)
        for (int x : a.a) cnt[x]++;
    for (auto& d : r.concl) {
        for (auto& a : d.atoms)
            for (int x : a.a) cnt[x]++;
        for (auto& e : d.eqs) {
            cnt[e.first]++;
            cnt[e.second]++;
        }
    }
    r.singleton.assign(r.nvars, 0);
    for (int x = 0; x < r.nvars; x++) r.singleton[x] = (cnt[x] == 1);
    r.trigger = compiler.addingTrigger;
    r.axiom = compiler.currentAxiom;
    for (auto& kv : vmap) {
        auto it = compiler.currentAbstractions.find(kv.first);
        if (it != compiler.currentAbstractions.end())
            r.abs.push_back({kv.second, it->second});
        else
            r.vars.push_back(kv);
    }
    ruleBase.rules.push_back(r);
    return true;
}

// premise-free equation s = t: choose triggers

// ---------------------------------------------------------------------------------------

void ProverRun::addEquationAxiom(const string& name, const TermP& s, const TermP& t) {
    compiler.addingTrigger = true;
    addEquationRules(name, s, t);
    compiler.addingTrigger = false;
}

// ---------------------------------------------------------------------------------------

// the triggers of an equation s = t over the variables vars: the alternatives (each a list of premises "u exists"
// that bind all of vars), or none (no term binds them all)
vector<vector<FormP>> ProverRun::equationTriggers(const TermP& s, const TermP& t, const set<string>& all) {
    set<string> vs, vt;
    s->variables(vs);
    t->variables(vt);
    auto existsAtom = [](const TermP& u) {   // premise "u exists": u = u
        auto f = make_shared<Formula>();
        f->kind = "eq";
        f->args = {u, u};
        return f;
    };
    auto covers = [&](const set<string>& v) {
        for (auto& x : all)
            if (!v.count(x)) return false;
        return true;
    };
    bool sAll = covers(vs) && !s->isVar, tAll = covers(vt) && !t->isVar;
    if (sAll && !t->isVar && t->occursIn(*s)) return {{existsAtom(s)}};
    if (tAll && !s->isVar && s->occursIn(*t)) return {{existsAtom(t)}};
    if (sAll && tAll) return {{existsAtom(s)}, {existsAtom(t)}};
    if (!sAll && !tAll) return {};
    const TermP& big = sAll ? s : t;
    // cover the variables with maximal proper subterms of `big`
    vector<TermP> subs;
    big->properSubterms(subs);
    vector<pair<set<string>, TermP>> cand;
    for (auto& u : subs) {
        set<string> v;
        u->variables(v);
        if (!v.empty()) cand.push_back({v, u});
    }
    set<string> covered;
    vector<FormP> trig;
    while (!covers(covered)) {
        int best = -1;
        size_t bestGain = 0;
        for (size_t i = 0; i < cand.size(); i++) {
            size_t g = 0;
            for (auto& v : cand[i].first)
                if (all.count(v) && !covered.count(v)) g++;
            if (g > bestGain) {
                bestGain = g;
                best = (int)i;
            }
        }
        if (best < 0) break;
        covered.insert(cand[best].first.begin(), cand[best].first.end());
        trig.push_back(existsAtom(cand[best].second));
    }
    if (covers(covered) && trig.size() >= 1) return {trig};
    return {{existsAtom(big)}};
}

void ProverRun::addEquationRules(const string& name, const TermP& s, const TermP& t) {
    set<string> all;
    s->variables(all);
    t->variables(all);
    auto eqf = make_shared<Formula>();
    eqf->kind = "eq";
    eqf->args = {s, t};
    if (all.empty()) {
        addRule(name, {}, eqf);
        return;
    }
    auto alts = equationTriggers(s, t, all);
    if (alts.empty()) {
        addRule(name, {}, eqf);
        return;
    }   // domain enumeration
    if (alts.size() == 1) {
        addRule(name, alts[0], eqf);
        return;
    }
    for (size_t i = 0; i < alts.size(); i++) addRule(name + "@" + to_string(i + 1), alts[i], eqf);
}

// A conditional equation P1 & .. & Pn => s = t whose premises do not connect the variables of the equation (as
// nonzero(X) & nonzero(Y) => ...) would match every combination of their instances: it also gets the triggers of
// s = t (a term of the equation exists). As the guarded equations, it makes no templates of the term creation
// (buildPremiseTemplates): incomplete, as they are. Returns false if the rule was not added this way.
bool ProverRun::addConditionalEquation(const string& name, const vector<FormP>& prem, const FormP& c) {
    if (c->kind != "eq" || prem.empty()) return false;
    set<string> all;
    c->args[0]->variables(all);
    c->args[1]->variables(all);
    if (all.size() < 2) return false;
    // the variables connected by the premises (union-find over the variables of each premise)
    map<string, string> up;
    function<string(const string&)> find = [&](const string& x) {
        if (!up.count(x)) up[x] = x;
        return up[x] == x ? x : up[x] = find(up[x]);
    };
    for (auto& p : prem) {
        set<string> v;
        for (auto& a : p->args) a->variables(v);
        for (auto& x : v) up[find(x)] = find(*v.begin());
    }
    set<string> comps;
    for (auto& x : all) comps.insert(find(x));
    if (comps.size() < 2) return false;   // the premises join them: no cross product
    auto alts = equationTriggers(c->args[0], c->args[1], all);
    if (alts.empty()) return false;
    for (size_t i = 0; i < alts.size(); i++) {
        vector<FormP> p2 = prem;
        p2.insert(p2.end(), alts[i].begin(), alts[i].end());
        compiler.addingTrigger = true;
        addRule(alts.size() == 1 ? name : name + "@" + to_string(i + 1), p2, c);
        compiler.addingTrigger = false;
    }
    return true;
}

// ---------------------------------------------------------------------------------------

// One axiom: ! [..] : ( prem => concl ) or a conjunction of atoms
void ProverRun::addAxiom(const string& name, FormP f) {
    axiomList.push_back({name, f});
    compiler.currentAxiom = (int)axiomList.size() - 1;
    // ! [..] : ? [X] : (P => Q) with X not in P is P => ? [X] : Q (the domain is not empty)
    for (;;) {
        while (f->kind == "all") f = f->sub[0];
        if (f->kind != "ex" || f->sub[0]->kind != "imp") break;
        set<string> pv;
        function<void(const FormP&)> fv = [&](const FormP& g) {
            for (auto& a : g->args) a->variables(pv);
            for (auto& s : g->sub) fv(s);
        };
        fv(f->sub[0]->sub[0]);
        bool free = false;
        for (auto& v : f->vars)
            if (pv.count(v)) free = true;
        if (free) break;
        auto e = make_shared<Formula>();
        e->kind = "ex";
        e->vars = f->vars;
        e->sub = {f->sub[0]->sub[1]};
        auto i = make_shared<Formula>();
        i->kind = "imp";
        i->sub = {f->sub[0]->sub[0], e};
        f = i;
    }
    if (f->kind == "imp") {
        vector<FormP> prem;
        f->sub[0]->conjuncts(prem);
        FormP c = f->sub[1];
        while (c->kind == "all") c = c->sub[0];
        if (c->kind == "imp") {
            vector<FormP> p2;
            c->sub[0]->conjuncts(p2);
            prem.insert(prem.end(), p2.begin(), p2.end());
            c = c->sub[1];
        }
        bool ok = true;
        for (auto& p : prem)
            if (p->kind == "or" || p->kind == "ex" || p->kind == "not") ok = false;
        if (!ok) {
            return;
        }
        if (addConditionalEquation(name, prem, c)) return;
        addRule(name, prem, c);
        return;
    }
    if (f->kind == "eq") {
        addEquationAxiom(name, f->args[0], f->args[1]);
        return;
    }
    if (f->kind == "and") {   // ! [X] : (s1 = t1 & s2 = t2 & ...): each conjunct on its own (equations become guarded)
        vector<FormP> cs;
        f->conjuncts(cs);
        bool eqs = false;
        for (auto& c : cs)
            if (c->kind == "eq") eqs = true;
        if (eqs) {
            int k = 0;
            for (auto& c : cs) {
                string part = name + "_" + to_string(++k);
                ruleBase.partOfAxiom[part] = ruleBase.partOfAxiom.count(name) ? ruleBase.partOfAxiom[name] : name;
                set<string> vs;
                function<void(const FormP&)> fv = [&](const FormP& g) {
                    for (auto& a : g->args) a->variables(vs);
                    for (auto& s : g->sub) fv(s);
                };
                fv(c);
                FormP q = c;
                if (!vs.empty()) {
                    q = make_shared<Formula>();
                    q->kind = "all";
                    q->vars.assign(vs.begin(), vs.end());
                    q->sub = {c};
                }   // (its variables)
                addAxiom(part, q);
            }
            return;
        }
    }
    if (f->kind == "not") {
        return;
    }
    addRule(name, {}, f);
}

}   // namespace adglib
