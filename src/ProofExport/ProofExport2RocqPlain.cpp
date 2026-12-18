#include <cstdlib>
#include <sstream>
#include "ProofExport2RocqPlain.h"
#include "CLProof/CLProof.h"
#include "CLTheory/Formula.h"

using namespace std;

// the tactics used when a step cannot be written as a proof term; they are defined in the file (LTAC_DEFS) by
// Rocq's built-in tactics (eauto does not fail when it does not solve the goal: hence solve)
static const string LTAC_DEFS =
    "Ltac split_hyps := repeat match goal with H : _ /\\ _ |- _ => destruct H end.\n"
    "Ltac by_search := first [ solve [ congruence ] | solve [ repeat split; eauto 4 with Sym ]\n"
    "  | solve [ split_hyps; first [ solve [ eauto 5 with Sym ] | congruence ] ]\n"
    "  | solve [ unfold not in *; eauto 5 with Sym ] ].\n"
    "Ltac premise := first [ eassumption | by_search ].\n";
static const string FALLBACK = "by_search";
static const string PREMISE_TAC = "premise";

// a step must be a proof term (no tactic fallback); for checking the export only
static bool Strict() { return getenv("LARUS_ROCQPLAIN_STRICT") != nullptr; }

static string Ind(unsigned level) { return string(3 * level, ' '); }

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::ModifyWitnessName(const string &w) {
  string s = "w";
  unsigned counter = mWitnesses.size();
  while (mSymbolsTaken.find(s) != mSymbolsTaken.end())
    s = "w" + to_string(counter++);
  mWitnesses[w] = s;
  mSymbolsTaken.insert(s);
}

// ---------------------------------------------------------------------------------------

// a term in SMT-lib form, written in Rocq ("(f a b)" is the same in both); each symbol is replaced by its value in
// sub, and a witness by its name in the proof
string ProofExport2RocqPlain::TermStr(const string &smt, const map<string, string> *sub) const {
  string out, tok;
  auto flush = [&]() {
    if (tok.empty()) return;
    string t = tok;
    if (sub) {
      auto it = sub->find(t);
      if (it != sub->end()) t = it->second;
    }
    auto w = mWitnesses.find(t);
    if (w != mWitnesses.end()) t = w->second;
    out += t;
    tok.clear();
  };
  for (char c : smt) {
    if (c == '(' || c == ')' || c == ' ') {
      flush();
      out += c;
    } else
      tok += c;
  }
  flush();
  return out;
}

// ---------------------------------------------------------------------------------------

// a predicate applied to arguments, in Rocq: the equality of Larus (eqnative) is =, a negated predicate is ~ p
static string PredStr(const string &pred, const vector<string> &args) {
  // the engine geo names the negated predicates not__p (not__eq for <>) in its substitution steps
  if (pred.rfind("not__", 0) == 0) {
    string p = pred.substr(5);
    return PredStr(PREFIX_NEGATED + (p == "eq" ? EQ_NATIVE_NAME : p), args);
  }
  if (pred == EQ_NATIVE_NAME && args.size() == 2) return args[0] + " = " + args[1];
  if (pred == PREFIX_NEGATED + EQ_NATIVE_NAME && args.size() == 2) return args[0] + " <> " + args[1];
  string s = pred.find(PREFIX_NEGATED) == 0 ? "~ " + pred.substr(PREFIX_NEGATED.size()) : pred;
  for (auto &a : args) s += " " + a;
  return s;
}

string ProofExport2RocqPlain::FactStr(const Fact &f, const map<string, string> *sub) const {
  if (f.GetName() == sBOT) return "False";
  if (f.GetName() == sTOP) return "True";
  vector<string> args;
  for (size_t i = 0; i < f.GetArity(); i++)
    args.push_back(TermStr(f.GetArg(i).ToSMTString(), sub));
  return PredStr(f.GetName(), args);
}

// ---------------------------------------------------------------------------------------

string ProofExport2RocqPlain::ConjStr(const ConjunctionFormula &c, const map<string, string> *sub) const {
  string s;
  for (size_t i = 0; i < c.GetSize(); i++)
    s += (i ? " /\\ " : "") + FactStr(c.GetElement(i), sub);
  return s;
}

// ---------------------------------------------------------------------------------------

