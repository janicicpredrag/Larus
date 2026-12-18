#include <functional>
#include <sstream>
#include "ProofExport2Rocq.h"
#include "CLProof/CLProof.h"
#include "CLTheory/Formula.h"

using namespace std;

ProofExport2Rocq::ProofExport2Rocq() {}

// ---------------------------------------------------------------------------------

void ProofExport2Rocq::modifyWitnessName(string w) {
  string s;
  s = "w";
  unsigned counter = mWitnesses.size();
  while (mSymbolsTaken.find(s) != mSymbolsTaken.end())
    s = "w" + to_string(counter++);
  mWitnesses[w] = s;
  mSymbolsTaken.insert(s);
}

// ---------------------------------------------------------------------------------

string ProofExport2Rocq::beautify(const string& w) {
  if (mWitnesses.find(w) != mWitnesses.end())
    return (mWitnesses.find(w)->second);
  return w;
}

// ---------------------------------------------------------------------------------

void ProofExport2Rocq::OutputCLFormula(ofstream &outfile, const CLFormula &cl,
                                      const string & /*name*/) {
  // outfile << "Theorem " << name << " : ";
  if (cl.GetNumOfUnivVars() > 0) {
    outfile << "forall ";
    for (size_t i = 0, size = cl.GetNumOfUnivVars(); i < size; i++) {
      outfile << cl.GetUnivVar(i);
      if (i < size - 1)
        outfile << " ";
    }
    outfile << " : MyT, ";
  }

  for (size_t i = 0; i < cl.GetPremises().GetSize(); i++) {
    OutputFact(outfile, cl.GetPremises().GetElement(i));
    if (i + 1 < cl.GetPremises().GetSize())
      outfile << " -> ";
  }
  if (cl.GetPremises().GetSize() != 0)
    OutputImplication(outfile);

  if (cl.GetNumOfExistVars() > 0) {
    outfile << "exists ";
    for (size_t i = 0, size = cl.GetNumOfExistVars(); i < size; i++)
      outfile << " " << cl.GetExistVar(i);
    outfile << " : MyT, ";
  }
  OutputDNF(outfile, cl.GetGoal());
  outfile << ".";
  outfile << endl;
}

// ---------------------------------------------------------------------------------

void ProofExport2Rocq::OutputFact(ofstream &outfile, const Fact &f) {
  if (f.GetName().compare(sBOT) == 0) {
    outfile << "False";
  } else if (f.GetName().compare(sTOP) == 0) {
    outfile << "True";
  } else {
    if (f.GetName() == EQ_NATIVE_NAME) {
      outfile << beautify(f.GetArg(0).ToSMTString()) << " = " << beautify(f.GetArg(1).ToSMTString());
    } else if (f.GetName() == PREFIX_NEGATED + EQ_NATIVE_NAME) {
      outfile << beautify(f.GetArg(0).ToSMTString()) << " <> " << beautify(f.GetArg(1).ToSMTString());
    } else {
      int ns = PREFIX_NEGATED.size();
      if (f.GetName().find(PREFIX_NEGATED) == 0)
        outfile << "~ " << f.GetName().substr(ns, string::npos);
      else
        outfile << f.GetName();
      for (size_t i = 0; i < f.GetArity(); i++) {
        outfile << " " << beautify(f.GetArg(i).ToSMTString());
      }
    }
  }
  // outfile << " ";
}
// ---------------------------------------------------------------------------------

void ProofExport2Rocq::OutputImplication(ofstream &outfile) {
  outfile << " -> ";
}

// ---------------------------------------------------------------------------------

void ProofExport2Rocq::OutputAnd(ofstream &outfile) { outfile << " /\\ "; }

// ---------------------------------------------------------------------------------

void ProofExport2Rocq::OutputOr(ofstream &outfile) { outfile << " \\/ "; }

