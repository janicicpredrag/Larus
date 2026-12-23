#include <iostream>
#include <fstream>
#include <string>
#include <iomanip>
#include "common.h"
#include "CLTheory/Formula.h"
#include "CLTheory/Theory.h"
#include "hammering.h"
#include <regex>
#include <set>
#include <sstream>
#include "CLProof/CLProof.h"
#include "ProvingEngine/GEO_Engine/ADGlibGeoLarusProofConversion.h"
#include "ProvingEngine/GEO_Engine/ADGlibProver.h"
#include "ProvingEngine/GEO_Engine/ADGlibProof.h"

extern ReturnValue ReadTPTPConjecture(const string inputFile,
                                      proverParams &params, Theory &T,
                                      CLFormula &theorem, string &theoremName,
                                      vector<tHint> &hints);

// ---------------------------------------------------------------------------------------------------------------------------

VampireReturnValue FilterOutNeededAxioms(vector<pair<CLFormula, string>> &axioms,
                      const CLFormula &theorem, const string &hammer_invoke,
                      unsigned time_limit) {
  cout << "--- Hammer filtering: filtering out input axioms (input: "
       << axioms.size() << ")" << endl;
  // export to TPTP
  string for_FOL_prover = "tptpfile.txt";// tmpnam(NULL); //
  ofstream TPTPfile;
  TPTPfile.open(for_FOL_prover);
  for (vector<pair<CLFormula, string>>::iterator it = axioms.begin();
       it != axioms.end(); it++)
    TPTPfile << "fof(" << it->second << ", axiom, " << it->first << ")."
             << endl;
  TPTPfile << "fof("
           << "conjecture"
           << ", conjecture, " << theorem << ")." << endl;
  TPTPfile.close();

  vector<string> neededAxioms;
  string vampire_solution = "hammeroutput.txt"; // tmpnam(NULL); //
  string hammer_invoke_ = replacestring(hammer_invoke, "#", for_FOL_prover);

  if (hammer_invoke.find("vampire") != string::npos)
    hammer_invoke_ += " --time_limit " + itos(time_limit);
  else if (hammer_invoke.find("eprover") != string::npos)
    hammer_invoke_ += " --cpu-limit=" + itos(time_limit);

  const string sCall = "timeout " + itos(time_limit) + " " + hammer_invoke_ +
                       " > " + vampire_solution;

  int rv = system(sCall.c_str());
  if (rv == 0 || rv == 512) {
    bool bProver9 = (hammer_invoke_.find("prover9") != std::string::npos);

    // Check validity first
    ifstream input_file(vampire_solution);
    if (input_file.good()) {
      string ss;
      while (getline(input_file, ss)) {
        if (ss.find("Satisfiable") != std::string::npos ||      // for vampire
            ss.find("No proof found!") != std::string::npos ||  // for eprover
            ss.find("SEARCH FAILED") != std::string::npos) {    // for prover9
          cout << "       Not valid! " << endl;
          input_file.close();
          return eVampireSat;
        }
      }
    } else {
      cout << "Error reading input file :" << vampire_solution << endl;
      return eVampireErrorReadingAxioms;
    }

    for (vector<pair<CLFormula, string>>::iterator it = axioms.begin();
         it != axioms.end(); it++) {
      ifstream input_file;
      input_file.open(vampire_solution);
        if (input_file.good()) {
          string ss;
        bool bProofStarted = !bProver9;
        while (getline(input_file, ss)) {
          if (bProver9 && (ss.find("=============== PROOF") != std::string::npos)) // for prover9
              bProofStarted = true;

          if (ss != "" && ss.at(0) != '%' && bProofStarted &&
              (ss.find("," + it->second + ")") != std::string::npos ||    // file('f',name)
               ss.find("'" + it->second + "')") != std::string::npos))   // file('f','name') (Vampire 5.1)
            neededAxioms.push_back(it->second);
        }
      } else {
        cout << "Error reading input file :" << vampire_solution << endl;
        return eVampireErrorReadingAxioms;
      }
      input_file.close();
    }
    for (vector<pair<CLFormula, string>>::iterator it = axioms.begin();
         it != axioms.end();) {
      bool axiomNeeded = false;
      for (size_t i = 0; i < neededAxioms.size(); i++) {
        if (it->second == neededAxioms[i]) {
          // if (!axiomNeeded)
          //    cout << "    Needed axiom: " << neededAxioms[i] << endl;
          axiomNeeded = true;
        }
      }
      if (!axiomNeeded)
        it = axioms.erase(it);
      else
        it++;
    }
    cout << "       Hammer filtering (success): output size: " << axioms.size()
         << endl;
    return eVampireUnsat;
  }
  cout << "       Hammer filtering (failure): output size: " << axioms.size()
       << endl;
  return eVampireUnknown;
}