string ProofExport2RocqPlain::DNFStr(const DNFFormula &d, const map<string, string> *sub) const {
  string s;
  for (size_t i = 0; i < d.GetSize(); i++)
    s += (i ? " \\/ " : "") + ConjStr(d.GetElement(i), sub);
  return s;
}

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::OutputFact(ofstream &outfile, const Fact &f) { outfile << FactStr(f); }

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::OutputImplication(ofstream &outfile) { outfile << " -> "; }

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::OutputAnd(ofstream &outfile) { outfile << " /\\ "; }

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::OutputOr(ofstream &outfile) { outfile << " \\/ "; }

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::OutputCLFormula(ofstream &outfile, const CLFormula &cl, const string &) {
  if (cl.GetNumOfUnivVars() > 0) {
    outfile << "forall";
    for (size_t i = 0; i < cl.GetNumOfUnivVars(); i++)
      outfile << " " << cl.GetUnivVar(i);
    outfile << " : MyT, ";
  }
  for (size_t i = 0; i < cl.GetPremises().GetSize(); i++)
    outfile << FactStr(cl.GetPremises().GetElement(i)) << " -> ";
  if (cl.GetNumOfExistVars() > 0) {
    outfile << "exists";
    for (size_t i = 0; i < cl.GetNumOfExistVars(); i++)
      outfile << " " << cl.GetExistVar(i);
    outfile << " : MyT, ";
  }
  outfile << DNFStr(cl.GetGoal()) << "." << endl;
}

// ---------------------------------------------------------------------------------------

// the name of a proof of the fact, or ""
string ProofExport2RocqPlain::Known(const string &fact) const {
  auto it = mKnown.find(fact);
  return it == mKnown.end() ? "" : it->second;
}

// ---------------------------------------------------------------------------------------

// the proof term of a conjunction from the proofs of its conjuncts
string ProofExport2RocqPlain::ConjTerm(const vector<string> &hyps) const {
  if (hyps.size() == 1) return hyps[0];
  string s = hyps.back();
  for (size_t i = hyps.size() - 1; i-- > 0;)
    s = "(conj " + hyps[i] + " " + s + ")";
  return s;
}

// ---------------------------------------------------------------------------------------

// an intro pattern for a right-nested conjunction (or a chain of existentials) of the given names
string ProofExport2RocqPlain::Pattern(const vector<string> &names) const {
  if (names.size() == 1) return names[0];
  string s = names.back();
  for (size_t i = names.size() - 1; i-- > 0;)
    s = "[" + names[i] + " " + s + "]";
  return s;
}

// ---------------------------------------------------------------------------------------

// a formula is proved by name: a conjunction is split into its facts (their names are returned in conjNames)
void ProofExport2RocqPlain::Register(const DNFFormula &d, const string &name, vector<string> &conjNames,
                                    unsigned &counter) {
  conjNames.clear();
  if (d.GetSize() == 1 && d.GetElement(0).GetSize() > 1) {
    const ConjunctionFormula &c = d.GetElement(0);
    for (size_t i = 0; i < c.GetSize(); i++) {
      string n = name + "_" + to_string(i + 1);
      conjNames.push_back(n);
      if (!mKnown.count(FactStr(c.GetElement(i)))) mKnown[FactStr(c.GetElement(i))] = n;
    }
    (void)counter;
  } else if (!mKnown.count(DNFStr(d)))
    mKnown[DNFStr(d)] = name;
}

// ---------------------------------------------------------------------------------------

const CLFormula *ProofExport2RocqPlain::FindAxiom(const string &name) const {
  for (size_t i = 0; i < mpT->NumberOfOriginalAxioms(); i++)
    if (get<1>(mpT->OriginalAxiom(i)) == name && name.find("sat") == string::npos)
      return &get<0>(mpT->OriginalAxiom(i));
  return nullptr;
}

// ---------------------------------------------------------------------------------------

// the proof term "(axiom values premises)" of a step, or "" if a premise is not known
string ProofExport2RocqPlain::AxiomTerm(const MP_Step &mp, unsigned numUniv) const {
  const CLFormula *ax = FindAxiom(mp.axiomName);
  if (!ax || ax->GetNumOfUnivVars() != numUniv) return "";
  map<string, string> sub;
  for (auto &[v, val] : mp.instantiation) sub[v] = val;
  string t = "(" + mp.axiomName;
  for (size_t i = 0; i < ax->GetNumOfUnivVars(); i++) {
    auto it = sub.find(ax->GetUnivVar(i));
    if (it == sub.end()) return "";
    t += " " + TermStr(it->second);
  }
  for (size_t i = 0; i < ax->GetPremises().GetSize(); i++) {
    string h = Known(FactStr(ax->GetPremises().GetElement(i), &sub));
    if (h.empty()) return "";
    t += " " + h;
  }
  return t + ")";
}

// ---------------------------------------------------------------------------------------

