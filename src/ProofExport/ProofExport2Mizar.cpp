#include "ProofExport2Mizar.h"
#include "CLProof/CLProof.h"
#include "CLTheory/Formula.h"
#include <sstream>
#include <algorithm>

static unsigned nProofStep;
static set<string> initialConstants;
// no CL -> CL2 transformation (stl, geo): the proof is in mAssumptions and from,
// and a step refers to its premises by their labels
static bool bNoCL2transformation;
static map<string, unsigned> labelOf;

static string FactKey(const Fact &f) {
  ostringstream os;
  os << f;
  return os.str();
}

// Mizar identifiers have no underscores (b_1 -> b1, full_angle(a, b) -> fullangle(a, b))
string strip_(string s) {
  string result;
  for (unsigned j = 0; j < s.size(); j++) {
    if (s[j] != '_')
      result += string(1, s[j]);
  }
  return result;
}

// the symbols of facts (predicates, and the identifiers in their arguments): only these are
// parameters of the scheme (Mizar allows about 50, ADGlib has 90 symbols)
static void Symbols(const Fact &f, set<string> &s) {
  string n = f.GetName();
  if (n.compare(0, PREFIX_NEGATED.size(), PREFIX_NEGATED) == 0) n = n.substr(PREFIX_NEGATED.size());
  s.insert(n);
  for (size_t i = 0; i < f.GetArity(); i++) {
    string a = f.GetArg(i).ToTPTPString(), tok;
    for (size_t j = 0; j <= a.size(); j++) {
      if (j < a.size() && (isalnum((unsigned char)a[j]) || a[j] == '_')) tok += a[j];
      else { if (!tok.empty()) s.insert(tok); tok.clear(); }
    }
  }
}
static void Symbols(const DNFFormula &d, set<string> &s) {
  for (size_t i = 0; i < d.GetSize(); i++)
    for (size_t j = 0; j < d.GetElement(i).GetSize(); j++) Symbols(d.GetElement(i).GetElement(j), s);
}
static void Symbols(const CLFormula &cl, set<string> &s) {
  for (size_t i = 0; i < cl.GetPremises().GetSize(); i++) Symbols(cl.GetPremises().GetElement(i), s);
  Symbols(cl.GetGoal(), s);
}
// the symbols of the proof, and the axioms it cites (only these are provided to the scheme)
static void Symbols(const CLProof &p, set<string> &s, set<string> &cited) {
  for (size_t i = 0; i < p.NumOfAssumptions(); i++) Symbols(p.GetAssumption(i), s);
  for (size_t i = 0; i < p.NumOfCLAssumptions(); i++) Symbols(p.GetCLAssumption(i), s);
  for (int i = 0; i < (int)p.NumOfMPs(); i++) {
    Symbols(p.GetMP(i).conclusion, s);
    cited.insert(p.GetMP(i).axiomName);
  }
  const CaseSplit *cs = dynamic_cast<const CaseSplit *>(p.GetProofEnd());
  if (cs)
    for (size_t i = 0; i < cs->GetNumOfCases(); i++) Symbols(cs->GetSubproof(i), s, cited);
}

static string Indent(unsigned level) { return (string(2 * (level+1), ' ')); }

static string decorateConstant(string var) {
    if (initialConstants.find(var) != initialConstants.end())
      return var + "()";
    else {
      for (set<string>::iterator it = initialConstants.begin(); it != initialConstants.end(); it++) {
        var = replaceAll(var, ", " + *it + ",", ", " + *it + "()," );
        var = replaceAll(var, "(" + *it + ",", "(" + *it + "(),");
        var = replaceAll(var, "(" + *it + ")", "(" + *it + "())");
        var = replaceAll(var, ", " + *it + ")", ", " + *it + "())");
      }
      return var;
    }
}

// ----------------------------------------------------------------------------------

ProofExport2Mizar::ProofExport2Mizar() { }

// ----------------------------------------------------------------------------------

