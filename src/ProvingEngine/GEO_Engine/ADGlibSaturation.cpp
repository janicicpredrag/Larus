// ADGlibSaturation.cpp: the facts (an e-graph as relations), matching, firing, levels and case splits (the prover's core, see ADGlibProver.cpp).
#include "ADGlibProverInternal.h"

namespace adglib {

// ------------------------------------------------------------------------------------------------------------------
// Matching

// ---------------------------------------------------------------------------------------

class Matcher {
public:
    Saturation& S;
    const Rule& R;
    vector<int> bind;
    vector<int> order;
    int deltaAtom;
    int deltaRound;
    vector<vector<int>>& out;   // bindings found
    Matcher(Saturation& s, const Rule& r, vector<vector<int>>& o) : S(s), R(r), out(o) {}
    void run(int di, int dr) {
        deltaAtom = di;
        deltaRound = dr;
        bind.assign(R.nvars, -1);
        // join order: the delta atom first, then greedily the atom with most bound variables
        order.clear();
        order.push_back(di);
        vector<char> used(R.prem.size(), 0);
        used[di] = 1;
        vector<char> b(R.nvars, 0);
        for (int x : R.prem[di].a) b[x] = 1;
        for (size_t k = 1; k < R.prem.size(); k++) {
            int best = -1;
            double bestScore = -1;
            for (size_t i = 0; i < R.prem.size(); i++)
                if (!used[i]) {
                    int nb = 0, nfree = 0;
                    for (int x : R.prem[i].a) {
                        nb += b[x];
                        if (!b[x] && !R.singleton[x]) nfree++;
                    }
                    double score = nb * 1e9 - (double)S.tables[R.prem[i].rel].size();
                    if (nfree == 0 && nb > 0) score += 1e15;
                    if (nb == 0) score = -1e18 - (double)S.tables[R.prem[i].rel].size();
                    if (S.prover->signature.relations[R.prem[i].rel]
                            .isFun) {   // a functional lookup (all inputs bound, e.g. a constant): at most one tuple
                        bool in = true;
                        for (size_t c = 0; c + 1 < R.prem[i].a.size(); c++)
                            if (!b[R.prem[i].a[c]]) in = false;
                        if (in) score = max(score, 1e14);
                    }
                    if (score > bestScore || best < 0) {
                        bestScore = score;
                        best = (int)i;
                    }
                }
            used[best] = 1;
            order.push_back(best);
            for (int x : R.prem[best].a) b[x] = 1;
        }
        step(0);
    }
    bool aborted = false, overBound = false;
    long steps = 0, bound = S.prover->limits.bindingsMax;
    vector<int> keyBuf;
    void step(size_t k) {
        if (aborted) return;
        if ((++steps & 0xFFFF) == 0 && S.prover->limits.elapsedSeconds() > S.prover->limits.timeLimit) {
            aborted = true;
            return;
        }
        if (k == order.size()) {
            out.push_back(bind);
            if ((long)out.size() > bound) aborted = overBound = true;
            return;
        }
        const Atom& A = R.prem[order[k]];
        const Table& T = S.tables[A.rel];
        if (T.arity == 0) {
            if (T.size()) step(k + 1);
            return;
        }
        if (T.isFun) {   // all inputs bound: a direct lookup of the arguments, at most one tuple
            int n = T.arity - 1;
            bool in = true;
            for (int c = 0; c < n; c++)
                if (bind[A.a[c]] < 0) {
                    in = false;
                    break;
                }
            if (in) {
                vector<int>& key = keyBuf;
                key.resize(n);
                for (int c = 0; c < n; c++) key[c] = bind[A.a[c]];
                auto it = T.tupleIndex.find(key);
                if (it == T.tupleIndex.end()) return;
                size_t t = (size_t)it->second;
                int ai = order[k];
                if (ai == deltaAtom && T.stamp[t] < deltaRound) return;
                if (ai < deltaAtom && T.stamp[t] >= deltaRound) return;
                int v = A.a[n], o = T.at(t, n);
                if (bind[v] >= 0) {
                    if (bind[v] == o) step(k + 1);
                    return;
                }
                bind[v] = o;
                step(k + 1);
                bind[v] = -1;
                return;
            }
        }
        if (!T.isFun) {   // all columns bound: a direct lookup of the tuple
            bool all = true;
            for (int c = 0; c < T.arity; c++)
                if (bind[A.a[c]] < 0) {
                    all = false;
                    break;
                }
            if (all) {
                vector<int>& key = keyBuf;
                key.resize(T.arity);
                for (int c = 0; c < T.arity; c++) key[c] = bind[A.a[c]];
                auto it = T.tupleIndex.find(key);
                if (it == T.tupleIndex.end()) return;
                size_t t = (size_t)it->second;
                int ai = order[k];
                if (ai == deltaAtom && T.stamp[t] < deltaRound) return;
                if (ai < deltaAtom && T.stamp[t] >= deltaRound) return;
                step(k + 1);
                return;
            }
        }
        const vector<int>* cand = nullptr;
        int bestc = -1;
        for (int c = 0; c < T.arity; c++)
            if (bind[A.a[c]] >= 0) {
                auto it = T.columnIndex[c].find(bind[A.a[c]]);
                if (it == T.columnIndex[c].end()) return;
                if (!cand || it->second.size() < cand->size()) {
                    cand = &it->second;
                    bestc = c;
                }
            }
        int ai = order[k];   // semi-naive: atoms before the delta atom are old, the delta atom is new
        bool mustNew = (ai == deltaAtom), mustOld = (ai < deltaAtom);
        bool exist = true;
        for (int c = 0; c < T.arity; c++)
            if (bind[A.a[c]] < 0 && !R.singleton[A.a[c]]) exist = false;
        if (exist) {   // only an existence check: no enumeration of the singleton positions
            auto ok = [&](size_t t) {
                if (mustNew && T.stamp[t] < deltaRound) return false;
                if (mustOld && T.stamp[t] >= deltaRound) return false;
                for (int c = 0; c < T.arity; c++) {
                    int v = A.a[c];
                    if (bind[v] >= 0 && bind[v] != T.at(t, c)) return false;
                }
                return true;
            };
            if (cand) {
                for (int t : *cand)
                    if (ok((size_t)t)) {
                        step(k + 1);
                        return;
                    }
            } else if (mustNew && deltaRound == S.round - 1) {
                for (int t : T.delta)
                    if (ok((size_t)t)) {
                        step(k + 1);
                        return;
                    }
            } else
                for (size_t t = 0; t < T.size(); t++)
                    if (ok(t)) {
                        step(k + 1);
                        return;
                    }
            return;
        }
        auto tryTuple = [&](size_t t) {
            if (mustNew && T.stamp[t] < deltaRound) return;
            if (mustOld && T.stamp[t] >= deltaRound) return;
            int setv[32], ns = 0;
            for (int c = 0; c < T.arity; c++) {
                int v = A.a[c], x = T.at(t, c);
                if (bind[v] >= 0) {
                    if (bind[v] != x) {
                        for (int i = 0; i < ns; i++) bind[setv[i]] = -1;
                        return;
                    }
                } else {
                    bind[v] = x;
                    setv[ns++] = v;
                }
            }
            step(k + 1);
            for (int i = 0; i < ns; i++) bind[setv[i]] = -1;
        };
        if (cand) {
            for (int t : *cand) tryTuple((size_t)t);
        } else if (mustNew && deltaRound == S.round - 1) {
            for (int t : T.delta) tryTuple((size_t)t);
        } else
            for (size_t t = 0; t < T.size(); t++) tryTuple(t);
        (void)bestc;
    }
};

// apply the conclusion of rule R under binding b; returns false if the depth bound blocked it
// returns -1 if fired; otherwise the level needed (NEVER: blocked by the absolute bounds)

// ---------------------------------------------------------------------------------------

// proofs: log a firing; an abstracted term f(X1..Xn) = V gets the arguments of an f-term with value V
void ProverRun::logFiringAt(Saturation& S, const Rule& R, const vector<int>& b,
                            int disj) {   // disj: the disjunct (-1: $false)
    Firing F;
    F.rule = searchTree.currentRule;
    F.disj = disj;
    F.bind = b;
    for (auto& [v, t] : R.abs) {
        int rel = signature.relationId(t->name, (int)t->args.size(), true);
        Table& T = S.tables[rel];
        int want = S.find(b[v]);
        vector<int> args;
        if (T.arity && (int)T.columnIndex.size() == T.arity) {
            auto it = T.columnIndex[T.arity - 1].find(b[v]);
            if (it != T.columnIndex[T.arity - 1].end())
                for (int k : it->second)
                    if (S.find(T.at(k, T.arity - 1)) == want) {
                        for (int c = 0; c + 1 < T.arity; c++) args.push_back(T.at(k, c));
                        break;
                    }
        }
        if (args.empty())
            for (size_t k = 0; k < T.size(); k++)
                if (S.find(T.at(k, T.arity - 1)) == want) {
                    for (int c = 0; c + 1 < T.arity; c++) args.push_back(T.at(k, c));
                    break;
                }
        F.absArgs.push_back(args);
    }
    searchTree.firingLog.push_back(std::move(F));
}

// ---------------------------------------------------------------------------------------

void ProverRun::logFiring(Saturation& S, const Rule& R, const vector<int>& b, const Disjunct& D) {
    logFiringAt(S, R, b, (int)(&D - &R.concl[0]));
}

// ---------------------------------------------------------------------------------------

// the weight of the fresh witnesses of D for binding b: one more than the heaviest bound element (1 if none is needed)
int Saturation::witnessWeight(const vector<int>& b, const Disjunct& D) {
    bool need = false;
    for (int x : D.exvars)
        if (b[x] < 0) need = true;
    if (!need) return 1;
    int w = 1;
    for (int v : b)
        if (v >= 0) w = max(w, weight[find(v)] + 1);
    return w;
}
// the label of a rule instance: the labels of its premise tuples and of the classes of its elements (~0: unknown)

// ---------------------------------------------------------------------------------------

uint64_t ProverRun::premisesLabel(Saturation& S, const Rule& R, const vector<int>& b) {
    if (!S.anyLab) return 0;
    uint64_t l = 0;
    vector<int> k;
    for (auto& a : R.prem) {
        Table& T = S.tables[a.rel];
        k.clear();
        bool fun = signature.relations[a.rel].isFun;
        for (size_t i = 0; i < a.a.size(); i++) {
            int x = b[a.a[i]];
            if (x < 0) return ~0ULL;
            x = S.find(x);
            l |= S.clab[x];
            if (!fun || i + 1 < a.a.size()) k.push_back(x);
        }
        auto it = T.tupleIndex.find(k);
        if (it == T.tupleIndex.end() || !searchTree.trackLabels) return ~0ULL;
        l |= T.caseLabels[it->second];
    }
    for (int x : b)
        if (x >= 0) l |= S.clab[S.find(x)];
    return l;
}

// ---------------------------------------------------------------------------------------

struct LabelScope {
    Saturation& S;
    uint64_t old;
    LabelScope(Saturation& s, uint64_t l) : S(s), old(s.curLab) { S.curLab = l; }
    ~LabelScope() { S.curLab = old; }
};

// ---------------------------------------------------------------------------------------

int ProverRun::fireIfNew(Saturation& S, const Rule& R, vector<int> b, const Disjunct& D) {
    LabelScope g(S, premisesLabel(S, R, b) | searchTree.caseLabel);
    return applyConclusion(S, R, b, D);
}

// ---------------------------------------------------------------------------------------

int ProverRun::applyConclusion(Saturation& S, const Rule& R, vector<int> b, const Disjunct& D) {
    // a fresh witness weighs one more than the heaviest element it is made from; it waits until the level allows it,
    // so that every level is finite (as in a breadth-first search by proof depth). Witnesses come first: terms of the
    // conclusion may contain them (e.g. ? [Y] : op(X,Y) = e).
    int exw = 1;
    if (!D.exvars.empty()) {
        for (int v : b)
            if (v >= 0) exw = max(exw, S.weight[S.find(v)] + 1);
        bool need = false;
        for (int x : D.exvars)
            if (b[x] < 0) need = true;
        if (need && exw > S.level) return exw;
    }
    vector<int> fresh;
    for (int x : D.exvars)
        if (b[x] < 0) {
            b[x] = S.fresh(0, exw);
            S.domain.push_back(b[x]);
            fresh.push_back(b[x]);
            if (buildProof) {
                ElementDefinition E;
                E.kind = 2;
                E.name = "w_" + to_string(b[x]);
                signature.defineElement(b[x], E);
            }
        }
    for (auto& a : R.create) {
        vector<int>& args = fireArgs;
        args.clear();
        int d = 0, w = 1;
        bool unbound = false;
        for (size_t i = 0; i + 1 < a.a.size(); i++) {
            if (b[a.a[i]] < 0) {
                unbound = true;
                break;
            }
            args.push_back(S.find(b[a.a[i]]));
            d = max(d, S.depth[args.back()]);
            w += S.weight[args.back()];
        }
        if (unbound) continue;   // a term of another disjunct (over its witnesses)
        int out = b[a.a.back()];
        int ex = S.lookupFun(a.rel, args);
        if (ex < 0 && out < 0) {
            if (w > S.level && fresh.empty()) return w;   // (with new witnesses, their terms are made now)
        }
        b[a.a.back()] = S.insertFun(a.rel, args, out);
    }
    for (auto& a : D.atoms) {
        vector<int>& t = fireTuple;
        t.clear();
        for (int x : a.a) t.push_back(b[x]);
        S.insertPred(a.rel, t);
    }
    for (auto& e : D.eqs)
        if (S.find(b[e.first]) != S.find(b[e.second])) S.unite(b[e.first], b[e.second]);
    if (buildProof && searchTree.currentRule >= 0) logFiring(S, R, b, D);
    return -1;
}

// ---------------------------------------------------------------------------------------

// does the disjunct hold already (for existentials / disjunctions)? only checks atoms with all args bound
// is there a witness for the existential variables of D (atoms and equations, binding b), atoms from index i on?
bool Saturation::findWitness(const Disjunct& D, vector<int>& b, size_t i) {
    if (i == D.atoms.size()) {
        for (auto& e : D.eqs)
            for (int x : {e.first, e.second})
                if (b[x] < 0) {   // a variable only in equations: any element
                    for (int v : domain) {
                        b[x] = v;
                        if (findWitness(D, b, i)) {
                            b[x] = -1;
                            return true;
                        }
                    }
                    b[x] = -1;
                    return false;
                }
        for (auto& e : D.eqs)
            if (find(b[e.first]) != find(b[e.second])) return false;
        return true;
    }
    auto& a = D.atoms[i];
    const Table& T = tables[a.rel];
    bool allBound = true;
    for (int x : a.a)
        if (b[x] < 0) allBound = false;
    if (allBound && T.isFun) {
        vector<int> t;
        for (size_t c = 0; c + 1 < a.a.size(); c++) t.push_back(find(b[a.a[c]]));
        auto it = T.tupleIndex.find(t);
        return it != T.tupleIndex.end() && find(T.at(it->second, T.arity - 1)) == find(b[a.a.back()]) &&
               findWitness(D, b, i + 1);
    }
    if (allBound) {
        vector<int> t;
        for (int x : a.a) t.push_back(find(b[x]));
        return T.tupleIndex.count(t) && findWitness(D, b, i + 1);
    }
    for (size_t k = 0; k < T.size(); k++) {
        vector<int> saved = b;
        bool ok = true;
        for (size_t c = 0; c < a.a.size() && ok; c++) {
            int v = find(T.at(k, (int)c));
            int& x = b[a.a[c]];
            if (x < 0)
                x = v;
            else if (find(x) != v)
                ok = false;
        }
        if (ok && findWitness(D, b, i + 1)) {
            b = saved;
            return true;
        }
        b = saved;
    }
    return false;
}

// ---------------------------------------------------------------------------------------

bool ProverRun::conclusionHolds(Saturation& S, const Rule& R, const vector<int>& b0, const Disjunct& D) {
    vector<int>& b = holdsBinding;
    b.assign(b0.begin(), b0.end());
    if (!D.exvars.empty() && !D.isFalse) {   // terms over the witnesses (? [Y] : op(X,Y) = e): searched as relations
        bool overEx = false;
        set<int> ex(D.exvars.begin(), D.exvars.end());
        for (auto& a : R.create)
            for (size_t i = 0; i + 1 < a.a.size(); i++)
                if (ex.count(a.a[i])) overEx = true;
        if (overEx) {
            Disjunct D2 = D;
            D2.atoms.clear();
            for (auto& a : R.create) D2.atoms.push_back(a);
            D2.atoms.insert(D2.atoms.end(), D.atoms.begin(), D.atoms.end());
            vector<int> bb(b0.begin(), b0.end());
            return S.findWitness(D2, bb, 0);
        }
    }
    for (auto& a : R.create) {
        vector<int>& args = holdsArgs;
        args.clear();
        for (size_t i = 0; i + 1 < a.a.size(); i++) {
            if (b[a.a[i]] < 0) return false;
            args.push_back(b[a.a[i]]);
        }
        int o = S.lookupFun(a.rel, args);
        if (o < 0) return false;
        if (b[a.a.back()] >= 0 && S.find(b[a.a.back()]) != o) return false;
        b[a.a.back()] = o;
    }
    if (D.isFalse) return false;
    if (!D.exvars.empty()) return S.findWitness(D, b, 0);   // an existential holds if some elements witness it
    for (auto& a : D.atoms) {
        vector<int>& t = holdsTuple;
        t.clear();
        for (int x : a.a) {
            if (b[x] < 0) return false;
            t.push_back(S.find(b[x]));
        }
        if (!S.tables[a.rel].tupleIndex.count(t)) return false;
    }
    for (auto& e : D.eqs)
        if (S.find(b[e.first]) != S.find(b[e.second])) return false;
    return true;
}

// ---------------------------------------------------------------------------------------

bool ProverRun::goalHolds(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst) {
    searchTree.closingLabel = ~0ULL;
    return goalHoldsWithLabel(S, goals, gconst);
}

// ---------------------------------------------------------------------------------------

bool ProverRun::goalHoldsWithLabel(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst) {
    for (auto& g : goals) {   // a disjunction of goals; each a conjunction over constants
        vector<int> b(g.nvars, -1);
        for (size_t i = 0; i < gconst.size() && i < b.size(); i++) b[i] = gconst[i];
        bool ok = true;
        bool openTerm = false;
        for (auto& a : g.create) {
            vector<int> args;
            for (size_t i = 0; i + 1 < a.a.size(); i++) {
                if (b[a.a[i]] < 0) {
                    openTerm = true;
                    break;
                }
                args.push_back(b[a.a[i]]);
            }
            if (openTerm) break;
            int o = S.lookupFun(a.rel, args);
            if (o < 0) {
                ok = false;
                break;
            }
            b[a.a.back()] = o;
        }
        if (openTerm) {   // terms over existential goal variables: the function tables are searched as relations
            Disjunct D;
            D.atoms = g.create;
            D.atoms.insert(D.atoms.end(), g.atoms.begin(), g.atoms.end());
            D.eqs = g.eqs;
            vector<int> b2(g.nvars, -1);
            for (size_t i = 0; i < gconst.size() && i < b2.size(); i++) b2[i] = gconst[i];
            if (S.findWitness(D, b2, 0)) {
                return true;
            }
            continue;
        }
        if (!ok) continue;
        bool open = false;
        for (auto& a : g.atoms)
            for (int x : a.a)
                if (b[x] < 0) open = true;
        for (auto& e : g.eqs)
            if (b[e.first] < 0 || b[e.second] < 0) open = true;
        if (open) {
            Disjunct D;
            D.atoms = g.atoms;
            D.eqs = g.eqs;
            if (S.findWitness(D, b, 0)) return true;
            continue;
        }   // ? [Y] : ...
        for (auto& a : g.atoms) {
            vector<int> t;
            for (int x : a.a) t.push_back(S.find(b[x]));
            if (!S.tables[a.rel].tupleIndex.count(t)) {
                ok = false;
                break;
            }
        }
        if (!ok) continue;
        for (auto& e : g.eqs)
            if (S.find(b[e.first]) != S.find(b[e.second])) {
                ok = false;
                break;
            }
        if (ok) {
            uint64_t l = 0;   // (witness searches above keep the label unknown: no backjump)
            for (int x : b)
                if (x >= 0) l |= S.clab[S.find(x)];
            if (searchTree.trackLabels)
                for (auto& a : g.atoms) {
                    vector<int> t;
                    for (int x : a.a) t.push_back(S.find(b[x]));
                    l |= S.tables[a.rel].caseLabels[S.tables[a.rel].tupleIndex[t]];
                }
            searchTree.closingLabel = l;
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------------------

struct Pending {
    int rule;
    vector<int> bind;
};

// ---------------------------------------------------------------------------------------

void Saturation::postponeFiring(int lvl, int ri, const vector<int>& b) {
    if (lvl < 0 || lvl >= NEVER) return;
    blocked[lvl].push_back({ri, b});
    nblocked++;
}

// ---------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

void ProverRun::buildPremiseTemplates() {
    set<pair<int, vector<int>>> seen, trigSeen;
    for (auto& cr :
         ruleBase
             .existentialGoalTerms) {   // e.g. ? [H] : rich(father(father(H))): the terms father(_), father(father(_))
        map<int, int> prod;
        for (auto& a : cr)
            if (!prod.count(a.a.back())) prod[a.a.back()] = a.rel;
        for (auto& a : cr) {
            vector<int> ps;
            for (size_t i = 0; i + 1 < a.a.size(); i++) {
                auto it = prod.find(a.a[i]);
                ps.push_back(it == prod.end() ? -1 : it->second);
            }
            if (seen.insert({a.rel, ps}).second) ruleBase.premiseTemplates.push_back({a.rel, ps});
        }
    }
    // Guarded rules (e.g. an equation s = t that applies once s exists) make no terms. Without any premise template
    // (as in f(f(f(X))) = X), their trigger terms become templates too, or no term would ever be made.
    bool anyPlain = false;
    for (auto& R : ruleBase.rules)
        if (!R.trigger)
            for (auto& a : R.prem)
                if (signature.relations[a.rel].isFun) anyPlain = true;
    bool useTrig = !anyPlain;
    for (auto& R : ruleBase.rules) {
        auto& into = R.trigger && !useTrig
                         ? ruleBase.triggerTemplates
                         : ruleBase.premiseTemplates;   // (made once the search has nothing else to do)
        map<int, int> prod;
        for (auto& a : R.prem)
            if (signature.relations[a.rel].isFun && !prod.count(a.a.back())) prod[a.a.back()] = a.rel;
        for (size_t ai = 0; ai < R.prem.size(); ai++) {
            const Atom& a = R.prem[ai];
            if (!signature.relations[a.rel].isFun) continue;
            vector<int>
                ps;   // producer of each argument; -1: any element of the sort; -2-j: the same variable as argument j
            for (size_t i = 0; i + 1 < a.a.size(); i++) {
                int same = -1;
                for (size_t j = 0; j < i; j++)
                    if (a.a[j] == a.a[i]) {
                        same = (int)j;
                        break;
                    }
                if (same >= 0) {
                    ps.push_back(-2 - same);
                    continue;
                }
                auto it = prod.find(a.a[i]);
                ps.push_back(it == prod.end() ? -1 : it->second);
            }
            if (&into == &ruleBase.premiseTemplates ? seen.insert({a.rel, ps}).second : !trigSeen.count({a.rel, ps})) {
                if (&into != &ruleBase.premiseTemplates) trigSeen.insert({a.rel, ps});
                into.push_back({a.rel, ps});
            }
        }
    }
    vector<pair<int, vector<int>>> trig;   // the guards' own templates: those that are not templates anyway
    for (auto& t : ruleBase.triggerTemplates)
        if (!seen.count(t)) trig.push_back(t);
    ruleBase.triggerTemplates.swap(trig);
}

// ---------------------------------------------------------------------------------------

// Fairness: create every well-sorted term f(e1,..,en) over existing elements with weight 1 + w(e1) + .. + w(en) <= L.
// Every ground term is thus created at the level of its weight, so every ground rule instance is eventually matched.
long ProverRun::createTermsUpToWeight(Saturation& S, int L) {
    map<int, vector<int>> bySort;
    vector<int> unsorted;
    for (int x = 0; x < (int)S.parent.size(); x++)
        if (S.find(x) == x && S.weight[x] <= L - 1) {
            if (S.esort[x] < 0)
                unsorted.push_back(x);
            else
                bySort[S.esort[x]].push_back(x);
        }
    long made = 0;
    vector<pair<int, vector<int>>> templates = ruleBase.premiseTemplates;
    if (S.guardTerms)
        templates.insert(templates.end(), ruleBase.triggerTemplates.begin(), ruleBase.triggerTemplates.end());
    map<int, vector<int>> outputs;   // function -> its existing values (representatives) of weight <= L - 1
    for (auto& [r, ps] : templates)
        for (int p : ps)
            if (p >= 0 && !outputs.count(p)) {   // values of producing functions
                Table& T = S.tables[p];
                set<int> o;
                for (size_t k = 0; k < T.size(); k++) {
                    int y = S.find(T.at(k, T.arity - 1));
                    if (S.weight[y] <= L - 1) o.insert(y);
                }
                outputs[p] = vector<int>(o.begin(), o.end());
            }
    for (auto& tp : templates) {
        int r = tp.first;
        auto& ps = tp.second;   // C++17 lambdas cannot capture structured bindings
        int n = signature.relations[r].arity - 1;
        vector<vector<int>> cand(n);
        bool ok = true;
        for (int i = 0; i < n; i++) {
            if (ps[i] >= 0)
                cand[i] = outputs[ps[i]];
            else if (ps[i] <= -2) {
                cand[i] = {-1};
                continue;
            }   // repeated argument: filled in by rec
            else {
                int s = signature.argumentSorts[r][i];
                if (s < 0) {
                    for (auto& kv : bySort) cand[i].insert(cand[i].end(), kv.second.begin(), kv.second.end());
                } else if (bySort.count(s))
                    cand[i] = bySort[s];
                cand[i].insert(cand[i].end(), unsorted.begin(), unsorted.end());
            }
            if (cand[i].empty()) {
                ok = false;
                break;
            }
            stable_sort(cand[i].begin(), cand[i].end(), [&](int a, int b) { return S.weight[a] < S.weight[b]; });
        }
        if (!ok) continue;
        vector<int> args(n);
        function<void(int, int)> rec = [&](int i, int budget) {
            if ((long)S.parent.size() > limits.maxElements) return;
            if (i == n) {
                if (S.lookupFun(r, args) < 0) {
                    S.insertFun(r, args, -1);
                    made++;
                }
                return;
            }
            if (ps[i] <= -2) {
                int x = args[-2 - ps[i]], w = S.weight[x];
                if (w <= budget - (n - 1 - i)) {
                    args[i] = x;
                    rec(i + 1, budget - w);
                }
                return;
            }
            for (int x : cand[i]) {
                int w = S.weight[x];
                if (w > budget - (n - 1 - i)) break;
                args[i] = x;
                rec(i + 1, budget - w);
            }
        };
        rec(0, L - 1);
    }
    return made;
}

// ---------------------------------------------------------------------------------------

// returns PROVED, TIMEOUT, RESOURCE, SATURATED (no new terms possible: a finite model), or OPEN (the level reached cap)
// One undecided instance of the excluded middle p(t) | not__p(t) (neither side holds yet): first one about an atom
// of the goal (proof by contradiction); unless goalOnly, then any, over elements of increasing weight.
bool ProverRun::findCaseSplit(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst, bool goalOnly,
                              Pending& out) {
    vector<int> emRules;
    for (size_t ri = 0; ri < ruleBase.rules.size(); ri++)
        if (ruleBase.excludedMiddleRules.count(ruleBase.rules[ri].name)) emRules.push_back((int)ri);
    if (emRules.empty()) return false;
    auto undecided = [&](int ri, const vector<int>& b) {
        const Rule& R = ruleBase.rules[ri];
        for (auto& D : R.concl) {
            if (conclusionHolds(S, R, b, D)) return false;
        }
        return true;
    };
    for (int ri : emRules) {
        const Rule& R = ruleBase.rules[ri];
        for (auto& g : goals) {
            vector<int> gb(g.nvars, -1);
            for (size_t i = 0; i < gconst.size() && i < gb.size(); i++) gb[i] = gconst[i];
            for (auto& ga : g.atoms)
                for (auto& D : R.concl)
                    for (auto& a : D.atoms)
                        if (a.rel == ga.rel) {
                            vector<int> b(R.nvars, -1);
                            bool ok = true;
                            for (size_t c = 0; c < a.a.size() && ok; c++) {
                                int y = gb[ga.a[c]];
                                if (y < 0)
                                    ok = false;
                                else
                                    b[a.a[c]] = S.find(y);
                            }
                            for (int x : R.domainVars)
                                if (b[x] < 0) ok = false;
                            if (ok && undecided(ri, b)) {
                                out = {ri, b};
                                return true;
                            }
                        }
        }
    }
    if (goalOnly) return false;
    for (int ri : emRules)
        if (ruleBase.rules[ri].domainVars.empty()) {
            vector<int> b(ruleBase.rules[ri].nvars, -1);
            if (undecided(ri, b)) {
                out = {ri, b};
                return true;
            }
        }
    vector<int> el;
    for (int e = 0; e < (int)S.parent.size(); e++)
        if (S.find(e) == e) el.push_back(e);
    stable_sort(el.begin(), el.end(), [&](int a, int b) { return S.weight[a] < S.weight[b]; });
    for (size_t n = 1; n <= el.size(); n++)   // tuples whose heaviest element is el[n-1]
        for (int ri : emRules) {
            const Rule& R = ruleBase.rules[ri];
            int k = (int)R.domainVars.size();
            if (k == 0) continue;
            vector<size_t> ix(k, 0);
            for (;;) {
                bool hasLast = false;
                for (size_t v : ix)
                    if (v == n - 1) hasLast = true;
                if (hasLast) {
                    vector<int> b(R.nvars, -1);
                    for (int j = 0; j < k; j++) b[R.domainVars[j]] = el[ix[j]];
                    if (undecided(ri, b)) {
                        out = {ri, b};
                        return true;
                    }
                }
                int j = 0;
                while (j < k && ++ix[j] == n) {
                    ix[j] = 0;
                    j++;
                }
                if (j == k) break;
                if (limits.elapsedSeconds() > limits.timeLimit) return false;
            }
        }
    return false;
}

// ---------------------------------------------------------------------------------------

// the sort of rule variable x, from its first position in a conclusion (or a created term); -1 if unknown
int ProverRun::ruleVariableSort(const Rule& R, int x) {
    for (auto& D : R.concl)
        for (auto& a : D.atoms)
            for (size_t i = 0; i < a.a.size(); i++)
                if (a.a[i] == x && a.rel < (int)signature.argumentSorts.size() &&
                    i < signature.argumentSorts[a.rel].size())
                    return signature.argumentSorts[a.rel][i];
    for (auto& a : R.create)
        for (size_t i = 0; i < a.a.size(); i++)
            if (a.a[i] == x && a.rel < (int)signature.argumentSorts.size() && i < signature.argumentSorts[a.rel].size())
                return signature.argumentSorts[a.rel][i];
    return -1;
}

// ---------------------------------------------------------------------------------------

Result ProverRun::saturate(Saturation& S, const vector<Goal>& goals, const vector<int>& gconst, int splitDepth,
                           int cap) {
    size_t lastDomain = 0;
    for (;;) {
        if (limits.elapsedSeconds() > limits.timeLimit) return TIMEOUT;
        if ((long)S.parent.size() > limits.maxElements) return RESOURCE;
        S.rebuild();
        if (goalHolds(S, goals, gconst)) return PROVED;
        // contradiction ($false derived)?
        int falseRel = signature.relationIndex.count({"$false/p", 0}) ? signature.relationIndex[{"$false/p", 0}] : -1;
        if (falseRel >= 0 && S.tables[falseRel].size()) {
            searchTree.closingLabel = searchTree.trackLabels ? S.tables[falseRel].caseLabels[0] : ~0ULL;
            return PROVED;
        }
        S.buildIndexes();
        int deltaRound = S.round;
        S.round++;
        bool newDomain = S.domain.size() != lastDomain;
        lastDomain = S.domain.size();
        // the excluded middle ranges over all elements (also constants and terms), not only over the domain
        bool newElems = S.parent.size() != searchTree.elementsAtLastRound;
        searchTree.elementsAtLastRound = S.parent.size();
        vector<int> allElems;
        if (!ruleBase.excludedMiddleRules.empty() || signature.matchOverAllElements)
            for (int e = 0; e < (int)S.parent.size(); e++)
                if (S.find(e) == e) allElems.push_back(e);
        vector<Pending> disj;
        size_t before = 0;
        for (auto& T : S.tables) before += T.size();
        long unionsBefore = S.nUnions;
        for (size_t ri = 0; ri < ruleBase.rules.size(); ri++) {
            const Rule& R = ruleBase.rules[ri];
            searchTree.currentRule = (int)ri;
            vector<vector<int>> binds;
            if (S.postponed.size() < ruleBase.rules.size()) S.postponed.resize(ruleBase.rules.size(), 0);
            if (S.deferLevel.size() < ruleBase.rules.size()) {
                S.deferLevel.resize(ruleBase.rules.size(), 0);
                S.bindBound.resize(ruleBase.rules.size(), limits.bindingsFirstRound);
            }
            if (S.deferLevel[ri] > S.level) {
                S.postponed[ri] = 1;
                continue;
            }   // deferred: too many bindings
            int dr = deltaRound;
            if (R.minCreateW > S.level) {
                S.postponed[ri] = 1;
                continue;
            }
            if (S.postponed[ri]) {
                S.postponed[ri] = 0;
                dr = 0;
            }   // now eligible: match in full once
            bool isEM = !ruleBase.excludedMiddleRules.empty() && ruleBase.excludedMiddleRules.count(R.name);
            if (isEM) continue;   // excluded-middle instances are chosen lazily, one per case split (findCaseSplit)
            if (R.prem.empty()) {
                if (dr == 0 || newDomain || (signature.matchOverAllElements && newElems))
                    binds.push_back(vector<int>(R.nvars, -1));
            } else {
                Matcher M(S, R, binds);
                M.bound = S.bindBound[ri];
                for (size_t i = 0; i < R.prem.size(); i++)
                    if (S.tables[R.prem[i].rel].maxStamp >= dr) M.run((int)i, dr);
                if (M.overBound && S.bindBound[ri] < limits.bindingsMax &&
                    limits.elapsedSeconds() <= limits.timeLimit) {   // defer it, matched in full later
                    S.bindBound[ri] = min(limits.bindingsMax, S.bindBound[ri] * limits.bindingsGrowth);
                    S.deferLevel[ri] = S.level + 1;
                    S.postponed[ri] = 1;
                    continue;
                }
                if (M.aborted) return limits.elapsedSeconds() > limits.timeLimit ? TIMEOUT : RESOURCE;
                S.deferLevel[ri] = 0;
            }
            vector<vector<int>> all;
            for (auto& b : binds) {
                // enumerate the domain for unbound conclusion variables
                if (!R.domainVars.empty()) {
                    all = {b};
                    for (int x : R.domainVars) {
                        vector<vector<int>> nx;
                        for (auto& bb : all) {
                            if (bb[x] >= 0) {
                                nx.push_back(bb);
                                continue;
                            }
                            if (nx.size() > 20000000) return RESOURCE;   // the product of the ranges is too large
                            if ((nx.size() & 0xFFFF) == 0xFFFF && limits.elapsedSeconds() > limits.timeLimit)
                                return TIMEOUT;
                            if (signature.matchOverAllElements) {
                                int s = ruleVariableSort(R, x);   // every element of the variable's sort (also terms)
                                for (int e : allElems)
                                    if (s < 0 || S.esort[e] < 0 || S.esort[e] == s) {
                                        auto c = bb;
                                        c[x] = e;
                                        nx.push_back(c);
                                    }
                            } else
                                for (int e : S.domain) {
                                    auto c = bb;
                                    c[x] = e;
                                    nx.push_back(c);
                                }
                        }
                        all.swap(nx);
                    }
                }
                vector<int>* first = &b;
                vector<int>* last = &b + 1;
                if (!R.domainVars.empty()) {
                    first = all.data();
                    last = all.data() + all.size();
                }
                for (vector<int>* pb = first; pb != last; ++pb) {
                    vector<int>& bb = *pb;
                    if (((pb - first) & 0xFFF) == 0xFFF && limits.elapsedSeconds() > limits.timeLimit)
                        return TIMEOUT;   // (many bindings)
                    if (R.concl.size() == 1 && R.concl[0].exvars.empty()) {
                        if (R.concl[0].isFalse) {
                            LabelScope g(S, premisesLabel(S, R, bb));
                            S.insertPred(signature.relationId("$false", 0, false), {});
                            if (buildProof && searchTree.currentRule >= 0) {
                                logFiringAt(S, R, bb, -1);
                            }
                            continue;
                        }
                        if (conclusionHolds(S, R, bb, R.concl[0])) continue;
                        S.postponeFiring(fireIfNew(S, R, bb, R.concl[0]), (int)ri, bb);
                    } else {
                        bool any = false;
                        for (auto& D : R.concl)
                            if (conclusionHolds(S, R, bb, D)) {
                                any = true;
                                break;
                            }
                        if (any) continue;
                        if (R.concl.size() == 1)
                            S.postponeFiring(fireIfNew(S, R, bb, R.concl[0]), (int)ri, bb);
                        else if (R.concl.empty()) {
                            LabelScope g(S, premisesLabel(S, R, bb));
                            S.insertPred(signature.relationId("$false", 0, false), {});
                            if (buildProof && searchTree.currentRule >= 0) logFiringAt(S, R, bb, -1);
                        } else {
                            disj.push_back({(int)ri, bb});
                            S.disjPending.push_back({(int)ri, bb});
                        }
                    }
                }
                if (limits.elapsedSeconds() > limits.timeLimit) return TIMEOUT;
            }
            if (!binds.empty() && goalHolds(S, goals, gconst)) return PROVED;   // so that the rule order matters
        }
        size_t after = 0;
        for (auto& T : S.tables) after += T.size();
        bool progress = after != before || !S.pendingUnions.empty() || S.nUnions != unionsBefore;
        if (!progress) {
            S.rebuild();
            if (goalHolds(S, goals, gconst)) return PROVED;
            // disjunctive firings of earlier rounds count too (semi-naive matching finds each binding only once)
            {
                vector<pair<int, vector<int>>> keep;
                for (auto& p : S.disjPending) {
                    const Rule& R = ruleBase.rules[p.first];
                    bool any = false;
                    for (auto& D : R.concl)
                        if (conclusionHolds(S, R, p.second, D)) {
                            any = true;
                            break;
                        }
                    if (!any) keep.push_back(p);
                }
                // excluded middle last; among its instances, first those about the goal's atoms (proof by contradiction)
                auto aboutGoal = [&](const pair<int, vector<int>>& p) {
                    const Rule& R = ruleBase.rules[p.first];
                    for (auto& g : goals) {
                        vector<int> gb(g.nvars, -1);
                        for (size_t i = 0; i < gconst.size() && i < gb.size(); i++) gb[i] = gconst[i];
                        for (auto& ga : g.atoms)
                            for (auto& D : R.concl) {
                                for (auto& a : D.atoms)
                                    if (a.rel == ga.rel) {
                                        bool same = true;
                                        for (size_t c = 0; c < a.a.size() && same; c++) {
                                            int x = p.second[a.a[c]], y = gb[ga.a[c]];
                                            same = x >= 0 && y >= 0 && S.find(x) == S.find(y);
                                        }
                                        if (same) return true;
                                    }
                            }
                    }
                    return false;
                };
                stable_partition(keep.begin(), keep.end(), [&](const pair<int, vector<int>>& p) {
                    return !ruleBase.excludedMiddleRules.count(ruleBase.rules[p.first].name);
                });
                {
                    auto em = find_if(keep.begin(), keep.end(), [&](const pair<int, vector<int>>& p) {
                        return ruleBase.excludedMiddleRules.count(ruleBase.rules[p.first].name) > 0;
                    });
                    stable_partition(em, keep.end(), aboutGoal);
                }
                S.disjPending.swap(keep);
                // a split whose existential case would need a witness heavier than the level waits for the level
                // (otherwise case splits could create new elements without bound)
                disj.clear();
                for (auto& p : S.disjPending) {
                    const Rule& R = ruleBase.rules[p.first];
                    bool fits = true;
                    for (auto& D : R.concl)
                        if (S.witnessWeight(p.second, D) > S.level) fits = false;
                    // the excluded middle is the last resort: an instance about the goal at any time, the others only
                    // when the level cannot be raised any more (the proof may need only witnesses of a higher level)
                    if (fits && ruleBase.excludedMiddleRules.count(R.name) && S.level < cap && !aboutGoal(p))
                        fits = false;
                    if (fits) disj.push_back({p.first, p.second});
                }
                // proof by contradiction first: an undecided excluded-middle instance about the goal (one branch is the goal)
                {
                    Pending em;
                    if (findCaseSplit(S, goals, gconst, true, em))
                        disj.insert(disj.begin(), em);
                    else if (disj.empty() && findCaseSplit(S, goals, gconst, S.level < cap, em))
                        disj.push_back(em);
                }
            }
            if (!disj.empty() && splitDepth >= 20000) return RESOURCE;   // nesting deeper than the stack (1 GB) allows
            if (!disj.empty()) {   // case split on the first unsatisfied disjunctive conclusion
                searchTree.caseSplitUsed = true;
                const Rule& R = ruleBase.rules[disj[0].rule];
                Result res = PROVED;
                uint64_t bit = 1ULL << min(splitDepth, 63), acc = premisesLabel(S, R, disj[0].bind);
                int me = searchTree.currentCase;
                if (buildProof) searchTree.keepElementDefinitions(me, S.parent.size(), signature.elementDefinitions);
                for (auto& D : R.concl) {
                    Saturation C = S;
                    int kid = -1;
                    if (buildProof) {
                        CaseNode k;
                        k.parent = me;
                        k.begin = searchTree.firingLog.size();
                        k.ebase = C.parent.size();
                        searchTree.cases.push_back(k);
                        kid = (int)searchTree.cases.size() - 1;
                        searchTree.cases[me].kids.push_back(kid);
                        searchTree.currentCase = kid;
                    }
                    searchTree.currentRule = disj[0].rule;   // (the firing of the case is logged with its rule)
                    searchTree.caseLabel = bit;
                    fireIfNew(C, R, disj[0].bind, D);
                    searchTree.caseLabel = 0;
                    Result r = saturate(C, goals, gconst, splitDepth + 1, cap);
                    if (buildProof) {
                        searchTree.cases[kid].end = searchTree.firingLog.size();
                        if (searchTree.cases[kid].kids.empty())
                            searchTree.keepElementDefinitions(kid, C.parent.size(), signature.elementDefinitions);
                        searchTree.currentCase = me;
                    }
                    if (r == PROVED) {
                        if (!(searchTree.closingLabel & bit)) {
                            if (buildProof) searchTree.cases[me].bj = kid;
                            return PROVED;
                        }   // closed without this case: so is this branch
                        acc |= searchTree.closingLabel & ~(splitDepth >= 63 ? 0ULL : bit);
                    }
                    if (r == PROVED) continue;
                    if (r == (Result)OPEN) {
                        res = (Result)OPEN;
                        continue;
                    }   // other branches may still fail finitely
                    return r;
                }
                searchTree.closingLabel = acc;
                return res;
            }
            // raise the level: create the terms of the new weight and replay the firings that waited for it
            if (S.level + 1 > cap) return (Result)OPEN;
            S.level++;
            long made = createTermsUpToWeight(S, S.level);
            long replay = 0;
            while (!S.blocked.empty() && S.blocked.begin()->first <= S.level) {
                vector<pair<int, vector<int>>> todo;
                todo.swap(S.blocked.begin()->second);
                S.blocked.erase(S.blocked.begin());
                S.nblocked -= (long)todo.size();
                for (auto& pd : todo) {
                    searchTree.currentRule = pd.first;
                    const Rule& R = ruleBase.rules[pd.first];
                    if ((++replay & 0xFFFF) == 0 && limits.elapsedSeconds() > limits.timeLimit) return TIMEOUT;
                    if (!conclusionHolds(S, R, pd.second, R.concl[0]))
                        S.postponeFiring(fireIfNew(S, R, pd.second, R.concl[0]), pd.first, pd.second);
                }
            }
            if (made == 0 && replay == 0 && S.blocked.empty() && S.disjPending.empty() && S.level > 64) {
                bool deferred = false;
                for (int d : S.deferLevel)
                    if (d > 0) deferred = true;
                if (deferred) continue;   // a deferred rule is matched at this level first
                if (!S.guardTerms && !ruleBase.triggerTemplates
                                          .empty()) {   // nothing else to do: the terms of the guards too (fairness)
                    S.guardTerms = true;
                    if (createTermsUpToWeight(S, S.level) > 0) continue;
                }
                return SATURATED;
            }
            continue;
        }
    }
}

}   // namespace adglib
