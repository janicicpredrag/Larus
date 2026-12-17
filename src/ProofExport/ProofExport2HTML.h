#ifndef PROOFEXPORT2HTML_H
#define PROOFEXPORT2HTML_H

#include "ProofExport.h"
#include "ProvingEngine/GEO_Engine/GeoProofPresentation.h"

// A proof as one self-contained HTML page (option -html): the statement, then the
// proof as nested lists, each case of a case split in a collapsible block.
class ProofExport2HTML : public ProofExport {
public:
  ProofExport2HTML(string &filename) { mFileName = filename; }
  void SetCondensed(const string &text) { mCondensed = text; }   // the condensed proof, put before the complete one
  // for ADGlib conjectures: the points' constants shown as the conjecture's variables (p -> P)
  void SetGeometric(const map<string, string> &pointConstants) { mPointConstants = pointConstants; }
  // for ADGlib conjectures: the statement in words and the figures (drawn again by gclc, as SVG, into the page)
  void SetIllustrations(const Illustrations &illustrations) { mIllustrations = illustrations; }

private:
  void OutputFact(ofstream &outfile, const Fact &f);
  void OutputImplication(ofstream &outfile);
  void OutputAnd(ofstream &outfile);
  void OutputOr(ofstream &outfile);
  void OutputCLFormula(ofstream &outfile, const CLFormula &cl, const string &name);

  void OutputPrologue(ofstream &outfile, Theory &T, const CLProof &p, proverParams &params);
  void OutputProof(ofstream &outfile, const CLProof &p, unsigned level);
  void OutputEpilogue(ofstream &outfile);
  void OutputProofEnd(ofstream &outfile, const CaseSplit *cs, unsigned level);
  void OutputProofEnd(ofstream &outfile, const ByAssumption *ba, unsigned level);
  void OutputProofEnd(ofstream &outfile, const EFQ *efq, unsigned level);
  void OutputProofEnd(ofstream &outfile, const ByNegIntro *bni, unsigned level);

  void modifyWitnessName(string w);
  string beautify(string w);
  static string escape(const string &s);
  static string LaTeXToHTML(const string &s);
  static string FigureSVG(const string &tikzFile);
  void OutputFigure(ofstream &outfile, const string &tikzFile, const string &caption);
  map<string, string> mWitnesses;
  set<string> mSymbolsTaken;
  string mFileName;
  string mCondensed;
  map<string, string> mPointConstants;   // constant -> p_<variable>
  Illustrations mIllustrations;
  string mCaseLabel = "Case";            // how a subproof's assumption is introduced
};

#endif // PROOFEXPORT2HTML_H
