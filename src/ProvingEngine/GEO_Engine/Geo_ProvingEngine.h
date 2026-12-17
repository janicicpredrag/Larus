// The engine geo (-egeo): Larus's interface to the ADGlib prover (namespace adglib). The condensed proof and the
// illustrations of a proof are in GeoProofPresentation.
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

#endif // GEOPROVINGENGINE_H
