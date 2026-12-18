#ifndef PROOFEXPORT2ROCQ_H
#define PROOFEXPORT2ROCQ_H

#include "ProofExport.h"

class ProofExport2Rocq : public ProofExport {
public:
  ProofExport2Rocq();

private:
  void OutputFact(ofstream &outfile, const Fact &f);
  void OutputImplication(ofstream &outfile);
  void OutputAnd(ofstream &outfile);
  void OutputOr(ofstream &outfile);
  void OutputCLFormula(ofstream &outfile, const CLFormula &cl,
                       const string &name);
  void OutputPrologue(ofstream &outfile, Theory &T, const CLProof &p,
                      proverParams &params);
  void OutputEqSubPremises(ofstream &outfile, const MP_Step &mp, unsigned level);
  void OutputProof(ofstream &outfile, const CLProof &p, unsigned level);
  void OutputEpilogue(ofstream &outfile);
  void OutputProofEnd(ofstream &outfile, const CaseSplit *cs, unsigned level);
  void OutputProofEnd(ofstream &outfile, const ByAssumption *ba,
                      unsigned level);
  void OutputProofEnd(ofstream &outfile, const EFQ *efq, unsigned);
  void OutputProofEnd(ofstream &outfile, const ByNegIntro *bni, unsigned level);
  void modifyWitnessName(string w);
  string Witnesses(const CLProof &p, const ConjunctionFormula &f);
  string beautify(const string& w);
  map<string, string> mWitnesses;
  set<string> mSymbolsTaken;
  const CLProof *mpTheorem = nullptr;   // the proof of the theorem (its goal, for the witnesses of exists)
};

#endif // PROOFEXPORT2ROCQ_H
