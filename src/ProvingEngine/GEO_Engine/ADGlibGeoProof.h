// ADGlibGeoProof.h: see ADGlibGeoProof.cpp.
#ifndef ADGlibPROVER_GEOPROOF_H
#define ADGlibPROVER_GEOPROOF_H

#include <map>
#include <string>
#include <utility>
#include <vector>
#include "ADGlibGeoProver.h"

namespace adglibgeoprover {

struct PT { string s; bool atom = true; vector<PT> a; };   // a term: an atom (constant, variable) or s(a..)
struct Fc { string p; vector<PT> a; };                     // a fact p(a..); an equation: p "=", a = {lhs, rhs}

// a lemma or a premise h_NN: hyps => concl
struct PItem { string name, latex; vector<Fc> hyps, concl; bool imp = false, disj = false, premise = false; };
// modus ponens with the lemma ax; group: the instance (Proof::groups) whose conclusion Rocq destructs at once.
// ax "$case": the assumption of a case. A contrapositive made by the prover (ax <base>_cp<i> or <base>_cd<i>, see
// contrapositives) also gives the instance of its lemma base: premises bPrem, disjuncts bConcl (literals).
struct PStep { Fc fact; vector<int> from; string ax; vector<pair<string, PT>> inst; int group = -1;
               string base; vector<Fc> bPrem, bConcl; };
// a node of a proof with case splits: its steps (indices into Proof::steps), then either the goal (or $false, then the
// goal by ex falso), or a case split on the instance splitAx/splitInst of a disjunctive lemma (its premises: the steps
// splitFrom; its disjuncts: cases), one kid per case
struct PNode { vector<int> steps; string splitAx; vector<pair<string, PT>> splitInst; vector<int> splitFrom;
               vector<vector<Fc>> cases; vector<int> kids; vector<Fc> goal; };   // goal: of a leaf, the facts proved
// goal: the facts proved (a goal with disjunctions or existentials: those of the alternative proved; $goal: by ex
// falso). tree empty: the proof is the sequence steps. negGoal: by contradiction, the negated goal negHyp (a premise) is
// assumed and $false is derived.
struct Proof { string name, author = "ADGlibGeoProver"; vector<PItem> items; vector<PStep> steps; vector<Fc> goal;
               vector<vector<Fc>> groups; vector<PNode> tree; bool negGoal = false; Fc negHyp; };
// the element of the domain made for a problem without constants
const string DOMAIN_ELEMENT = "dom__0";
extern Proof THE_PROOF; extern bool HAVE_PROOF;   // the proof found in this run
// a caller's own export of THE_PROOF to file (not set: the caller exports THE_PROOF itself);
// returns "" or the error
extern string (*PROOF_EXPORT)(const Proof& P, const string& file);

// terms and facts
PT ptApp(const string& f, vector<PT> a);
string ptStr(const PT& t);
string fcStr(const Fc& f);   // a canonical text of a fact (to identify the same fact)
PT ptSubst(const PT& t, const map<string, PT>& m);
Fc fcSubst(const Fc& f, const map<string, PT>& m);
// from the parsed input formulas
PT ptOf(const TermP& t);
bool fcOf(const FormP& f, Fc& r);
void fcsOf(const FormP& f, vector<Fc>& out, bool& disj);   // the facts of a conjunction (of disjunctions, existentials)
void itemOf(const FormP& f0, PItem& it);

namespace latex {

// text helpers
bool isW(char c);                                                     // a letter, digit or _
bool allDigits(const string& s);
string replaceAll(string s, const string& a, const string& b);
string esc(const string& s);                                          // _ as \_

// the notation of proofs in the format of argoclp.sty
string formula(const FormP& f, bool top = true);                      // an axiom
string header(const Proof& P, const string& author);                  // the beginning of a LaTeX document of a proof

}   // namespace latex

}   // namespace adglibgeoprover

#endif