// ---------------------------------------------------------------------------------------------------------------------------

// invoke full hammering (no proving)
// ---------------------------------------------------------------------------------------------------------------------------
// -u on ADGlib input: the premise cut by larus/geo (no external prover).
// The cuttable premises are the non-degeneracy facts (not_*) and the order and orientation facts; the main premises are
// always kept, and so are the presupposed not_equal(X,Y): X,Y a line of a kept premise or of the goal (both lines of
// fullAngle, parallel and perpendicular, the line AB of foot(F,P,A,B)). First the cuttable premises that the proof does
// not use are dropped; then each remaining cuttable premise is dropped in turn if larus/geo still proves the conjecture
// (each attempt with the time limit max(10 s, 5 x the first proving time), at most -l). The output file
// (<input>_filtered) has the lemmas the last proof uses and the conjecture with the kept premises.

static const set<string> GEO_ORDER_PREDICATES = {
    "between", "between_4", "between4", "betweenNonStrict", "between_strict", "between_strict4", "sameOrientation",
    "sameSide", "oppositeSides", "sameBetweenness", "same_point_side", "obtuse", "sameAngleType", "triangleNdg"};

static string GeoFactText(const Fact &f) {
  ostringstream o;
  o << f;
  return o.str();
}

static bool GeoCuttable(const Fact &f) {
  const string n = f.GetName();
  return n.compare(0, 4, "not_") == 0 || GEO_ORDER_PREDICATES.count(n);
}

// the lines (pairs of different variables, both orders) that a formula text uses
static void GeoLines(const string &text, set<pair<string, string>> &lines) {
  static const regex atom(R"((?:^|[^\w])(fullAngle|parallel|perpendicular|foot)\(\s*([\w\s,]+?)\s*\))");
  for (sregex_iterator it(text.begin(), text.end(), atom), e; it != e; ++it) {
    vector<string> a;
    string args = (*it)[2], x;
    istringstream in(args);
    while (getline(in, x, ',')) {
      x.erase(0, x.find_first_not_of(" \t"));
      x.erase(x.find_last_not_of(" \t") + 1);
      a.push_back(x);
    }
    vector<pair<int, int>> ls;
    if ((*it)[1] == "foot") ls = {{2, 3}};
    else ls = {{0, 1}, {2, 3}};
    for (auto [i, j] : ls)
      if (j < (int)a.size() && a[i] != a[j]) lines.insert({a[i], a[j]}), lines.insert({a[j], a[i]});
  }
}

struct GeoAttempt {
  bool proved = false;
  double seconds = 0;
  set<string> used;       // the lemmas and premises (h_NN) the proof uses
  bool premisesByIndex = false;   // h_NN is the NN-th premise (one literal per premise)
};