string ProofExport2RocqPlain::NegElimTerm(const string &pos, const string &neg) const {
  string hp = Known(pos), hn = Known(neg);
  return hp.empty() || hn.empty() ? "" : "(" + hn + " " + hp + ")";
}

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::CollectExcludedMiddle(const CLProof &p) {
  for (int i = 0; i < p.NumOfMPs(); i++) {
    const string &a = p.GetMP(i).axiomName;
    if (a.find("eq_excluded_middle") != string::npos)
      mEM.insert("=");
    else if (a.find("ExcludedMiddle") != string::npos)
      mEM.insert(a.substr(0, a.find("ExcludedMiddle")));
  }
  const CLProofEnd *e = p.GetProofEnd();
  if (auto cs = dynamic_cast<const CaseSplit *>(e))
    for (size_t i = 0; i < cs->GetNumOfSubproofs(); i++) CollectExcludedMiddle(cs->GetSubproof(i));
  if (auto bni = dynamic_cast<const ByNegIntro *>(e)) CollectExcludedMiddle(bni->GetSubproof());
}

// ---------------------------------------------------------------------------------------

static string Letter(size_t i) { return string(1, (char)('A' + i)); }

static bool IsFunction(const Theory *T, const string &f) {
  for (auto &x : T->mSignatureF)
    if (x.first == f) return true;
  return false;
}

// an equality step of the geo engine (ADGlibGeoLarusProofConversion): eq_refl (A), eq_sym (A, B), eq_trans (A, B,
// X) or <symbol>EqSub<i> (A, B, .., X: the i-th argument A_i replaced by X); the lemma proving it in the file (the
// names eq_refl, eq_sym, eq_trans are Rocq's) and its statement with its proof
bool ProofExport2RocqPlain::EqLemma(const MP_Step &mp, string &lemma, string &statement) const {
  const string &a = mp.axiomName;
  const auto &in = mp.instantiation;
  auto vars = [&](size_t n) {
    if (in.size() != n) return false;
    for (size_t i = 0; i < n; i++)
      if (in[i].first != (i + 1 == n && n > 1 && a != "eq_sym" ? string("X") : Letter(i))) return false;
    return true;
  };
  if (a == "eq_refl" && vars(1)) {
    lemma = "EqRefl";
    statement = "Lemma EqRefl : forall A : MyT, A = A.\nProof. reflexivity. Qed.";
    return true;
  }
  if (a == "eq_sym" && vars(2)) {
    lemma = "EqSym";
    statement = "Lemma EqSym : forall A B : MyT, A = B -> B = A.\nProof. intros; congruence. Qed.";
    return true;
  }
  if (a == "eq_trans" && vars(3)) {
    lemma = "EqTrans";
    statement = "Lemma EqTrans : forall A B X : MyT, A = B -> B = X -> A = X.\nProof. intros; congruence. Qed.";
    return true;
  }
  size_t k = a.rfind("EqSub");
  if (k == string::npos || k == 0 || k + 5 == a.size() || !mpT) return false;
  string f = a.substr(0, k);
  for (size_t j = k + 5; j < a.size(); j++)
    if (!isdigit((unsigned char)a[j])) return false;
  size_t i = (size_t)atoi(a.c_str() + k + 5), n = in.size() - 1;
  if (in.size() < 2 || i >= n || !vars(n + 1)) return false;
  bool fun = IsFunction(mpT, f);
  string qv, a1, a2;
  vector<string> v1, v2;
  for (size_t j = 0; j < n; j++) {
    qv += " " + Letter(j);
    a1 += " " + Letter(j);
    a2 += " " + (j == i ? string("X") : Letter(j));
    v1.push_back(Letter(j));
    v2.push_back(j == i ? string("X") : Letter(j));
  }
  lemma = a;
  statement = "Lemma " + a + " : forall" + qv + " X : MyT, " + Letter(i) + " = X -> " +
              (fun ? "(" + f + a1 + ") = (" + f + a2 + ")" : "(" + PredStr(f, v1) + ") -> (" + PredStr(f, v2) + ")") +
              ".\nProof. intros; subst; " + (fun ? "reflexivity" : "first [ assumption | reflexivity ]") + ". Qed.";
  return true;
}

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::CollectEqLemmas(const CLProof &p) {
  for (int i = 0; i < p.NumOfMPs(); i++) {
    string lemma, statement;
    if (EqLemma(p.GetMP(i), lemma, statement)) mEqLemmas[lemma] = statement;
  }
  const CLProofEnd *e = p.GetProofEnd();
  if (auto cs = dynamic_cast<const CaseSplit *>(e))
    for (size_t i = 0; i < cs->GetNumOfSubproofs(); i++) CollectEqLemmas(cs->GetSubproof(i));
  if (auto bni = dynamic_cast<const ByNegIntro *>(e)) CollectEqLemmas(bni->GetSubproof());
}

