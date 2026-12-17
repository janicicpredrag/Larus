// ADGlibProofCondensed.h: the condensed proof (see ADGlibProofCondensed.cpp).
#ifndef ADGLIBPROVER_GEOCONDENSEDPROOF_H
#define ADGLIBPROVER_GEOCONDENSEDPROOF_H

#include <map>
#include <set>
#include <string>
#include <vector>
#include "ADGlibProver.h"
#include "ADGlibProof.h"

namespace adglib {

// ---------------------------------------------------------------------------------------

// A step of the condensed proof: fact by the lemma how (or, for a merged step, by "angle chasing" or "equality
// reasoning", shown as the chain of equal terms chain), from the premises and steps cites ("H<k>" or a step number).
struct CondensedStep {
    ProofFact fact;
    vector<ProofTerm> chain;
    string how;
    bool merged = false;
    vector<string> cites;
};

// ---------------------------------------------------------------------------------------

// A condensed proof: the premises (H1), (H2), ... (non-degeneracy conditions are not numbered), the lemmas cited,
// the goal and the steps.
struct CondensedProof {
    size_t fullSteps = 0;   // the number of steps of the complete proof
    map<string, int> pointOrder;   // the points in the order of the premises (AB rather than BA)
    vector<ProofFact> premises;
    vector<string> lemmas;
    vector<ProofFact> goal;
    vector<CondensedStep> steps;
};

// ---------------------------------------------------------------------------------------

// The notation of the condensed proof: terms and facts in words, as in the statement, with the points of a segment
// or line in the given order.
class ProofNotation {
public:
    explicit ProofNotation(map<string, int> pointOrder = {}) : order(std::move(pointOrder)) {}
    // the constants p_x and the variables A, B, X1, ... are points: the point as shown ("" if not a point)
    static string pointName(const ProofTerm& t);
    string term(const ProofTerm& t) const;
    string words(const ProofFact& f) const;
    vector<string> chainText(const vector<ProofTerm>& chain) const;   // repetitions of the same text dropped

private:
    map<string, int> order;
    string inOrder(vector<string> points) const;   // the points of a segment or line, concatenated in order
    static string shown(const string& s);   // P1 as P_{1}; an underscore as \_
    static bool allPoints(const vector<ProofTerm>& a);
};

// ---------------------------------------------------------------------------------------

// Condenses a proof: non-degeneracy facts and reformulations are hidden, equality reasoning is merged into chains
// a = b = c, other steps cite their lemma. One object per proof.
class ProofCondenser {
public:
    explicit ProofCondenser(const Proof& proof) : P(proof), steps(proof.steps) {}
    string condense(CondensedProof& out);   // "" or the reason why there is no condensed proof

private:
    // what a step of the complete proof is in the condensed proof
    enum class Kind { Hidden, Premise, Equality, Reformulation, Geometric };

    const Proof& P;
    const vector<ProofStep>& steps;
    CondensedProof C;
    ProofNotation notation;
    vector<Kind> kind;   // of each step
    map<string, string> premiseLabel;   // the key of a premise -> "H<k>"
    map<int, set<int>> leavesMemo;
    map<int, string> citation;   // step -> its citation ("" if hidden)
    map<string, string> stepByKey;   // the key of a fact -> its step number in the condensed proof

    void orderPoints();
    void numberPremises();
    void classifySteps();
    string factKey(const ProofFact& f) const;   // facts that read the same have the same key
    bool isTrivial(const ProofFact& f) const;
    set<int> leaves(int i);   // what a merged step rests on: premises and geometric steps
    vector<ProofTerm> equalityChain(int i, int depth) const;   // a chain of transitivity steps
    vector<string> inlinePremises(int i) const;   // premises applied inline (a hypothesis of the lemma, not cited)
    string emit(int i, CondensedStep s);
    string cite(int i);   // the citation of step i: "H<k>", a step number, or "" (hidden)
    static vector<string> sortCitations(vector<string> cs);
    static string lookup(const map<string, string>& m, const string& k);   // "" if k is not in m
};

// ---------------------------------------------------------------------------------------

// The condensed proof in LaTeX.
class CondensedProofWriter {
public:
    CondensedProofWriter(const Proof& proof, const CondensedProof& condensed)
        : P(proof), C(condensed), notation(condensed.pointOrder) {}
    // the theorem: in one sentence, then its premises, the non-degeneracy conditions the proof uses and its goal
    string premisesAndGoal() const;   // after a theorem environment of the caller
    string statement() const;   // in a theorem environment
    string lemmas() const;   // the lemmas used
    string steps() const;   // the proof steps, up to the box
    // the document: the statement, the figure (if the file figure exists, relative to the document), the lemmas, the
    // condensed proof and the complete proof complete (LaTeX); "" or the error
    string writeDocument(const string& file, const string& figure = "", const string& complete = "") const;

private:
    const Proof& P;
    const CondensedProof& C;
    ProofNotation notation;

    string premisesList() const;   // (H1) ...; (H2) ...
    string premisesText() const;
    static string joinAnd(const vector<string>& v, const string& w = " and ");   // a, b and c
    static void pointOrder(const vector<ProofFact>& fs, map<string, int>& order);
    static string lemmaWords(const ProofLemma& lemma);
};

}   // namespace adglib

#endif
