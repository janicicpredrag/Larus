// ADGlibPreprocessing.cpp: the transformations of the input: equality given as a predicate, contrapositives, negations, demand-driven specialization (the prover's core, see ADGlibProver.cpp).
#include "ADGlibProverInternal.h"

namespace adglib {

// ------------------------------------------------------------------------------------------------------------------
// Rule-shaped formulas: ! [X..] : (L1 & .. & Lk => M1 | .. | Mm), literals atoms, equations or their negations
class RuleShape {
public:
    vector<string> vars;
    vector<FormP> prem, concl;

    static bool of(const FormP& f, RuleShape& r);   // false: f is not rule-shaped

private:
    static bool isLiteral(const FormP& f);
};

// ---------------------------------------------------------------------------------------

bool RuleShape::isLiteral(const FormP& f) {
    return f->kind == "atom" || f->kind == "eq" ||
           (f->kind == "not" && (f->sub[0]->kind == "atom" || f->sub[0]->kind == "eq"));
}

// ---------------------------------------------------------------------------------------

bool RuleShape::of(const FormP& f0, RuleShape& r) {
    FormP f = f0;
    r = RuleShape();
    while (f->kind == "all") {
        r.vars.insert(r.vars.end(), f->vars.begin(), f->vars.end());
        f = f->sub[0];
    }
    if (f->kind == "imp") {
        vector<FormP> ps;
        f->sub[0]->conjuncts(ps);
        for (auto& p : ps) {
            if (p->kind == "true") continue;
            if (!isLiteral(p)) return false;
            r.prem.push_back(p);
        }
        f = f->sub[1];
        while (f->kind == "all") {
            r.vars.insert(r.vars.end(), f->vars.begin(), f->vars.end());
            f = f->sub[0];
        }
    }
    if (f->kind == "false") return true;
    vector<FormP> ds;
    if (f->kind == "or")
        ds = f->sub;
    else
        ds = {f};
    for (auto& d : ds) {
        if (d->kind == "false") continue;
        if (!isLiteral(d)) return false;
        r.concl.push_back(d);
    }
    return true;
}

// ---------------------------------------------------------------------------------------

void ProverRun::contrapositiveStepInfo(ProofBuilder& P, const ProofBuilder::Step& st, ProofStep& s,
                                       const function<ProofTerm(int)>& pt) {
    size_t d = st.ax.size();
    while (d > 0 && isdigit((unsigned char)st.ax[d - 1])) d--;   // <base>_cp<i>, <base>_cd<i>
    if (d == st.ax.size() || d < 4 || st.ax.compare(d - 3, 2, "_c") != 0 ||
        (st.ax[d - 1] != 'p' && st.ax[d - 1] != 'd'))
        return;
    string baseName = st.ax.substr(0, d - 3);
    int b = -1;
    for (size_t i = 0; i < axiomList.size(); i++)
        if (axiomList[i].first == baseName) {
            b = (int)i;
            break;
        }
    RuleShape r;
    if (b < 0 || !RuleShape::of(axiomList[b].second, r)) return;
    map<string, int> sub;
    for (auto& [x, n] : st.inst) sub[x] = n;
    bool ok = true;
    vector<GroundLiteral> ps, cs;
    for (auto& f : r.prem) P.groundLiterals(f, sub, ps, ok);
    for (auto& f : r.concl) P.groundLiterals(f, sub, cs, ok);
    if (!ok || ps.size() != r.prem.size() || cs.size() != r.concl.size()) return;
    auto fc = [&](const GroundLiteral& L) {
        ProofFact f;
        f.predicate = L.eq ? "=" : L.p;
        for (int x : L.a) f.args.push_back(pt(x));
        return f;
    };
    s.baseLemma = baseName;
    for (auto& L : ps) s.basePremises.push_back(fc(L));
    for (auto& L : cs) s.baseDisjuncts.push_back(fc(L));
}

// ---------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

// Equality given as predicates (as in TPTP's SYN/CLF: p(X,X), symmetry, transitivity and substitution clauses for every
// function and predicate; in many-sorted problems one such predicate per sort): they are replaced by the built-in
// equality and their axioms (valid for =) are dropped. Done for a predicate p (on the inferred sort s of both arguments,
// at most one per sort) only if p is reflexive, symmetric and transitive by its axioms and every argument position of
// sort s of every function and predicate has a substitution axiom. Then p is a congruence on s in every model (an
// unsorted model is a sorted one with every sort the whole domain), and the quotient satisfies the same formulas.
void ProverRun::detectEqualityPredicate(vector<Input>& in) {
    Sorts so(in);
    map<string, int> fsyms, psyms;   // function / predicate symbols with arities
    function<void(const TermP&)> st = [&](const TermP& t) {
        if (!t->isVar && !t->args.empty()) fsyms[t->name] = (int)t->args.size();
        for (auto& a : t->args) st(a);
    };
    function<void(const FormP&)> sf = [&](const FormP& f) {
        if (f->kind == "atom") psyms[f->pred] = (int)f->args.size();
        for (auto& a : f->args) st(a);
        for (auto& s : f->sub) sf(s);
    };
    for (auto& x : in) sf(x.f);
    vector<RuleShape> rs(in.size());
    vector<char> shaped(in.size(), 0);
    for (size_t i = 0; i < in.size(); i++)
        if (in[i].role != "conjecture") shaped[i] = RuleShape::of(in[i].f, rs[i]);
    // candidates: reflexive binary predicates whose two arguments have the same sort
    map<int, vector<string>> bySort;
    for (auto& [p, n] : psyms) {
        if (n != 2) continue;
        int s0 = so.of("P:" + p + "/2:0");
        if (s0 < 0 || s0 != so.of("P:" + p + "/2:1")) continue;
        bool refl = false;
        for (size_t i = 0; i < in.size(); i++)
            if (shaped[i]) {
                auto& r = rs[i];
                if (r.prem.empty() && r.concl.size() == 1 && r.concl[0]->kind == "atom" && r.concl[0]->pred == p &&
                    r.concl[0]->args[0]->isVar && r.concl[0]->args[0]->text() == r.concl[0]->args[1]->text())
                    refl = true;
            }
        if (refl) bySort[s0].push_back(p);
    }
    set<string> sel;
    for (auto& [s, ps] : bySort)
        if (ps.size() == 1) sel.insert(ps[0]);   // (two candidates on one sort: none)
    // validity of a rule for the predicates of sel as =: congruence closure over its terms, their premises as equations
    auto valid = [&](const RuleShape& r, set<string>* cov) -> bool {
        if (r.concl.size() != 1 || r.concl[0]->kind != "atom") return false;
        const FormP& c = r.concl[0];
        vector<FormP> other;
        for (auto& q : r.prem) {
            if (q->kind != "atom") return false;
            if (!sel.count(q->pred)) {
                if (q->pred != c->pred) return false;
                other.push_back(q);
            }
        }
        map<string, string> par;
        map<string, TermP> node;
        function<void(const TermP&)> add = [&](const TermP& t) {
            string k = t->text();
            if (!node.count(k)) {
                node[k] = t;
                par[k] = k;
            }
            for (auto& a : t->args) add(a);
        };
        for (auto& q : r.prem) {
            for (auto& a : q->args) add(a);
        }
        for (auto& a : c->args) add(a);
        function<string(const string&)> fd = [&](const string& k) -> string {
            return par[k] == k ? k : par[k] = fd(par[k]);
        };
        for (auto& q : r.prem)
            if (sel.count(q->pred)) par[fd(q->args[0]->text())] = fd(q->args[1]->text());
        for (bool ch = true; ch;) {
            ch = false;
            for (auto& [k1, t1] : node)
                for (auto& [k2, t2] : node)
                    if (k1 < k2 && !t1->isVar && !t2->isVar && t1->name == t2->name &&
                        t1->args.size() == t2->args.size() && !t1->args.empty() && fd(k1) != fd(k2)) {
                        bool eq = true;
                        for (size_t i = 0; i < t1->args.size(); i++)
                            if (fd(t1->args[i]->text()) != fd(t2->args[i]->text())) eq = false;
                        if (eq) {
                            par[fd(k1)] = fd(k2);
                            ch = true;
                        }
                    }
        }
        auto same = [&](const TermP& a, const TermP& b) { return fd(a->text()) == fd(b->text()); };
        if (sel.count(c->pred)) {
            if (!same(c->args[0], c->args[1])) return false;
            if (cov) {
                auto& a = c->args[0];
                auto& b = c->args[1];   // p(f(x..), f(y..)): the positions of f
                if (!a->isVar && !b->isVar && a->name == b->name && a->args.size() == b->args.size())
                    for (size_t i = 0; i < a->args.size(); i++)
                        if (a->args[i]->text() != b->args[i]->text())
                            cov->insert("F:" + a->name + "/" + to_string(a->args.size()) + ":" + to_string(i));
            }
            return true;
        }
        for (auto& q : other) {
            bool ok = q->args.size() == c->args.size();   // q(x..) & x = y .. => q(y..)
            for (size_t i = 0; ok && i < q->args.size(); i++)
                if (!same(q->args[i], c->args[i])) ok = false;
            if (ok) {
                if (cov)
                    for (size_t i = 0; i < q->args.size(); i++)
                        if (q->args[i]->text() != c->args[i]->text())
                            cov->insert("P:" + c->pred + "/" + to_string(c->args.size()) + ":" + to_string(i));
                return true;
            }
        }
        return false;
    };
    // symmetric and transitive by the rules over p alone (tried on the elements a, b, c)
    auto equivalence = [&](const string& p) {
        vector<RuleShape*> po;
        for (size_t i = 0; i < in.size(); i++)
            if (shaped[i]) {
                auto& r = rs[i];
                bool ok =
                    r.concl.size() == 1 && r.concl[0]->kind == "atom" && r.concl[0]->pred == p && r.vars.size() <= 6;
                for (auto& q : r.prem)
                    if (q->kind != "atom" || q->pred != p) ok = false;
                if (ok) {
                    for (auto& q : r.prem)
                        for (auto& a : q->args)
                            if (!a->isVar) ok = false;
                    for (auto& a : r.concl[0]->args)
                        if (!a->isVar) ok = false;
                }
                if (ok) po.push_back(&r);
            }
        auto closure = [&](set<pair<int, int>> facts) {
            for (int e = 0; e < 3; e++) facts.insert({e, e});
            for (bool ch = true; ch;) {
                ch = false;
                for (auto* r : po) {
                    int n = (int)r->vars.size();
                    long tot = 1;
                    for (int k = 0; k < n; k++) tot *= 3;
                    for (long m = 0; m < tot; m++) {
                        map<string, int> as;
                        long mm = m;
                        for (auto& v : r->vars) {
                            as[v] = (int)(mm % 3);
                            mm /= 3;
                        }
                        bool ok = true;
                        for (auto& q : r->prem)
                            if (!facts.count({as[q->args[0]->name], as[q->args[1]->name]})) {
                                ok = false;
                                break;
                            }
                        if (ok && facts.insert({as[r->concl[0]->args[0]->name], as[r->concl[0]->args[1]->name]}).second)
                            ch = true;
                    }
                }
            }
            return facts;
        };
        return closure({{0, 1}}).count({1, 0}) > 0 && closure({{0, 1}, {1, 2}}).count({0, 2}) > 0;
    };
    for (auto it = sel.begin(); it != sel.end();)
        if (!equivalence(*it))
            it = sel.erase(it);
        else
            ++it;
    // every position of a sort with an equality predicate needs a substitution axiom; otherwise that predicate is kept
    for (bool ch = true; ch && !sel.empty();) {
        ch = false;
        set<string> cov;
        for (size_t i = 0; i < in.size(); i++)
            if (shaped[i]) valid(rs[i], &cov);
        set<int> esorts;
        map<int, string> pOf;
        for (auto& p : sel) {
            int s = so.of("P:" + p + "/2:0");
            esorts.insert(s);
            pOf[s] = p;
        }
        set<int> bad;
        for (auto& [f, n] : fsyms)
            for (int i = 0; i < n; i++) {
                string k = "F:" + f + "/" + to_string(n) + ":" + to_string(i);
                int s = so.of(k);
                if (esorts.count(s) && !cov.count(k)) bad.insert(s);
            }
        for (auto& [q, n] : psyms)
            if (!sel.count(q))
                for (int i = 0; i < n; i++) {
                    string k = "P:" + q + "/" + to_string(n) + ":" + to_string(i);
                    int s = so.of(k);
                    if (esorts.count(s) && !cov.count(k)) bad.insert(s);
                }
        for (int s : bad) {
            sel.erase(pOf[s]);
            ch = true;
        }
    }
    if (sel.empty()) return;
    bool nativeEq = false;
    {
        function<void(const FormP&)> ne = [&](const FormP& f) {
            if (f->kind == "eq") nativeEq = true;
            for (auto& s : f->sub) ne(s);
        };
        for (auto& x : in) ne(x.f);
    }
    function<FormP(const FormP&)> rp = [&](const FormP& f) -> FormP {
        auto g = make_shared<Formula>(*f);
        if (g->kind == "atom" && sel.count(g->pred)) {
            g->kind = "eq";
            g->pred = "";
        }
        for (auto& s : g->sub) {
            s = rp(s);
        }
        return g;
    };
    vector<Input> out;
    int nd = 0;
    for (size_t i = 0; i < in.size(); i++) {
        bool drop = false;
        if (shaped[i]) {
            auto& r = rs[i];
            if (r.prem.empty() && r.concl.size() == 1 && r.concl[0]->kind == "atom" && sel.count(r.concl[0]->pred) &&
                r.concl[0]->args[0]->text() == r.concl[0]->args[1]->text())
                drop = true;
            else if (valid(r, nullptr))
                drop = true;
        }
        if (drop) {
            nd++;
            if (shaped[i]) {
                EqualityPredicateAxiom A;
                A.name = in[i].name;
                A.vars = rs[i].vars;
                for (auto& q : rs[i].prem) A.prem.push_back(rp(q));
                A.concl = rp(rs[i].concl[0]);
                equalityPredicate.axioms.push_back(A);
                equalityPredicate.original.push_back({in[i].name, in[i].f});
            }
            continue;
        }
        Input x = in[i];
        x.f = rp(x.f);
        out.push_back(x);
    }
    in.swap(out);
    // the proofs in terms of the given axioms: for one equality predicate, in a problem without =
    equalityPredicate.on = sel.size() == 1 && !nativeEq;
    equalityPredicate.pred = *sel.begin();
    if (!equalityPredicate.on) {
        equalityPredicate.axioms.clear();
        equalityPredicate.original.clear();
    }
}

// ---------------------------------------------------------------------------------------

// Proof by contradiction with addContrapositives (for problems without a conjecture, e.g. cnf, and for those
// with negation; disjunctions alone are split directly: shorter proofs):
// the negated goal is assumed (a conjecture P => G with an atomic G becomes P & ~G => $false), and for every rule
// L1 & .. & Lk => M1 | .. | Mm the rules "the other literals hold / are false => ~Li" and "=> Mj" are added (only if
// range-restricted). Negated literals become atoms not__p (see negations), so forward chaining also
// reasons backwards from the negated goal, as unit resolution does.
void ProverRun::addContrapositives(vector<Input>& in, bool refutation) {
    bool negation = false;   // negation somewhere (not so in ADGlib, where contrapositives would only cost)
    function<void(const FormP&)> nh = [&](const FormP& f) {
        if (f->kind == "not") negation = true;
        for (auto& s : f->sub) nh(s);
    };
    for (auto& x : in) nh(x.f);
    if (!refutation && !negation) return;
    auto neg = [](const FormP& l) -> FormP {
        if (l->kind == "not") return l->sub[0];
        auto n = make_shared<Formula>();
        n->kind = "not";
        n->sub = {l};
        return n;
    };
    function<void(const TermP&, set<string>&)> tv = [&](const TermP& t, set<string>& s) {
        if (t->isVar) s.insert(t->name);
        for (auto& a : t->args) tv(a, s);
    };
    auto lv = [&](const FormP& l, set<string>& s) {
        const FormP& a = l->kind == "not" ? l->sub[0] : l;
        for (auto& t : a->args) tv(t, s);
    };
    for (auto& x : in)
        if (x.role == "conjecture" && !refutation) {   // the negated goal as an assumption
            Conjecture conj(x.name, x.f);
            vector<string> vars = conj.vars;
            vector<FormP> prem = conj.prem;
            FormP g = conj.goal;
            if (!(g->kind == "atom" || g->kind == "eq")) continue;
            prem.push_back(neg(g));
            auto c = make_shared<Formula>();
            c->kind = "and";
            c->sub = prem;
            auto fl = make_shared<Formula>();
            fl->kind = "false";
            auto i = make_shared<Formula>();
            i->kind = "imp";
            i->sub = {c, fl};
            FormP f = i;
            if (!vars.empty()) {
                auto a = make_shared<Formula>();
                a->kind = "all";
                a->vars = vars;
                a->sub = {i};
                f = a;
            }
            x.f = f;
            proofGoal.negated = true;
        }
    vector<Input> add;
    for (auto& x : in) {
        if (x.role == "conjecture") continue;
        RuleShape r;
        if (!RuleShape::of(x.f, r)) continue;
        size_t k = r.prem.size(), m = r.concl.size();
        if (k + m < 2 || k + m > 8) continue;
        auto addAxiomRule = [&](vector<FormP> ps, FormP c, const string& nm) {
            set<string> pv, cv;
            for (auto& p : ps) lv(p, pv);
            lv(c, cv);
            for (auto& v : cv)
                if (!pv.count(v)) return;   // not range-restricted
            auto a = make_shared<Formula>();
            a->kind = "and";
            a->sub = ps;
            auto i = make_shared<Formula>();
            i->kind = "imp";
            i->sub = {a, c};
            set<string> all(pv);
            vector<string> vs(all.begin(), all.end());
            FormP f = i;
            if (!vs.empty()) {
                auto q = make_shared<Formula>();
                q->kind = "all";
                q->vars = vs;
                q->sub = {i};
                f = q;
            }
            add.push_back({nm, "axiom", f});
        };
        for (size_t i = 0; i < k; i++) {
            vector<FormP> ps;
            for (size_t j = 0; j < k; j++)
                if (j != i) ps.push_back(r.prem[j]);
            for (auto& c : r.concl) ps.push_back(neg(c));
            if (!ps.empty()) addAxiomRule(ps, neg(r.prem[i]), x.name + "_cp" + to_string(i));
        }
        if (m >= 2)
            for (size_t j = 0; j < m; j++) {
                vector<FormP> ps = r.prem;
                for (size_t l = 0; l < m; l++)
                    if (l != j) ps.push_back(neg(r.concl[l]));
                addAxiomRule(ps, r.concl[j], x.name + "_cd" + to_string(j));
            }
    }
    in.insert(in.end(), add.begin(), add.end());
}

// ---------------------------------------------------------------------------------------

// Negation: ~p(t..) becomes the atom not__p(t..), ~(s = t) the atom not__eq(s, t); for every negated
// predicate the axioms p & not__p => $false and the excluded middle p | not__p (split only when nothing else is left)
// are added. Any other negated formula ~F becomes F => $false.
void ProverRun::encodeNegations(vector<Input>& in) {
    signature.relationId("$false", 0, false);   // so that its table exists from the start
    map<string, int> neg;   // negated predicate -> arity
    function<FormP(const FormP&)> nf = [&](const FormP& f) -> FormP {
        if (f->kind == "not") {
            auto& g = f->sub[0];
            if (g->kind == "atom" || g->kind == "eq") {
                auto a = make_shared<Formula>();
                a->kind = "atom";
                a->args = g->args;
                a->pred = g->kind == "eq" ? "not__eq" : "not__" + g->pred;
                neg[g->kind == "eq" ? "=" : g->pred] = (int)g->args.size();
                return a;
            }
            auto i = make_shared<Formula>();
            i->kind = "imp";
            auto fl = make_shared<Formula>();
            fl->kind = "false";
            i->sub = {nf(g), fl};
            return i;
        }
        if (f->sub.empty()) return f;
        auto c = make_shared<Formula>(*f);
        for (auto& s : c->sub) s = nf(s);
        return c;
    };
    for (auto& x : in) x.f = nf(x.f);
    // the negated predicates used: not__p in a premise (or anywhere in the conjecture). For any other p the excluded
    // middle is not needed: its case not__p can only close by p & not__p => $false, i.e. by p, derivable without the split
    set<string> usedNeg;
    function<void(const FormP&, bool)> un = [&](const FormP& f, bool prem) {
        if (f->kind == "atom" && prem && f->pred.rfind("not__", 0) == 0) usedNeg.insert(f->pred);
        if (f->kind == "imp") {
            un(f->sub[0], true);
            un(f->sub[1], prem);
            return;
        }
        for (auto& s : f->sub) un(s, prem);
    };
    for (auto& x : in) un(x.f, x.role == "conjecture");
    for (auto& [p, n] : neg) {
        vector<TermP> vs;
        vector<string> names;
        for (int i = 0; i < n; i++) {
            auto v = make_shared<Term>();
            v->name = "X" + to_string(i);
            v->isVar = true;
            vs.push_back(v);
            names.push_back(v->name);
        }
        auto pos = make_shared<Formula>();
        auto ng = make_shared<Formula>();
        ng->kind = "atom";
        ng->args = vs;
        if (p == "=") {
            pos->kind = "eq";
            pos->args = vs;
            ng->pred = "not__eq";
        } else {
            pos->kind = "atom";
            pos->pred = p;
            pos->args = vs;
            ng->pred = "not__" + p;
        }
        auto wrap = [&](FormP b) {
            if (names.empty()) return b;
            auto a = make_shared<Formula>();
            a->kind = "all";
            a->vars = names;
            a->sub = {b};
            return a;
        };
        auto conj = make_shared<Formula>();
        conj->kind = "and";
        conj->sub = {pos, ng};
        auto imp = make_shared<Formula>();
        imp->kind = "imp";
        auto fl = make_shared<Formula>();
        fl->kind = "false";
        imp->sub = {conj, fl};
        string base = p == "=" ? "eq" : p;
        in.push_back({"neg_elim_" + base, "axiom", wrap(imp)});
        if (usedNeg.count(ng->pred)) {
            auto o = make_shared<Formula>();
            o->kind = "or";
            o->sub = {pos, ng};   // also X = Y | not__eq(X, Y)
            in.push_back({"excluded_middle_" + base, "axiom", wrap(o)});
            ruleBase.excludedMiddleRules.insert("excluded_middle_" + base);
        }
    }
}

// ---------------------------------------------------------------------------------------

// Demand-driven specialization (as magic sets in Datalog), only for problems without equality and without function
// symbols (constants are allowed), where distinct constants stay distinct elements: if every premise (and goal)
// occurrence of p has a constant at some argument position where a Horn rule concluding p(..) has a variable, the rule
// is needed only for those constants and is replaced by its instances. Repeated until nothing changes.
void specializeOnDemand(vector<Input>& in) {
    bool bad = false;
    function<void(const TermP&)> ct = [&](const TermP& u) {
        if (!u->isVar && !u->args.empty()) bad = true;
        for (auto& a : u->args) ct(a);
    };
    function<void(const FormP&)> cf = [&](const FormP& g) {
        if (g->kind == "eq") bad = true;
        for (auto& a : g->args) ct(a);
        for (auto& s : g->sub) cf(s);
    };
    for (auto& x : in) cf(x.f);
    if (bad) return;
    using Pat = vector<string>;   // per argument: a constant, or "" (anything)
    // a Horn rule: variables, premises, one atom as the conclusion
    auto horn = [](const FormP& f0, vector<string>& vars, vector<FormP>& prem, FormP& concl) {
        FormP f = f0;
        vars.clear();
        prem.clear();
        while (f->kind == "all") {
            vars.insert(vars.end(), f->vars.begin(), f->vars.end());
            f = f->sub[0];
        }
        if (f->kind == "imp") {
            f->sub[0]->conjuncts(prem);
            f = f->sub[1];
            while (f->kind == "all") {
                vars.insert(vars.end(), f->vars.begin(), f->vars.end());
                f = f->sub[0];
            }
        }
        concl = f;
        return f->kind == "atom";
    };
    for (int iter = 0; iter < 8; iter++) {
        map<string, set<Pat>> dem;   // predicate -> demanded patterns
        function<void(const FormP&)> addDem = [&](const FormP& g) {
            if (g->kind == "atom") {
                Pat p;
                for (auto& a : g->args) p.push_back(a->isVar ? "" : a->name);
                dem[g->pred + "/" + to_string(g->args.size())].insert(p);
            }
            for (auto& s : g->sub) addDem(s);
        };
        for (auto& x : in) {
            FormP f = x.f;
            while (f->kind == "all") f = f->sub[0];
            if (x.role == "conjecture") {
                if (f->kind == "imp")
                    addDem(f->sub[1]);
                else
                    addDem(f);
                continue;
            }   // the goal
            if (f->kind == "imp") addDem(f->sub[0]);   // premises
            // a premise of a nested implication in a conclusion, or a quantified implication under ?: also demands
            function<void(const FormP&)> nested = [&](const FormP& g) {
                if (g->kind == "imp") addDem(g->sub[0]);
                for (auto& s : g->sub) nested(s);
            };
            if (f->kind == "imp")
                nested(f->sub[1]);
            else
                nested(f);
        }
        vector<Input> out;
        bool changed = false;
        for (auto& x : in) {
            vector<string> vars;
            vector<FormP> prem;
            FormP c;
            if (x.role == "conjecture" || !horn(x.f, vars, prem, c)) {
                out.push_back(x);
                continue;
            }
            string key = c->pred + "/" + to_string(c->args.size());
            auto it = dem.find(key);
            if (it == dem.end()) {
                out.push_back(x);
                continue;
            }
            // specialize only if every pattern fixes some position where the conclusion has a variable
            bool all = true;
            for (auto& p : it->second) {
                bool fixes = false;
                for (size_t i = 0; i < p.size(); i++)
                    if (!p[i].empty() && c->args[i]->isVar) fixes = true;
                if (!fixes) all = false;
            }
            if (!all) {
                out.push_back(x);
                continue;
            }
            changed = true;
            int k = 0;
            for (auto& p : it->second) {
                map<string, string> sub;
                bool ok = true;
                for (size_t i = 0; i < p.size() && ok; i++) {
                    if (p[i].empty()) continue;
                    auto& a = c->args[i];
                    if (!a->isVar) {
                        if (a->name != p[i]) ok = false;
                        continue;
                    }
                    auto s = sub.find(a->name);
                    if (s != sub.end() && s->second != p[i])
                        ok = false;
                    else
                        sub[a->name] = p[i];
                }
                if (!ok) continue;
                function<TermP(const TermP&)> st = [&](const TermP& u) -> TermP {
                    if (u->isVar) {
                        auto s = sub.find(u->name);
                        if (s != sub.end()) {
                            auto v = make_shared<Term>();
                            v->name = s->second;
                            return v;
                        }
                        return u;
                    }
                    auto v = make_shared<Term>(*u);
                    for (auto& a : v->args) a = st(a);
                    return v;
                };
                function<FormP(const FormP&)> sf = [&](const FormP& g) -> FormP {
                    auto h = make_shared<Formula>(*g);
                    for (auto& a : h->args) a = st(a);
                    for (auto& s : h->sub) s = sf(s);
                    return h;
                };
                vector<string> rest;
                for (auto& v : vars)
                    if (!sub.count(v)) rest.push_back(v);
                FormP body;
                if (prem.empty())
                    body = sf(c);
                else {
                    auto cj = make_shared<Formula>();
                    cj->kind = "and";
                    for (auto& q : prem) cj->sub.push_back(sf(q));
                    body = make_shared<Formula>();
                    body->kind = "imp";
                    body->sub = {prem.size() == 1 ? cj->sub[0] : cj, sf(c)};
                }
                if (!rest.empty()) {
                    auto a = make_shared<Formula>();
                    a->kind = "all";
                    a->vars = rest;
                    a->sub = {body};
                    body = a;
                }
                out.push_back({x.name + "@d" + to_string(++k), x.role, body});
            }
        }
        in.swap(out);
        if (!changed) break;
    }
}

}   // namespace adglib
