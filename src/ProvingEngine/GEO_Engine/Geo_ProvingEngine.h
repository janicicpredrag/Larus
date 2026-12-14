// The engine geo (-egeo): Larus's interface to the ADGlib prover (namespace adglibgeoprover). Also, for ADGlib
// conjectures proved by any engine: the condensed proof and the illustrations.
#ifndef GEOPROVINGENGINE_H
#define GEOPROVINGENGINE_H

#include <string>
#include "CLProof/CLProof.h"
#include "CLTheory/Theory.h"
#include "ProvingEngine/ProvingEngine.h"
#include "common.h"

using namespace std;

class Geo_ProvingEngine : public ProvingEngine {
public:
  Geo_ProvingEngine(Theory *T, proverParams &params);
  virtual ~Geo_ProvingEngine() {}

  void AddPremise(const Fact &f) { mPremises.push_back(f); }
  bool ProveFromPremises(const DNFFormula &formula, CLProof &proof);
  virtual void SetTimeLimit(unsigned timeLimit) { mParams.time_limit = timeLimit; }
  virtual PROVING_ENGINE GetKind() { return eGEO_ProvingEngine; }

  bool mLarusProof = false;   // converted to a CLProof, so Larus's exports apply
  bool mFigureMade = false;   // the figure of the premises was made in the same run

private:
  vector<Fact> mPremises;
};

// The parts of the condensed proof in LaTeX: the premises (H1), ... and the goal; the lemmas used in words; the steps
struct CondensedLaTeX {
  string statement, lemmas, steps;
};

// The condensed proof (LaTeX parts and text) of a linear proof; returns "" or the reason.
string CondenseCLProof(Theory &T, const CLProof &proof, CondensedLaTeX &latex, string &text, string &msg);

// The illustrations in the LaTeX file; the .tkz paths are relative to the output folder ("" if not made).
struct Illustrations {
  string statement;   // the statement in words
  string premisesTikZ;
  string proofTikZ;
};

// figureMade: the geo engine already made the figure of the premises; returns a report
string PrepareIllustrations(Theory &T, const CLProof &proof, bool figureMade, Illustrations &illustrations);

#endif // GEOPROVINGENGINE_H
