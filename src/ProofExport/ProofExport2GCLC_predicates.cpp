#include "ProofExport2GCLC_predicates.h"
#include "CLProof/CLProof.h"
#include "CLTheory/Formula.h"
#include <ostream>
#include <fstream>
#include <iostream>
#include <sstream>
#include <functional>
#include <cctype>

using namespace std;

// ---------------------------------------------------------------------------------

ProofExport2GCLC_predicates::ProofExport2GCLC_predicates() {}

ProofExport2GCLC_predicates::~ProofExport2GCLC_predicates() {}

// ---------------------------------------------------------------------------------

void ProofExport2GCLC_predicates::modifyWitnessName(string w) {
  string s;
  s = "w";
  unsigned counter = mWitnesses.size();
  while (mSymbolsTaken.find(s) != mSymbolsTaken.end())
    s = "w" + to_string(counter++);
  mWitnesses[w] = s;
  mSymbolsTaken.insert(s);
}

// ---------------------------------------------------------------------------------

string ProofExport2GCLC_predicates::beautify(string w) {
  if (mWitnesses.find(w) != mWitnesses.end())
    return (mWitnesses.find(w)->second);
  return w;
}

//-----------------------------------------------------------------------------------

void ProofExport2GCLC_predicates::OutputPrologue(ofstream &outfile, Theory &T,
                                                 const CLProof &p,
                                                 proverParams & /*params*/) {

  for (size_t j = 0; j < T.NumberOfAxioms(); j++)
    mAxioms[T.Axiom(j).second] = T.Axiom(j).first;
  outfile << "include predicates.gcl" << endl;
  outfile << "% ----- Proof illustration -----" << endl;
  outfile << "include " << p.GetTheoremName() << "_exists.gcl" << endl;

  map<string, string> inst = p.GetInstantiation();
  mFunctionParamsExists << p.GetTheoremName() << "_exists { ";
  for (unsigned i = 0; i < T.mConstants.size(); i++) {
    mFunctionParamsExists << T.mConstants[i] << " ";
  }
  for (unsigned i = 0; i < p.GetTheorem().GetNumOfUnivVars(); i++) {
      string const_symb = inst.find(p.GetTheorem().GetUnivVar(i))->second;
      bool found = false;
      for (unsigned i = 0; i < T.mConstants.size() && !found; i++) {
        if (const_symb == T.mConstants[i])
            found = true;
      }
      if (!found)
        mFunctionParamsExists << inst.find(p.GetTheorem().GetUnivVar(i))->second
                          << " ";
  }
  mFunctionParamsExists << " } ";

  ofstream premisesExistTPTP;
  premisesExistTPTP.open(p.GetTheoremName() + "_exists.p");
  if (!premisesExistTPTP)
    return;
  premisesExistTPTP << "fof(" << p.GetTheoremName()
                    << "_exists, conjecture, ( ? [";

  for (unsigned i = 0; i < T.mConstants.size(); i++) {
    premisesExistTPTP << T.mConstants[i];
    if (i + 1 < T.mConstants.size())
      premisesExistTPTP << ",";
  }
  for (unsigned i = 0; i < p.GetTheorem().GetNumOfUnivVars(); i++) {
    premisesExistTPTP << p.GetTheorem().GetUnivVar(i);
    if (i + 1 < p.GetTheorem().GetNumOfUnivVars())
      premisesExistTPTP << ",";
  }
  premisesExistTPTP << "] : " << p.GetTheorem().GetPremises() << "))." << endl;
  premisesExistTPTP.close();

  outfile << "%-----------------------------" << endl;
  outfile << "call " << mFunctionParamsExists.str() << endl;

  mProofSteps = 0;
  // 2026-11-28: static figure (for a printed proof): the construction, the premises, and the goal in red
  if (!mStaticFileName.empty()) {
    ofstream st(mStaticFileName);
    if (st) {
      st << "include predicates.gcl" << endl;
      st << "include " << p.GetTheoremName() << "_exists.gcl" << endl;
      st << "call " << mFunctionParamsExists.str() << endl;
      unsigned counter = 0;
      // the premises: those of the theorem and the hypotheses h_* (ground facts, as Larus states them)
      st << "% premises" << endl;
      vector<Fact> prem;
      for (size_t j = 0; j < p.GetTheorem().GetPremises().GetSize(); j++)
        prem.push_back(p.GetTheorem().GetPremises().GetElement(j));
      for (size_t j = 0; j < T.NumberOfAxioms(); j++) {
        const CLFormula &a = T.Axiom(j).first;
        if (T.Axiom(j).second.rfind("h_", 0) == 0 && a.GetPremises().GetSize() == 0 && a.GetGoal().GetSize() == 1)
          for (size_t k = 0; k < a.GetGoal().GetElement(0).GetSize(); k++)
            prem.push_back(a.GetGoal().GetElement(0).GetElement(k));
      }
      for (const Fact &f : prem) {
        string s = "call draw_" + f.GetName() + " {";
        for (size_t k = 0; k < f.GetArity(); k++)
          s += " " + flattenTerm(f.GetArg(k).ToSMTString(), inst, st, counter);
        st << s << " 2 }" << endl;
      }
      const DNFFormula &goal = p.GetTheorem().GetGoal();
      st << "% goal" << endl << "color 200 0 0" << endl;
      if (goal.GetSize() == 1)
        for (size_t j = 0; j < goal.GetElement(0).GetSize(); j++) {
          const Fact &f = goal.GetElement(0).GetElement(j);
          string s = "call draw_" + f.GetName() + " {";
          for (size_t k = 0; k < f.GetArity(); k++)
            s += " " + flattenTerm(f.GetArg(k).ToSMTString(), inst, st, counter);
          st << s << " 1 }" << endl;
        }
      st << "color 0 0 0" << endl;
    }
  }
  mAnimation = true;
}

