#ifndef PROOFEXPORT2TEXT_H
#define PROOFEXPORT2TEXT_H

#include "ProofExport.h"

class ProofExport2Text : public ProofExport {
public:
  ProofExport2Text(string &filename) { mFileName = filename; }
  void SetCondensed(const string &text) { mCondensed = text; }   // the condensed proof, put before the complete one
  // for ADGlib conjectures: the points' constants shown as the conjecture's variables (p -> P), as in the LaTeX export
  void SetGeometric(const map<string, string> &pointConstants) { mPointConstants = pointConstants; }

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
  void OutputProofEnd(ofstream &outfile, const CaseSplit *cs, unsigned level);
  void OutputProofEnd(ofstream &outfile, const ByAssumption *ba,
                      unsigned level);
  void OutputProofEnd(ofstream &outfile, const EFQ *efq, unsigned level);
  void OutputProofEnd(ofstream &outfile, const ByNegIntro * /*bni*/,
                      unsigned level);

  void modifyWitnessName(string w);
  string beautify(string w);
  map<string, string> mWitnesses;
  set<string> mSymbolsTaken;
  string mFileName;
  string mCondensed;
  map<string, string> mPointConstants;   // constant -> p_<variable>
};

#endif // PROOFEXPORT2TEXT_H
