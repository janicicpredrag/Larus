#ifndef PROOFEXPORT2LATEX_H
#define PROOFEXPORT2LATEX_H

#include "ProvingEngine/GEO_Engine/Geo_ProvingEngine.h"
#include "ProofExport.h"

class ProofExport2LaTeX : public ProofExport {
public:
  ProofExport2LaTeX(string &filename) { mFileName = filename; }
  // ADGlib conjectures: the condensed proof; its statement and lemmas after the theorem, its steps before the complete proof
  void SetCondensed(const CondensedLaTeX &latex) { mCondensed = latex; }
  // the statement in words and the figure of the premises (after the theorem), the proof illustration (at the end)
  void SetIllustrations(const Illustrations &illustrations) { mIllustrations = illustrations; }
  // an ADGlib conjecture: the facts of the complete proof in geometric notation, the constants of the theorem as its points
  void SetGeometric(const map<string, string> &pointConstants) { mGeometric = true; mPointConstants = pointConstants; }

private:
  void OutputFact(ofstream &outfile, const Fact &f);
  void OutputImplication(ofstream &outfile);
  void OutputAnd(ofstream &outfile);
  void OutputOr(ofstream &outfile);
  void OutputCLFormula(ofstream &outfile, const CLFormula &cl,
                       const string &name);

  void OutputPrologue(ofstream &outfile, Theory &T, const CLProof &p,
                      proverParams &params);
  void OutputProof(ofstream &outfile, const CLProof &p, unsigned level);
  void OutputEpilogue(ofstream &outfile);
  void OutputAxioms(ofstream &outfile, Theory &T, const string &title);
  void OutputProofIllustration(ofstream &outfile);
  void OutputProofEnd(ofstream &outfile, const CaseSplit *cs, unsigned level);
  void OutputProofEnd(ofstream &outfile, const ByAssumption *ba,
                      unsigned level);
  void OutputProofEnd(ofstream &outfile, const EFQ *efq, unsigned level);
  void OutputProofEnd(ofstream &outfile, const ByNegIntro * /*bni*/,
                      unsigned level);

  void modifyWitnessName(string w);
  string beautify(string w);
  string InstantiationValue(const string &v);
  map<string, string> GeometricConstants();
  map<string, string> mWitnesses;
  set<string> mSymbolsTaken;
  string mFileName;
  CondensedLaTeX mCondensed;
  Illustrations mIllustrations;
  bool mOldIllustration = false;   // -gclcp: Larus's illustration of the proof
  bool mGeometric = false;
  map<string, string> mPointConstants;   // c39 -> p_a
};

#endif // PROOFEXPORT2LATEX_H
