// ADGlibProofExtraction.cpp: the proof from the log of firings: a congruence closure with a proof forest, the case tree, foundProof (the prover's core, see ADGlibProver.cpp).
#include "ADGlibProverInternal.h"

namespace adglib {

// ---------------------------------------------------------------------------------------

int ProofBuilder::makeTerm(const string& f, const vector<int>& k) {
    auto key = make_pair(f, k);
    auto it = termIndex.find(key);
    if (it != termIndex.end()) return it->second;
    nodes.push_back({f, k});
    int n = (int)nodes.size() - 1;
    termIndex[key] = n;
    classParent.push_back(n);
    proofParent.push_back(-1);
    proofEdge.push_back(-1);
    added.push_back(0);
    uses.emplace_back();
    return n;
}

// ---------------------------------------------------------------------------------------

int ProofBuilder::find(int x) {
    while (classParent[x] != x) {
        classParent[x] = classParent[classParent[x]];
        x = classParent[x];
    }
    return x;
}

// ---------------------------------------------------------------------------------------

pair<string, vector<int>> ProofBuilder::key(int n) {
    vector<int> k;
    for (int c : nodes[n].args) k.push_back(find(c));
    return {nodes[n].functor, k};
}

// ---------------------------------------------------------------------------------------

void ProofBuilder::addTerm(int n) {
    if (added[n]) {
        return;
    }
    for (int c : nodes[n].args) addTerm(c);
    added[n] = 1;
    auto k = key(n);
    auto it = signatureTable.find(k);
    if (it != signatureTable.end() && find(it->second) != find(n))
        queue.push_back({n, it->second, -1});
    else if (it == signatureTable.end())
        signatureTable[k] = n;
    for (int c : nodes[n].args) uses[find(c)].push_back(n);
    flushPending();
}

// ---------------------------------------------------------------------------------------

void ProofBuilder::reroot(int x) {
    int prev = -1, pe = -1, cur = x;
    while (cur != -1) {
        int nx = proofParent[cur], e = proofEdge[cur];
        proofParent[cur] = prev;
        proofEdge[cur] = pe;
        prev = cur;
        pe = e;
        cur = nx;
    }
}

// ---------------------------------------------------------------------------------------

void ProofBuilder::merge(int a, int b, int inst) {
    queue.push_back({a, b, inst});
    flushPending();
}

// ---------------------------------------------------------------------------------------

void ProofBuilder::flushPending() {
    while (!queue.empty()) {
        auto [a, b, inst] = queue.back();
        queue.pop_back();
        int ra = find(a), rb = find(b);
        if (ra == rb) continue;
        reroot(a);
        edges.push_back({a, b, inst, seq++});
        proofParent[a] = b;
        proofEdge[a] = (int)edges.size() - 1;
        if (uses[ra].size() > uses[rb].size()) swap(ra, rb);
        classParent[ra] = rb;
        for (int p : uses[ra]) {
            auto k = key(p);
            auto it = signatureTable.find(k);
            if (it != signatureTable.end()) {
                if (find(it->second) != find(p)) queue.push_back({p, it->second, -1});
            } else
                signatureTable[k] = p;
        }
        uses[rb].insert(uses[rb].end(), uses[ra].begin(), uses[ra].end());
        uses[ra].clear();
    }
}

// ---------------------------------------------------------------------------------------

// replay one instance: add its terms, then assert its conclusion
void ProofBuilder::replayFiring(int k) {
    LemmaInstance& I = lemmaInstances[k];
    for (auto* v : {&I.prem, &I.concl})
        for (auto& L : *v)
            for (int n : L.a) addTerm(n);
    I.seqAt = seq;
    for (auto& L : I.concl) {
        if (L.eq)
            merge(L.a[0], L.a[1], k);
        else {
            facts.push_back({L.p, L.a, k, seq++});
            byPred[L.p].push_back((int)facts.size() - 1);
        }
    }
}

// ---------------------------------------------------------------------------------------

string ProofBuilder::fmt(int n, const string& sep) {
    string s = nodes[n].functor;
    if (nodes[n].args.empty()) return s;
    s += "(";
    for (size_t i = 0; i < nodes[n].args.size(); i++) {
        s += (i ? sep : "") + fmt(nodes[n].args[i], sep);
    }
    return s + ")";
}

// ---------------------------------------------------------------------------------------

string ProofBuilder::statementOf(const GroundLiteral& L) {
    if (L.eq) return esc(fmt(L.a[0]) + " = " + fmt(L.a[1]));
    if (L.p == "$false") return "\\bot";
    string s = L.p + "(";
    for (size_t i = 0; i < L.a.size(); i++) s += (i ? ", " : "") + fmt(L.a[i]);
    return esc(s + ")");
}

// ---------------------------------------------------------------------------------------

GroundLiteral ProofBuilder::eqLit(int a, int b) {
    GroundLiteral L;
    L.eq = true;
    L.a = {a, b};
    return L;
}

// ---------------------------------------------------------------------------------------

void ProofBuilder::useAxiom(const string& name, const string& text) {
    if (prover->equalityPredicate.on &&
        (name == "eq_reflx" || name == "eq_symm" || name == "eq_sub1" || prover->equalityPredicate.builtin.count(name)))
        return;   // (the given axioms instead)
    if (axSeen.insert(name).second) {
        axOrder.push_back(name);
        axText[name] = text;
    }
}

// ---------------------------------------------------------------------------------------

void ProofBuilder::emitStep(const GroundLiteral& L, const vector<string>& from, const string& ax,
                            const vector<pair<string, int>>& inst, int instId) {
    string s = statementOf(L);
    if (done.count(s)) {
        return;
    }
    if (prover->equalityPredicate.on &&
        (ax == "eq_reflx" || ax == "eq_symm" || ax == "eq_sub1" || prover->equalityPredicate.builtin.count(ax))) {
        vector<GroundLiteral> g;
        for (auto& f : from) {
            auto it = litOf.find(f);
            if (it != litOf.end()) g.push_back(it->second);
        }
        if (!emitGiven(L, g, 2) && prover->equalityPredicate.err.empty())
            prover->equalityPredicate.err = "the step " + s + " (" + ax + ") is not derived from the given axioms of " +
                                            prover->equalityPredicate.pred;
        return;
    }
    done.insert(s);
    litOf[s] = L;
    string l = "\\proofstep{0}{$" + s + "$ ({\\scriptsize by MP, ";
    if (!from.empty()) {
        l += "from ";
        for (size_t i = 0; i < from.size(); i++) l += (i ? ", " : "") + string("$") + from[i] + "$";
        l += " ";
    }
    l += "using axiom " + esc(ax);
    if (!inst.empty()) {
        l += "; instantiation: ";
        for (size_t i = 0; i < inst.size(); i++)
            l += (i ? ",  " : "") + string("$") + inst[i].first + "$ $\\mapsto$  $" + esc(fmt(inst[i].second, ",")) +
                 "$";
    }
    steps.push_back({L, s, ax, l + "}) }", from, inst, instId});
}

// ---------------------------------------------------------------------------------------

// keep only the steps the goal depends on (every step is derived on demand, but this guarantees it)
void ProofBuilder::prune(const vector<string>& goals) {
    map<string, int> at;
    for (size_t i = 0; i < steps.size(); i++) at[steps[i].stmt] = (int)i;
    vector<char> need(steps.size(), 0);
    vector<int> st;
    for (auto& g : goals)
        if (at.count(g)) st.push_back(at[g]);
    while (!st.empty()) {
        int i = st.back();
        st.pop_back();
        if (need[i]) continue;
        need[i] = 1;
        for (auto& f : steps[i].from)
            if (at.count(f)) st.push_back(at[f]);
    }
    vector<Step> s2;
    for (size_t i = 0; i < steps.size(); i++)
        if (need[i]) s2.push_back(steps[i]);
    pruned = steps.size() - s2.size();
    steps.swap(s2);
}

// ---------------------------------------------------------------------------------------

bool ProofBuilder::proveLit(const GroundLiteral& L, int limit) {
    return L.eq ? proveEq(L.a[0], L.a[1], limit) : proveAtom(L.p, L.a, limit);
}

// ---------------------------------------------------------------------------------------

bool ProofBuilder::proveAtom(const string& p, const vector<int>& a, int limit) {
    GroundLiteral G;
    G.p = p;
    G.a = a;
    if (done.count(statementOf(G))) return true;
    int best = -1;
    for (int fi : byPred[p]) {
        Fact& F = facts[fi];
        if (F.seq >= limit) continue;
        bool ok = true;
        for (size_t i = 0; i < a.size(); i++)
            if (find(F.a[i]) != find(a[i])) {
                ok = false;
                break;
            }
        if (ok)
            for (size_t i = 0; i < a.size(); i++)
                if (pathMaxSeq(F.a[i], a[i]) >= limit) {
                    ok = false;
                    break;
                }   // equal already then
        if (ok) {
            best = fi;
            break;
        }
    }
    if (best < 0) {
        err = "no fact for " + statementOf(G);
        return false;
    }
    Fact F = facts[best];
    if (!proveLemmaInstance(F.inst)) return false;
    vector<int> cur = F.a;
    for (size_t i = 0; i < a.size(); i++)
        if (cur[i] != a[i]) {
            if (!proveEq(cur[i], a[i], limit)) return false;
            vector<int> nx = cur;
            nx[i] = a[i];
            GroundLiteral A;
            A.p = p;
            A.a = cur;
            GroundLiteral B;
            B.p = p;
            B.a = nx;
            string ax = subName(p + "_sub" + to_string(i));
            subAxiom(ax, p, (int)a.size(), (int)i, false);
            vector<pair<string, int>> inst;
            for (size_t j = 0; j < a.size(); j++) inst.push_back({letter((int)j), cur[j]});
            inst.push_back({"X", a[i]});
            emitStep(B, {statementOf(eqLit(cur[i], a[i])), statementOf(A)}, ax, inst);
            cur = nx;
        }
    return true;
}

// ---------------------------------------------------------------------------------------

string ProofBuilder::subName(string n) {   // generated substitution axioms must not clash with input axioms
    for (;;) {
        bool clash = false;
        for (auto& a : prover->axiomList)
            if (a.first == n) {
                clash = true;
                break;
            }
        if (!clash) return n;
        n += "x";
    }
}

// ---------------------------------------------------------------------------------------

string ProofBuilder::letter(int j) {
    string L = "ABCDEFGHIJKLMNOPQRSTUVWYZ";
    return string(1, L[j % L.size()]);
}

// ---------------------------------------------------------------------------------------

bool ProofBuilder::matchTerm(const TermP& t, int n, map<string, int>& b) {
    if (t->isVar) {
        auto it = b.find(t->name);
        if (it != b.end()) return it->second == n;
        b[t->name] = n;
        return true;
    }
    if (nodes[n].functor != t->name || nodes[n].args.size() != t->args.size()) return false;
    for (size_t i = 0; i < t->args.size(); i++)
        if (!matchTerm(t->args[i], nodes[n].args[i], b)) return false;
    return true;
}

// ---------------------------------------------------------------------------------------

// L from the facts given, by one given axiom of the equality predicate; a premise may also be a given equation reversed
// or an equation t = t, derived first (depth: how deep such derivations may go)
bool ProofBuilder::emitGiven(const GroundLiteral& L, const vector<GroundLiteral>& given, int depth) {
    string s = statementOf(L);
    if (done.count(s)) return true;
    for (auto& D : prover->equalityPredicate.axioms) {
        const FormP& c = D.concl;
        if (L.eq != (c->kind == "eq") || (!L.eq && c->pred != L.p) || c->args.size() != L.a.size()) continue;
        map<string, int> b0;
        bool ok = true;
        for (size_t i = 0; ok && i < L.a.size(); i++) ok = matchTerm(c->args[i], L.a[i], b0);
        if (!ok) continue;
        // the premises, one by one: a given fact, a given equation reversed, or t = t
        struct Use {
            GroundLiteral lit;
            int how;
        };   // how: 0 given, 1 reversed, 2 reflexivity
        vector<Use> uses;
        map<string, int> bf;
        function<bool(size_t, map<string, int>)> go = [&](size_t k, map<string, int> b) -> bool {
            if (k == D.prem.size()) {
                for (auto& v : D.vars)
                    if (!b.count(v)) return false;
                bf = b;
                return true;
            }
            const FormP& q = D.prem[k];
            for (auto& g : given)
                for (int how = 0; how < 2; how++) {
                    if (how == 1 && (!g.eq || depth == 0)) continue;
                    if (g.eq != (q->kind == "eq") || (!g.eq && q->pred != g.p) || q->args.size() != g.a.size())
                        continue;
                    GroundLiteral h = g;
                    if (how == 1) swap(h.a[0], h.a[1]);
                    map<string, int> b2 = b;
                    bool m = true;
                    for (size_t i = 0; m && i < h.a.size(); i++) m = matchTerm(q->args[i], h.a[i], b2);
                    if (!m) continue;
                    uses.push_back({h, how});
                    if (go(k + 1, b2)) return true;
                    uses.pop_back();
                }
            if (q->kind == "eq" && depth > 0) {   // t = t, for a term t bound already (or bound by the other side)
                for (int side = 0; side < 2; side++) {
                    map<string, int> b2 = b;
                    int n = -1;
                    function<int(const TermP&)> inst = [&](const TermP& t) -> int {
                        if (t->isVar) {
                            auto it = b2.find(t->name);
                            return it == b2.end() ? -1 : it->second;
                        }
                        vector<int> k;
                        for (auto& a : t->args) {
                            int x = inst(a);
                            if (x < 0) return -1;
                            k.push_back(x);
                        }
                        return makeTerm(t->name, k);
                    };
                    n = inst(q->args[side]);
                    if (n < 0) continue;
                    if (!matchTerm(q->args[1 - side], n, b2)) continue;
                    GroundLiteral h = eqLit(n, n);
                    uses.push_back({h, 2});
                    if (go(k + 1, b2)) return true;
                    uses.pop_back();
                }
            }
            return false;
        };
        if (!go(0, b0)) continue;
        // the derivations of the premises first
        bool sub = true;
        for (auto& u : uses) {
            if (u.how == 1) {
                GroundLiteral r = u.lit;
                swap(r.a[0], r.a[1]);
                sub = emitGiven(u.lit, {r}, depth - 1);
            } else if (u.how == 2)
                sub = emitGiven(u.lit, {}, depth - 1);
            if (!sub) break;
        }
        if (!sub) continue;
        vector<string> from;
        for (auto& u : uses) from.push_back(statementOf(u.lit));
        vector<pair<string, int>> inst;
        for (auto& v : D.vars) inst.push_back({v, bf[v]});
        for (auto& u : uses)
            for (int x : u.lit.a) addTerm(x);
        // (as emit, without the interception)
        done.insert(s);
        litOf[s] = L;
        string l = "\\proofstep{0}{$" + s + "$ ({\\scriptsize by MP, ";
        if (!from.empty()) {
            l += "from ";
            for (size_t i = 0; i < from.size(); i++) l += (i ? ", " : "") + string("$") + from[i] + "$";
            l += " ";
        }
        l += "using axiom " + esc(D.name);
        if (!inst.empty()) {
            l += "; instantiation: ";
            for (size_t i = 0; i < inst.size(); i++)
                l += (i ? ",  " : "") + string("$") + inst[i].first + "$ $\\mapsto$  $" +
                     esc(fmt(inst[i].second, ",")) + "$";
        }
        steps.push_back({L, s, D.name, l + "}) }", from, inst, -1});
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------------------

void ProofBuilder::subAxiom(const string& name, const string& f, int n, int i, bool fun) {
    prover->equalityPredicate.builtin.insert(name);
    string q, a1, a2;
    for (int j = 0; j < n; j++) {
        q += "\\forall " + letter(j) + " \\; ";
        a1 += (j ? ", " : "") + letter(j);
        a2 += (j ? ", " : "") + (j == i ? string("X") : letter(j));
    }
    q += "\\forall X \\; ";
    string body =
        fun ? "( " + letter(i) + " = X \\Rightarrow " + esc(f + "(" + a1 + ") = " + f + "(" + a2 + ")") + "\\;)"
            : "( " + letter(i) + " = X\\wedge " + esc(f + "(" + a1 + ")") + " \\Rightarrow " + esc(f + "(" + a2 + ")") +
                  "\\;)";
    useAxiom(name, q + body);
}

// ---------------------------------------------------------------------------------------

int ProofBuilder::pathMaxSeq(int a, int b) {   // the latest edge on the path a .. b (-1: a == b)
    if (a == b) {
        return -1;
    }
    if (find(a) != find(b)) return INT_MAX;
    set<int> onA;
    for (int x = a; x != -1; x = proofParent[x]) onA.insert(x);
    int m = -1, lca = b;
    while (!onA.count(lca)) {
        m = max(m, edges[proofEdge[lca]].seq);
        lca = proofParent[lca];
    }
    for (int x = a; x != lca; x = proofParent[x]) m = max(m, edges[proofEdge[x]].seq);
    return m;
}

// ---------------------------------------------------------------------------------------

// a = b along the proof forest, by transitivity of the edges
bool ProofBuilder::proveEq(int a, int b, int limit) {
    string s = statementOf(eqLit(a, b));
    if (done.count(s)) return true;
    if (a == b) {
        useAxiom("eq_reflx", "\\forall A \\; ( A = A\\;)");
        emitStep(eqLit(a, b), {}, "eq_reflx", {{"A", a}});
        return true;
    }
    if (find(a) != find(b)) {
        err = "not equal: " + s;
        return false;
    }
    vector<int> pa;
    for (int x = a; x != -1; x = proofParent[x]) pa.push_back(x);
    set<int> onA(pa.begin(), pa.end());
    vector<int> pb;
    int lca = b;
    while (!onA.count(lca)) {
        pb.push_back(lca);
        lca = proofParent[lca];
    }
    vector<array<int, 3>> path;   // edge, from, to
    for (int x = a; x != lca; x = proofParent[x]) path.push_back({proofEdge[x], x, proofParent[x]});
    for (int i = (int)pb.size() - 1; i >= 0; i--) path.push_back({proofEdge[pb[i]], proofParent[pb[i]], pb[i]});
    for (auto& e : path) {
        if (edges[e[0]].seq >= limit) {
            err = "edge order";
        }
        if (!proveUnionEdge(e[0], e[1], e[2])) return false;
    }
    int cur = path[0][2];
    for (size_t i = 1; i < path.size(); i++) {
        int nx = path[i][2];
        useAxiom("eq_sub1", "\\forall A \\; \\forall B \\; \\forall X \\; ( A = B\\wedge B = X \\Rightarrow A = X\\;)");
        emitStep(eqLit(a, nx), {statementOf(eqLit(a, cur)), statementOf(eqLit(cur, nx))}, "eq_sub1",
                 {{"A", a}, {"B", cur}, {"X", nx}});
        cur = nx;
    }
    return true;
}

// ---------------------------------------------------------------------------------------

void ProofBuilder::symm(int a, int b) {   // from a = b: b = a
    useAxiom("eq_symm", "\\forall A \\; \\forall B \\; ( A = B \\Rightarrow B = A\\;)");
    emitStep(eqLit(b, a), {statementOf(eqLit(a, b))}, "eq_symm", {{"A", a}, {"B", b}});
}

// ---------------------------------------------------------------------------------------

bool ProofBuilder::proveUnionEdge(int e, int from, int /*to*/) {
    Edge E = edges[e];
    if (!done.count(statementOf(eqLit(E.a, E.b)))) {
        if (E.inst >= 0) {
            if (!proveLemmaInstance(E.inst)) return false;
        } else if (!proveCong(E.a, E.b, E.seq))
            return false;
    }
    if (from != E.a) symm(E.a, E.b);
    return true;
}

// ---------------------------------------------------------------------------------------

bool ProofBuilder::proveCong(int a, int b, int limit) {   // f(x..) = f(y..): one argument at a time, then transitivity
    const string f = nodes[a].functor;
    vector<int> cur = nodes[a].args, y = nodes[b].args;
    vector<int> chain = {a};
    for (size_t i = 0; i < cur.size(); i++)
        if (find(cur[i]) != find(y[i]) || cur[i] != y[i]) {
            if (cur[i] == y[i]) continue;
            if (!proveEq(cur[i], y[i], limit)) return false;
            vector<int> nx = cur;
            nx[i] = y[i];
            int from = makeTerm(f, cur), to = makeTerm(f, nx);
            string ax = subName(f + "_sub" + to_string(i));
            subAxiom(ax, f, (int)cur.size(), (int)i, true);
            vector<pair<string, int>> inst;
            for (size_t j = 0; j < cur.size(); j++) inst.push_back({letter((int)j), cur[j]});
            inst.push_back({"X", y[i]});
            emitStep(eqLit(from, to), {statementOf(eqLit(cur[i], y[i]))}, ax, inst);
            chain.push_back(to);
            cur = nx;
        }
    for (size_t i = 2; i < chain.size(); i++) {
        useAxiom("eq_sub1", "\\forall A \\; \\forall B \\; \\forall X \\; ( A = B\\wedge B = X \\Rightarrow A = X\\;)");
        emitStep(eqLit(a, chain[i]), {statementOf(eqLit(a, chain[i - 1])), statementOf(eqLit(chain[i - 1], chain[i]))},
                 "eq_sub1", {{"A", a}, {"B", chain[i - 1]}, {"X", chain[i]}});
    }
    return true;
}

// ---------------------------------------------------------------------------------------

bool ProofBuilder::proveLemmaInstance(int k) {
    if (instDone.count(k)) return true;
    if (instBusy.count(k)) {
        err = "cyclic justification";
        return false;
    }
    instBusy.insert(k);
    LemmaInstance& I = lemmaInstances[k];
    vector<string> from;
    for (auto& L : I.prem) {
        if (!proveLit(L, I.seqAt)) return false;
        from.push_back(statementOf(L));
    }
    for (auto& L : I.concl) emitStep(L, from, I.name, I.subst, k);
    instBusy.erase(k);
    instDone.insert(k);
    return true;
}

// ---------------------------------------------------------------------------------------

int ProofBuilder::groundTerm(const TermP& t, const map<string, int>& s, bool& ok) {
    if (t->isVar) {
        auto it = s.find(t->name);
        if (it == s.end()) {
            ok = false;
            return 0;
        }
        return it->second;
    }
    vector<int> k;
    for (auto& a : t->args) k.push_back(groundTerm(a, s, ok));
    return makeTerm(t->name, k);
}

// ---------------------------------------------------------------------------------------

void ProofBuilder::groundLiterals(const FormP& f, const map<string, int>& s, vector<GroundLiteral>& out, bool& ok) {
    if (f->kind == "and") {
        for (auto& g : f->sub) groundLiterals(g, s, out, ok);
        return;
    }
    if (f->kind == "true") return;
    if (f->kind == "false") {
        GroundLiteral L;
        L.p = "$false";
        out.push_back(L);
        return;
    }   // a contradiction (written \bot)
    if (f->kind == "ex") {
        groundLiterals(f->sub[0], s, out, ok);
        return;
    }
    if (f->kind == "atom") {
        GroundLiteral L;
        L.p = f->pred;
        for (auto& a : f->args) L.a.push_back(groundTerm(a, s, ok));
        out.push_back(L);
        return;
    }
    if (f->kind == "eq") {
        GroundLiteral L;
        L.eq = true;
        L.a = {groundTerm(f->args[0], s, ok), groundTerm(f->args[1], s, ok)};
        out.push_back(L);
        return;
    }
    ok = false;
}

// ---------------------------------------------------------------------------------------
// The proof of the goal (after the firings were replayed): extracted backwards, as foundProof (ADGlibProof.h), and given to
// exportProof, if set
// literals ps (atoms, equations) matched to the facts of P, extending s (variable -> term); found(): the next match
// (true: stop). A literal is matched once its function terms have no unbound variables; a variable bound by no
// literal is any constant.
bool ProofBuilder::matchLiterals(const vector<FormP>& ps, map<string, int>& s, const function<bool()>& found) {
    function<void(const TermP&, bool&)> unb = [&](const TermP& u, bool& x) {
        if (u->isVar && !s.count(u->name)) x = true;
        for (auto& a : u->args) unb(a, x);
    };
    auto ready = [&](const TermP& u) {
        if (u->isVar) return true;
        bool x = false;
        unb(u, x);
        return !x;
    };
    vector<char> used(ps.size(), 0);
    long budget = 100000;
    function<bool(size_t)> go = [&](size_t left) -> bool {
        if (--budget < 0) return false;
        if (left == 0) {   // variables bound by no literal: a constant
            set<string> vs;
            function<void(const TermP&)> all = [&](const TermP& u) {
                if (u->isVar && !s.count(u->name)) vs.insert(u->name);
                for (auto& a : u->args) all(a);
            };
            for (auto& q : ps)
                for (auto& a : q->args) all(a);
            if (!vs.empty()) {
                int c = -1;
                for (size_t n = 0; n < nodes.size(); n++)
                    if (nodes[n].args.empty() && added[n]) {
                        c = (int)n;
                        break;
                    }
                if (c < 0) {
                    c = makeTerm(DOMAIN_ELEMENT, {});
                    addTerm(c);
                }   // (no term yet: the element of the domain)
                map<string, int> save = s;
                for (auto& v : vs) s[v] = c;
                if (found()) return true;
                s = save;
                return false;
            }
            return found();
        }
        for (size_t i = 0; i < ps.size(); i++) {
            if (used[i]) continue;
            const FormP& q = ps[i];
            bool ok = true;
            for (auto& a : q->args)
                if (!ready(a)) ok = false;
            if (!ok) continue;
            used[i] = 1;
            bool r = false;
            auto term = [&](const TermP& a, int& n) {
                if (a->isVar) {
                    auto it = s.find(a->name);
                    if (it == s.end()) return false;
                    n = it->second;
                    return true;
                }
                bool g = true;
                n = groundTerm(a, s, g);
                if (g) addTerm(n);
                return g;
            };
            if (q->kind == "eq") {
                int x = -1, y = -1;
                bool bx = term(q->args[0], x), by = term(q->args[1], y);
                if (bx && by)
                    r = find(x) == find(y) && go(left - 1);
                else if (bx || by) {
                    map<string, int> save = s;
                    s[(bx ? q->args[1] : q->args[0])->name] = bx ? x : y;
                    r = go(left - 1);
                    if (!r) s = save;
                } else {
                    used[i] = 0;
                    continue;
                }   // both unbound: later (or a constant)
            } else if (q->kind == "atom") {
                auto it = byPred.find(q->pred);
                if (it != byPred.end())
                    for (int fi : vector<int>(it->second)) {
                        auto& Fa = facts[fi];
                        if (Fa.a.size() != q->args.size()) continue;
                        map<string, int> save = s;
                        bool m = true;
                        for (size_t j = 0; j < q->args.size() && m; j++) {
                            auto& a = q->args[j];
                            if (a->isVar && !s.count(a->name))
                                s[a->name] = Fa.a[j];
                            else {
                                int n;
                                m = term(a, n) && find(n) == find(Fa.a[j]);
                            }
                        }
                        if (m && go(left - 1)) {
                            r = true;
                            break;
                        }
                        s = save;
                    }
            } else if (q->kind == "true")
                r = go(left - 1);
            used[i] = 0;
            return r;
        }
        // only equations between unbound variables are left: a constant for them
        return go(0);
    };
    return go(ps.size());
}

// ---------------------------------------------------------------------------------------

bool ProofGoal::alternativesOf(const FormP& f, vector<vector<FormP>>& out) {
    if (f->kind == "ex") return alternativesOf(f->sub[0], out);
    if (f->kind == "or") {
        for (auto& g : f->sub)
            if (!alternativesOf(g, out)) return false;
        return true;
    }
    if (f->kind == "and") {
        vector<vector<FormP>> acc = {{}};
        for (auto& g : f->sub) {
            vector<vector<FormP>> a;
            if (!alternativesOf(g, a)) return false;
            vector<vector<FormP>> nx;
            for (auto& x : acc)
                for (auto& y : a) {
                    auto z = x;
                    z.insert(z.end(), y.begin(), y.end());
                    nx.push_back(z);
                    if (nx.size() > 256) return false;
                }
            acc.swap(nx);
        }
        out.insert(out.end(), acc.begin(), acc.end());
        return true;
    }
    if (f->kind == "atom" || f->kind == "eq") {
        out.push_back({f});
        return true;
    }
    if (f->kind == "true") {
        out.push_back({});
        return true;
    }
    if (f->kind == "false") return true;
    return false;
}
// the goal (proofGoal.alternatives) in P: the first alternative whose instance by the facts can be proved; otherwise $false and the
// goal by ex falso. goal: the facts proved (or the pseudo fact $goal after ex falso).
string ProverRun::proveGoalAlternatives(ProofBuilder& P, vector<GroundLiteral>& goal) {
    goal.clear();
    string err = "no alternative of the goal holds";
    for (auto& alt : proofGoal.alternatives) {
        map<string, int> s = proofGoal.constants;
        vector<GroundLiteral> got;
        bool ok = P.matchLiterals(alt, s, [&]() {
            vector<GroundLiteral> ls;
            bool g = true;
            for (auto& q : alt) P.groundLiterals(q, s, ls, g);
            if (!g) return false;
            for (auto& L : ls)
                if (!P.proveLit(L, INT_MAX)) {
                    err = P.err;
                    return false;
                }
            got = ls;
            return true;
        });
        if (ok) {
            goal = got;
            return "";
        }
    }
    GroundLiteral F;
    F.p = "$false";
    if (P.byPred["$false"].empty() || !P.proveLit(F, INT_MAX)) return "extraction failed: " + err;
    P.useAxiom("efq", "\\bot \\Rightarrow A");
    GroundLiteral G;
    G.p = "$goal";
    P.emitStep(G, {P.statementOf(F)}, "efq", {});
    goal = {G};
    return "";
}

string ProverRun::extractProof(ProofBuilder& P, const vector<pair<string, GroundLiteral>>& hyps,
                               vector<GroundLiteral> goal) {
    if (proofGoal.hasAlternatives) {
        string e = proveGoalAlternatives(P, goal);
        if (!e.empty()) return e;
    }
    // the proof of the goal; after a contradiction (\bot), the goal follows by ex falso quodlibet
    for (auto& L : goal)
        if (!P.proveLit(L, INT_MAX)) {
            string e = P.err;
            GroundLiteral F;
            F.p = "$false";
            if (P.byPred["$false"].empty() || !P.proveLit(F, INT_MAX)) return "extraction failed: " + e;
            P.useAxiom("efq", "\\bot \\Rightarrow A");
            P.emitStep(L, {P.statementOf(F)}, "efq", {});
        }
    {
        vector<string> gs;
        for (auto& L : goal) gs.push_back(P.statementOf(L));
        P.prune(gs);
    }
    // the proof as data (foundProof, ADGlibProof.cpp), written in LaTeX
    map<string, int> axIdx;
    for (size_t i = 0; i < axiomList.size(); i++) axIdx[axiomList[i].first] = (int)i;
    vector<string> used;
    set<string> usedSet;
    for (auto& st : P.steps)
        if (usedSet.insert(st.ax).second) used.push_back(st.ax);
    {
        function<ProofTerm(int)> pt = [&](int n) {
            ProofTerm r;
            r.symbol = P.nodes[n].functor;
            if (!P.nodes[n].args.empty()) {
                r.isAtom = false;
                for (int c : P.nodes[n].args) r.args.push_back(pt(c));
            }
            return r;
        };
        auto fc = [&](const GroundLiteral& L) {
            ProofFact f;
            f.predicate = L.eq ? "=" : L.p;
            for (int n : L.a) f.args.push_back(pt(n));
            return f;
        };
        Proof& R = foundProof;
        R = Proof();
        R.name = conjecture.name;
        for (int pass = 0; pass < 2; pass++)   // lemmas, then premises given as axioms h_NN (as in the input files)
            for (auto& n : used)
                if (axIdx.count(n) && Proof::isPremiseName(n) == (pass == 1)) {
                    ProofLemma it;
                    it.name = n;
                    it.latex = latex::formula(axiomList[axIdx[n]].second);
                    it.isPremise = pass == 1;
                    it.readFrom(axiomList[axIdx[n]].second);
                    R.lemmas.push_back(it);
                }
        for (auto& [n, L] : hyps) {
            ProofLemma it;
            it.name = n;
            it.latex = P.statementOf(L) + "\\;";
            it.isPremise = true;
            it.conclusions.push_back(fc(L));
            R.lemmas.push_back(it);
        }
        for (auto& n : P.axOrder) {
            ProofLemma it;
            it.name = n;
            it.latex = P.axText[n];
            R.lemmas.push_back(it);
        }   // equality and substitution
        map<string, int> at;
        map<int, int> grp;   // grp: instance -> group
        for (auto& st : P.steps) {
            ProofStep s;
            s.fact = fc(st.lit);
            s.lemma = st.ax;
            contrapositiveStepInfo(P, st, s, pt);
            if (st.instId >= 0) {
                auto g = grp.find(st.instId);
                if (g == grp.end()) {
                    g = grp.emplace(st.instId, (int)R.groups.size()).first;
                    R.groups.emplace_back();
                    for (auto& L : P.lemmaInstances[st.instId].concl) R.groups.back().push_back(fc(L));
                }
                s.group = g->second;
            }
            for (auto& f : st.from) {
                auto it = at.find(f);
                if (it == at.end()) return "a step uses a fact not derived before: " + f;
                s.from.push_back(it->second);
            }
            for (auto& [x, n] : st.inst) s.instance.push_back({x, pt(n)});
            at.emplace(st.stmt, (int)R.steps.size());
            R.steps.push_back(s);
        }
        for (auto& L : goal) R.goal.push_back(fc(L));
        proofFound = true;
    }
    if (!exportProof || proofFile.empty()) {   // no export set: the caller exports foundProof itself
        return "";
    }
    fprintf(stderr, "proof: %zu steps (%zu unneeded removed) written to %s\n", P.steps.size(), P.pruned,
            proofFile.c_str());
    return exportProof(foundProof, axiomList, proofFile);   // the caller's own exports
}

// ------------------------------------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

// the instance of the lemma of the firing F in the proof builder P (elem: the term of an element): its premises and the
// conclusion of the disjunct fired ($false for -1)
string ProverRun::firingLemmaInstance(ProofBuilder& P, const function<int(int)>& elem, const Firing& F,
                                      LemmaInstance& I) {
    if (F.rule < 0 || F.rule >= (int)ruleBase.rules.size()) return "firing without a rule";
    const Rule& R = ruleBase.rules[F.rule];
    if (R.axiom < 0) return "firing without an axiom";
    map<string, int> s;
    for (auto& [v, i] : R.vars)
        if (i < (int)F.bind.size() && F.bind[i] >= 0) {
            int n = elem(F.bind[i]);
            if (n >= 0) s[v] = n;
        }
    for (size_t j = 0; j < R.abs.size(); j++) {
        auto& t = R.abs[j].second;
        if (F.absArgs[j].size() != t->args.size()) return "abstracted term without arguments";
        for (size_t i = 0; i < t->args.size(); i++) s[t->args[i]->name] = elem(F.absArgs[j][i]);
    }
    FormP f = axiomList[R.axiom].second;
    vector<string> qv;
    // (existentials before the implication, as in ! [X] : ? [Y] : (p(X) => q(X,Y)): their witnesses are bound)
    vector<string> outerEx;   // (existentials outside a disjunction are distributed over its disjuncts: addConclusion)
    while (f->kind == "all" || f->kind == "ex") {
        qv.insert(qv.end(), f->vars.begin(), f->vars.end());
        if (f->kind == "ex") outerEx.insert(outerEx.end(), f->vars.begin(), f->vars.end());
        f = f->sub[0];
    }
    if (f->kind ==
        "imp") {   // variables only in premises may be unlogged (e.g. => $false): matched to the facts so far
        vector<FormP> ps;
        f->sub[0]->conjuncts(ps);
        function<void(const TermP&, bool&)> unb = [&](const TermP& u, bool& x) {
            if (u->isVar && !s.count(u->name)) x = true;
            for (auto& a : u->args) unb(a, x);
        };
        bool any = false;
        for (auto& q : ps)
            for (auto& a : q->args) unb(a, any);
        if (any) P.matchLiterals(ps, s, []() { return true; });
    }
    I = LemmaInstance();
    I.axiom = R.axiom;
    I.name = axiomList[R.axiom].first;
    bool ok2 = true;
    FormP c = f;
    if (f->kind == "imp") {
        P.groundLiterals(f->sub[0], s, I.prem, ok2);
        c = f->sub[1];
        while (c->kind == "all") {
            qv.insert(qv.end(), c->vars.begin(), c->vars.end());
            c = c->sub[0];
        }
        if (c->kind == "imp") {
            P.groundLiterals(c->sub[0], s, I.prem, ok2);
            c = c->sub[1];
        }
    }
    if (F.disj < 0) {
        GroundLiteral L;
        L.p = "$false";
        I.concl = {L};
    }   // a contradiction
    else {
        vector<string> ev = outerEx;
        while (c->kind == "ex") {
            ev.insert(ev.end(), c->vars.begin(), c->vars.end());
            c = c->sub[0];
        }
        if (c->kind == "or") {   // the rule's disjuncts: those of the axiom without $false
            vector<FormP> ds;
            for (auto& d : c->sub)
                if (d->kind != "false") ds.push_back(d);
            if (F.disj >= (int)ds.size()) {
                return "disjunction";
            }
            c = ds[F.disj];
        }
        // the witnesses of the disjunct fired: its own copies of the existential variables
        {
            FormP d = c;
            vector<string> names = ev;
            while (d->kind == "ex") {
                names.insert(names.end(), d->vars.begin(), d->vars.end());
                d = d->sub[0];
            }
            if (F.disj < (int)R.concl.size() && R.concl[F.disj].exvars.size() == names.size())
                for (size_t k = 0; k < names.size(); k++) {
                    int x = R.concl[F.disj].exvars[k];
                    if (x < (int)F.bind.size() && F.bind[x] >= 0) {
                        int n = elem(F.bind[x]);
                        if (n >= 0) s[names[k]] = n;
                    }
                }
        }
        P.groundLiterals(c, s, I.concl, ok2);
    }
    if (!ok2) return "cannot instantiate " + I.name;
    for (auto& v : qv) {
        auto it = s.find(v);
        if (it == s.end()) return "variable " + v + " of " + I.name + " not bound";
        I.subst.push_back({v, it->second});
    }
    return "";
}

// ---------------------------------------------------------------------------------------

// the proof of a search with case splits (searchTree.cases): every node is extracted in its own copy of the proof builder, which
// has replayed the firings of the path from the root (a case's assumption as the step "$case"); a node with kids
// proves the premises of the split instance, a leaf the goal (or $false). The steps of all nodes, in this order (the
// kids after their parent), make foundProof.
class ProofTree {
public:
    struct RStep {
        ProofBuilder::Step st;
        ProofFact fact;
        vector<pair<string, ProofTerm>> inst;
        vector<ProofFact> gconcl;
        string gkey;
        ProofStep extra;
    };
    vector<RStep> steps;
    vector<ProofNode> nodes;
    vector<vector<string>> splitFrom;   // splitFrom: as statements
    vector<vector<ProofFact>> caseOf;   // the assumption of each node (a case)
    map<int, vector<string>> goalStmt;   // the goal of each leaf (statements)
    vector<string> axOrder;
    map<string, string> axText;   // equality and substitution axioms used

    // keeps only what node o needs (see below); caseUsed: a case of a split was used
    set<string> prune(int o, bool& caseUsed, const map<string, const ProofFact*>& factOf);
};

// ---------------------------------------------------------------------------------------

string ProverRun::buildProofTree(ProofBuilder P, vector<int> enode, int n, bool skipAssumption, int out, ProofTree& T,
                                 const vector<GroundLiteral>& goal0) {
    CaseNode& N = searchTree.cases[n];
    for (size_t i = 0; i < N.edefs.size(); i++)
        if (N.ebase + i < signature.elementDefinitions.size())
            signature.elementDefinitions[N.ebase + i] = N.edefs[i];   // this path's elements
    if (enode.size() < signature.elementDefinitions.size()) enode.resize(signature.elementDefinitions.size(), -1);
    for (size_t e = N.ebase; e < enode.size(); e++) enode[e] = -1;   // (elements of this node: not those of a sibling)
    function<int(int)> elem = [&](int e) -> int {
        if (e < 0 || e >= (int)signature.elementDefinitions.size()) return -1;
        if (enode[e] >= 0) return enode[e];
        const ElementDefinition& D = signature.elementDefinitions[e];
        int x = -1;
        if (D.kind == 0 || D.kind == 2)
            x = P.makeTerm(D.name, {});
        else if (D.kind == 1) {
            vector<int> k;
            for (int a : D.args) {
                int y = elem(a);
                if (y < 0) return -1;
                k.push_back(y);
            }
            x = P.makeTerm(signature.relations[D.rel].name, k);
        }
        return enode[e] = x;
    };
    size_t base = P.steps.size();
    size_t own = N.kids.empty() ? N.end : searchTree.cases[N.kids[0]].begin;
    function<ProofTerm(int)> pt = [&](int x) {
        ProofTerm r;
        r.symbol = P.nodes[x].functor;
        if (!P.nodes[x].args.empty()) {
            r.isAtom = false;
            for (int c : P.nodes[x].args) r.args.push_back(pt(c));
        }
        return r;
    };
    auto fc = [&](const GroundLiteral& L) {
        ProofFact f;
        f.predicate = L.eq ? "=" : L.p;
        for (int x : L.a) f.args.push_back(pt(x));
        return f;
    };
    for (size_t i = N.begin; i < own; i++) {
        LemmaInstance I;
        string e = firingLemmaInstance(P, elem, searchTree.firingLog[i], I);
        if (!e.empty()) return e;
        if (i == N.begin && N.parent >= 0) {   // the assumption of the case
            if (skipAssumption) continue;
            I.name = "$case";
            I.prem.clear();
            I.subst.clear();
            P.lemmaInstances.push_back(I);
            int k = (int)P.lemmaInstances.size() - 1;
            P.replayFiring(k);
            for (auto& L : I.concl) {
                P.emitStep(L, {}, "$case", {}, k);
                T.caseOf[out].push_back(fc(L));
            }
            P.instDone.insert(k);
            continue;
        }
        P.lemmaInstances.push_back(I);
        P.replayFiring((int)P.lemmaInstances.size() - 1);
    }
    auto take = [&](size_t from) {   // the new steps, as data
        for (auto& n : P.axOrder)
            if (!T.axText.count(n)) {
                T.axOrder.push_back(n);
                T.axText[n] = P.axText[n];
            }
        for (size_t i = from; i < P.steps.size(); i++) {
            auto& st = P.steps[i];
            ProofTree::RStep r;
            r.st = st;
            r.fact = fc(st.lit);
            for (auto& [x, m] : st.inst) r.inst.push_back({x, pt(m)});
            if (st.instId >= 0) {
                r.gkey = st.ax;
                for (auto& [x, m] : st.inst) r.gkey += " " + x + "=" + P.fmt(m, ",");
                if (st.ax == "$case") r.gkey += " " + st.stmt;
                for (auto& L : P.lemmaInstances[st.instId].concl) r.gconcl.push_back(fc(L));
            }
            contrapositiveStepInfo(P, st, r.extra, pt);
            T.nodes[out].steps.push_back((int)T.steps.size());
            T.steps.push_back(r);
        }
    };
    if (N.bj >= 0) {   // closed by a case that did not need its assumption: that case's proof, here
        take(base);
        return buildProofTree(P, enode, N.bj, true, out, T, goal0);
    }
    if (N.kids.empty()) {   // a leaf: the goal; after a contradiction, the goal by ex falso quodlibet
        vector<GroundLiteral> goal = goal0;
        if (proofGoal.hasAlternatives) {
            string e = proveGoalAlternatives(P, goal);
            if (!e.empty()) return e;
        }
        for (auto& L : goal) {
            T.nodes[out].goal.push_back(fc(L));
            T.goalStmt[out].push_back(P.statementOf(L));
        }
        for (auto& L : goal)
            if (!P.proveLit(L, INT_MAX)) {
                string e = P.err;
                GroundLiteral F;
                F.p = "$false";
                if (P.byPred["$false"].empty() || !P.proveLit(F, INT_MAX)) return "extraction failed: " + e;
                P.useAxiom("efq", "\\bot \\Rightarrow A");
                P.emitStep(L, {P.statementOf(F)}, "efq", {});
            }
        // keep only the new steps the goal depends on
        map<string, int> at;
        for (size_t i = base; i < P.steps.size(); i++) at[P.steps[i].stmt] = (int)i;
        vector<char> need(P.steps.size(), 0);
        vector<int> stk;
        for (auto& L : goal) {
            auto it = at.find(P.statementOf(L));
            if (it != at.end()) stk.push_back(it->second);
        }
        while (!stk.empty()) {
            int i = stk.back();
            stk.pop_back();
            if (need[i]) continue;
            need[i] = 1;
            for (auto& f : P.steps[i].from) {
                auto it = at.find(f);
                if (it != at.end()) stk.push_back(it->second);
            }
        }
        vector<ProofBuilder::Step> keep(P.steps.begin(), P.steps.begin() + base);
        for (size_t i = base; i < P.steps.size(); i++)
            if (need[i]) keep.push_back(P.steps[i]);
        P.steps.swap(keep);
        take(base);
        return "";
    }
    // a case split: the premises of the instance, then the kids
    LemmaInstance I;
    {
        const Firing& F = searchTree.firingLog[searchTree.cases[N.kids[0]].begin];
        string e = firingLemmaInstance(P, elem, F, I);
        if (!e.empty()) return e;
    }
    vector<string> from;
    for (auto& L : I.prem) {
        if (!P.proveLit(L, INT_MAX)) return "split premise: " + P.err;
        from.push_back(P.statementOf(L));
    }
    {   // the witnesses in the instance (e.g. an excluded middle without premises): their introduction first, by the
        // first instance on this path that concludes something about them without having them in its premises
        set<int> seen;
        string err;
        function<void(int)> intro = [&](int x) {
            if (!seen.insert(x).second) return;
            for (int c : P.nodes[x].args) intro(c);
            if (!P.nodes[x].args.empty()) return;
            auto has = [&](const vector<GroundLiteral>& ls) {
                for (auto& L : ls)
                    for (int a : L.a) {
                        function<bool(int)> in = [&](int y) {
                            if (y == x) return true;
                            for (int c : P.nodes[y].args)
                                if (in(c)) return true;
                            return false;
                        };
                        if (in(a)) return true;
                    }
                return false;
            };
            for (size_t k = 0; k < P.lemmaInstances.size(); k++)
                if (has(P.lemmaInstances[k].concl) && !has(P.lemmaInstances[k].prem) &&
                    !(P.lemmaInstances[k].name.size() > 2 && P.lemmaInstances[k].name[0] == 'h' &&
                      P.lemmaInstances[k].name[1] == '_')) {
                    if (!P.proveLemmaInstance((int)k)) err = P.err;
                    return;
                }
        };
        for (auto& [v, x] : I.subst) intro(x);
        if (!err.empty()) return "split witness: " + err;
    }
    take(base);
    T.nodes[out].splitLemma = I.name;
    for (auto& [x, m] : I.subst) T.nodes[out].splitInstance.push_back({x, pt(m)});
    T.splitFrom[out] = from;
    for (int k : N.kids) {
        int o = (int)T.nodes.size();
        T.nodes.emplace_back();
        T.splitFrom.emplace_back();
        T.caseOf.emplace_back();
        T.nodes[out].children.push_back(o);
        // the case: the conclusion of the kid's first firing
        CaseNode& K = searchTree.cases[k];
        if (K.begin >= searchTree.firingLog.size() ||
            searchTree.firingLog[K.begin].rule != searchTree.firingLog[searchTree.cases[N.kids[0]].begin].rule)
            return "a case without its assumption";
        string e = buildProofTree(P, enode, k, false, o, T, goal0);
        if (!e.empty()) return e;
        // (restore this node's elements for the next kid)
        for (size_t i = 0; i < N.edefs.size(); i++)
            if (N.ebase + i < signature.elementDefinitions.size())
                signature.elementDefinitions[N.ebase + i] = N.edefs[i];
    }
    for (int o : T.nodes[out].children) T.nodes[out].cases.push_back(T.caseOf[o]);
    return "";
}

// ---------------------------------------------------------------------------------------

// the extracted tree, simplified bottom up: a step is kept only if a later step on its path, a split's premises, a
// leaf's goal or a kept fact naming a findWitness (its introduction) needs it; a split one of whose cases does not use its
// assumption is replaced by that case's proof. Returns the statements a node needs from its ancestors ("c:" + a witness
// whose introduction is needed); caseUsed: whether the node's own case assumption is used.
set<string> ProofTree::prune(int o, bool& caseUsed, const map<string, const ProofFact*>& factOf) {
    auto consts = [](const ProofFact& f, set<string>& out) {
        function<void(const ProofTerm&)> go = [&](const ProofTerm& t) {
            if (t.isAtom) {
                if (t.symbol.rfind("w_", 0) == 0) out.insert("c:" + t.symbol);
            } else
                for (auto& a : t.args) go(a);
        };
        for (auto& a : f.args) go(a);
    };
    // the steps st[0, n) of a node, from the last: only the needed ones are kept (N: what is needed after them)
    auto walk = [&](vector<int>& st, size_t n, set<string>& N) {
        vector<int> keep;
        for (int i = (int)n - 1; i >= 0; i--) {
            auto& r = steps[st[i]];
            set<string> fc, fromC;
            consts(r.fact, fc);
            for (auto& f : r.st.from) {
                auto it = factOf.find(f);
                if (it != factOf.end()) consts(*it->second, fromC);
            }
            bool intro = false;
            for (auto& c : fc)
                if (!fromC.count(c) && N.count(c)) intro = true;   // a witness introduced
            if (!N.count(r.st.stmt) && !intro) continue;
            if (r.st.ax == "$case") caseUsed = true;
            N.erase(r.st.stmt);
            for (auto& c : fc)
                if (!fromC.count(c)) N.erase(c);
            for (auto& f : r.st.from) N.insert(f);
            N.insert(fromC.begin(), fromC.end());
            keep.push_back(st[i]);
        }
        reverse(keep.begin(), keep.end());
        keep.insert(keep.end(), st.begin() + n, st.end());
        st = keep;
    };
    set<string> N;
    ProofNode& nd = nodes[o];
    if (nd.children.empty()) {
        for (auto& s : goalStmt[o]) N.insert(s);
        for (auto& f : nd.goal) consts(f, N);
        walk(nd.steps, nd.steps.size(), N);
        return N;
    }
    vector<set<string>> kn;
    vector<char> used;
    for (int k : nd.children) {
        bool u = false;
        kn.push_back(prune(k, u, factOf));
        used.push_back(u);
    }
    function<size_t(int)> size = [&](int x) {
        size_t r = nodes[x].steps.size();
        for (int c : nodes[x].children) r += size(c);
        return r;
    };
    int best = -1;
    for (size_t i = 0; i < nd.children.size(); i++)
        if (!used[i] && (best < 0 || size(nd.children[i]) < size(nd.children[best]))) best = (int)i;
    size_t nOwn = nd.steps.size();
    if (best >= 0) {   // a case that does not use its assumption: its proof instead of the split
        int k = nd.children[best];
        ProofNode kid = nodes[k];
        for (int s : kid.steps)
            if (steps[s].st.ax != "$case") nd.steps.push_back(s);
        nd.children = kid.children;
        nd.cases = kid.cases;
        nd.splitLemma = kid.splitLemma;
        nd.splitInstance = kid.splitInstance;
        nd.goal = kid.goal;
        splitFrom[o] = splitFrom[k];
        goalStmt[o] = goalStmt[k];
        N = kn[best];
    } else {
        // a step derived the same way in two or more cases, from facts known before the split: derived once, before it
        auto wits = [&](const ProofTree::RStep& r) {
            set<string> c;
            consts(r.fact, c);
            for (auto& [x, t] : r.inst) {
                ProofFact f;
                f.args.push_back(t);
                consts(f, c);
            }
            return c;
        };
        auto stepKey = [&](const ProofTree::RStep& r) {
            string g = r.st.stmt + "|" + r.st.ax;
            for (auto& f : r.st.from) g += "|" + f;
            return g;
        };
        vector<map<string, vector<int>>> hoistable(
            nd.children.size());   // per kid: signature -> the step, with its hoistable dependencies (in order)
        for (size_t i = 0; i < nd.children.size(); i++) {
            const ProofNode& K = nodes[nd.children[i]];
            set<string> inKid, introduced;
            map<string, vector<int>> chainOf;   // stmt -> the hoistable steps it needs (itself last)
            for (int si : K.steps) {
                auto& r = steps[si];
                bool ok = r.st.ax != "$case";
                set<string> fromC;
                for (auto& f : r.st.from) {
                    auto it = factOf.find(f);
                    if (it != factOf.end()) consts(*it->second, fromC);
                }
                vector<int> chain;
                for (auto& f : r.st.from)
                    if (inKid.count(f)) {
                        auto c = chainOf.find(f);
                        if (c == chainOf.end())
                            ok = false;
                        else
                            for (int x : c->second)
                                if (find(chain.begin(), chain.end(), x) == chain.end()) chain.push_back(x);
                    }
                for (auto& c : wits(r))
                    if (introduced.count(c) && !fromC.count(c)) ok = false;
                inKid.insert(r.st.stmt);
                set<string> fc;
                consts(r.fact, fc);
                bool intro = false;
                for (auto& c : fc)
                    if (!fromC.count(c)) intro = true;
                if (ok) {
                    chain.push_back(si);
                    chainOf[r.st.stmt] = chain;
                    hoistable[i][stepKey(r)] = chain;
                } else if (intro)
                    for (auto& c : fc)
                        if (!fromC.count(c)) introduced.insert(c);
            }
        }
        map<string, int> count;
        for (auto& h : hoistable)
            for (auto& [g, c] : h) count[g]++;
        vector<int> up;
        set<string> upStmt;
        for (size_t i = 0; i < nd.children.size(); i++)
            for (auto& [g, c] : hoistable[i])
                if (count[g] >= 2)
                    for (int si : c)
                        if (upStmt.insert(steps[si].st.stmt).second) up.push_back(si);
        if (!up.empty()) {
            // (the dependencies first: in the order of the steps)
            sort(up.begin(), up.end());
            for (int si : up) nd.steps.push_back(si);
            nOwn = nd.steps.size();
            for (int k : nd.children) {
                vector<int> keep;
                for (int si : nodes[k].steps)
                    if (!upStmt.count(steps[si].st.stmt) || steps[si].st.ax == "$case") keep.push_back(si);
                nodes[k].steps = keep;
            }
            N.insert(upStmt.begin(), upStmt.end());
        }
        for (auto& s : kn) N.insert(s.begin(), s.end());
        for (auto& f : splitFrom[o]) N.insert(f);
        for (auto& c : nd.cases)
            for (auto& f : c) consts(f, N);
        for (auto& [x, t] : nd.splitInstance) {
            ProofFact f;
            f.args.push_back(t);
            consts(f, N);
        }
    }
    walk(nd.steps, nOwn, N);
    return N;
}

// ---------------------------------------------------------------------------------------

// returns an error message, or "" when the proof was written; with equality given as a predicate (equalityPredicate), in terms
// of its axioms: = (and not__eq) written as the predicate
string ProverRun::writeProof(Saturation& S) {
    equalityPredicate.err.clear();
    if (equalityPredicate.on) {   // the given axioms dropped by detectEqualityPredicate: lemmas of the proof
        set<string> have;
        for (auto& a : axiomList) have.insert(a.first);
        for (auto& [n, f] : equalityPredicate.original)
            if (!have.count(n)) axiomList.push_back({n, f});
    }
    string e = extractProofFromFirings(S);
    if (e.empty() && !equalityPredicate.err.empty()) {
        proofFound = false;
        return equalityPredicate.err;
    }
    if (e.empty() &&
        !ruleBase.partOfAxiom.empty()) {   // a part of a conjunction of equations: the given axiom (all its conjuncts)
        Proof& R = foundProof;
        set<string> have;
        vector<ProofLemma> items;
        for (auto& s : R.steps) {
            auto it = ruleBase.partOfAxiom.find(s.lemma);
            if (it != ruleBase.partOfAxiom.end()) s.lemma = it->second;
        }
        for (auto& it : R.lemmas) {
            auto pt = ruleBase.partOfAxiom.find(it.name);
            if (pt == ruleBase.partOfAxiom.end()) {
                if (have.insert(it.name).second) items.push_back(it);
                continue;
            }
            if (!have.insert(pt->second).second) continue;
            for (auto& a : axiomList)
                if (a.first == pt->second) {
                    ProofLemma b;
                    b.name = a.first;
                    b.latex = latex::formula(a.second);
                    b.readFrom(a.second);
                    items.push_back(b);
                    break;
                }
        }
        R.lemmas = items;
    }
    if (!e.empty() || !equalityPredicate.on) return e;
    auto fix = [&](ProofFact& f) {
        if (f.predicate == "=")
            f.predicate = equalityPredicate.pred;
        else if (f.predicate == "not__eq")
            f.predicate = "not__" + equalityPredicate.pred;
    };
    auto fixAll = [&](vector<ProofFact>& v) {
        for (auto& f : v) fix(f);
    };
    Proof& R = foundProof;
    for (auto& it : R.lemmas) {
        fixAll(it.premises);
        fixAll(it.conclusions);
    }
    for (auto& s : R.steps) {
        fix(s.fact);
        fixAll(s.basePremises);
        fixAll(s.baseDisjuncts);
    }
    fixAll(R.goal);
    for (auto& g : R.groups) fixAll(g);
    for (auto& n : R.nodes) {
        for (auto& c : n.cases) fixAll(c);
        fixAll(n.goal);
    }
    fix(R.negatedGoal);
    return "";
}

// ---------------------------------------------------------------------------------------

string ProverRun::extractProofFromFirings(Saturation& /*S*/) {
    bool ownExport = exportProof && !proofFile.empty();   // the caller's own exports: proofs without case splits only
    if (proofGoal.negated && ownExport) return "proofs by contradiction are not supported yet";
    if (searchTree.cases[0].kids.size() && ownExport) return "case splits are not supported yet";
    ProofBuilder P;
    P.prover = this;
    vector<int> enode(signature.elementDefinitions.size(), -1);
    function<int(int)> elem = [&](int e) -> int {
        if (e < 0 || e >= (int)signature.elementDefinitions.size()) return -1;
        if (enode[e] >= 0) return enode[e];
        const ElementDefinition& D = signature.elementDefinitions[e];
        int n = -1;
        if (D.kind == 0 || D.kind == 2)
            n = P.makeTerm(D.name, {});
        else if (D.kind == 1) {
            vector<int> k;
            for (int a : D.args) {
                int x = elem(a);
                if (x < 0) return -1;
                k.push_back(x);
            }
            n = P.makeTerm(signature.relations[D.rel].name, k);
        }
        return enode[e] = n;
    };
    map<string, int> cs;
    for (auto& v : conjecture.vars) {
        string l = v;
        for (auto& c : l) c = (char)tolower(c);
        cs[v] = P.makeTerm("p_" + l, {});
    }
    bool ok = true;
    // the premises (h_00, ...)
    vector<pair<string, GroundLiteral>> hyps;
    for (auto& p : conjecture.prem) {
        vector<GroundLiteral> ls;
        P.groundLiterals(p, cs, ls, ok);
        for (auto& L : ls) {
            char b[16];
            snprintf(b, sizeof b, "h_%02d", (int)hyps.size());
            hyps.push_back({b, L});
            LemmaInstance I;
            I.name = b;
            I.concl = {L};
            P.lemmaInstances.push_back(I);
            P.replayFiring((int)P.lemmaInstances.size() - 1);
        }
    }
    // a disjunctive goal with $true or $false disjuncts: $true makes the goal trivial, $false disjuncts are dropped
    FormP g = conjecture.goal;
    if (g && g->kind == "or") {
        vector<FormP> ds;
        bool tr = false;
        for (auto& d : g->sub) {
            if (d->kind == "true")
                tr = true;
            else if (d->kind != "false")
                ds.push_back(d);
        }
        if (tr) {
            g = make_shared<Formula>(*g);
            g->kind = "true";
            g->sub.clear();
        } else if (ds.size() == 1)
            g = ds[0];
        else if (ds.empty()) {
            g = make_shared<Formula>(*g);
            g->kind = "false";
            g->sub.clear();
        }
    }
    if (!ok) return "unsupported premises";
    vector<GroundLiteral> goal;
    P.groundLiterals(g, cs, goal, ok);
    proofGoal.hasAlternatives = false;
    proofGoal.alternatives.clear();
    if (!ok) {   // disjunctions or existentials: proved by an alternative that holds
        goal.clear();
        if (!g || !ProofGoal::alternativesOf(g, proofGoal.alternatives)) return "unsupported goal";
        proofGoal.hasAlternatives = true;
        proofGoal.constants = cs;
    }
    for (auto& L : goal)
        for (int n : L.a) P.addTerm(n);
    auto negGoal = [&]() {   // the negated goal: the last premise (contrapositives)
        if (!proofGoal.negated || hyps.empty()) return;
        auto& L = hyps.back().second;
        ProofFact f;
        f.predicate = L.eq ? "=" : L.p;
        function<ProofTerm(int)> pt = [&](int x) {
            ProofTerm r;
            r.symbol = P.nodes[x].functor;
            if (!P.nodes[x].args.empty()) {
                r.isAtom = false;
                for (int c : P.nodes[x].args) r.args.push_back(pt(c));
            }
            return r;
        };
        for (int x : L.a) f.args.push_back(pt(x));
        foundProof.byContradiction = true;
        foundProof.negatedGoal = f;
    };
    if (searchTree.cases[0].kids.empty()) {   // a proof without case splits: the firings in order
        for (auto& F : searchTree.firingLog) {
            LemmaInstance I;
            string e = firingLemmaInstance(P, elem, F, I);
            if (!e.empty()) return e;
            P.lemmaInstances.push_back(I);
            P.replayFiring((int)P.lemmaInstances.size() - 1);
        }
        // the proof of the goal, written in LaTeX and Rocq
        string e = extractProof(P, hyps, goal);
        if (e.empty()) negGoal();
        return e;
    }
    // with case splits
    searchTree.cases[0].begin = 0;
    ProofTree T;
    T.nodes.emplace_back();
    T.splitFrom.emplace_back();
    T.caseOf.emplace_back();
    vector<ElementDefinition> saved = signature.elementDefinitions;
    string e = buildProofTree(P, enode, 0, false, 0, T, goal);
    signature.elementDefinitions = saved;
    if (!e.empty()) return e;
    {   // simplified
        map<string, const ProofFact*> factOf;
        for (auto& r : T.steps) factOf.emplace(r.st.stmt, &r.fact);
        bool u = false;
        T.prune(0, u, factOf);
    }
    Proof& R = foundProof;
    R = Proof();
    R.name = conjecture.name;
    map<string, int> axIdx;
    for (size_t i = 0; i < axiomList.size(); i++) axIdx[axiomList[i].first] = (int)i;
    vector<string> used;
    set<string> usedSet;
    for (auto& r : T.steps)
        if (usedSet.insert(r.st.ax).second) used.push_back(r.st.ax);
    for (auto& nd : T.nodes)
        if (!nd.splitLemma.empty() && usedSet.insert(nd.splitLemma).second) used.push_back(nd.splitLemma);
    for (auto& r : T.steps)
        if (!r.extra.baseLemma.empty() && usedSet.insert(r.extra.baseLemma).second) used.push_back(r.extra.baseLemma);
    for (int pass = 0; pass < 2; pass++)
        for (auto& n : used)
            if (axIdx.count(n) && Proof::isPremiseName(n) == (pass == 1)) {
                ProofLemma it;
                it.name = n;
                it.latex = latex::formula(axiomList[axIdx[n]].second);
                it.isPremise = pass == 1;
                it.readFrom(axiomList[axIdx[n]].second);
                R.lemmas.push_back(it);
            }
    {   // the premises, and equality and substitution (as in extractProof)
        function<ProofTerm(int)> pt = [&](int x) {
            ProofTerm r;
            r.symbol = P.nodes[x].functor;
            if (!P.nodes[x].args.empty()) {
                r.isAtom = false;
                for (int c : P.nodes[x].args) r.args.push_back(pt(c));
            }
            return r;
        };
        for (auto& [n, L] : hyps) {
            ProofLemma it;
            it.name = n;
            it.latex = P.statementOf(L) + "\\;";
            it.isPremise = true;
            ProofFact f;
            f.predicate = L.eq ? "=" : L.p;
            for (int x : L.a) f.args.push_back(pt(x));
            it.conclusions.push_back(f);
            R.lemmas.push_back(it);
        }
        for (auto& n : T.axOrder) {
            ProofLemma it;
            it.name = n;
            it.latex = T.axText[n];
            R.lemmas.push_back(it);
        }
        for (auto& L : goal) {
            ProofFact f;
            f.predicate = L.eq ? "=" : L.p;
            for (int x : L.a) f.args.push_back(pt(x));
            R.goal.push_back(f);
        }
    }
    // the steps, in the order of the nodes (depth first): a statement refers to its latest derivation on the path
    R.nodes.resize(T.nodes.size());
    map<string, int> grp;
    function<string(int, map<string, int>)> emitNode = [&](int o, map<string, int> at) -> string {
        ProofNode& pn = R.nodes[o];
        pn.cases = T.nodes[o].cases;
        pn.goal = T.nodes[o].goal;
        pn.splitLemma = T.nodes[o].splitLemma;
        pn.splitInstance = T.nodes[o].splitInstance;
        pn.children = T.nodes[o].children;
        for (int si : T.nodes[o].steps) {
            auto& r = T.steps[si];
            ProofStep s = r.extra;
            s.fact = r.fact;
            s.lemma = r.st.ax;
            s.instance = r.inst;
            if (!r.gkey.empty()) {
                auto gi = grp.find(r.gkey);
                if (gi == grp.end()) {
                    gi = grp.emplace(r.gkey, (int)R.groups.size()).first;
                    R.groups.push_back(r.gconcl);
                }
                s.group = gi->second;
            }
            for (auto& f : r.st.from) {
                auto it = at.find(f);
                if (it == at.end()) return "a step uses a fact not derived before: " + f;
                s.from.push_back(it->second);
            }
            at[r.st.stmt] = (int)R.steps.size();
            pn.steps.push_back((int)R.steps.size());
            R.steps.push_back(s);
        }
        for (auto& f : T.splitFrom[o]) {
            auto it = at.find(f);
            if (it == at.end()) return "a split uses a fact not derived before: " + f;
            pn.splitFrom.push_back(it->second);
        }
        for (int k : T.nodes[o].children) {
            string e = emitNode(k, at);
            if (!e.empty()) return e;
        }
        return "";
    };
    e = emitNode(0, {});
    if (!e.empty()) return e;
    negGoal();
    proofFound = true;
    return "";
}

}   // namespace adglib
