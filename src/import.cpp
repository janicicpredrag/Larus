#include <cctype>
#include "CLTheory/Formula.h"
#include "CLTheory/Theory.h"
#include "ProofExport/ProofExport2Rocq.h"
#include "ProofExport/ProofExport2RocqPlain.h"
#include "ProofExport/ProofExport2Mizar.h"
#include "ProofExport/ProofExport2GCLC.h"
#include "ProofExport/ProofExport2GCLC_predicates.h"
#include "ProofExport/ProofExport2Isabelle.h"
#include "ProofExport/ProofExport2LaTeX.h"
#include "ProofExport/ProofExport2Text.h"
#include "ProofExport/ProofExport2HTML.h"
#include "ProvingEngine/STL_Engine/STL_ProvingEngine.h"
#include "ProvingEngine/URSA_Engine/URSA_ProvingEngine.h"
#include "ProvingEngine/SMT_Engine/SMT_ProvingEngine.h"
#include "ProvingEngine/GEO_Engine/Geo_ProvingEngine.h"
#include "ProvingEngine/GEO_Engine/GeoProofPresentation.h"
#include "ProvingEngine/GEO_Engine/ADGlibGeoLarusProofConversion.h"
#include "ProvingEngine/GEO_Engine/ADGlibSignature.h"
#include "common.h"
#include <filesystem>
#include <set>
#include <sstream>
#include "hammering.h"
#include "import.h"
#include "GeometricReasoningToolkit/Declarative2Procedural.h"

ReturnValue ProveTheorem(proverParams &params, Theory &T, ProvingEngine &engine,
                         CLFormula &theorem, const string &theoremName,
                         const string &theoremFileName,
                         const vector<tHint> &hints);

// ---------------------------------------------------------------------------------------------------------------------------

// filters the axioms by the external prover (-h) and prints them
static VampireReturnValue HammerFilter(Theory &T, CLFormula &theorem, proverParams &params, const string &stage) {
  VampireReturnValue r = FilterOutNeededAxioms(T.mCLaxioms, theorem, params.msHammerInvoke,
                                               params.vampire_time_limit);
  cout << "       " << stage << ": output size: " << T.mCLaxioms.size() << endl;
  T.printAxioms();
  return r;
}

// ---------------------------------------------------------------------------------------

// CL -> CL2 normalization of the axioms and of the conjecture
static void NormalizeToCL2(Theory &T, CLFormula &theorem, string &theoremName) {
  cout << "--- Normalization to CL2 : input size: " << T.mCLaxioms.size() << endl;
  T.normalizeToCL2();
  vector<pair<CLFormula, string>> output;
  theorem.NormalizeGoal(theoremName, to_string(0), output, T.mDefinitions);

  if (output.size() > 0) {
    theorem = output[output.size() - 1].first;
    cout << "          New conjecture: " << theorem << endl;
  }
  if (output.size() > 1) {
    cout << "          Additional axioms: " << endl;
    for (size_t j = 0; j < output.size() - 1; j++) {
      T.AddAxiom(output[j].first, output[j].second);
      T.UpdateSignature(output[j].first);
      cout << "                    " << j << ". " << output[j].first << endl;
    }
  }
  if (T.mDefinitions.size() > 0) {
    cout << "          Definitions : " << endl;
    for (unsigned i = 0; i < T.mDefinitions.size(); i++)
      cout << "          " << T.mDefinitions[i].first << " -> "
           << T.mDefinitions[i].second << endl;
  }
}

// ---------------------------------------------------------------------------------------

// the axioms for negation elimination, excluded middle and equality
static void AddLogicalAxioms(Theory &T, proverParams &params) {
  if (!params.mbNoNegElim) {
    cout << "--- Adding axioms for negation elimination." << endl;
    T.AddNegElimAxioms();
  }
  if (!params.mbNoExcludedMiddle) {
    cout << "--- Adding axioms for excluded middle." << endl;
    T.AddExcludedMiddleAxioms();
  }
  if (params.mbNativeEQ) {
    cout << "--- Adding axioms for =." << endl;
    T.AddAxiomEqReflexive();
    T.AddAxiomEqSymm();
    T.AddAxiomNEqSymm();
    if (!params.mbNoNegElim) // if mbNoNegElim, do not include neg elim =
      T.AddEqNegElimAxioms();
    if (!params.mbNoExcludedMiddle) // if mbNoExcludedMiddle, do not include excluded middle for =
      T.AddEqExcludedMiddleAxiom();
    cout << "--- Adding substitution axioms: " << endl;
    T.AddEqSubAxioms(); // no built in support
    if (params.eEngine == eSMTUFLIA_ProvingEngine ||
        params.eEngine == eSMTUFBV_ProvingEngine)
      T.AddEqSubAxiomsForFunctionSymbols();
    T.printAxioms();
  }
}

// ---------------------------------------------------------------------------------------