static GeoAttempt GeoProveWith(Theory &T, const CLFormula &theorem, const vector<size_t> &kept,
                               const string &name, double timeLimit) {
  ConjunctionFormula premises;
  for (size_t i : kept) premises.Add(theorem.GetPremises().GetElement(i));
  CLFormula thm = theorem;
  thm.SetBody(premises, theorem.GetGoal());
  CLProof proof;
  proof.SetTheorem(thm, name, map<string, string>());
  adglib::GeoOptions o;
  o.timeLimit = timeLimit;
  o.proof = true;
  GeoAttempt r;
  bool eq = USING_ORIGINAL_SIGNATURE_EQ, neg = USING_ORIGINAL_SIGNATURE_NEG;
  USING_ORIGINAL_SIGNATURE_EQ = USING_ORIGINAL_SIGNATURE_NEG = false;   // as larus/geo is called otherwise
  try {
    adglib::GeoResult g = adglib::ADGlibProver(o).prove(GeoInputs(&T, proof), GEO_CONJECTURE);
    r.proved = g.status == "Theorem";
    r.seconds = g.seconds;
    if (r.proved && g.proof) {
      r.used = g.proof->usedLemmaNames();
      size_t h = 0;
      for (auto &it : g.proof->lemmas)
        if (it.isPremise && adglib::Proof::isPremiseName(it.name)) h++;
      r.premisesByIndex = h == kept.size();
    }
  } catch (const exception &e) {
    cout << "       larus/geo: " << e.what() << endl;
  }
  USING_ORIGINAL_SIGNATURE_EQ = eq;
  USING_ORIGINAL_SIGNATURE_NEG = neg;
  return r;
}

static string GeoPremiseName(size_t k) {
  char b[16];
  snprintf(b, sizeof b, "h_%02d", (int)k);
  return b;
}