// ---------------------------------------------------------------------------------
string repeat(int n, string s) {
  ostringstream os;
  for (int i = 0; i < n; i++)
    os << s;
  return os.str();
}
//-----------------------------------------------------------------------------------
void ProofExport2Rocq::OutputPrologue(ofstream &outfile, Theory &T,
                                     const CLProof &p,
                                     proverParams & /*params*/) {

  mSymbolsTaken = T.mOccuringPredicateSymbols;
  for (vector<string>::const_iterator it = T.mConstants.begin();
       it != T.mConstants.end(); it++)
    mSymbolsTaken.insert(*it);
  for (set<string>::iterator it = T.mConstantsPermissible.begin();
       it != T.mConstantsPermissible.end(); it++)
    mSymbolsTaken.insert(*it);

  outfile << "Require Import src.general_tactics." << endl;
  // if (params.mbExcludedMiddle) TODO FIX This
  outfile << "From Stdlib Require Import Classical." << endl;
  outfile << endl;
  outfile << "Section Sec." << endl << endl;

  outfile << "Parameter MyT : Type." << endl;
  for (vector<pair<string, unsigned>>::iterator it = T.mSignatureP.begin();
       it != T.mSignatureP.end(); ++it) {
    if (it - T.mSignatureP.begin() >= T.number_of_original_predicate_symbols)
       break;
    string name = get<0>(*it);
    if (name != sBOT && name != sTOP && name.find(PREFIX_NEGATED) != 0 &&
        name.find("eqnative") != 0)
      outfile << "Parameter " << get<0>(*it) << " : "
              << repeat(get<1>(*it), "MyT -> ") << "Prop." << endl;
  }
  for (vector<pair<string, unsigned>>::iterator it = T.mSignatureF.begin();
       it != T.mSignatureF.end(); ++it) {
    outfile << "Parameter " << (*it).first << " :";
    for (unsigned i = 0; i < (*it).second; i++) {
       outfile << " MyT ->";
    }
    outfile << " MyT." << endl;
  }

  for (vector<string>::iterator it = T.mInitialConstants.begin();
       it != T.mInitialConstants.end(); ++it)
    outfile << "Hypothesis " << (*it) << " : MyT." << endl;

  outfile << endl;
  for (size_t i = 0, size = T.NumberOfOriginalAxioms(); i < size; i++) {
    std::string name = get<1>(T.OriginalAxiom(i));
    std::size_t found = name.find("sat");
    if (found == std::string::npos) {
      outfile << "Hypothesis " << name << " : ";
      OutputCLFormula(outfile, get<0>(T.OriginalAxiom(i)), name);
    }
  }
  // The axioms Larus may inline (simple, or simple up to function symbols with the UFBV engine) are hints,
  // so that the tactics (applying, inline_lemma_solver) can redo inlined premises in Rocq.
  outfile << endl;
  for (size_t i = 0, size = T.NumberOfOriginalAxioms(); i < size; i++) {
    const CLFormula &ax = get<0>(T.OriginalAxiom(i));
    std::string name = get<1>(T.OriginalAxiom(i));
    if (name.find("sat") == std::string::npos && (ax.IsSimpleFormula() || ax.IsSimpleUFFormula()))
      outfile << "Hint Resolve " << name << " : Sym." << endl;
  }
  outfile << endl;
  /* for (size_t i = 0, size = T.NumberOfAxioms(); i < size; i++) {
      std::string name = get<1>(T.Axiom(i));
      if (name.find("sat") != std::string::npos)
          {
              outfile << "Lemma " << name << " : ";
              OutputCLFormula(outfile, get<0>(T.Axiom(i)), name);
              outfile << "Proof." << endl;
              outfile << "strong_spliter;eauto with Sym." << endl;
              outfile << "Qed." << endl << endl;
              outfile << "Hint Resolve " << get<1>(T.Axiom(i)) << " : Sym." <<
  endl << endl;
          }
  } */

  for (size_t i = 0; i < T.mDerivedLemmas.size(); i++) {
    outfile << "Lemma ";
    outfile << T.mDerivedLemmas[i].name << " : ";
    if (T.mDerivedLemmas[i].mUniversalVars.size() > 0) {
      outfile << "forall ";
      for (size_t j = 0, size = T.mDerivedLemmas[i].mUniversalVars.size();
           j < size; j++) {
        outfile << " " << T.mDerivedLemmas[i].mUniversalVars[j];
        if (j + 1 < T.mDerivedLemmas[i].mUniversalVars.size())
          outfile << " ";
        else
          outfile << ", ";
      }
      outfile << " ";
    }
    OutputDNF(outfile, T.mDerivedLemmas[i].lhs);
    if (T.mDerivedLemmas[i].lhs.GetSize() != 0)
      OutputImplication(outfile);
    OutputDNF(outfile, T.mDerivedLemmas[i].rhs);
    outfile << "." << endl;
    outfile << "Proof." << endl;
    outfile << "inline_lemma_solver." << endl;
    outfile << "Qed." << endl << endl;
    outfile << "Hint Resolve " << T.mDerivedLemmas[i].name << " : Sym." << endl
            << endl;
  }

  outfile << endl;
  outfile << "Theorem " << p.GetTheoremName() << " : ";
  OutputCLFormula(outfile, p.GetTheorem(), p.GetTheoremName());
  outfile << "Proof. " << endl;
  if (p.GetTheorem().GetNumOfUnivVars() !=0)
  {
    outfile << "intros ";
    for (size_t i = 0, size = p.GetTheorem().GetNumOfUnivVars(); i < size; i++) {
      // outfile << theorem.GetUnivVar(i);
      outfile << p.GetInstantiation().find(p.GetTheorem().GetUnivVar(i))->second;
      if (i < size - 1)
        outfile << " ";
    }
    outfile << "." << endl;
  }
  mpTheorem = &p;
  outfile << "intros." << endl;
  if (p.GetByRefutation())
    outfile << "intro." << endl;
}