// use or not native (built-in, not by axioms) support for ~ and =, decided by the external prover (-h);
// T0: the theory without the logical axioms
static void ChooseNativeNegEq(Theory &T, Theory &T0, CLFormula &theorem, proverParams &params) {
  if (params.msHammerInvoke == "")
    return;
  if (params.mbNoNegElim || params.mbNoExcludedMiddle) {
    cout << "       Filtering without native neg and eq axioms: size: " << T.mCLaxioms.size() << endl;
    T.printAxioms();
    if (FilterOutNeededAxioms(T.mCLaxioms, theorem, params.msHammerInvoke,
                              params.vampire_time_limit) == eVampireUnsat) {
      params.mbNativeEQ = false;
      params.mbNativeEQsub = false;
    }
    cout << "       Not using native neg and eq support: size: " << T.mCLaxioms.size() << endl;
    T.printAxioms();
    return;
  }
  cout << "       Checking validity without neg and eq axioms: size: " << T0.mCLaxioms.size() << endl;
  T0.printAxioms();
  USING_ORIGINAL_SIGNATURE_NEG = false;
  USING_ORIGINAL_SIGNATURE_EQ = false;
  if (FilterOutNeededAxioms(T0.mCLaxioms, theorem, params.msHammerInvoke,
                            params.vampire_time_limit) == eVampireUnsat) {
    params.mbNativeEQ = false;
    params.mbNativeEQsub = false;
    T = T0;
    T.printAxioms();
    return;
  }
  cout << "       Checking validity with neg and eq axioms: size: " << T.mCLaxioms.size() << endl;
  bool unsat = FilterOutNeededAxioms(T.mCLaxioms, theorem, params.msHammerInvoke,
                                     params.vampire_time_limit) == eVampireUnsat;
  params.mbNativeEQ = !unsat;
  params.mbNativeEQsub = !unsat;
  USING_ORIGINAL_SIGNATURE_NEG = !unsat;
  USING_ORIGINAL_SIGNATURE_EQ = !unsat;
  cout << (unsat ? "       Not using native neg and eq support: size: "
                 : "       Using native neg and eq support: size: ")
       << T.mCLaxioms.size() << endl;
  T.printAxioms();
}

// ---------------------------------------------------------------------------------------

// saturation for inlining simple axioms; the derived lemmas are stored
static void SaturateForInlining(Theory &T, proverParams &params) {
  size_t AxiomsBeforeSaturation = T.mCLaxioms.size();
  if (params.mbInlineAxioms) {
    cout << "--- Saturating for inlining. " << endl;
    T.Saturate();
    if (params.mbNativeEQsub)
      T.SaturateEqSub();
    T.EliminateRedundant(AxiomsBeforeSaturation);
    cout << "       After saturation: output size: " << T.mCLaxioms.size() << endl;
    T.printAxioms(true);
  }

  for (size_t j = AxiomsBeforeSaturation, size = T.NumberOfAxioms(); j < size; j++) {
    DerivedLemma lemma;
    for (size_t k = 0; k < T.Axiom(j).first.GetNumOfUnivVars(); k++)
      lemma.mUniversalVars.push_back(T.Axiom(j).first.GetUnivVar(k));
    if (T.Axiom(j).first.GetPremises().GetSize() > 0)
      lemma.lhs.Add(T.Axiom(j).first.GetPremises());
    lemma.rhs = T.Axiom(j).first.GetGoal();
    lemma.name = T.Axiom(j).second;
    T.mDerivedLemmas.push_back(lemma);
  }
}

// ---------------------------------------------------------------------------------------

ReturnValue SetUpAxioms(proverParams &params, Theory &T, CLFormula &theorem,
                        string &theoremName) {
  cout << "--- Input axioms : " << endl;
  T.printAxioms();
  T.mCLOriginalAxioms = T.mCLaxioms;
  T.number_of_original_predicate_symbols = T.mSignatureP.size();

  // ************ Check if equality is used ************
  bool nativeEq = theorem.UsesNativeEq();
  for (const auto &ax : T.mCLaxioms)
    nativeEq = nativeEq || ax.first.UsesNativeEq();
  if (nativeEq) {
    T.SetUseNativeEq(true);
    params.mbNativeEQ = true;
    params.mbNativeEQsub = true;
  }

  // if mbNoExcludedMiddle, rename neg and eq so as not to allow the hammer to use them
  USING_ORIGINAL_SIGNATURE_EQ = !params.mbNoExcludedMiddle;
  USING_ORIGINAL_SIGNATURE_NEG = !params.mbNoExcludedMiddle;

  // ************ Filtering by the external prover (-h), before and after CL2 normalization ************
  bool try_hammering = params.msHammerInvoke != "" && !params.mbNoNegElim && !params.mbNoExcludedMiddle;
  if (try_hammering)
    HammerFilter(T, theorem, params, "After initial filtering");

  // larus/geo takes the axioms as read (filtered by -h, if given): no normalization, no added axioms
  if (params.eEngine == eGEO_ProvingEngine) {
    USING_ORIGINAL_SIGNATURE_EQ = false;
    USING_ORIGINAL_SIGNATURE_NEG = false;
    return eOK;
  }

  if (params.eEngine != eSTL_ProvingEngine)
    NormalizeToCL2(T, theorem, theoremName);
  if (try_hammering) // even if the initial filtering failed
    HammerFilter(T, theorem, params, "After initial CL2 filtering");

  // ************ Axioms for ~ and =; native support for them or not ************
  Theory T0 = T;
  USING_ORIGINAL_SIGNATURE_NEG = false;
  USING_ORIGINAL_SIGNATURE_EQ = false;
  AddLogicalAxioms(T, params);
  ChooseNativeNegEq(T, T0, theorem, params);

  // ************ Filtering by reachability ************
  FilterOurNeededAxiomsByReachability(T.mCLaxioms, theorem);
  cout << "       After filtering by reachability: output size: " << T.mCLaxioms.size() << endl;
  T.printAxioms();

  if (params.eEngine != eSTL_ProvingEngine && params.eEngine != eURSA_ProvingEngine)
    SaturateForInlining(T, params);

  // ************ Use or not support for case splits ************
  params.mbNeedsCaseSplits = false;
  if (params.max_nesting_depth != 0)
    for (const auto &ax : T.mCLaxioms)
      if (ax.first.GetGoal().GetSize() > 1)
        params.mbNeedsCaseSplits = true;
  cout << "--- Support for case splits turned " << (params.mbNeedsCaseSplits ? "ON. " : "OFF. ") << endl;

  cout << "--------------------------------------------------------------------" << endl;
  return eOK;
}