static void GeoFullHammering(const string &inputFileName, proverParams &params, Theory &T, CLFormula &theorem,
                             const string &theoremName) {
  Timer timer;
  timer.start();
  const ConjunctionFormula &P = theorem.GetPremises();
  size_t n = P.GetSize();
  // the presupposed not_equal: lines of the main premises and of the goal
  set<pair<string, string>> lines;
  for (size_t i = 0; i < n; i++)
    if (!GeoCuttable(P.GetElement(i))) GeoLines(GeoFactText(P.GetElement(i)), lines);
  {
    ostringstream g;
    g << theorem.GetGoal();
    GeoLines(g.str(), lines);
  }
  vector<bool> cuttable(n);
  for (size_t i = 0; i < n; i++) {
    const Fact &f = P.GetElement(i);
    cuttable[i] = GeoCuttable(f);
    if (cuttable[i] && f.GetName() == "not_equal" && f.GetArity() == 2 &&
        lines.count({f.GetArg(0).ToTPTPString(), f.GetArg(1).ToTPTPString()}))
      cuttable[i] = false;
  }
  size_t nCuttable = count(cuttable.begin(), cuttable.end(), true);
  cout << "--- Premise cut by larus/geo: " << n << " premises, " << n - nCuttable
       << " kept (main premises and presupposed not_equal), " << nCuttable << " cuttable" << endl;

  vector<size_t> kept;
  for (size_t i = 0; i < n; i++) kept.push_back(i);
  GeoAttempt last = GeoProveWith(T, theorem, kept, theoremName, params.time_limit);
  if (!last.proved) {
    cout << "       not proved by larus/geo within " << params.time_limit << " s: no cut" << endl;
    cout << "Elapsed time: " << fixed << setprecision(2) << timer.elapsed() << "s" << endl << endl;
    return;
  }
  double limit = min((double)params.time_limit, max(10.0, 5 * last.seconds));
  cout << "       proved in " << fixed << setprecision(2) << last.seconds << " s; limit of each attempt: " << limit
       << " s" << endl;

  // drops the cuttable premises that the proof does not use (and proves the rest again); false: nothing dropped
  auto dropUnused = [&]() {
    if (!last.premisesByIndex) return false;
    vector<size_t> next;
    for (size_t k = 0; k < kept.size(); k++)
      if (!cuttable[kept[k]] || last.used.count(GeoPremiseName(k))) next.push_back(kept[k]);
    if (next.size() == kept.size()) return false;
    GeoAttempt a = GeoProveWith(T, theorem, next, theoremName, limit);
    if (!a.proved) return false;
    cout << "       unused by the proof, dropped: " << kept.size() - next.size() << endl;
    kept = next;
    last = a;
    return true;
  };
  dropUnused();
  // each remaining cuttable premise in turn
  for (size_t i = 0; i < n; i++) {
    if (!cuttable[i] || find(kept.begin(), kept.end(), i) == kept.end()) continue;
    vector<size_t> next;
    for (size_t k : kept)
      if (k != i) next.push_back(k);
    GeoAttempt a = GeoProveWith(T, theorem, next, theoremName, limit);
    if (!a.proved) continue;
    cout << "       dropped: " << GeoFactText(P.GetElement(i)) << endl;
    kept = next;
    last = a;
    dropUnused();
  }

  // the output: the lemmas the last proof uses and the conjecture with the kept premises (its unused variables removed)
  ConjunctionFormula premises;
  for (size_t i : kept) premises.Add(P.GetElement(i));
  CLFormula cut = theorem;
  cut.SetBody(premises, theorem.GetGoal());
  ostringstream body;
  for (size_t i : kept) body << GeoFactText(P.GetElement(i)) << " ";
  body << theorem.GetGoal();
  vector<string> vars;
  static const regex word(R"(\w+)");
  set<string> words;
  string b = body.str();
  for (sregex_iterator it(b.begin(), b.end(), word), e; it != e; ++it) words.insert(it->str());
  for (size_t v = 0; v < theorem.GetNumOfUnivVars(); v++)
    if (words.count(theorem.GetUnivVar(v))) vars.push_back(theorem.GetUnivVar(v));
  cut.SetUnivVars(vars);
  ofstream out(inputFileName + "_filtered");
  out << "% " << inputFileName << ": premise cut by larus/geo (larus -u): " << n << " -> " << kept.size()
      << " premises; the lemmas its proof uses" << endl;
  size_t nLemmas = 0;
  for (auto &ax : T.mCLaxioms)
    if (last.used.count(ax.second)) {
      out << "fof(" << ax.second << ", axiom, " << ax.first << ")." << endl;
      nLemmas++;
    }
  out << "fof(" << theoremName << ", conjecture, " << cut << ")." << endl;
  out.close();
  cout << "--- Premises kept: " << kept.size() << " of " << n << "; lemmas used: " << nLemmas << endl;
  cout << "       fof(" << theoremName << ", conjecture, " << cut << ")." << endl;
  cout << "--- Written: " << inputFileName << "_filtered" << endl;
  cout << "Elapsed time: " << fixed << setprecision(2) << timer.elapsed() << "s" << endl << endl;
}

// ---------------------------------------------------------------------------------------------------------------------------

