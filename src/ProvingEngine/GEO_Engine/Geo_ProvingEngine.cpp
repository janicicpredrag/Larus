// Geo_ProvingEngine.cpp (see Geo_ProvingEngine.h).
#include "ProvingEngine/GEO_Engine/Geo_ProvingEngine.h"
#include <iostream>
#include <string>
#include <vector>
#include <sys/stat.h>
#include "ProvingEngine/GEO_Engine/ADGlibGeoLarusProofConversion.h"
#include "ProvingEngine/GEO_Engine/ADGlibProver.h"
#include "ProvingEngine/GEO_Engine/ADGlibProof.h"

// ---------------------------------------------------------------------------------------

// the prover called directly, on the inputs converted from Larus's structures (GeoInputs); error: "" or the reason
static adglib::GeoResult RunGeo(const vector<adglib::Input> &in, const adglib::GeoOptions &o,
                                        string &error) {
  using namespace adglib;
  try {
    return ADGlibProver(o).prove(in, GEO_CONJECTURE);
  } catch (const exception &e) {
    error = e.what();
  }
  return {};
}

// ---------------------------------------------------------------------------------------

Geo_ProvingEngine::Geo_ProvingEngine(Theory *T, proverParams &params) {
  mpT = T;
  mParams = params;
  mName = "GEO";
}

// ---------------------------------------------------------------------------------------

bool Geo_ProvingEngine::ProveFromPremises(const DNFFormula & /*formula*/, CLProof &proof) {
  if (!mParams.mbNoProof)
    mkdir(OUTPUT_FOLDER.c_str(), 0755);
  if (mParams.show)
    cout << "--- The problem given to larus/geo:" << endl << GeoTPTPProblem(mpT, proof) << endl;
  adglib::GeoOptions options;
  options.timeLimit = mParams.time_limit;
  options.proof = !mParams.mbNoProof;  // the proof is built (as data) and exported only through Larus's classes
  // the figure of the premises is made in the same run (one run per process)
  if (mParams.mbADGlib && !mParams.mbNoProof) {
    string dir = OUTPUT_FOLDER + FigureDir(proof.GetTheoremName());
    mkdir(dir.c_str(), 0755);
    options.figDir = dir;
    options.figRules = GeoFigRules();
    mFigureMade = true;
  }
  string e;
  adglib::GeoResult r = RunGeo(GeoInputs(mpT, proof), options, e);
  string status = e.empty() ? r.status : "Error: " + e;
  bool proved = status == "Theorem";
  if (proved)   // (as the other engines)
    cout << "proof FOUND! (" << r.seconds << " s)" << endl;
  else
    cout << "proof not found (" << status << ")" << endl;
  if (mParams.mbNoProof)
    return proved;
  if (proved && !r.proof)
    cout << "larus/geo: the proof was not extracted" << endl;
  else if (proved) {
    const adglib::Proof &gp = *r.proof;
    string conversionError = GeoProofToCLProof(*mpT, mPremises, gp, proof);
    mLarusProof = conversionError.empty();
    if (!mLarusProof)
      cout << "larus/geo: the proof is not converted for Larus's exports (" << conversionError << ")" << endl;
  }
  return proved;
}