// ---------------------------------------------------------------------------------------------------------------------------

ReturnValue SetUpEngineAndProveConjecture(proverParams &params, Theory &T,
                                          CLFormula &theorem,
                                          string &theoremName,
                                          const string &theoremFileName,
                                          vector<tHint> &hints) {
  size_t numberOfCases = theorem.GetGoal().GetSize();
  size_t numberOfConjInCases = theorem.GetGoal().GetElement(0).GetSize();
  if (params.eEngine == eGEO_ProvingEngine) { // larus/geo proves the conjecture as a whole
    Geo_ProvingEngine engine(&T, params);
    return ProveTheorem(params, T, engine, theorem, theoremName,
                        theoremFileName, hints);
  }
  if (numberOfCases == 1 && numberOfConjInCases > 1 &&
      theorem.GetNumOfExistVars() ==
          0) { // if there are more conjuncts in the goal
    for (size_t i = 0; i < numberOfConjInCases; i++) {
      Theory T1 = T;
      ProvingEngine *engine;
      if (params.eEngine == eSTL_ProvingEngine)
        engine = new STL_ProvingEngine(&T1, params);
      else if (params.eEngine == eURSA_ProvingEngine)
        engine = new URSA_ProvingEngine(&T1, params);

      else if (params.eEngine == eSMTLIA_ProvingEngine ||
               params.eEngine == eSMTBV_ProvingEngine ||
               params.eEngine == eSMTUFLIA_ProvingEngine ||
               params.eEngine == eSMTUFBV_ProvingEngine ||
               params.eEngine == eMiniZinc)
        engine = new SMT_ProvingEngine(&T1, params);

      else // default
        engine = new STL_ProvingEngine(&T1, params);

      DNFFormula dnf;
      ConjunctionFormula cn;
      cn.Add(theorem.GetGoal().GetElement(0).GetElement(i));
      dnf.Add(cn);
      CLFormula thm(theorem.GetPremises(), dnf);
      thm.TakeExistVars(theorem);
      thm.TakeUnivVars(theorem);

      ReturnValue r =
          ProveTheorem(params, T1, *engine, thm, theoremName + itos(i),
                       theoremFileName + itos(i), hints);
      delete engine;
      if (r != eConjectureProved)
        return r;
    }
  } else {
    ProvingEngine *engine;
    if (params.eEngine == eSTL_ProvingEngine)
      engine = new STL_ProvingEngine(&T, params);
    else if (params.eEngine == eURSA_ProvingEngine)
      engine = new URSA_ProvingEngine(&T, params);

    else if (params.eEngine == eSMTLIA_ProvingEngine ||
             params.eEngine == eSMTBV_ProvingEngine ||
             params.eEngine == eSMTUFLIA_ProvingEngine  ||
             params.eEngine == eSMTUFBV_ProvingEngine ||
             params.eEngine == eMiniZinc)
      engine = new SMT_ProvingEngine(&T, params);
    else // default
      engine = new STL_ProvingEngine(&T, params);
    ReturnValue r = ProveTheorem(params, T, *engine, theorem, theoremName,
                                 theoremFileName, hints);
    delete engine;
    return r;
  }
  return eConjectureProved;
}

// ---------------------------------------------------------------------------------------------------------------------------

// ADGlib conjectures (any engine): the constant for a universal variable of the conjecture is the variable's name in lower case (A -> a),
// with a number appended if that name is taken by a constant or a symbol
static string NewConstantNamedAfter(Theory &T, const string &var) {
  string base = var;
  for (auto &ch : base) ch = (char)tolower((unsigned char)ch);
  auto taken = [&](const string &s) {
    Term t;
    t.ReadNonCompoundString(s);
    if (T.IsConstant(t) || T.mOccuringPredicateSymbols.count(s)) return true;
    for (auto &f : T.mSignatureF) if (f.first == s) return true;
    for (auto &p : T.mSignatureP) if (p.first == s) return true;
    return false;
  };
  string s = base;
  for (unsigned counter = 1; taken(s); counter++) s = base + to_string(counter);
  T.mConstants.push_back(s);
  return s;
}