// ---------------------------------------------------------------------------------

void ProofExport2Rocq::OutputEpilogue(ofstream &outfile) {
  outfile << "Qed." << endl << endl;
  outfile << "End Sec." << endl;
}

string Indent(unsigned level) { return (string(3 * level, ' ')); }

// A step by a substitution axiom <pred>EqSub<k> (pred(A1..An) & Ak = X => pred(A1..X..An), or for a function
// symbol f: Ak = X => f(..Ak..) = f(..X..)) may have premises that Larus inlined, e.g. pred(...) obtained by a
// symmetry lemma and Ak = X by an equational axiom. congruence cannot redo the former, inline_lemma_solver
// cannot rewrite: each premise is therefore asserted first, so that congruence then only has to rewrite.
void ProofExport2Rocq::OutputEqSubPremises(ofstream &outfile, const MP_Step &mp, unsigned level) {
  const string &name = mp.axiomName;
  size_t pos = name.find("EqSub");
  if (pos == string::npos || pos == 0 || !mp.new_witnesses.empty())
    return;
  const vector<pair<string, string>> &inst = mp.instantiation;
  unsigned k;
  try { k = stoul(name.substr(pos + 5)); } catch (...) { return; }
  if (inst.size() < 2 || k + 1 >= inst.size())
    return;
  string pred = name.substr(0, pos);
  string X = beautify(inst.back().second);

  auto assertPremise = [&](const string &fact) {
    outfile << Indent(level) << "assert (" << fact << ") by (congruence || inline_lemma_solver)." << endl;
  };
  // the substituted fact, only for a predicate (for a function symbol, the conclusion is an equality)
  bool predicate = mp.conclusion.GetSize() == 1 && mp.conclusion.GetElement(0).GetSize() == 1 &&
                   mp.conclusion.GetElement(0).GetElement(0).GetName() == pred;
  if (predicate) {
    vector<string> args;
    for (size_t j = 0; j + 1 < inst.size(); j++)
      args.push_back(beautify(inst[j].second));
    string fact;
    if (pred == EQ_NATIVE_NAME && args.size() == 2)
      fact = args[0] + " = " + args[1];
    else if (pred == PREFIX_NEGATED + EQ_NATIVE_NAME && args.size() == 2)
      fact = args[0] + " <> " + args[1];
    else {
      bool negated = pred.find(PREFIX_NEGATED) == 0;
      fact = negated ? "~ " + pred.substr(PREFIX_NEGATED.size()) : pred;
      for (const string &a : args)
        fact += " " + a;
    }
    assertPremise(fact);
  }
  assertPremise(beautify(inst[k].second) + " = " + X);
}
// ---------------------------------------------------------------------------------

