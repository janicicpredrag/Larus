// GeoProofPresentation (Larus only, not in the prover core): the condensed proof and the illustrations of a Larus
// proof of an ADGlib conjecture, whichever engine found it (for import.cpp: the LaTeX and text exports). The proof is
// converted to the prover core's form (CLProofToGeoProof) and given to the core's condenser and figure step.
#ifndef GEOPROOFPRESENTATION_H
#define GEOPROOFPRESENTATION_H

#include <string>
#include "CLProof/CLProof.h"
#include "CLTheory/Theory.h"

using namespace std;

// The parts of the condensed proof in LaTeX: the premises (H1), ... and the goal; the lemmas used in words; the steps
struct CondensedLaTeX {
  string statement, lemmas, steps;
};

// ---------------------------------------------------------------------------------------

// The illustrations in the LaTeX file; the .tkz paths are relative to the output folder ("" if not made).
struct Illustrations {
  string statement;   // the statement in words
  string premisesTikZ;
  string proofTikZ;
};

// ---------------------------------------------------------------------------------------

class GeoProofPresentation {
public:
  GeoProofPresentation(Theory &T, const CLProof &proof) : mTheory(T), mProof(proof) {}

  // The condensed proof (LaTeX parts and text) of a linear proof; returns "" or the reason.
  string Condense(CondensedLaTeX &latex, string &text, string &msg);

  // The statement in words, the figure of the premises and the proof illustration; figureMade: the geo engine
  // already made the figure of the premises. Returns a report.
  string Illustrate(bool figureMade, Illustrations &illustrations);

private:
  Theory &mTheory;
  const CLProof &mProof;
};

#endif // GEOPROOFPRESENTATION_H