// ---------------------------------------------------------------------------------------------------------------------------

ReturnValue ProveTheorem(proverParams &params, Theory &T, ProvingEngine &engine,
                         CLFormula &theorem, const string &theoremName,
                         const string &theoremFileName,
                         const vector<tHint> &hints) {
  unsigned int nbInconsistentAbducts = 0;
  unsigned int nbConsistentAbducts = 0;
  unsigned int nbUnknownStatusAbducts = 0;
  unsigned int nbAbducts = 0;

  if (T.mConstants.size() + T.mConstantsPermissible.size() == 0 &&
      (theorem.GetNumOfUnivVars() == 0 /*|| theorem.GetPremises().GetSize() == 0*/)
      /*&& theorem.GetPremises().GetSize() != 0*/)
    T.MakeNewConstant();
  T.StoreInitialConstants();
  vector<Fact> InstantiatedPremises;

  map<string, string> instantiation;
  for (size_t i = 0, size = theorem.GetNumOfUnivVars(); i < size; i++) {
    string constantName = params.mbADGlib ? NewConstantNamedAfter(T, theorem.GetUnivVar(i))
                                                                : T.MakeNewConstant();
    instantiation[theorem.GetUnivVar(i)] = constantName;
  }

  DNFFormula goalInstantiated;
  T.InstantiateGoal(theorem, instantiation, goalInstantiated, false);

  vector<vector<Fact>> ExistingAbducts;
  ReturnValue proved = eConjectureNotProved;

  // Proving loops only if abducts are sought; otherwise, it runs only once
  do {
   
    CLProof proof;
    proof.SetTheory(&T);
    cout << "--- Instantiating the goal." << endl;
    for (size_t i = 0, size = theorem.GetPremises().GetSize(); i < size; i++) {
      Fact premiseFactInstantiated;
      T.InstantiateFact(theorem, theorem.GetPremises().GetElement(i),
                      instantiation, premiseFactInstantiated, true);
      engine.AddPremise(premiseFactInstantiated);
      InstantiatedPremises.push_back(premiseFactInstantiated);
    }
    proof.SetTheorem(theorem, theoremName, instantiation);
    proof.SetByRefutation(false);

    for(unsigned i = 0; i < params.number_of_abducts; i++) {
      engine.AddAbduct();
    }


    engine.SetMaxNestingDepth(params.max_nesting_depth);
    engine.SetHints(&hints);
    engine.SetTimeLimit(params.time_limit);

    proved = eConjectureNotProved;
    if (engine.ProveFromPremises(goalInstantiated, proof, ExistingAbducts)) {
      proved = eConjectureProved;
      // larus/geo: Larus's exports follow if its proof was converted
      bool geo = engine.GetKind() == eGEO_ProvingEngine;
      if (geo && !static_cast<Geo_ProvingEngine &>(engine).mLarusProof)
        break;
      std::size_t found = theoremFileName.find_last_of("/\\");
      string isminproof = params.shortest_proof ? "min" : "";
      string fileName =
          theoremFileName.substr(found + 1) + engine.mName + isminproof;
      fileName = SkipChar(fileName, '.');
      fileName = SkipChar(fileName, '-');
      cout << endl
          << "The proof found size (without assumptions): "
           << proof.Size() - proof.NumOfAssumptions() << endl
           << flush;
      if (params.mbSimp && !geo) { // larus/geo's proofs are already without unneeded steps
        if (engine.GetKind() == eSTL_ProvingEngine)
          proof.SimplifyByFormulae(goalInstantiated);
        else if (!params.shortest_proof) {
          if (engine.GetKind() == eSMTBV_ProvingEngine ||
              engine.GetKind() == eSMTUFBV_ProvingEngine ||
              engine.GetKind() == eSMTLIA_ProvingEngine ||
              engine.GetKind() == eSMTUFLIA_ProvingEngine ||
              engine.GetKind() == eMiniZinc)
              proof.SimplifyByProofSteps();
          else
            proof.SimplifyByFormulae(goalInstantiated);
        }
        cout << endl
             << "Done! (simplified proof length without assumptions: "
             << proof.Size() - proof.NumOfAssumptions() << ")" << endl;
      }

      if (params.eEngine != eSTL_ProvingEngine && !geo)
        proof.CL2toCL();

      if (params.number_of_abducts > 0) {
        cout << endl << "Using abducts: " << endl;
        cout << ExistingAbducts.size() << ". set:" << endl;
        unsigned int lastAbductSet = ExistingAbducts.size()-1;
        for(unsigned j = 0; j < params.number_of_abducts; j++) {
          cout << "  " << j+1 << ". " << proof.GetCLAssumption(proof.NumOfAssumptions()-params.number_of_abducts+j) << endl;
          InstantiatedPremises.push_back(ExistingAbducts[lastAbductSet][j]);
        }
        VampireReturnValue vret = SatStatus(T.mCLaxioms, InstantiatedPremises,
                              params.msHammerInvokeForAbducts, DEFAULT_VAMPIRE_TIME_LIMIT);
	
        if (vret == eVampireUnsat) {
          cout << "Abducts inconsistent!" << endl;
          nbInconsistentAbducts++;
          nbAbducts++;
        }
        else if (vret == eVampireSat) {
          cout << "Abducts CONSISTENT!" << endl;
          nbConsistentAbducts++;
          nbAbducts++;
        }
        else {
          cout << "Abducts unknown consistency" << endl;
          nbUnknownStatusAbducts++;
          nbAbducts++;
        }
        cout << "Number of abducts found so far:" << endl << "Inconsistent : " << nbInconsistentAbducts << " Consistent : " << nbConsistentAbducts << " Unknown Status : " << nbUnknownStatusAbducts << endl;
        InstantiatedPremises.clear();
        cout << "--------------------- " << endl << endl;
      }

      if (params.mbNoProof)
        continue;

      // the condensed proof, for each ADGlib conjecture: before the complete proof, in LaTeX and in the text export
      CondensedLaTeX condensedLaTeX;
      string condensedText;
      if (params.mbADGlib && params.number_of_abducts == 0) {
        string msg;
        string e = GeoProofPresentation(T, proof).Condense(condensedLaTeX, condensedText, msg);
        cout << "Condensed proof: " << (e.empty() ? msg : "not made (" + e + ")") << endl << endl;
      }
      // the illustrations, for each ADGlib conjecture: the statement in words, the figure of the premises, the proof illustration
      Illustrations illustrations;
      if (params.mbADGlib && params.number_of_abducts == 0) {
        bool made = geo && static_cast<Geo_ProvingEngine &>(engine).mFigureMade;
        cout << "Illustrations: " << GeoProofPresentation(T, proof).Illustrate(made, illustrations) << endl << endl;
      }

      ProofExport2LaTeX ex(fileName);
      ex.SetCondensed(condensedLaTeX);
      ex.SetIllustrations(illustrations);
      if (params.mbADGlib && params.number_of_abducts == 0)
        ex.SetPointConstants(GeoPointConstants(proof));
      string sFileName(OUTPUT_FOLDER + "PROOF" + fileName + to_string(nbAbducts) + ".tex");
      ex.ToFile(T, proof, sFileName, params);

      if (params.mbHTML) {
        ProofExport2HTML exhtml(fileName);
        exhtml.SetCondensed(condensedText);
        exhtml.SetIllustrations(illustrations);
        if (params.mbADGlib && params.number_of_abducts == 0)
          exhtml.SetGeometric(GeoPointConstants(proof));
        string sFileNameHTML(OUTPUT_FOLDER + "PROOF" + fileName + to_string(nbAbducts) + ".html");
        exhtml.ToFile(T, proof, sFileNameHTML, params);
      }

      if (params.show){
         ProofExport2Text ex(fileName);
         ex.SetCondensed(condensedText);
         if (params.mbADGlib && params.number_of_abducts == 0)
           ex.SetGeometric(GeoPointConstants(proof));
         string sFileName("std::cout");
         ex.ToFile(T, proof, sFileName, params);
      }
      if (params.mbRocq && params.number_of_abducts == 0) {
        ProofExport2Rocq exrocq;
        string sFileName3(OUTPUT_FOLDER + "PROOF" + fileName + ".v");
        exrocq.ToFile(T, proof, sFileName3, params);
        cout << "Verifying Rocq proof ... " << flush;
        string s = "rocq compile -R proofs src -q  " + sFileName3;
        int rv = system(s.c_str());
        if (!rv) {
          cout << "RocqCorrect!";
        } else {
          cout << "RocqWrong!";
          params.mbVerificationFailed = true;
        }
        cout << endl << endl;
      }
      if (params.mbRocqPlain && params.number_of_abducts == 0) {
        ProofExport2RocqPlain exrocq;
        string sFileName3(OUTPUT_FOLDER + "PROOF" + fileName + "plain.v");
        exrocq.ToFile(T, proof, sFileName3, params);
        cout << "Verifying Rocq proof (no libraries; " << exrocq.mNumTerms << " of " << exrocq.mNumSteps
             << " steps as proof terms) ... " << flush;
        string s = "rocq compile -q " + sFileName3;
        int rv = system(s.c_str());
        if (!rv) {
          cout << "RocqPlainCorrect!";
        } else {
          cout << "RocqPlainWrong!";
          params.mbVerificationFailed = true;
        }
        cout << endl << endl;
      }
      if (params.mbIsa && params.number_of_abducts == 0) {
        ProofExport2Isabelle exisa;
        string sFileName3(OUTPUT_FOLDER + "PROOF" + fileName + ".thy");
        exisa.ToFile(T, proof, sFileName3, params);
        if (!params.sIsaLarusFolder.empty()) {
          // if params.sIsaLarusFolder is not empty, proof verification is invoked
          // a value for params.sIsaLarusFolder should be given after "-visa" argument
          // the value for params.sIsaLarusFolder should the folder where the isabelle
          // is installed, eg. /home/Isabelle/bin
          // There must be a folder for isabelle sessions:
          // proofs/LarusSession
          // You must prepare it beforehand:
          // > /home/Isabelle/bin/isabelle mkroot proofs/LarusSession
          string sFileName4("proofs/LarusSession/Larus.thy");
          string sCopyFile = "cp " + sFileName3 + " " + sFileName4;
          system(sCopyFile.c_str());
          cout << "Verifying Isabelle proof ... " << flush;
          string s = params.sIsaLarusFolder + "/isabelle build -D " + "proofs/LarusSession";
          int rv = system(s.c_str());
          if (!rv) {
            cout << "IsabelleCorrect!";
          } else {
            cout << "IsabelleWrong!";
            params.mbVerificationFailed = true;
          }
          cout << endl << endl;
        }
      }
      if (params.mbMizar && params.number_of_abducts == 0) {
        ProofExport2Mizar exMizar;
        string sFileName3(OUTPUT_FOLDER + "PROOF" + fileName + ".miz");
        exMizar.ToFile(T, proof, sFileName3, params);
        cout << "Verifying Mizar proof ... " << flush;
        string s = "accom " + sFileName3;
        int rv = system(s.c_str());
        s = "verifier -l " + sFileName3;
        rv = system(s.c_str());
        if (!rv) {
          cout << "MizarCorrect!" << endl;
        } else {
          cout << "MizarWrong!" << endl;
          params.mbVerificationFailed = true;
        }
      }

      if (params.mbGCLCaxioms) {
        ProofExport2GCLC exisa;
        string sFileName3(OUTPUT_FOLDER + "PROOF" + fileName + "_illustration_axioms.gcl");
        exisa.ToFile(T, proof, sFileName3, params);
        cout << "Generating illustration ... " << endl << flush;
      }
      if (params.mbGCLCpredicates) {
        ProofExport2GCLC_predicates exisa;
        string sFileName3(OUTPUT_FOLDER + "PROOF" + fileName + "_illustration_predicates.gcl");
        exisa.SetStaticFileName(OUTPUT_FOLDER + "PROOF" + fileName + "_illustration_static.gcl");
        exisa.ToFile(T, proof, sFileName3, params);
        cout << "Generating illustration ... " << endl << flush;
      }

      if (params.mbADGLibConstruction) {
          string sFileName1(OUTPUT_FOLDER + "PROOF" + fileName + ".gcl");
          string sFileName2(OUTPUT_FOLDER + "PROOF" + fileName + ".p_correctness");
          TransformDeclarativeConstructionToProcedural(theorem, theoremName, instantiation, InstantiatedPremises, proof, sFileName1, sFileName2);
      }
    }
  } while (proved == eConjectureProved && params.number_of_abducts > 0);

  return proved;
}