// ---------------------------------------------------------------------------------

void ProofExport2GCLC_predicates::OutputEpilogue(ofstream &outfile) {

  mIndividualOutputFile << "} " << endl << endl;
  mIndividualOutputFile.close();
  outfile << "%-----------------------------" << endl;
  // outfile << "call " << mFunctionParams.str() << endl;
  // outfile << "%-----------------------------" << endl << endl;
  if (mAnimation) {
    outfile << "animation_frames " << mProofSteps * 2 + 1 << " 1" << endl;
    outfile << "point A0 0 0 " << endl;
    outfile << "point A1 1 0 " << mProofSteps * 2 + 1 << " 0  " << endl;
    outfile << "distance dA A0 A1 " << endl;
    outfile << "hide_layers_from dA " << endl << endl;
  }
}

// ---------------------------------------------------------------------------------
// 2026-11-28: terms in the proof illustration. A term such as (dirn (line p_b p_c)) becomes
//   call compute_line { t5_1 p_b p_c }
//   call compute_dirn { t5_2 t5_1 }
// and the atom is drawn with t5_2 in place of the term. The procedures compute_<f> are in predicates.gcl.

namespace {
struct SExp {
  string head;           // the symbol (function symbol, constant or variable)
  vector<SExp> args;     // empty for a symbol
};

void SkipSpaces(const string &s, size_t &i) {
  while (i < s.size() && isspace((unsigned char)s[i]))
    i++;
}

SExp ParseSExp(const string &s, size_t &i) {
  SExp e;
  SkipSpaces(s, i);
  if (i < s.size() && s[i] == '(') {
    i++;
    SkipSpaces(s, i);
    while (i < s.size() && !isspace((unsigned char)s[i]) && s[i] != '(' && s[i] != ')')
      e.head += s[i++];
    for (;;) {
      SkipSpaces(s, i);
      if (i >= s.size() || s[i] == ')')
        break;
      e.args.push_back(ParseSExp(s, i));
    }
    if (i < s.size())
      i++; // ')'
  } else {
    while (i < s.size() && !isspace((unsigned char)s[i]) && s[i] != '(' && s[i] != ')')
      e.head += s[i++];
  }
  return e;
}
} // namespace

string ProofExport2GCLC_predicates::flattenTerm(const string &smt, const map<string, string> &inst,
                                                ofstream &outfile, unsigned &counter) {
  size_t i = 0;
  SExp e = ParseSExp(smt, i);
  if (e.args.empty()) {
    map<string, string>::const_iterator it = inst.find(e.head);
    if (it != inst.end())
      return flattenTerm(it->second, map<string, string>(), outfile, counter);
    return beautify(e.head);
  }
  vector<string> names;
  for (size_t k = 0; k < e.args.size(); k++) {
    // re-serialise the argument and flatten it
    string a;
    function<void(const SExp &)> ser = [&](const SExp &x) {
      if (x.args.empty()) { a += x.head; return; }
      a += "(" + x.head;
      for (const SExp &y : x.args) { a += " "; ser(y); }
      a += ")";
    };
    ser(e.args[k]);
    names.push_back(flattenTerm(a, inst, outfile, counter));
  }
  string name = "t" + to_string(mProofSteps) + "_" + to_string(++counter);
  outfile << "call compute_" << e.head << " { " << name;
  for (const string &n : names)
    outfile << " " << n;
  outfile << " }" << endl;
  return name;
}

// ---------------------------------------------------------------------------------