// ---------------------------------------------------------------------------------------

// the proof term of an equality step: (lemma values premises), or "" (a premise is not known)
string ProofExport2RocqPlain::EqTerm(const MP_Step &mp) const {
  string lemma, statement;
  if (!EqLemma(mp, lemma, statement)) return "";
  vector<string> v;
  for (auto &x : mp.instantiation) v.push_back(TermStr(x.second));
  vector<string> prem;
  if (lemma == "EqSym") prem = {v[0] + " = " + v[1]};
  else if (lemma == "EqTrans") prem = {v[0] + " = " + v[1], v[1] + " = " + v[2]};
  else if (lemma != "EqRefl") {
    size_t k = lemma.rfind("EqSub"), i = (size_t)atoi(lemma.c_str() + k + 5), n = v.size() - 1;
    prem = {v[i] + " = " + v[n]};
    string f = lemma.substr(0, k);
    if (!IsFunction(mpT, f)) {
      prem.push_back(PredStr(f, vector<string>(v.begin(), v.begin() + n)));
    }
  }
  string t = "(" + lemma;
  for (auto &x : v) t += " " + x;
  for (auto &f : prem) {
    string h = Known(f);
    if (h.empty()) return "";
    t += " " + h;
  }
  return t + ")";
}

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::OutputPrologue(ofstream &outfile, Theory &T, const CLProof &p, proverParams &) {
  mpT = &T;
  mSymbolsTaken = T.mOccuringPredicateSymbols;
  for (auto &c : T.mConstants) mSymbolsTaken.insert(c);
  for (auto &c : T.mConstantsPermissible) mSymbolsTaken.insert(c);
  CollectExcludedMiddle(p);
  CollectEqLemmas(p);

  outfile << "(* " << p.GetTheoremName() << ": proof found by Larus, exported without libraries. Check: rocq compile <file>.v *)"
          << endl << endl;
  outfile << "Section Sec." << endl << endl;
  outfile << "Parameter MyT : Type." << endl;
  map<string, unsigned> arity;
  for (auto it = T.mSignatureP.begin(); it != T.mSignatureP.end(); ++it) {
    if (it - T.mSignatureP.begin() >= T.number_of_original_predicate_symbols) break;
    const string &name = it->first;
    if (name != sBOT && name != sTOP && name.find(PREFIX_NEGATED) != 0 && name.find("eqnative") != 0) {
      outfile << "Parameter " << name << " :";
      for (unsigned i = 0; i < it->second; i++) outfile << " MyT ->";
      outfile << " Prop." << endl;
      arity[name] = it->second;
    }
  }
  for (auto &[f, n] : T.mSignatureF) {
    outfile << "Parameter " << f << " :";
    for (unsigned i = 0; i < n; i++) outfile << " MyT ->";
    outfile << " MyT." << endl;
  }
  for (auto &c : T.mInitialConstants) outfile << "Hypothesis " << c << " : MyT." << endl;

  outfile << endl;
  for (size_t i = 0; i < T.NumberOfOriginalAxioms(); i++) {
    const string &name = get<1>(T.OriginalAxiom(i));
    if (name.find("sat") == string::npos) {
      outfile << "Hypothesis " << name << " : ";
      OutputCLFormula(outfile, get<0>(T.OriginalAxiom(i)), name);
    }
  }
  // excluded middle, only for the predicates the proof splits on
  for (auto &pr : mEM) {
    if (pr == "=") {
      outfile << "Hypothesis EM_eq : forall A B : MyT, A = B \\/ A <> B." << endl;
      continue;
    }
    unsigned n = arity.count(pr) ? arity[pr] : 0;
    string vars, app = pr;
    for (unsigned i = 0; i < n; i++) {
      vars += " X" + to_string(i + 1);
      app += " X" + to_string(i + 1);
    }
    outfile << "Hypothesis EM_" << pr << " : " << (n ? "forall" + vars + " : MyT, " : "") << app << " \\/ ~ " << app
            << "." << endl;
  }

  // the hint database for the steps not written as proof terms: the axioms Larus may inline
  outfile << endl << "Create HintDb Sym." << endl << "Hint Resolve not_eq_sym : Sym." << endl;
  for (size_t i = 0; i < T.NumberOfOriginalAxioms(); i++) {
    const CLFormula &ax = get<0>(T.OriginalAxiom(i));
    const string &name = get<1>(T.OriginalAxiom(i));
    if (name.find("sat") == string::npos && (ax.IsSimpleFormula() || ax.IsSimpleUFFormula()))
      outfile << "Hint Resolve " << name << " : Sym." << endl;
  }
  // the projections of axioms with conjunctive conclusions, for premises Larus inlined from them
  for (size_t i = 0; i < T.NumberOfOriginalAxioms(); i++) {
    const CLFormula &ax = get<0>(T.OriginalAxiom(i));
    const string &name = get<1>(T.OriginalAxiom(i));
    if (name.find("sat") != string::npos || ax.GetNumOfExistVars() != 0 || ax.GetGoal().GetSize() != 1 ||
        ax.GetGoal().GetElement(0).GetSize() < 2)
      continue;
    const ConjunctionFormula &c = ax.GetGoal().GetElement(0);
    string vars, hyps, app = name;
    for (size_t j = 0; j < ax.GetNumOfUnivVars(); j++) { vars += " " + ax.GetUnivVar(j); app += " " + ax.GetUnivVar(j); }
    string prem;
    for (size_t j = 0; j < ax.GetPremises().GetSize(); j++) {
      prem += FactStr(ax.GetPremises().GetElement(j)) + " -> ";
      hyps += " h" + to_string(j + 1);
      app += " h" + to_string(j + 1);
    }
    for (size_t k = 0; k < c.GetSize(); k++) {
      string term = "(" + app + ")";
      for (size_t m = 0; m < k; m++) term = "(proj2 " + term + ")";
      if (k + 1 < c.GetSize()) term = "(proj1 " + term + ")";
      string lname = name + "_p" + to_string(k + 1);
      outfile << "Lemma " << lname << " : " << (vars.empty() ? "" : "forall" + vars + " : MyT, ") << prem
              << FactStr(c.GetElement(k)) << "." << endl;
      outfile << "Proof. " << (vars.empty() && hyps.empty() ? "" : "intros" + vars + hyps + ". ") << "exact " << term
              << ". Qed." << endl;
      outfile << "Hint Resolve " << lname << " : Sym." << endl;
    }
  }
  outfile << LTAC_DEFS;
  outfile << "Lemma eq_neg_elim : forall A B : MyT, A = B -> A <> B -> False." << endl
          << "Proof. intros A B h n. exact (n h). Qed." << endl;
  // the equality steps of the geo engine, as lemmas
  for (auto &[name, st] : mEqLemmas) outfile << st << endl;

  for (auto &lem : T.mDerivedLemmas) {
    outfile << endl << "Lemma " << lem.name << " : ";
    if (!lem.mUniversalVars.empty()) {
      outfile << "forall";
      for (auto &v : lem.mUniversalVars) outfile << " " << v;
      outfile << ", ";
    }
    outfile << DNFStr(lem.lhs);
    if (lem.lhs.GetSize() != 0) outfile << " -> ";
    outfile << DNFStr(lem.rhs) << "." << endl;
    outfile << "Proof. intros; " << FALLBACK << ". Qed." << endl;
    outfile << "Hint Resolve " << lem.name << " : Sym." << endl;
  }

  // the theorem, as the original conjecture
  const CLFormula &th = p.GetTheorem();
  outfile << endl << "Theorem " << p.GetTheoremName() << " : ";
  OutputCLFormula(outfile, th, p.GetTheoremName());
  outfile << "Proof." << endl;
  Goal g;
  g.dnf = th.GetGoal();
  for (size_t i = 0; i < th.GetNumOfExistVars(); i++) g.evars.push_back(th.GetExistVar(i));
  map<string, string> inst = p.GetInstantiation();
  if (th.GetNumOfUnivVars() != 0) {
    outfile << "intros";
    for (size_t i = 0; i < th.GetNumOfUnivVars(); i++) {
      string c = inst.find(th.GetUnivVar(i))->second;
      g.sub[th.GetUnivVar(i)] = c;
      outfile << " " << c;
    }
    outfile << "." << endl;
  }
  mKnown.clear();
  mKnown["True"] = "I";
  if (th.GetPremises().GetSize() > 0) {
    outfile << "intros";
    for (size_t i = 0; i < th.GetPremises().GetSize(); i++) {
      string h = "h" + to_string(i);   // not a name already taken (e.g. a point h1 of an ADGlib conjecture)
      for (int k = 0; mSymbolsTaken.count(h); k++) h = "hp" + to_string(i) + (k ? "_" + to_string(k) : "");
      mSymbolsTaken.insert(h);
      outfile << " " << h;
      string f = FactStr(th.GetPremises().GetElement(i), &g.sub);
      if (!mKnown.count(f)) mKnown[f] = h;
    }
    outfile << "." << endl;
  }
  if (p.GetByRefutation()) outfile << "intro." << endl;
  mGoals = {g};
}

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::OutputEpilogue(ofstream &outfile) {
  outfile << "Qed." << endl << endl << "End Sec." << endl;
  outfile << endl << "(* " << mNumTerms << " of " << mNumSteps << " steps written as proof terms *)" << endl;
}

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::OutputProof(ofstream &outfile, const CLProof &p, unsigned level) {
  for (int i = 0; i < p.NumOfMPs(); i++) {
    const MP_Step mp = p.GetMP(i);
    const vector<pair<string, string>> &W = mp.new_witnesses;
    const string &a = mp.axiomName;
    unsigned numUniv = mp.instantiation.size() - W.size();
    string args;
    for (unsigned j = 0; j < numUniv; j++) args += " " + TermStr(mp.instantiation[j].second);

    // the proof term, if the cited facts are known; otherwise the tactic
    string term, tactic = FALLBACK;
    if (a.find("NegElim") != string::npos) {
      string pred = a.substr(PREFIX_NEGATED.size(), a.find("NegElim") - PREFIX_NEGATED.size());
      term = NegElimTerm(pred + args, "~ " + pred + args);
      tactic = "first [ contradiction | " + FALLBACK + " ]";
    } else if (a == "eq_neg_elim" && numUniv == 2) {
      string x = TermStr(mp.instantiation[0].second), y = TermStr(mp.instantiation[1].second);
      term = NegElimTerm(x + " = " + y, x + " <> " + y);
      tactic = "first [ contradiction | " + FALLBACK + " ]";
    } else if (a.find("eq_excluded_middle") != string::npos) {
      term = "(EM_eq" + args + ")";
      tactic = "first [ tauto | destruct (EM_eq" + args + "); tauto ]";
    } else if (a.find("ExcludedMiddle") != string::npos) {
      string pred = a.substr(0, a.find("ExcludedMiddle"));
      term = "(EM_" + pred + args + ")";
      tactic = "first [ tauto | destruct (EM_" + pred + args + "); tauto ]";
    } else if (a == "trivial") {
      vector<string> hs;
      if (mp.conclusion.GetSize() == 1) {
        for (size_t j = 0; j < mp.conclusion.GetElement(0).GetSize(); j++) {
          string h = Known(FactStr(mp.conclusion.GetElement(0).GetElement(j)));
          if (h.empty()) { hs.clear(); break; }
          hs.push_back(h);
        }
      }
      if (!hs.empty()) term = ConjTerm(hs);
    } else if (a.find("eqnative") != string::npos || a.find("EqSub") != string::npos ||
               a.find("eq_sym") != string::npos || a == "eq_refl" || a == "eq_trans") {
      // equality steps: a lemma of the file (those of the geo engine), otherwise congruence (built in)
      term = EqTerm(mp);
      // a premise not known as a fact may have been inlined by Larus (e.g. a fact by a symmetry lemma, an equality
      // by an axiom f(A,B) = f(B,A)): the lemma is applied, so that each premise is a goal of its own
      string lemma, statement;
      if (EqLemma(mp, lemma, statement))
        tactic = "first [ (eapply (" + lemma + args + "); " + PREMISE_TAC + ") | " + FALLBACK + " ]";
    } else {
      term = AxiomTerm(mp, numUniv);
      tactic = "(eapply (" + a + args + "); " + PREMISE_TAC + ")";
    }

    // the step
    string name = "s" + to_string(++mCounter);
    while (mSymbolsTaken.count(name)) name = "s" + to_string(++mCounter);
    mSymbolsTaken.insert(name);
    vector<string> wnames;
    for (auto &w : W) {
      ModifyWitnessName(w.second);
      wnames.push_back(mWitnesses[w.second]);
    }
    string type;
    if (!wnames.empty()) {
      type = "exists";
      for (auto &w : wnames) type += " " + w;
      type += ", ";
    }
    type += DNFStr(mp.conclusion);

    string how;
    mNumSteps++;
    if (!term.empty()) {
      mNumTerms++;
      how = Strict() ? "exact " + term : "first [ exact " + term + " | " + tactic + " ]";
    } else
      how = tactic;
    outfile << Ind(level) << "assert (" << name << " : " << type << ") by (" << how << ").";

    // the witnesses and the conjuncts get names
    vector<string> conj;
    unsigned dummy = 0;
    if (!wnames.empty()) {
      string body = name + "_b";
      vector<string> pat = wnames;
      if (mp.conclusion.GetSize() == 1 && mp.conclusion.GetElement(0).GetSize() > 1) {
        Register(mp.conclusion, name, conj, dummy);
        pat.push_back(Pattern(conj));
      } else {
        Register(mp.conclusion, body, conj, dummy);
        pat.push_back(body);
      }
      outfile << " destruct " << name << " as " << Pattern(pat) << ".";
    } else {
      Register(mp.conclusion, name, conj, dummy);
      if (!conj.empty()) outfile << " destruct " << name << " as " << Pattern(conj) << ".";
    }
    outfile << endl;
  }
  OutputProofEndGeneric(outfile, p.GetProofEnd(), level);
}

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::OutputProofEnd(ofstream &outfile, const CaseSplit *cs, unsigned level) {
  string disj;
  for (size_t i = 0; i < cs->GetNumOfCases(); i++) disj += (i ? " \\/ " : "") + DNFStr(cs->GetCases()[i]);
  string h = Known(disj);
  if (h.empty()) {   // the disjunction is not a step of the proof
    h = "c" + to_string(++mCounter);
    outfile << Ind(level) << "assert (" << h << " : " << disj << ") by (" << FALLBACK << ")." << endl;
  }
  // the pattern [c1 | [c2 | c3]], a case with several facts split into them
  vector<vector<string>> names(cs->GetNumOfCases());
  string pat;
  for (size_t i = cs->GetNumOfCases(); i-- > 0;) {
    const DNFFormula &c = cs->GetCases()[i];
    string base = h + "_" + to_string(i + 1);
    string pi;
    if (c.GetSize() == 1 && c.GetElement(0).GetSize() > 1) {
      for (size_t j = 0; j < c.GetElement(0).GetSize(); j++) names[i].push_back(base + "_" + to_string(j + 1));
      pi = Pattern(names[i]);
    } else {
      names[i].push_back(base);
      pi = base;
    }
    pat = pat.empty() ? pi : "[" + pi + " | " + pat + "]";
  }
  if (cs->GetNumOfCases() == 1) pat = "[" + pat + "]";
  outfile << Ind(level) << "destruct " << h << " as " << pat << "." << endl;
  for (size_t i = 0; i < cs->GetNumOfCases(); i++) {
    map<string, string> saved = mKnown;
    // destruct removed h from the context: a fact known by it must be proved again (by a step of its own)
    for (auto it = mKnown.begin(); it != mKnown.end();)
      it = it->second == h ? mKnown.erase(it) : std::next(it);
    const DNFFormula &c = cs->GetCases()[i];
    if (c.GetSize() == 1 && c.GetElement(0).GetSize() > 1) {
      for (size_t j = 0; j < c.GetElement(0).GetSize(); j++) mKnown[FactStr(c.GetElement(0).GetElement(j))] = names[i][j];
    } else
      mKnown[DNFStr(c)] = names[i][0];
    outfile << Ind(level) << "- {" << endl;
    OutputProof(outfile, cs->GetSubproof(i), level + 1);
    outfile << Ind(level) << "  }" << endl;
    mKnown = saved;
  }
}