// ---------------------------------------------------------------------------------------------------------------------------

// the role and the symbols (lower-case names: predicates, functions, constants) of a statement without spaces
static string TPTPSymbols(const string &st, set<string> &symbols) {
  size_t a = st.find(','), b = a == string::npos ? a : st.find(',', a + 1);
  if (b == string::npos) return "";
  bool quoted = false;
  for (size_t i = b + 1; i < st.size(); i++) {
    if (st[i] == '\'') quoted = !quoted;
    if (quoted || !islower((unsigned char)st[i]) || (i > 0 && (isalnum((unsigned char)st[i - 1]) || st[i - 1] == '_' || st[i - 1] == '$')))
      continue;
    size_t j = i;
    while (j < st.size() && (isalnum((unsigned char)st[j]) || st[j] == '_')) j++;
    symbols.insert(st.substr(i, j - i));
    i = j - 1;
  }
  return st.substr(a + 1, b - a - 1);
}

// ---------------------------------------------------------------------------------------------------------------------------

// the statements of a TPTP file (includes resolved, also nested): the text from the start of a statement to its
// closing ")" before the final "." at bracket depth 0; comments (% to the end of the line, /* ... */) are removed.
// An include is resolved against the folder of the including file, then against the current directory, and then
// against the parent folders of the including file.
static bool ReadTPTPStatements(const string &file, vector<string> &statements, bool &adglib,
                               bool inADGlib = false, int depth = 0) {
  ifstream in(file, ios::in);
  if (!in.good()) {
    cout << "Error reading input file :" << file << endl;
    return false;
  }
  stringstream buf;
  buf << in.rdbuf();
  const string text = buf.str();

  string cur;
  int brackets = 0;
  bool quoted = false, dquoted = false;
  for (size_t i = 0; i < text.size(); i++) {
    char c = text[i];
    if (!quoted && !dquoted) {
      if (c == '%') { // a comment to the end of the line
        while (i < text.size() && text[i] != '\n') i++;
        continue;
      }
      if (c == '/' && i + 1 < text.size() && text[i + 1] == '*') { // a block comment
        size_t e = text.find("*/", i + 2);
        i = e == string::npos ? text.size() : e + 1;
        continue;
      }
    }
    if (c == '\'' && !dquoted) quoted = !quoted;
    else if (c == '"' && !quoted) dquoted = !dquoted;
    else if (!quoted && !dquoted) {
      if (c == '(' || c == '[') brackets++;
      else if (c == ')' || c == ']') brackets--;
      // the end of a statement; as before, also with unbalanced brackets when the '.' is followed by a space or the end
      else if (c == '.' && (brackets <= 0 || i + 1 == text.size() || isspace((unsigned char)text[i + 1]))) {
        brackets = 0;
        string st;
        for (char x : cur)
          if (!isspace((unsigned char)x)) st += x;
        cur.clear();
        if (st.empty()) continue;
        if (st.compare(0, 8, "include(") == 0) { // include('file') or include('file',[names])
          size_t q1 = st.find('\''), q2 = q1 == string::npos ? q1 : st.find('\'', q1 + 1);
          if (q2 == string::npos) {
            cout << "Input error: cannot read the include statement " << st << endl;
            return false;
          }
          if (st.find('[') != string::npos)
            cout << "Warning: the selection in " << st << " is ignored; the whole file is included." << endl;
          string name = st.substr(q1 + 1, q2 - q1 - 1);
          string dir = dirnameOf(file);
          string path = dir.empty() ? name : dir + "/" + name;
          if (!ifstream(path).good() && ifstream(name).good())
            path = name;
          if (!ifstream(path).good()) {   // not found as before: in the parent folders of the including file
            error_code ec;
            filesystem::path d = filesystem::absolute(dir.empty() ? "." : dir, ec);
            for (d = d.lexically_normal(); !ec && d.has_parent_path() && d != d.parent_path(); d = d.parent_path()) {
              filesystem::path candidate = d.parent_path() / name;
              if (ifstream(candidate.string()).good()) {
                path = candidate.string();
                break;
              }
            }
          }
          if (depth > 20) {
            cout << "Input error: includes nested too deep (" << path << ")" << endl;
            return false;
          }
          cout << "       Including file : " << path << endl;
          bool fromADGlib = inADGlib || name.find("ADGlib") != string::npos;
          if (fromADGlib) adglib = true;
          if (!ReadTPTPStatements(path, statements, adglib, fromADGlib, depth + 1))
            return false;
        } else {
          statements.push_back(st);
        }
        continue;
      }
    }
    cur += c;
  }
  for (char x : cur)
    if (!isspace((unsigned char)x)) {
      cout << "Input error: the text at the end of " << file << " is not a complete statement" << endl;
      return false;
    }
  return true;
}