void ProofExport2Rocq::OutputProof(ofstream &outfile, const CLProof &p,
                                  unsigned level) {
  for (size_t i = 0, size = p.NumOfMPs(); i < size; i++) {
    vector<pair<string, string>> new_witnesses = p.GetMP(i).new_witnesses;

    OutputEqSubPremises(outfile, p.GetMP(i), level);

    if (new_witnesses.size() > 0)
      outfile << Indent(level) << "let Tf:=fresh in" << endl;
    outfile << Indent(level) << "assert (";
    if (new_witnesses.size() > 0) {
      outfile << "Tf:exists";
      for (size_t j = 0; j != new_witnesses.size(); j++)
      {
        modifyWitnessName(new_witnesses[j].second);
        outfile << " " << beautify(new_witnesses[j].second);
      }
      outfile << ", ";
    }

    OutputDNF(outfile, p.GetMP(i).conclusion);
    outfile << ") ";

    if (p.GetMP(i).axiomName == "trivial") {
      outfile << "by (splits;one_lemma)";
    } else if (p.GetMP(i).axiomName.find("NegElim") != std::string::npos) {
      outfile << "by contradiction_on (";
      std::size_t dpos = PREFIX_NEGATED.length();
      std::size_t epos = p.GetMP(i).axiomName.find("NegElim");
      string pred_name = p.GetMP(i).axiomName.substr(dpos, epos - dpos);
      outfile << pred_name;
      vector<pair<string, string>> inst = p.GetMP(i).instantiation;
      for (size_t j = 0, size = inst.size(); j < size - new_witnesses.size();
           j++)
        outfile << " " << beautify(inst[j].second);
      outfile << ")";
    } else if (p.GetMP(i).axiomName.find("ExcludedMiddle") !=
               std::string::npos) {
      outfile << "by (destruct (classic (";
      std::size_t epos = p.GetMP(i).axiomName.find("ExcludedMiddle");
      string pred_name = p.GetMP(i).axiomName.substr(0, epos);
      outfile << pred_name;
      vector<pair<string, string>> inst = p.GetMP(i).instantiation;
      for (size_t j = 0, size = inst.size(); j < size - new_witnesses.size();
           j++)
        outfile << " " << beautify(inst[j].second);
      outfile << "));auto)";
    } else if (p.GetMP(i).axiomName.find("eq_excluded_middle") !=
               std::string::npos) {
      outfile << "by (destruct (classic (";
      std::size_t epos = p.GetMP(i).axiomName.find("_excluded_middle");
      string pred_name = p.GetMP(i).axiomName.substr(0, epos);
      outfile << pred_name;
      vector<pair<string, string>> inst = p.GetMP(i).instantiation;
      for (size_t j = 0, size = inst.size(); j < size - new_witnesses.size();
           j++)
        outfile << " " << beautify(inst[j].second);
      outfile << "));auto)";
    } else if (p.GetMP(i).axiomName.find("eqnative") != std::string::npos ||
               p.GetMP(i).axiomName.find("EqSub") != std::string::npos ||
               p.GetMP(i).axiomName.find("eq_sym") != std::string::npos ||
               p.GetMP(i).axiomName == "eq_refl" || p.GetMP(i).axiomName == "eq_trans") {
      // congruence alone cannot redo a premise that Larus inlined by an axiom
      outfile << "by (congruence || inline_lemma_solver)";
    } else {
      outfile << "by applying (" << p.GetMP(i).axiomName;
      vector<pair<string, string>> inst = p.GetMP(i).instantiation;
      for (size_t j = 0, size = inst.size(); j < size - new_witnesses.size();
           j++)
        outfile << " " << beautify(inst[j].second);
      outfile << ")";
    }

    /* maybe this is useful for some prove assistants */
    unsigned numPremises = p.GetMP(i).fromSteps.size();
    if (numPremises > 0) {
      outfile << " (* from steps: ";
      for(unsigned f=0; f<numPremises; f++) {
        outfile << p.GetMP(i).fromSteps[f];
        if (f+1 < numPremises)
          outfile << ", ";
      }
      outfile << " *)";
    }

    if (new_witnesses.size() > 0) {
      outfile << "; destruct Tf as [";
      for (size_t j = 0; j != new_witnesses.size(); j++) {
        outfile << beautify(new_witnesses[j].second);
        if (j < new_witnesses.size() - 1)
          outfile << "[";
      }
      for (size_t j = 0; j != new_witnesses.size(); j++)
        outfile << "]";
      outfile << ";spliter";
    }
    if (p.GetMP(i).conclusion.GetSize() == 1 &&
        p.GetMP(i).conclusion.GetElement(0).GetSize() > 1)
      outfile << ". spliter." << endl;
    else
      outfile << "." << endl;
  }
  OutputProofEndGeneric(outfile, p.GetProofEnd(), level);
}

// ---------------------------------------------------------------------------------

void ProofExport2Rocq::OutputProofEnd(ofstream &outfile, const CaseSplit *cs,
                                     unsigned level) {
  outfile << Indent(level) << "by cases on (";
  for (size_t i = 0, size = cs->GetNumOfCases(); i < size; i++) {
    outfile << " ( ";
    OutputDNF(outfile, cs->GetCases()[i]);
    outfile << " ) ";
    if (i + 1 < cs->GetNumOfCases())
      outfile << " \\/ ";
  }
  outfile << ")." << endl;
  for (size_t i = 0, size = cs->GetNumOfCases(); i < size; i++) {
    outfile << Indent(level) << "- {" << endl;
    OutputProof(outfile, cs->GetSubproof(i), level + 1);
    outfile << Indent(level) << "  }" << endl;
  }
  // outfile << "' have ?thesis by auto" << endl;
}

// ---------------------------------------------------------------------------------