void ProofExport2Mizar::OutputCLFormula(ofstream &outfile,
                                           const CLFormula &cl,
                                           const string & /*name*/) {
  if (cl.GetNumOfUnivVars() > 0) {
    outfile << "for ";
    for (size_t i = 0, size = cl.GetNumOfUnivVars(); i < size; i++) {
      outfile << strip_(cl.GetUnivVar(i));
      if (i + 1 < size)
         outfile << ", ";
    }
    outfile << " being object ";
    outfile << " holds ";
  }

  for (size_t i = 0; i < cl.GetPremises().GetSize(); i++) {
    OutputFact(outfile, cl.GetPremises().GetElement(i));
    if (i + 1 < cl.GetPremises().GetSize())
      outfile << " & ";
  }
  if (cl.GetPremises().GetSize() != 0)
    OutputImplication(outfile);
  if (cl.GetNumOfExistVars() > 0) {
    outfile << " ex ";
    for (size_t i = 0, size = cl.GetNumOfExistVars(); i < size; i++) {
      outfile << strip_(cl.GetExistVar(i));
      if (i < size - 1)
         outfile << ", ";
    }
    outfile << " being object st ";
  }
  OutputDNF(outfile, cl.GetGoal());
}

// ---------------------------------------------------------------------------------

void ProofExport2Mizar::OutputFact(ofstream &outfile, const Fact &f) {
  if (f.GetName() == sBOT) {
    outfile << "contradiction";
    return;
  }
  if (f.GetName() == sTOP) {
    outfile << "not contradiction";
    return;
  }
  if (f.GetName() == EQ_NATIVE_NAME) {
    outfile << strip_(decorateConstant(f.GetArg(0).ToTPTPString())) << " = " << strip_(decorateConstant(f.GetArg(1).ToTPTPString()));
    return;
  }
  else if (f.GetName() == PREFIX_NEGATED + EQ_NATIVE_NAME) {
    outfile << strip_(decorateConstant(f.GetArg(0).ToTPTPString())) << " <> " << strip_(decorateConstant(f.GetArg(1).ToTPTPString()));
    return;
  }
  else if (f.GetName().find(PREFIX_NEGATED) != string::npos)
    outfile << "not " << strip_(f.GetName().substr(3,f.GetName().size()));
  else
    outfile << strip_(f.GetName());

  outfile << "[";
  for (size_t i = 0; i < f.GetArity(); i++) {
    outfile << strip_(decorateConstant(f.GetArg(i).ToTPTPString()));
    if (i+1 < f.GetArity())
        outfile << ",";
  }
  outfile << "]";
}

// ---------------------------------------------------------------------------------

void ProofExport2Mizar::OutputImplication(ofstream &outfile) {
  outfile << " implies ";
}

// ---------------------------------------------------------------------------------

void ProofExport2Mizar::OutputAnd(ofstream &outfile) {
  outfile << " & ";
}

// ---------------------------------------------------------------------------------

void ProofExport2Mizar::OutputOr(ofstream &outfile) {
    outfile << " or ";
}

// ---------------------------------------------------------------------------------