// ---------------------------------------------------------------------------------------

ReturnValue ReadTPTPConjecture(const string inputFile, proverParams &params,
                               Theory &T, CLFormula &theorem,
                               string &theoremName, vector<tHint> &hints) {
  if (params.input_format != eTPTP)
    return eWrongFormatParameter;
  cout << endl
       << "--------------------------------------------------------------------"
       << endl;
  cout << "--- Reading axioms and conjecture : " << endl;
  if (!ifstream(inputFile).good())
    return eBadOrMissingInputFile;
  vector<string> statements;
  if (!ReadTPTPStatements(inputFile, statements, params.mbADGlib))
    return eBadOrMissingInputFile;
  // ADGlib input: every predicate and function symbol and every constant of the axioms and the conjecture (included
  // files too) must be one of ADGlib's (ADGlibSignature.h); hints are not checked (they name axioms)
  for (const string &st : statements) {
    if (!params.mbADGlib) break;
    set<string> symbols;
    if (TPTPSymbols(st, symbols) == "hint") continue;
    for (const string &f : symbols)
      if (!IsADGlibSymbol(f)) {
        string name = st.substr(st.find('(') + 1, st.find(',') - st.find('(') - 1);
        cout << "       Not an ADGlib input: " << f << " (in " << name << ") is not in ADGlib" << endl;
        params.mbADGlib = false;
        break;
      }
  }

  string statementName, ordinal;
  CLFormula cl, hint;
  Fact justification;

  unsigned skipped = 0;   // cnf, tff, ... statements are ignored, as before
  bool hintsIgnored = false;
  for (const string &s : statements) {
    if (s.compare(0, 4, "fof(") != 0) {
      skipped++;
      continue;
    }
    fofType type = eAny;

    if (cl.ReadTPTPStatement(s, statementName, ordinal, justification, type)) {

      if (type != eHint) {
        for (unsigned i = 0; i < cl.GetPremises().GetSize(); i++) {
          for (unsigned j = 0; j < cl.GetPremises().GetElement(i).GetArity(); j++) {
            Term t = cl.GetPremises().GetElement(i).GetArg(j);
            for (unsigned k = 0; k < t.NumArgs(); k++) {
                if (cl.ExistVarOrdinalNumber(t.GetArg(k)) == -1 &&
                    cl.UnivVarOrdinalNumber(t.GetArg(k)) == -1) {
                  T.AddConstant(t.GetArg(k));
                }
            }
          }
        }

        for (unsigned i = 0; i < cl.GetGoal().GetSize(); i++)
          for (unsigned j = 0; j < cl.GetGoal().GetElement(i).GetSize(); j++)
            for (unsigned k = 0; k < cl.GetGoal().GetElement(i).GetElement(j).GetArity(); k++) {
                Term t = cl.GetGoal().GetElement(i).GetElement(j).GetArg(k);
                for (unsigned l = 0; l < t.NumArgs(); l++) {
                   if (cl.ExistVarOrdinalNumber(t.GetArg(l)) == -1 &&
                      cl.UnivVarOrdinalNumber(t.GetArg(l)) == -1) {
                        T.AddConstant(t.GetArg(l));
                   }
                }
            }
      }

      if (type == eAxiom) {
        T.AddAxiom(cl, statementName);
        T.UpdateSignature(cl);

      } else if (type == eConjecture) {
        theorem = cl;
        theoremName = statementName;
        T.UpdateSignature(theorem);
        cout << "--- Theorem to be proved: " << endl;
        cout << "       File name:    " << inputFile << endl;
        cout << "       Theorem name: " << theoremName << endl;
        cout << "       Conjecture:   " << theorem << endl;

      } else if (type == eHint) {
        // only the SMT and URSA engines use hints: the others ignore them, instead of rejecting the problem
        // for a hint they would not use (e.g. one with function symbols, which only smtufbv accepts)
        if (params.eEngine == eSTL_ProvingEngine || params.eEngine == eGEO_ProvingEngine) {
          if (!hintsIgnored)
            cout << "Warning: the hints are ignored by this proving engine." << endl;
          hintsIgnored = true;
          continue;
        }
        hint = cl;

        // hintFact can be only a ground fact over the signature
        Fact hintFact = cl.GetGoal().GetElement(0).GetElement(0);
        if (hintFact.GetName() != "_") {
          bool bPredicateSymbolExists = false;
          for(unsigned i = 0; i<T.mSignatureP.size() && !bPredicateSymbolExists; i++) {
            if (hintFact.GetName() == T.mSignatureP[i].first) {
              bPredicateSymbolExists = true;
              if (hintFact.GetArity() != T.mSignatureP[i].second) {
                cout << "Wrong hint fact: " << hintFact << " is ill-formed (wrong arity of predicate symbol)" << endl;
                return eErrorReadingAxioms;
              }
            }
          }
          if (!bPredicateSymbolExists) {
            cout << "Wrong hint fact: " << hintFact << " (given predicate symbol does not exist)" << endl;
            return eErrorReadingAxioms;
          }
          for(unsigned i = 0; i<hintFact.GetArity(); i++) {
            if (!isHintArgument(hintFact.GetArg(i).ToSMTString()) && (params.eEngine != eSMTUFBV_ProvingEngine)) {
              cout << "Wrong hint fact: " << hintFact << " has bad arguments" << endl;
              return eErrorReadingAxioms;
            }
          }
        }

        // justification can be only be an axiom with instantiation of its variables
        if (justification.GetName() != "_") {
          bool bAxiomExists = false;
          for(unsigned i = 0; i<T.mCLaxioms.size() && !bAxiomExists; i++) {
            if (justification.GetName() == T.mCLaxioms[i].second) {
              bAxiomExists = true;
              if (justification.GetArity()
                  != T.mCLaxioms[i].first.GetNumOfUnivVars()+
                     T.mCLaxioms[i].first.GetNumOfExistVars()) {
                cout << "Wrong hint justification: " << justification << " is ill-formed (wrong number of variables)" << endl;
                return eErrorReadingAxioms;
              }
            }
          }
          if (!bAxiomExists &&
                  justification.GetName().find("ExcludedMiddle") == string::npos &&
                  justification.GetName() != "eq_excluded_middle" &&
                  justification.GetName() != "eq_neg_elim" &&
                  justification.GetName() != "leq" &&
                  justification.GetName() != "less") {
              cout << "Wrong hint justification: " << justification << " (given axiom does not exist)" << endl;
            return eErrorReadingAxioms;
          }
          for(unsigned i = 0; i<justification.GetArity(); i++) {
            if (!isHintArgument(justification.GetArg(i).ToSMTString()) && (params.eEngine != eSMTUFBV_ProvingEngine)) {  // UFBV: terms allowed, as for hint facts
              cout << "Wrong hint justification: " << justification << " has bad arguments" << endl;
              return eErrorReadingAxioms;
            }
          }
        }

        // Hint ordinal must be '_' or a natural number or a variable
        if (!isHintArgument(ordinal)) {
          cout << "Hint " << hintFact << " ordinal must be '_' or a natural number or a variable" << endl;
          return eErrorReadingAxioms;
        }

        hints.push_back(tuple<CLFormula, string, string, Fact>(
            hint, statementName, ordinal, justification));
        cout << "Hint: name: " << statementName << "; hint formula: " << hint
             << "; proof step: " << ordinal
             << "; justification: " << justification << endl;
      }
    } else {
      cout << "Error: cannot read the statement " << s << endl;
      return eErrorReadingAxioms;
    }
  }
  if (skipped > 0)
    cout << "Warning: " << skipped << " statements other than fof (cnf, tff, ...) are ignored." << endl;

  if (theoremName == "")
    return eNoConjectureGiven;

  return eOK;
}

// ---------------------------------------------------------------------------------------------------------------------------
