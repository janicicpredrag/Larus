// ADGlibGeoProofCondensed.h: see ADGlibGeoProofCondensed.cpp.
#ifndef ADGLIBGEOPROVER_GEOCONDENSEDPROOF_H
#define ADGLIBGEOPROVER_GEOCONDENSEDPROOF_H

#include <map>
#include <set>
#include <string>
#include <vector>
#include "ADGlibGeoProver.h"
#include "ADGlibGeoProof.h"

namespace adglibgeoprover {

// a merged step (equality reasoning) may be shown as a chain of equal terms
struct CStep { Fc fact; vector<PT> chain; string how; bool merged = false; vector<string> cites; };   // cites: "H<k>" or a step number
struct CProof { size_t fullSteps = 0; map<string, int> order; vector<Fc> premises; vector<string> lemmas; vector<Fc> goal; vector<CStep> steps; };

// hidden
extern const set<string> NDG_PREDS;

namespace latex {

// the condensed proof in words
extern map<string, int> ORDER;   // the order of the points (as in the premises): AB rather than BA
extern bool FAITHFUL;            // the points in their order, full_angle as \angle[AB,CD] (complete proofs)
string pt(const PT& a);          // the constants p_x and the variables A, B, X1, ... are points ("" if not a point)
string term(const PT& t);
string words(const Fc& f);       // a fact in words, as in the statement
vector<string> chainText(const vector<PT>& chain);   // a chain of equal terms as shown
// the parts of the condensed proof: the premises (H1), ... and the theorem; the lemmas used; the proof steps
string condensedPremisesAndGoal(const Proof& P, const CProof& C);   // after a theorem environment of the caller
string condensedStatement(const Proof& P, const CProof& C);         // in a theorem environment
string condensedLemmas(const Proof& P, const CProof& C);
string condensedSteps(const CProof& C);
// the condensed proof as a document: the statement, the lemmas, the proof
string writeCondensed(const Proof& P, const CProof& C, const string& file);
// one document: the statement, the figure (if the file figure exists, relative to the document), the lemmas,
// the condensed proof, and the complete proof given by the caller (LaTeX)
string writeDocument(const Proof& P, const CProof& C, const string& figure, const string& complete, const string& file);

}   // namespace latex

namespace condense {

// returns "" or the reason
string condense(const Proof& P, CProof& C);

}   // namespace condense

}   // namespace adglibgeoprover

#endif