void ProofExport2GCLC_predicates::OutputProof(ofstream &outfile,
                                              const CLProof &p,
                                              unsigned level) {
  set<string> axioms_used;
  for (size_t i = 0, size = p.NumOfMPs(); i < size; i++) {
    if (p.GetMP(i).axiomName == "trivial" ||
        p.GetMP(i).axiomName.find("NegElim") != std::string::npos ||
        p.GetMP(i).axiomName.find("ExcludedMiddle") != std::string::npos ||
        p.GetMP(i).axiomName.find("eq_excluded_middle") != std::string::npos ||
        p.GetMP(i).axiomName.find("eqnative") != std::string::npos ||
        p.GetMP(i).axiomName.find("EqSub") != std::string::npos ||
        p.GetMP(i).axiomName.find("eq_sym") != std::string::npos)
      continue;

    vector<pair<string, string>> instantiation = p.GetMP(i).instantiation;
    map<string, string> inst(instantiation.begin(), instantiation.end());
    unsigned counter = 0;
    vector<pair<string, string>> new_witnesses = p.GetMP(i).new_witnesses;
    for (size_t j = 0; j != new_witnesses.size(); j++)
      modifyWitnessName(new_witnesses[j].second);

    /* Use only if there is something specific in the axioms to be shown
    if (axioms_used.find(p.GetMP(i).axiomName) == axioms_used.end()) {
      outfile << endl << "include " << p.GetMP(i).axiomName << ".gcl" << endl;
      axioms_used.insert(p.GetMP(i).axiomName);
    }
*/

    CLFormula &ax = mAxioms[p.GetMP(i).axiomName];
    // Use only if there is something specific in the axioms to be shown
    outfile << "% Application of axiom (" << p.GetMP(i).axiomName << "): " << ax
            << " " << endl;
    outfile << "layer " << 2 * mProofSteps << endl;
  /*  outfile << "call " << p.GetMP(i).axiomName << " { ";
    for (size_t j = 0; j != instantiation.size(); j++) {
      string const_name = instantiation[j].second;
      const_name = beautify(const_name);
      outfile << const_name << " ";
    }
    outfile << "} " << endl;
    */

    for (size_t j = 0; j != new_witnesses.size(); j++) {
      outfile << "mark_t " << beautify(new_witnesses[j].second) << endl;
    }
    outfile << endl;

    string soutput;
    for (size_t j = 0; j < ax.GetPremises().GetSize(); j++) {
      const Fact &f = ax.GetPremises().GetElement(j);
      soutput = "call draw_" + f.GetName() + " {";
      for (size_t k = 0; k < f.GetArity(); k++)
        soutput += " " + flattenTerm(f.GetArg(k).ToSMTString(), inst, outfile, counter);
      soutput += " 0 }\n";
      outfile << soutput;
      soutput.clear();
    }

    const DNFFormula &dnf = p.GetMP(i).conclusion;
    if (dnf.GetSize() == 1) {
      for (size_t j = 0; j < dnf.GetElement(0).GetSize(); j++) {
        const Fact &f = dnf.GetElement(0).GetElement(j);
        soutput = "call draw_" + f.GetName() + " {";
        for (size_t k = 0; k < f.GetArity(); k++)
          soutput += " " + flattenTerm(f.GetArg(k).ToSMTString(), map<string, string>(), outfile, counter);
        soutput += " 1 }\n";
        outfile << soutput;
        soutput.clear();
      }
    }

    outfile << "layer " << 2 * mProofSteps + 1 << endl;
    if (dnf.GetSize() == 1) {
      for (size_t j = 0; j < dnf.GetElement(0).GetSize(); j++) {
        const Fact &f = dnf.GetElement(0).GetElement(j);
        soutput = "call draw_" + f.GetName() + " {";
        for (size_t k = 0; k < f.GetArity(); k++)
          soutput += " " + flattenTerm(f.GetArg(k).ToSMTString(), map<string, string>(), outfile, counter);
        soutput += " 2 }\n";
        outfile << soutput;
        soutput.clear();
      }
    }

    mProofSteps++;
    for (unsigned int k = 0; k < 1 + (unsigned)mAnimation; k++) {
      mIndividualOutputFile << "layer " << 2 * mProofSteps + k - 1 << endl;
      mIndividualOutputFile << "color " << 200 * (mAnimation - k) << " 0 0 "
                            << endl;
/*    Use only if there is something specific in the axioms to be shown
      mIndividualOutputFile << "call " << p.GetMP(i).axiomName << " { ";
      for (size_t j = 0; j != instantiation.size(); j++) {
        string const_name = instantiation[j].second;
        const_name = beautify(const_name);
        mIndividualOutputFile << const_name << " ";
      }
      mIndividualOutputFile << "} " << endl;
*/
      for (size_t j = 0; j != new_witnesses.size(); j++) {
        mIndividualOutputFile << "mark_t " << beautify(new_witnesses[j].second)
                              << endl;
      }
    }
    mIndividualOutputFile << endl;
  }
  OutputProofEndGeneric(outfile, p.GetProofEnd(), level);
}

// ---------------------------------------------------------------------------------

void ProofExport2GCLC_predicates::OutputProofEnd(ofstream &outfile,
                                                 const CaseSplit *cs,
                                                 unsigned level) {
  unsigned size = 0, subproof = 0;
  for (size_t i = 0, NoCases = cs->GetNumOfCases(); i < NoCases; i++) {
    if (!cs->GetSubproof(i).IsContradiction() &&
        cs->GetSubproof(i).Size() > size) {
      subproof = i;
      size = cs->GetSubproof(i).Size();
    }
  }
  mIndividualOutputFile << "% --- Illustration for branch " << subproof << endl;
  OutputProof(outfile, cs->GetSubproof(subproof), level + 1);
}

// ---------------------------------------------------------------------------------