// ---------------------------------------------------------------------------------------

// the tokens of a formula as written: symbols, "(" and ")"
static vector<string> Tokens(const string &s) {
  vector<string> t;
  string cur;
  for (char c : s) {
    if (c == ' ' || c == '(' || c == ')') {
      if (!cur.empty()) t.push_back(cur);
      cur.clear();
      if (c != ' ') t.push_back(string(1, c));
    } else
      cur += c;
  }
  if (!cur.empty()) t.push_back(cur);
  return t;
}

// ---------------------------------------------------------------------------------------

// matches a pattern (variables "?k") against a formula; the values of the variables are terms (a symbol or a
// bracketed term)
static bool MatchTokens(const vector<string> &p, size_t i, const vector<string> &v, size_t j,
                        map<string, vector<string>> &b) {
  if (i == p.size()) return j == v.size();
  if (j >= v.size()) return false;
  if (p[i][0] == '?') {
    auto it = b.find(p[i]);
    if (it != b.end()) {
      const vector<string> &val = it->second;
      if (j + val.size() > v.size() || !equal(val.begin(), val.end(), v.begin() + j)) return false;
      return MatchTokens(p, i + 1, v, j + val.size(), b);
    }
    size_t e = j + 1;
    if (v[j] == "(") {
      int depth = 0;
      for (e = j; e < v.size(); e++) {
        if (v[e] == "(") depth++;
        if (v[e] == ")" && --depth == 0) break;
      }
      if (e == v.size()) return false;
      e++;
    } else if (v[j] == ")")
      return false;
    b[p[i]] = vector<string>(v.begin() + j, v.begin() + e);
    if (MatchTokens(p, i + 1, v, e, b)) return true;
    b.erase(p[i]);
    return false;
  }
  return p[i] == v[j] && MatchTokens(p, i + 1, v, j + 1, b);
}