void ProofExport2Rocq::OutputProofEnd(ofstream &outfile,
                                     const ByAssumption *ba,
                                     unsigned level) {
  //  outfile << "from ";
  //  OutputConjFormula(outfile, ba->GetConjunctionFormula());
  // a goal with exists and the ground facts that prove it (as given by the GEO engine): the witnesses explicitly,
  // as conclude takes the first fitting assumption for each
  string w = mpTheorem ? Witnesses(*mpTheorem, ba->GetConjunctionFormula()) : "";
  outfile << Indent(level) << w << "conclude." << endl;
}

// ---------------------------------------------------------------------------------

// the variables of the SMT-lib term s replaced (by s1, then s2)
static string Subst(const string &s, const map<string, string> &s1, const map<string, string> &s2) {
  string out, tok;
  auto flush = [&]() {
    if (tok.empty()) return;
    auto a = s1.find(tok), b = s2.find(tok);
    out += a != s1.end() ? a->second : b != s2.end() ? b->second : tok;
    tok.clear();
  };
  for (char c : s) {
    if (c == '(' || c == ')' || c == ' ') { flush(); out += c; }
    else tok += c;
  }
  flush();
  return out;
}

// ---------------------------------------------------------------------------------

// "exists t1, .., tn; " if the facts f are an instance of a disjunct of the goal of the theorem (with exists); otherwise ""
string ProofExport2Rocq::Witnesses(const CLProof &p, const ConjunctionFormula &f) {
  const CLFormula &th = p.GetTheorem();
  size_t n = th.GetNumOfExistVars();
  if (n == 0 || f.GetSize() == 0) return "";
  set<string> ex;
  for (size_t i = 0; i < n; i++) ex.insert(th.GetExistVar(i));
  for (size_t i = 0; i < f.GetSize(); i++)   // only ground facts (Larus's own proofs give the goal with its variables)
    for (size_t j = 0; j < f.GetElement(i).GetArity(); j++)
      if (ex.count(f.GetElement(i).GetArg(j).ToSMTString())) return "";
  map<string, string> inst = p.GetInstantiation();
  const DNFFormula &g = th.GetGoal();
  for (size_t d = 0; d < g.GetSize(); d++) {
    const ConjunctionFormula &c = g.GetElement(d);
    map<string, string> b;   // exists variable -> term
    // the facts of the disjunct, one by one, matched to f (a variable as a whole argument)
    function<bool(size_t)> match = [&](size_t i) -> bool {
      if (i == c.GetSize()) return true;
      const Fact &pat = c.GetElement(i);
      for (size_t k = 0; k < f.GetSize(); k++) {
        const Fact &h = f.GetElement(k);
        if (h.GetName() != pat.GetName() || h.GetArity() != pat.GetArity()) continue;
        map<string, string> saved = b;
        bool ok = true;
        for (size_t j = 0; j < pat.GetArity() && ok; j++) {
          string a = pat.GetArg(j).ToSMTString(), v = h.GetArg(j).ToSMTString();
          auto u = inst.find(a);
          if (u != inst.end()) ok = u->second == v;
          else if (ex.count(a)) {
            auto e = b.find(a);
            if (e == b.end()) b[a] = v; else ok = e->second == v;
          } else ok = Subst(a, inst, b) == v;   // a term: the variables bound so far substituted
        }
        if (ok && match(i + 1)) return true;
        b = saved;
      }
      return false;
    };
    if (!match(0)) continue;
    string s = "exists ";
    for (size_t i = 0; i < n; i++) {
      auto e = b.find(th.GetExistVar(i));
      if (e == b.end()) return "";
      s += (i ? ", " : "") + beautify(e->second);
    }
    return s + "; ";
  }
  return "";
}

// ---------------------------------------------------------------------------------

void ProofExport2Rocq::OutputProofEnd(ofstream &outfile, const EFQ * /*efq*/,
                                     unsigned level) {
  outfile << Indent(level) << "contradict. " << endl;
}

// ---------------------------------------------------------------------------------

void ProofExport2Rocq::OutputProofEnd(ofstream &outfile, const ByNegIntro *bni,
                                     unsigned level) {
  outfile << Indent(level) << "assert (~ ";
  OutputFact(outfile, bni->GetAssumption());
  outfile << ")." << endl;
  outfile << Indent(level + 1) << "{" << endl;
  outfile << Indent(level + 1) << "intro." << endl;
  OutputProof(outfile, bni->GetSubproof(), level + 1);
  // outfile << Indent(level+1) << "contradict." << endl;
  outfile << Indent(level + 1) << "}" << endl;
  outfile << Indent(level) << "conclude." << endl;
}

// ---------------------------------------------------------------------------------