void ProofExport2Mizar::OutputPrologue(ofstream &outfile, Theory &T,
                                          const CLProof &p,
                                          proverParams &params) {

  for (vector<string>::iterator it = T.mInitialConstants.begin();
      it < T.mInitialConstants.end(); it++)
    initialConstants.insert(*it);
  outfile << "environ" << endl << endl;
  outfile << "begin" << endl << endl;
  set<string> used, cited;
  Symbols(p, used, cited);
  Symbols(p.GetTheorem(), used);
  vector<size_t> axioms;
  for (size_t i = 0, size = T.mCLOriginalAxioms.size(); i < size; i++)
    if (cited.count(get<1>(T.mCLOriginalAxioms[i]))) {
      axioms.push_back(i);
      Symbols(get<0>(T.mCLOriginalAxioms[i]), used);
    }
  vector<string> schemeParams;
  for (vector<pair<string, unsigned>>::iterator it = T.mSignatureP.begin();
    it != T.mSignatureP.end(); ++it) {
    if (it - T.mSignatureP.begin() >= T.number_of_original_predicate_symbols)
       break;
    if (get<0>(*it) == sBOT || get<0>(*it) == sTOP)
       continue;
    if (get<0>(*it).find(PREFIX_NEGATED) != string::npos || !used.count(get<0>(*it)))
       continue;
    unsigned arity = get<1>(*it);
    string s = strip_(get<0>(*it)) + "[";
    for (unsigned int i = 0; i < arity; i++)
      s += i + 1 < arity ? "object," : "object";
    schemeParams.push_back(s + "]");
  }
  for (vector<pair<string, unsigned>>::iterator it = T.mSignatureF.begin();
       it != T.mSignatureF.end(); ++it)
    if (used.count(get<0>(*it)))
      schemeParams.push_back(strip_(get<0>(*it)) + "(" + repeat2(get<1>(*it) - 1, "object, ") + "object) -> object");
  for (vector<string>::iterator it = T.mInitialConstants.begin();
      it < T.mInitialConstants.end(); it++)
    if (used.count(*it))
      schemeParams.push_back(strip_(*it) + "()->object");
  if (schemeParams.empty())   // a scheme needs a parameter
    schemeParams.push_back(T.mInitialConstants.empty() ? string("dummyobject()->object") : strip_(T.mInitialConstants[0]) + "()->object");
  outfile << "scheme SMyT { ";
  for (size_t i = 0; i < schemeParams.size(); i++)
    outfile << (i ? ", " : "") << schemeParams[i];
  outfile << " }:" << endl;
  outfile << "  ";
  OutputCLFormula(outfile, p.GetTheorem(), p.GetTheoremName());

  if (axioms.size() > 0)
    outfile << endl << "provided" << endl;
  for (size_t k = 0, size = axioms.size(); k < size; k++) {
    size_t i = axioms[k];
    outfile << strip_(get<1>(T.mCLOriginalAxioms[i])) << ": ";
    OutputCLFormula(outfile, get<0>(T.mCLOriginalAxioms[i]), strip_(get<1>(T.mCLOriginalAxioms[i])));
    if (k+1 < size)
        outfile << " and";
    outfile << endl;
  }
  outfile << endl;
  outfile << Indent(0) << "proof " << endl;
  map<string, string> inst = p.GetInstantiation();
  if (p.GetTheorem().GetNumOfUnivVars() > 0) {
      outfile << Indent(0) << "let ";
    for (unsigned i = 0; i < p.GetTheorem().GetNumOfUnivVars(); i++) {
      outfile << strip_(inst.find(p.GetTheorem().GetUnivVar(i))->second);
      if (i + 1 != p.GetTheorem().GetNumOfUnivVars())
        outfile << ", ";
    }
    outfile << Indent(0) << "be object;" << endl;
  }
  nProofStep=0;
  bNoCL2transformation = params.eEngine == eSTL_ProvingEngine || params.eEngine == eGEO_ProvingEngine;
  labelOf.clear();
}

// ---------------------------------------------------------------------------------

void ProofExport2Mizar::OutputEpilogue(ofstream &outfile) {
  outfile <<  endl;
}

// ---------------------------------------------------------------------------------

