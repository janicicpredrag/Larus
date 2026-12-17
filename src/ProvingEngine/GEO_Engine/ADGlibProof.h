// ADGlibProof.h: see ADGlibProof.cpp.
#ifndef ADGlibPROVER_GEOPROOF_H
#define ADGlibPROVER_GEOPROOF_H

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "ADGlibProver.h"

namespace adglib {

// ---------------------------------------------------------------------------------------

// A term of a proof: a constant or variable (isAtom), or symbol(args..). The points of the theorem are the
// constants p_<x>.
class ProofTerm {
public:
    string symbol;
    bool isAtom = true;
    vector<ProofTerm> args;

    static ProofTerm application(const string& f, vector<ProofTerm> args);   // f(args..)
    static ProofTerm fromInput(const TermP& t);                              // from a parsed input term
    string text() const;                                                     // e.g. f(a,b)
    ProofTerm substitute(const map<string, ProofTerm>& m) const;             // the atoms replaced by m
};

// ---------------------------------------------------------------------------------------

// A fact: predicate(args..); an equation has the predicate "=" and args {lhs, rhs}.
class ProofFact {
public:
    string predicate;
    vector<ProofTerm> args;

    string key() const;                                           // a canonical text (to identify the same fact)
    ProofFact substitute(const map<string, ProofTerm>& m) const;  // the atoms replaced by m
    // from a parsed input literal (an atom, an equation or their negations); false: not a literal
    static bool fromInput(const FormP& f, ProofFact& out);
    // the literals of a conjunction (of disjunctions, existentials); disjunctive: a disjunction was met
    static void fromInput(const FormP& f, vector<ProofFact>& out, bool& disjunctive);
};

// ---------------------------------------------------------------------------------------

// A lemma (an axiom of the library) or a premise of the theorem (named h_NN): premises => conclusions.
class ProofLemma {
public:
    string name;
    string latex;                    // the lemma in LaTeX
    vector<ProofFact> premises;
    vector<ProofFact> conclusions;   // a conjunction, or a disjunction (isDisjunctive)
    bool isImplication = false;
    bool isDisjunctive = false;
    bool isPremise = false;          // a premise of the theorem

    void readFrom(const FormP& f);   // the premises and conclusions of the parsed axiom f
};

// ---------------------------------------------------------------------------------------

// A step: fact by modus ponens with the lemma, instantiated by instance, from the facts of the steps from.
// lemma "$case": the assumption of a case. A contrapositive made by the prover (lemma <base>_cp<i> or <base>_cd<i>,
// see addContrapositives) also gives the instance of its base lemma: the premises basePremises and the disjuncts
// baseDisjuncts (literals).
class ProofStep {
public:
    ProofFact fact;
    vector<int> from;                           // indices into Proof::steps
    string lemma;
    vector<pair<string, ProofTerm>> instance;   // the lemma's variable -> term
    int group = -1;                             // the instance (Proof::groups) whose conclusion Rocq destructs at once
    string baseLemma;
    vector<ProofFact> basePremises, baseDisjuncts;
};

// ---------------------------------------------------------------------------------------

// A node of a proof with case splits: its steps, then either the goal (or $false, then the goal by ex falso), or a
// case split on the instance splitInstance of the disjunctive lemma splitLemma (its premises: the steps splitFrom; its
// disjuncts: cases), with one child per case.
class ProofNode {
public:
    vector<int> steps;                               // indices into Proof::steps
    string splitLemma;
    vector<pair<string, ProofTerm>> splitInstance;
    vector<int> splitFrom;
    vector<vector<ProofFact>> cases;
    vector<int> children;                            // indices into Proof::nodes
    vector<ProofFact> goal;                          // of a leaf: the facts proved
};

// ---------------------------------------------------------------------------------------

// A proof. goal: the facts proved (for a goal with disjunctions or existentials, those of the alternative proved;
// $goal: by ex falso). Without nodes, the proof is the sequence of steps. byContradiction: the negated goal
// negatedGoal (a premise) is assumed and $false is derived.
class Proof {
public:
    string name;
    string author = "ADGlibProver";
    vector<ProofLemma> lemmas;              // the lemmas used and the premises
    vector<ProofStep> steps;
    vector<ProofFact> goal;
    vector<vector<ProofFact>> groups;
    vector<ProofNode> nodes;                // the case tree (node 0: the root); empty without case splits
    bool byContradiction = false;
    ProofFact negatedGoal;

    vector<ProofFact> premiseFacts() const;   // the facts of the premises of the theorem, in their order
    set<string> usedLemmaNames() const;       // the lemmas and premises the steps use (also through a contrapositive)
    const ProofLemma* lemma(const string& name) const;   // the lemma or premise of that name (nullptr: none)
    int stepOf(const ProofFact& f) const;     // the first step whose fact is f (-1: none)
    string latexHeader(const string& author) const;   // the beginning of a LaTeX document of the proof
    static bool isPremiseName(const string& name);    // h_<digits>: a premise of the theorem, given as an axiom
};
// the element of the domain made for a problem without constants
const string DOMAIN_ELEMENT = "dom__0";

namespace latex {

// text helpers
bool isWordChar(char c);                                                   // a letter, digit or _
bool allDigits(const string& s);
string replaceAll(string s, const string& a, const string& b);
string esc(const string& s);                                          // _ as \_

// the notation of proofs in the format of argoclp.sty
string formula(const FormP& f, bool top = true);                      // an axiom

}   // namespace latex

}   // namespace adglib

#endif
