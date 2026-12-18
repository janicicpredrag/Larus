#ifndef PROOFEXPORT2ROCQPLAIN_H
#define PROOFEXPORT2ROCQPLAIN_H

#include <map>
#include <set>
#include "ProofExport.h"

// Export to Rocq without libraries: no src.general_tactics, no Classical. The file is checked by "rocq compile file.v".
// Steps are proof terms (exact (axiom args premises)) where the cited facts are found, otherwise Rocq's built-in
// tactics (congruence, eauto with a hint database declared in the file). The equality steps of the engine geo
// (eq_refl, eq_sym, eq_trans, <symbol>EqSub<i>) are proof terms too, by lemmas proved in the file (EqRefl, EqSym,
// EqTrans, <symbol>EqSub<i>), so that a proof of geo is a proof term at every step. Excluded middle is not imported: an
// explicit hypothesis EM_p : forall X.., p X.. \/ ~ p X.. is declared for each predicate the proof splits on.
class ProofExport2RocqPlain : public ProofExport {
public:
  ProofExport2RocqPlain() {}
  unsigned mNumSteps = 0, mNumTerms = 0;   // the steps, and the steps written as proof terms

private:
  struct Goal {
    DNFFormula dnf;                  // the goal, possibly with existential variables
    vector<string> evars;            // its existential variables
    map<string, string> sub;         // the values of its universal variables
  };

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

  string TermStr(const string &smt, const map<string, string> *sub = nullptr) const;
  string FactStr(const Fact &f, const map<string, string> *sub = nullptr) const;
  string ConjStr(const ConjunctionFormula &c, const map<string, string> *sub = nullptr) const;
  string DNFStr(const DNFFormula &d, const map<string, string> *sub = nullptr) const;
  string Known(const string &fact) const;
  string ConjTerm(const vector<string> &hyps) const;
  string Pattern(const vector<string> &names) const;
  void Register(const DNFFormula &d, const string &name, vector<string> &conjNames, unsigned &counter);
  const CLFormula *FindAxiom(const string &name) const;
  string AxiomTerm(const MP_Step &mp, unsigned numUniv) const;
  string NegElimTerm(const string &pos, const string &neg) const;
  void CollectExcludedMiddle(const CLProof &p);
  // the equality steps of the geo engine (eq_refl, eq_sym, eq_trans, <symbol>EqSub<i>, instantiated A, B, .., X):
  // the lemma in the file proving the step, its statement, and the proof term of a step ("" if not of this form)
  bool EqLemma(const MP_Step &mp, string &lemma, string &statement) const;
  void CollectEqLemmas(const CLProof &p);
  string EqTerm(const MP_Step &mp) const;
  bool FindFacts(const vector<vector<string>> &pats, size_t k, map<string, vector<string>> &b,
                 vector<string> &hyps, unsigned &budget) const;
  void CloseGoal(ofstream &outfile, unsigned level);
  void ModifyWitnessName(const string &w);

  Theory *mpT = nullptr;
  map<string, string> mWitnesses;
  set<string> mSymbolsTaken;
  map<string, string> mKnown;        // a fact (as written in Rocq) -> the name of its proof
  set<string> mEM;                   // predicates with excluded-middle steps ("=" for equality)
  map<string, string> mEqLemmas;     // the equality lemmas proved in the file: name -> statement and proof
  vector<Goal> mGoals;               // the current goal (the theorem, or False in a proof by negation introduction)
  unsigned mCounter = 0;             // for fresh names of steps
};

#endif // PROOFEXPORT2ROCQPLAIN_H