void ProofExport2Mizar::OutputProof(ofstream &outfile, const CLProof &p,
                                       unsigned level) {
    for (size_t i = 0, size = p.NumOfAssumptions(); i < size; i++) {
        outfile << Indent(level);
        if (level == 0)
           outfile << "assume ";
        else
           outfile << "suppose ";
        if (p.NumOfCLAssumptions() == 0) labelOf[FactKey(p.GetAssumption(i))] = nProofStep;
        outfile << "H" << nProofStep++ << ": ";
        if ( p.NumOfCLAssumptions() >0)
          OutputDNF(outfile, p.GetCLAssumption(i) );
        else
          OutputFact(outfile, p.GetAssumption(i) );
        outfile << ";" << endl;
    }

  for (size_t i = 0, size = p.NumOfMPs(); i < size; i++) {
    vector<pair<string, string>> new_witnesses = p.GetMP(i).new_witnesses;

    outfile << Indent(level);
    if (new_witnesses.size() > 0) {
      outfile << Indent(level) << "consider ";
      for (size_t j = 0; j != new_witnesses.size(); j++) {
        outfile  << strip_(new_witnesses[j].second) << " being object ";
        if (j+1 != new_witnesses.size())
          outfile << ", ";
      }
      outfile << " such that ";
    }
    unsigned label = nProofStep++;
    outfile << "H" << label << ": ";
    OutputDNF(outfile, p.GetMP(i).conclusion);

    bool builtin = false;
    if (
        p.GetMP(i).axiomName == "trivial" ||
        p.GetMP(i).axiomName.find("eq_excluded_middle") != string::npos ||
        p.GetMP(i).axiomName.find("ExcludedMiddle") != string::npos || 
        p.GetMP(i).axiomName.find("not_eq_sym") != string::npos ||
        p.GetMP(i).axiomName.find("eq_neg_elim") != string::npos ||
        p.GetMP(i).axiomName.find("NegElim") != string::npos ||
        p.GetMP(i).axiomName.find("eq_refl") != string::npos ||
        p.GetMP(i).axiomName.find("eq_sym") != string::npos ||
        p.GetMP(i).axiomName == "eq_trans" ||
        p.GetMP(i).axiomName.find("EqSub") != string::npos ) {
      builtin = true;
    }

    vector<unsigned> refs = p.GetMP(i).fromSteps;
    if (bNoCL2transformation) {   // the labels of the premises of the step
      refs.clear();
      for (size_t j = 0; j < p.GetMP(i).from.GetSize(); j++) {
        auto it = labelOf.find(FactKey(p.GetMP(i).from.GetElement(j)));
        if (it != labelOf.end() && find(refs.begin(), refs.end(), it->second) == refs.end()) refs.push_back(it->second);
      }
      if (p.GetMP(i).conclusion.GetSize() == 1)
        for (size_t j = 0; j < p.GetMP(i).conclusion.GetElement(0).GetSize(); j++)
          labelOf.insert({FactKey(p.GetMP(i).conclusion.GetElement(0).GetElement(j)), label});
    }
    unsigned numPremises = refs.size();
    if (!builtin || numPremises != 0) {
      outfile << " by ";
      if (numPremises > 0) {
        for(unsigned f=0; f<numPremises; f++) {
          outfile << "H" << refs[f];
          if (!builtin || f + 1 != numPremises)
            outfile << ",";
        }
      }
      if (!builtin)
        outfile << strip_(p.GetMP(i).axiomName);
    }
    outfile << ";" << endl;
  }
  OutputProofEndGeneric(outfile, p.GetProofEnd(), level);
}

// ---------------------------------------------------------------------------------

void ProofExport2Mizar::OutputProofEnd(ofstream &outfile,
                                          const CaseSplit *cs, unsigned level) {
    outfile << Indent(level) << " per cases by H" << nProofStep-1 << ";" << endl;
    for (size_t i = 0, size = cs->GetNumOfCases(); i < size; i++) {
      OutputProof(outfile, cs->GetSubproof(i), level + 1);
    }
    nProofStep++;
    outfile << Indent(level) << "end;" << endl;
}

// ---------------------------------------------------------------------------------

void ProofExport2Mizar::OutputProofEnd(ofstream &outfile,
                                          const ByAssumption *ba,
                                          unsigned level) {
  if ((ba->GetConjunctionFormula().GetSize() == 1 &&
       ba->GetConjunctionFormula().GetElement(0).GetName() == "true") || nProofStep == 0)
    outfile << Indent(level) << "thus thesis";
  else
    outfile << Indent(level) << "thus thesis by H" << nProofStep -1;
  outfile << ";" << endl << Indent(level) << "end;" << endl;
  nProofStep++;
}

// ---------------------------------------------------------------------------------

void ProofExport2Mizar::OutputProofEnd(ofstream &outfile,
                                          const EFQ * /*efq*/,
                                          unsigned level) {
    outfile << Indent(level) << "hence thesis;" << endl;
    outfile << Indent(level) << "end;" << endl;
    nProofStep++;
}

// ---------------------------------------------------------------------------------

void ProofExport2Mizar::OutputProofEnd(ofstream &outfile,
                                          const ByNegIntro * /*bni*/,
                                          unsigned /*level*/) {
  outfile << "end of proof by neg intro" << endl;
}

// ---------------------------------------------------------------------------------
