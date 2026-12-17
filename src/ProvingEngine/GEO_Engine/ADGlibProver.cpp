// ADGlibProver: a forward-chaining prover for coherent logic with equality and function symbols (2026-12-07).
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
// Called through ADGlibProver(options).prove(inputs, name) (ADGlibProver.h); the result is the SZS status (Theorem / GaveUp /
// Timeout / ResourceOut) and the proof as data (foundProof).

// The stages are in ADGlibPreprocessing, ADGlibRuleCompiler, ADGlibSaturation and ADGlibProofExtraction.
#include "ADGlibProverInternal.h"

namespace adglib {

// ------------------------------------------------------------------------------------------------------------------
// The input: the syntax trees of the axioms and the conjecture, given by the caller

// ---------------------------------------------------------------------------------------

TermP Term::constant(const string& name) {
    auto t = make_shared<Term>();
    t->name = name;
    return t;
}

// ---------------------------------------------------------------------------------------

string Term::text(const char* sep) const {
    if (args.empty()) return name;
    string s = name + "(";
    for (size_t i = 0; i < args.size(); i++) s += (i ? sep : "") + args[i]->text(sep);
    return s + ")";
}

// ---------------------------------------------------------------------------------------

bool Term::hasVariable() const {
    if (isVar) return true;
    for (auto& s : args)
        if (s->hasVariable()) return true;
    return false;
}

// ---------------------------------------------------------------------------------------

void Term::variables(set<string>& out) const {
    if (isVar) out.insert(name);
    for (auto& s : args) s->variables(out);
}

// ---------------------------------------------------------------------------------------

void Term::leaves(set<string>& out) const {
    if (args.empty())
        out.insert(name);
    else
        for (auto& u : args) u->leaves(out);
}

// ---------------------------------------------------------------------------------------

bool Term::sameAs(const Term& b) const {
    if (isVar != b.isVar || name != b.name || args.size() != b.args.size()) return false;
    for (size_t i = 0; i < args.size(); i++)
        if (!args[i]->sameAs(*b.args[i])) return false;
    return true;
}

// ---------------------------------------------------------------------------------------

bool Term::occursIn(const Term& big) const {
    if (sameAs(big)) return true;
    for (auto& s : big.args)
        if (occursIn(*s)) return true;
    return false;
}

// ---------------------------------------------------------------------------------------

void Term::properSubterms(vector<TermP>& out) const {
    for (auto& a : args)
        if (!a->isVar) {
            out.push_back(a);
            a->properSubterms(out);
        }
}

// ---------------------------------------------------------------------------------------

TermP Term::copy() const {
    auto u = make_shared<Term>(*this);
    for (auto& a : u->args) a = a->copy();
    return u;
}

// ---------------------------------------------------------------------------------------

TermP Term::substitute(const map<string, string>& m) const {
    if (args.empty()) {
        auto it = m.find(name);
        return it == m.end() ? make_shared<Term>(*this) : constant(it->second);
    }
    auto r = make_shared<Term>();
    r->name = name;
    for (auto& u : args) r->args.push_back(u->substitute(m));
    return r;
}

// ---------------------------------------------------------------------------------------

void Formula::conjuncts(vector<FormP>& out) {
    if (kind == "and")
        for (auto& s : sub) s->conjuncts(out);
    else
        out.push_back(shared_from_this());
}

// ---------------------------------------------------------------------------------------

FormP Formula::copy() const {
    auto g = make_shared<Formula>(*this);
    for (auto& a : g->args) a = a->copy();
    for (auto& h : g->sub) h = h->copy();
    return g;
}

// ---------------------------------------------------------------------------------------

Conjecture::Conjecture(const string& n, const FormP& f0) : name(n) {
    FormP f = f0;
    while (f->kind == "all") {
        vars.insert(vars.end(), f->vars.begin(), f->vars.end());
        f = f->sub[0];
    }
    goal = f;
    // (! [X] : P) => Q with X free in Q (a misplaced parenthesis, read as intended): ! [X] : (P => Q)
    if (f->kind == "imp" && f->sub[0]->kind == "all") {
        FormP p = f->sub[0];
        while (p->kind == "all") {
            vars.insert(vars.end(), p->vars.begin(), p->vars.end());
            p = p->sub[0];
        }
        set<string> vs(vars.begin(), vars.end());   // the goal was parsed outside the quantifier: its X are constants
        function<TermP(const TermP&)> tv = [&](const TermP& u) -> TermP {
            auto v = make_shared<Term>(*u);
            if (!v->isVar && v->args.empty() && vs.count(v->name)) {
                v->isVar = true;
            }
            for (auto& a : v->args) a = tv(a);
            return v;
        };
        function<FormP(const FormP&)> fv = [&](const FormP& g) -> FormP {
            auto h = make_shared<Formula>(*g);
            for (auto& a : h->args) {
                a = tv(a);
            }
            for (auto& s : h->sub) s = fv(s);
            return h;
        };
        p->conjuncts(prem);
        goal = fv(f->sub[1]);
        return;
    }
    // P1 => (! [Z] : (P2 => G)): the premises P1, P2 and the goal G over the constants X.., Z..
    // ? [X] : (P => G) with X not in P: P => ? [X] : G (the domain is not empty)
    for (;;) {
        if (goal->kind == "all") {
            vars.insert(vars.end(), goal->vars.begin(), goal->vars.end());
            goal = goal->sub[0];
            continue;
        }
        if (goal->kind == "imp") {
            goal->sub[0]->conjuncts(prem);
            goal = goal->sub[1];
            continue;
        }
        if (goal->kind == "ex" && goal->sub[0]->kind == "imp") {
            set<string> pv;
            function<void(const FormP&)> fv = [&](const FormP& g) {
                for (auto& a : g->args) a->variables(pv);
                for (auto& s : g->sub) fv(s);
            };
            fv(goal->sub[0]->sub[0]);
            bool free = false;
            for (auto& v : goal->vars)
                if (pv.count(v)) free = true;
            if (free) break;
            goal->sub[0]->sub[0]->conjuncts(prem);
            auto e = make_shared<Formula>();
            e->kind = "ex";
            e->vars = goal->vars;
            e->sub = {goal->sub[0]->sub[1]};
            goal = e;
            continue;
        }
        break;
    }
}

// ---------------------------------------------------------------------------------------

// the figure of the premises, before proving (its time does not count); returns "" if it was made, else the reason
string ProverRun::makeFigure(const vector<Input>& in, const string& base, const FigRules& rules) {
    string dir = figureDir.empty() ? "." : figureDir;
    string err = "no conjecture";
    for (auto& x : in)
        if (x.role == "conjecture") {
            Conjecture c(x.name, x.f);
            err = fig::FigureMaker().make(x.name, c.vars, c.prem, c.goal, rules, dir, base);
        }
    if (!err.empty()) fprintf(stderr, "figure: not made (%s)\n", err.c_str());
    printf("%% figure: %s\n", err.empty() ? "ok" : "FAILED");
    limits.startTime = chrono::steady_clock::now();
    return err;
}

// ---------------------------------------------------------------------------------------

// the conjecture: its variables become fresh constants, its premises are asserted, its goal(s) recorded and their
// terms created; returns false if there is no conjecture
bool ProverRun::loadConjecture(Saturation& S, const vector<Input>& in, Sorts& sorts, vector<Goal>& goals,
                               vector<int>& gconst) {
    bool found = false;
    for (auto& x : in) {
        if (x.role != "conjecture") continue;
        found = true;
        conjecture = Conjecture(x.name, x.f);
        vector<string> vars = conjecture.vars;
        vector<FormP> prem = conjecture.prem;
        FormP g = conjecture.goal;
        // ground the variables: fresh domain elements
        int fi = (int)(&x - &in[0]);
        for (auto& v : vars) {
            int e = S.fresh(0, 1, sorts.of("V" + to_string(fi) + ":" + v));
            S.domain.push_back(e);
            gconst.push_back(e);
            if (buildProof) {
                ElementDefinition D;
                D.kind = 0;
                D.name = "p_" + v;
                for (auto& c : D.name) c = (char)tolower(c);
                signature.defineElement(e, D);
            }
        }
        // premises: a rule without premises over the constants = a rule whose variables are pre-bound; fired now
        Rule pr;
        pr.name = x.name + "_premises";
        map<string, int> vm;
        for (size_t i = 0; i < vars.size(); i++) vm[vars[i]] = (int)i;
        pr.nvars = (int)vars.size();
        auto conj = make_shared<Formula>();
        conj->kind = "and";
        conj->sub = prem;
        addConclusion(pr, vm, conj);
        S.initTables(signature);
        vector<int> b(pr.nvars, -1);
        for (size_t i = 0; i < vars.size(); i++) b[i] = gconst[i];
        S.level = 1 << 20;
        fireIfNew(S, pr, b, pr.concl[0]);
        S.level = 1;
        if (pr.concl[0].isFalse)
            S.insertPred(signature.relationId("$false", 0, false), {});   // a premise $false: a contradiction
        // goal(s)
        Rule gr;
        gr.nvars = (int)vars.size();
        map<string, int> gm = vm;
        compiler.conclusionIgnored = false;
        addConclusion(gr, gm, g);
        if (compiler.conclusionIgnored) compiler.goalUnsupported = true;
        for (auto& D : gr.concl) {
            if (D.isFalse) continue;   // a $false goal: only a contradiction proves it
            Goal G;
            G.create = gr.create;
            G.atoms = D.atoms;
            G.eqs = D.eqs;
            G.nvars = gr.nvars;
            goals.push_back(G);
        }
        // create the goal's terms (they may trigger rules)
        vector<int> gb(gr.nvars, -1);
        for (size_t i = 0; i < vars.size(); i++) gb[i] = gconst[i];
        S.initTables(signature);
        for (auto& a : gr.create) {
            vector<int> args;
            bool ok = true;
            for (size_t i = 0; i + 1 < a.a.size(); i++) {
                if (gb[a.a[i]] < 0) ok = false;
                args.push_back(gb[a.a[i]]);
            }
            if (ok) gb[a.a.back()] = S.insertFun(a.rel, args, -1);
        }   // (not over existential goal variables)
        for (auto& G : goals) {
            bool open = false;
            for (auto& a : G.create)
                for (size_t i = 0; i + 1 < a.a.size(); i++)
                    if (gb[a.a[i]] < 0) open = true;   // (nested goal terms are not open)
            if (open) ruleBase.existentialGoalTerms.push_back(G.create);
        }
    }
    return found;
}

// ---------------------------------------------------------------------------------------

// the axioms (all but the conjecture) become rules; with sine > 0, only those selected by SInE (Hoder & Voronkov):
// an axiom is triggered by its rarest symbols (occurrence count at most sine times the least count of its symbols);
// starting from the symbols of the conjecture (and of the hypotheses, always kept), the axioms triggered by a selected
// symbol are selected, and their symbols too, for sineDepth steps (0: until the fixpoint). Incomplete.
void ProverRun::addAxioms(const vector<Input>& in, double sine, int sineDepth) {
    vector<char> sel(in.size(), sine <= 0);
    if (sine > 0) {
        vector<set<string>> sy(in.size());
        map<string, int> occ;
        set<string> D;
        function<void(const TermP&, set<string>&)> ts = [&](const TermP& u, set<string>& s) {
            if (u->isVar) return;
            s.insert(u->name);
            for (auto& v : u->args) ts(v, s);
        };
        function<void(const FormP&, set<string>&)> fs = [&](const FormP& f, set<string>& s) {
            if (f->kind == "atom") s.insert(f->pred);
            for (auto& u : f->args) ts(u, s);
            for (auto& g : f->sub) fs(g, s);
        };
        for (size_t i = 0; i < in.size(); i++) {
            fs(in[i].f, sy[i]);
            if (in[i].role == "conjecture" || in[i].role == "hypothesis") {
                sel[i] = 1;
                D.insert(sy[i].begin(), sy[i].end());
            } else
                for (auto& s : sy[i]) occ[s]++;
        }
        map<string, vector<int>> trig;
        for (size_t i = 0; i < in.size(); i++)
            if (!sel[i]) {
                if (sy[i].empty()) {
                    sel[i] = 1;
                    continue;
                }
                int mn = INT_MAX;
                for (auto& s : sy[i]) mn = min(mn, occ[s]);
                for (auto& s : sy[i])
                    if (occ[s] <= sine * mn) trig[s].push_back((int)i);
            }
        set<string> frontier = D;
        int depth = 0;
        while (!frontier.empty() && (sineDepth == 0 || depth < sineDepth)) {
            set<string> nf;
            for (auto& s : frontier)
                for (int i : trig[s])
                    if (!sel[i]) {
                        sel[i] = 1;
                        for (auto& u : sy[i])
                            if (!D.count(u)) {
                                D.insert(u);
                                nf.insert(u);
                            }
                    }
            frontier.swap(nf);
            depth++;
        }
        int n = 0, all = 0;
        for (size_t i = 0; i < in.size(); i++)
            if (in[i].role != "conjecture") {
                all++;
                n += sel[i];
            }
        cerr << "SInE (tolerance " << sine << "): " << n << " of " << all << " axioms selected" << endl;
        if (getenv("GEO_SINE_DUMP"))
            for (size_t i = 0; i < in.size(); i++)
                if (in[i].role != "conjecture") cerr << "SINE " << (sel[i] ? "in " : "out ") << in[i].name << endl;
    }
    for (size_t i = 0; i < in.size(); i++)
        if (in[i].role != "conjecture" && sel[i]) addAxiom(in[i].name, in[i].f);
}

// ---------------------------------------------------------------------------------------

// the sorts of the argument and result positions of the relations (signature.argumentSorts), also for terms created before they were known
void ProverRun::assignSorts(Saturation& S, Sorts& sorts) {
    signature.argumentSorts.assign(signature.relations.size(), {});
    for (size_t r = 0; r < signature.relations.size(); r++) {
        int n = signature.relations[r].isFun ? signature.relations[r].arity - 1 : signature.relations[r].arity;
        string base = (signature.relations[r].isFun ? "F:" : "P:") + signature.relations[r].name + "/" + to_string(n);
        for (int i = 0; i < n; i++) signature.argumentSorts[r].push_back(sorts.of(base + ":" + to_string(i)));
        if (signature.relations[r].isFun) signature.argumentSorts[r].push_back(sorts.of(base + ":out"));
    }
    for (int x = 0; x < (int)S.parent.size(); x++)
        if (S.esort[x] < 0) {
            for (size_t r = 0; r < signature.relations.size(); r++)
                if (signature.relations[r].isFun) {
                    Table& T = S.tables[r];
                    for (size_t k = 0; k < T.size(); k++)
                        if (T.at(k, T.arity - 1) == x) S.esort[x] = signature.argumentSorts[r].back();
                }
        }
}

// ---------------------------------------------------------------------------------------

// the rules before the search: premise templates, the first level, postponement bounds
void ProverRun::prepareRules(Saturation& S) {
    buildPremiseTemplates();
    createTermsUpToWeight(S, 1);
    // Postponement. A conclusion term f(..) heavier than the level cannot exist yet unless the problem itself has an
    // f-term at least as heavy; until the level reaches the lower bound of such a term, every firing of the rule would be
    // blocked, so the rule is not matched at all (and is matched in full once eligible). This only delays rules: the
    // search stays complete.
    vector<int> initW(signature.relations.size(), 0);
    for (size_t r = 0; r < signature.relations.size(); r++)
        if (signature.relations[r].isFun) {
            Table& T = S.tables[r];
            for (size_t k = 0; k < T.size(); k++) {
                int w = 1;
                for (int c = 0; c + 1 < T.arity; c++) w += S.weight[S.find(T.at(k, c))];
                initW[r] = max(initW[r], w);
            }
        }
    for (auto& R : ruleBase.rules) {
        map<int, int> w;
        int mx = 0;   // lower bounds: premise variables weigh >= 1, created outputs as computed
        for (auto& a : R.create) {
            int s = 1;
            for (size_t i = 0; i + 1 < a.a.size(); i++) s += w.count(a.a[i]) ? w[a.a[i]] : 1;
            w[a.a.back()] = s;
            if (s > initW[a.rel]) mx = max(mx, s);
        }
        R.minCreateW = mx;
    }
}

// ---------------------------------------------------------------------------------------

// One complete strategy: the level rises without bound. Without case splits the search simply continues; with case
// splits, the search is restarted with a higher cap (iterative deepening), so no open branch starves the others.
Result ProverRun::search(Saturation& S, vector<Goal>& goals, vector<int>& gconst) {
    Saturation S0 = S;
    Result r;
    int cap = limits.firstLevelCap;
    size_t log0 =
        searchTree.firingLog.size();   // proofs: a restart forgets the firings and the tree of the previous attempt
    char* reserve = new char[64 << 20];   // freed when memory runs out, so the result can still be reported
    try {
        for (;;) {
            searchTree.caseSplitUsed = false;
            r = saturate(S, goals, gconst, 0, cap);
            if (r != (Result)OPEN) break;
            cap += limits.levelCapStep;
            if (searchTree.caseSplitUsed) {
                S = S0;
                if (buildProof) {
                    searchTree.firingLog.resize(log0);
                    searchTree.cases.assign(1, CaseNode());
                    searchTree.currentCase = 0;
                }
            }
        }
    } catch (const bad_alloc&) {
        delete[] reserve;
        reserve = nullptr;
        r = RESOURCE;
    }
    delete[] reserve;
    return r;
}

// ---------------------------------------------------------------------------------------

GeoResult ProverRun::run(vector<Input> in, const string& base, const GeoOptions& o) {
    limits.startTime = chrono::steady_clock::now();
    limits.timeLimit = o.timeLimit;
    buildProof = o.proof || !o.proofFile.empty();
    proofFile = o.proofFile;
    exportProof = o.exportProof;
    figureDir = o.figDir;
    figureOnly = o.figOnly;
    GeoResult res;
    bool refutation = true;
    for (auto& x : in)
        if (x.role == "conjecture") refutation = false;
    bool clauses = any_of(in.begin(), in.end(), [](const Input& x) { return x.clause; });
    if (refutation) {
        auto fl = make_shared<Formula>();
        fl->kind = "false";
        in.push_back({"refutation", "conjecture", fl});
    }   // no conjecture: derive $false
    detectEqualityPredicate(in);
    addContrapositives(in, refutation);
    encodeNegations(in);
    specializeOnDemand(in);
    if (!figureDir.empty() || figureOnly) {
        res.figureError = makeFigure(in, base, o.figRules);
        if (figureOnly) return res;
    }
    Sorts sorts(in);
    Saturation S;
    S.prover = this;
    vector<Goal> goals;
    vector<int> gconst;
    bool hasConj = loadConjecture(S, in, sorts, goals, gconst);
    if (hasConj && S.domain.empty()) {   // the domain is not empty (proofs: the element DOMAIN_ELEMENT)
        int e = S.fresh(0);
        S.domain.push_back(e);
        S.initTables(signature);
        if (buildProof) {
            ElementDefinition D;
            D.kind = 0;
            D.name = DOMAIN_ELEMENT;
            signature.defineElement(e, D);
        }
    }
    addAxioms(in, o.sine, o.sineDepth);
    S.initTables(
        signature);   // premises may also be given as hypothesis/axiom ground facts (handled as rules without premises)
    if (!hasConj) {
        res.status = "Error: no conjecture";
        return res;
    }
    if (compiler.goalUnsupported) {   // the goal has a part the prover cannot express (e.g. <=>): no claim at all
        res.status = "Inappropriate";
        cerr << "the conjecture's goal is not coherent (e.g. <=>, a nested quantifier or implication)" << endl;
        return res;
    }
    assignSorts(S, sorts);
    {
        set<int> ss;
        for (auto& v : signature.argumentSorts)
            for (int s : v)
                if (s >= 0) ss.insert(s);
        signature.matchOverAllElements = ss.size() <= 1 || refutation;
    }   // refutation: no conjecture constants
    prepareRules(S);
    // backjumping needs labels only if some rule can split (a disjunction or an excluded middle)
    searchTree.trackLabels = false;
    for (auto& R : ruleBase.rules)
        if (R.concl.size() > 1) searchTree.trackLabels = true;
    if (searchTree.trackLabels)
        for (auto& T : S.tables) T.caseLabels.resize(T.size(), 0);   // (tuples so far: no splits yet)
    Result r;
    bool canSplit = false;
    for (auto& R : ruleBase.rules)
        if (R.concl.size() > 1) canSplit = true;
    if (!canSplit)
        r = search(S, goals, gconst);   // (a thread costs about 5%: its memory allocation is slower)
    else {   // the search on a thread with a 1 GB stack: case splits may nest thousands deep (each case adds a fact)
        struct A {
            ProverRun* run;
            Saturation* S;
            vector<Goal>* g;
            vector<int>* c;
            Result r;
        } a{this, &S, &goals, &gconst, TIMEOUT};
        pthread_attr_t at;
        pthread_attr_init(&at);
        pthread_attr_setstacksize(&at, (size_t)1 << 30);
        pthread_t th;
        auto fn = [](void* p) -> void* {
            A* x = (A*)p;
            x->r = x->run->search(*x->S, *x->g, *x->c);
            return nullptr;
        };
        if (pthread_create(&th, &at, fn, &a) == 0) {
            pthread_join(th, nullptr);
            r = a.r;
        } else
            r = search(S, goals, gconst);
        pthread_attr_destroy(&at);
    }
    const char* st = r == PROVED      ? (refutation ? (clauses ? "Unsatisfiable" : "ContradictoryAxioms") : "Theorem")
                     : r == SATURATED ? "GaveUp"
                     : r == TIMEOUT   ? "Timeout"
                                      : "ResourceOut";
    res.status = st;
    res.seconds = limits.elapsedSeconds();
    if (buildProof && r == PROVED) {
        string proofErr = writeProof(S);
        if (!proofErr.empty()) fprintf(stderr, "proof: not written (%s)\n", proofErr.c_str());
    }
    if (proofFound) res.proof = make_shared<Proof>(foundProof);
    return res;
}

// The prover's entry point: all the axioms; after ResourceOut or GaveUp (incomplete with fewer axioms or not),
// the axioms selected by SInE with the tolerance o.sineFallback, in the remaining time (o.sine > 0: only SInE)
GeoResult ADGlibProver::prove(vector<Input> in, const string& base) const {
    const GeoOptions& o = options;
    auto t0 = chrono::steady_clock::now();
    vector<Input> again;
    for (auto& x : in) again.push_back({x.name, x.role, x.f->copy()});   // (a run changes its inputs)
    GeoResult r = ProverRun().run(in, base, o);
    if (o.sine > 0 || o.sineFallback <= 0 || o.figOnly || (r.status != "ResourceOut" && r.status != "GaveUp")) return r;
    double left = o.timeLimit - chrono::duration<double>(chrono::steady_clock::now() - t0).count();
    if (left < 1) return r;
    cerr << r.status << " with all the axioms; SInE in the remaining " << left << " s" << endl;
    GeoOptions o2 = o;
    o2.sine = o.sineFallback;
    o2.timeLimit = left;
    o2.figDir = "";   // (the figure is made)
    GeoResult r2 = ProverRun().run(again, base, o2);
    r2.seconds = chrono::duration<double>(chrono::steady_clock::now() - t0).count();
    r2.figureError = r.figureError;
    return r2;
}

}   // namespace adglib