void FullHammering(const string inputFileName,
                   proverParams &params, Theory &T,
                   CLFormula &theorem, string &theoremName,
                   vector<tHint> &hints) {
    Timer timer;
    timer.start();

    cout << "--- Reading file: " << inputFileName << endl;
    if (ReadTPTPConjecture(inputFileName, params, T, theorem, theoremName, hints) == eOK) {
        cout << "--- Axioms: " << endl;
        for (vector<pair<CLFormula, string>>::iterator it = T.mCLaxioms.begin();  it != T.mCLaxioms.end(); it++)
            cout << "       fof(" << it->second << ", axiom, " << it->first << ")."  << endl;
        cout << "--- Theorem name: " << theoremName << endl;
        cout << "--- Theorem to be proved: " << endl;
        cout << "       fof(" << theoremName << ", " << " conjecture, " << theorem << ")." << endl;
    } else {
        cout << "Bad or missing input file." << endl << endl;
        return;
    }
    if (params.mbADGlib) {   // ADGlib input: the premise cut by larus/geo
        GeoFullHammering(inputFileName, params, T, theorem, theoremName);
        return;
    }

    // Filter out not only needed axioms, but also needed premises
    // Store all individual premises as separate axioms
    vector<pair<CLFormula, string>> Axioms = T.mCLaxioms;
    ConjunctionFormula premises = theorem.GetPremises();
    ConjunctionFormula empty;
    for (size_t i = 0; i < premises.GetSize(); i++) {
        CLFormula cl;
        ConjunctionFormula conj;
        DNFFormula dnf;
        Fact f = premises.GetElement(i);
        conj.Add(f);
        dnf.Add(conj);
        cl.SetBody(empty, dnf);
        cl.RenameVars("npaVar");
        Axioms.push_back(make_pair(cl, "premise_ax" + itos(i)));
    }

    CLFormula thm_current_ground = theorem;
    thm_current_ground.ClearUnivVars();
    thm_current_ground.SetBody(empty, theorem.GetGoal());
    thm_current_ground.RenameVars("npaVar");

    unsigned inputSize, outputSize, i=1;
    VampireReturnValue r;
    do {
        cout << "--------------------------------------------- " << endl;
        cout << "Iteration " << i++ << endl;
        inputSize = Axioms.size();
        r = FilterOutNeededAxioms(Axioms, thm_current_ground, params.msHammerInvoke, params.vampire_time_limit);
        outputSize = Axioms.size();
        if (r == eVampireUnsat) {
            ofstream outputFile;
            outputFile.open(inputFileName+"_filtered");
            ConjunctionFormula premises;
            ConjunctionFormula conj;

            for (vector<pair<CLFormula, string>>::iterator it = Axioms.begin();  it != Axioms.end(); it++) {
                if (it->second.substr(0, strlen("premise_ax")) == "premise_ax") {
                    int index;
                    stoi(it->second.substr(strlen("premise_ax")),index);
                    premises.Add(theorem.GetPremises().GetElement(index));
                } else {
                    cout << "       fof(" << it->second << ", axiom, " << it->first << ")."  << endl;
                    outputFile << "fof(" << it->second << ", axiom, " << it->first << ")."  << endl;
                }
            }
            CLFormula thm_filtered = theorem;
            thm_filtered.SetBody(premises, theorem.GetGoal());

            cout << "Theorem to be proved: " << endl;
            cout << "       fof(" << theoremName  << ", conjecture, " << thm_filtered << ")." << endl;
            outputFile << "fof(" << theoremName  << ", conjecture, " << thm_filtered << ")." << endl;
            outputFile.close();
        }
    } while (r == eVampireUnsat && inputSize != outputSize);

    if (r != eVampireUnsat) {
        switch (r) {
        case eVampireSat:                cout << "       Conjecture not valid! "; break;
        case eVampireErrorReadingAxioms: cout << "       Error reading axioms! "; break;
        default:                         cout << "       Unknown status! ";
        }
    }
    cout << "--------------------------------------------- " << endl;
    cout << "Elapsed time: " << fixed << setprecision(2) << timer.elapsed() << "s" << endl << endl;
}

// ---------------------------------------------------------------------------------------------------------------------------