// ---------------------------------------------------------------------------------------

// the facts of a disjunct of the goal are found among the known facts (backtracking over the choices)
bool ProofExport2RocqPlain::FindFacts(const vector<vector<string>> &pats, size_t k, map<string, vector<string>> &b,
                                     vector<string> &hyps, unsigned &budget) const {
  if (k == pats.size()) return true;
  for (auto &[fact, name] : mKnown) {
    if (budget == 0) return false;
    budget--;
    map<string, vector<string>> b2 = b;
    if (MatchTokens(pats[k], 0, Tokens(fact), 0, b2)) {
      hyps.push_back(name);
      if (FindFacts(pats, k + 1, b2, hyps, budget)) {
        b = b2;
        return true;
      }
      hyps.pop_back();
    }
  }
  return false;
}

// ---------------------------------------------------------------------------------------

// closes the current goal from known facts: a proof term if its facts are found, otherwise Rocq searches
void ProofExport2RocqPlain::CloseGoal(ofstream &outfile, unsigned level) {
  const Goal &g = mGoals.back();
  size_t n = g.dnf.GetSize();
  mNumSteps++;
  map<string, string> sub = g.sub;
  for (size_t k = 0; k < g.evars.size(); k++) sub[g.evars[k]] = "?" + to_string(k);
  for (size_t d = 0; d < n; d++) {
    const ConjunctionFormula &gd = g.dnf.GetElement(d);
    vector<vector<string>> pats;
    for (size_t j = 0; j < gd.GetSize(); j++) pats.push_back(Tokens(FactStr(gd.GetElement(j), &sub)));
    map<string, vector<string>> b;
    vector<string> hyps;
    unsigned budget = 200000;
    if (!FindFacts(pats, 0, b, hyps, budget)) continue;
    string s;
    if (!g.evars.empty()) {
      s = "exists ";
      for (size_t k = 0; k < g.evars.size(); k++) {
        auto it = b.find("?" + to_string(k));
        string val;
        if (it == b.end())
          val = g.sub.empty() ? (mpT->mInitialConstants.empty() ? "_" : mpT->mInitialConstants[0]) : g.sub.begin()->second;
        else
          for (auto &t : it->second) val += (val.empty() || t == ")" || val.back() == '(' ? "" : " ") + t;
        s += (k ? ", " : "") + val;
      }
      s += "; ";
    }
    for (size_t k = 0; k < d; k++) s += "right; ";
    if (d + 1 < n) s += "left; ";
    outfile << Ind(level) << s << "exact " << ConjTerm(hyps) << "." << endl;
    mNumTerms++;
    return;
  }
  string paths;
  for (size_t d = 0; d < n; d++) {
    string s;
    for (size_t k = 0; k < d; k++) s += "right; ";
    if (d + 1 < n) s += "left; ";
    paths += (d ? " | " : "") + s + "repeat split; " + PREMISE_TAC;
  }
  outfile << Ind(level) << (g.evars.empty() ? "" : "repeat eexists; ") << "solve [ " << paths << " ]." << endl;
}

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::OutputProofEnd(ofstream &outfile, const ByAssumption *, unsigned level) {
  CloseGoal(outfile, level);
}

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::OutputProofEnd(ofstream &outfile, const EFQ *, unsigned level) {
  string h = Known("False");
  mNumSteps++;
  if (!h.empty()) {
    mNumTerms++;
    outfile << Ind(level) << "exact (False_ind _ " << h << ")." << endl;
  } else
    outfile << Ind(level) << "first [ contradiction | (exfalso; " << FALLBACK << ") ]." << endl;
}

// ---------------------------------------------------------------------------------------

void ProofExport2RocqPlain::OutputProofEnd(ofstream &outfile, const ByNegIntro *bni, unsigned level) {
  string a = FactStr(bni->GetAssumption());
  string n = "n" + to_string(++mCounter), h = n + "_a";
  outfile << Ind(level) << "assert (" << n << " : ~ " << a << ")." << endl;
  outfile << Ind(level + 1) << "{" << endl;
  outfile << Ind(level + 1) << "intro " << h << "." << endl;
  map<string, string> saved = mKnown;
  mKnown[a] = h;
  Goal f;
  DNFFormula bot;
  ConjunctionFormula cb;
  Fact fb;
  fb.SetName(sBOT);
  cb.Add(fb);
  bot.Add(cb);
  f.dnf = bot;
  mGoals.push_back(f);
  OutputProof(outfile, bni->GetSubproof(), level + 1);
  mGoals.pop_back();
  mKnown = saved;
  outfile << Ind(level + 1) << "}" << endl;
  mKnown["~ " + a] = n;
  CloseGoal(outfile, level);   // the goal, from the negation
}

// ---------------------------------------------------------------------------------------