VampireReturnValue SatStatus(const vector<pair<CLFormula, string>>& axioms,
                             const vector<Fact>& premises, const string &hammer_invoke,
                             unsigned time_limit) {
  string for_FOL_prover = "tptpfile_abduct.txt"; // tmpnam(NULL); //
  ofstream TPTPfile;
  TPTPfile.open(for_FOL_prover);
  for (vector<pair<CLFormula, string>>::const_iterator it = axioms.begin(); it != axioms.end(); it++)
    TPTPfile << "fof(" << it->second << ", axiom, " << it->first << ")." << endl;
  for (vector<Fact>::const_iterator it = premises.begin(); it != premises.end(); it++)
    TPTPfile << "fof(premise, axiom, " << *it << ")." << endl;
  TPTPfile.close();

  string hammer_invoke_ = replacestring(hammer_invoke, "#", for_FOL_prover);
  string vampire_solution = "vampire_abduct.txt";// tmpnam(NULL); //
  const string sCall = "timeout " + itos(time_limit) + " " + hammer_invoke_ +
                       " " + " > " + vampire_solution;
  int rv = system(sCall.c_str());
  if (!rv) {
    ifstream input_file(vampire_solution);
    if (input_file.good()) {
      string ss;
      while (getline(input_file, ss)) {
        if (ss.find("Satisfiable") != std::string::npos) {
          input_file.close();
          return eVampireSat;
        }
      }
      input_file.clear();
      input_file.seekg(0);
      while (getline(input_file, ss)) {
        if (ss.find("Refutation") != std::string::npos) {
          input_file.close();
          return eVampireUnsat;
        }
      }
      input_file.close();
      return eVampireUnknown;
    }
  }
  return eVampireUnknown;
}

// ---------------------------------------------------------------------------------------------------------------------------

bool FilterOurNeededAxiomsByReachability(
    vector<pair<CLFormula, string>> &axioms, const CLFormula &theorem) {
  set<string> mReachablePredicateSymbols;
    cout << "--- Reachability filtering: filtering out input axioms (input: "
       << axioms.size() << ")" << endl;

  for (size_t i = 0; i < theorem.GetPremises().GetSize(); i++) {
      string pName = theorem.GetPremises().GetElement(i).GetName();
      if (pName.rfind(PREFIX_NEGATED, 0) == 0)
          pName.erase(0, PREFIX_NEGATED.length());
      mReachablePredicateSymbols.insert(pName);
  }

  size_t RCount;
  do {
    RCount = mReachablePredicateSymbols.size();
    for (const auto& ax: axioms) {
      size_t size = ax.first.GetPremises().GetSize();
      bool bAllSymbolsReachable = true;
      for (size_t i = 0; i < size; i++) {
          string pName = ax.first.GetPremises().GetElement(i).GetName();
          if (pName.rfind(PREFIX_NEGATED, 0) == 0)
              pName.erase(0, PREFIX_NEGATED.length());
          if (pName != sTOP &&
             mReachablePredicateSymbols.find(pName) == mReachablePredicateSymbols.end()) {
            bAllSymbolsReachable = false;
              break;
          }
      }
      if (bAllSymbolsReachable) {
          for (size_t j = 0; j < ax.first.GetGoal().GetSize(); j++) {
            for (size_t k = 0; k < ax.first.GetGoal().GetElement(j).GetSize(); k++) {
               string pName = ax.first.GetGoal().GetElement(j).GetElement(k).GetName();
               if (pName.rfind(PREFIX_NEGATED, 0) == 0)
                    pName.erase(0, PREFIX_NEGATED.length());
               mReachablePredicateSymbols.insert(pName);
            }
         }
      }
    }
  } while (mReachablePredicateSymbols.size() != RCount);

  for (auto it = axioms.begin(); it != axioms.end();) {
    size_t size = it->first.GetPremises().GetSize();
    bool bAllSymbolsReachable = true;
    for (size_t i = 0; i < size; i++) {
      string pName = it->first.GetPremises().GetElement(i).GetName();
      if (pName.rfind(PREFIX_NEGATED, 0) == 0)
          pName.erase(0, PREFIX_NEGATED.length());
      if (pName != sTOP &&
          mReachablePredicateSymbols.find(pName) == mReachablePredicateSymbols.end()) {
        bAllSymbolsReachable = false;
        break;
      }
    }
    if (!bAllSymbolsReachable)
      it = axioms.erase(it);
    else
      it++;
  }
  return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
