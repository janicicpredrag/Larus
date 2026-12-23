#include <iostream>
#include <iomanip>
#include <string>
#include <string.h>
#include <filesystem>
#include <system_error>
#include "CLTheory/Theory.h"
#include "hammering.h"
#include "import.h"
#include "common.h"



using namespace std;

bool USING_ORIGINAL_SIGNATURE_EQ  = true;
bool USING_ORIGINAL_SIGNATURE_NEG = true;

void printHelp();

// ---------------------------------------------------------------------------------------------------------------------------

int main(int argc, char **argv) {
  proverParams params;
  USING_ORIGINAL_SIGNATURE_EQ = true;
  USING_ORIGINAL_SIGNATURE_NEG = true;

  bool wrongInput = false;
  bool bFullHammering = false;

  string inputFileName;
  for (int i = 1; i < argc; i++) {

    if (!strcmp(argv[i], "-html")) {
      params.mbHTML = true;
      continue;
    }

    if (!strcmp(argv[i], "-noproof")) {
      params.mbNoProof = true;
      continue;
    }

    // choosing input format
    if (argv[i][0] == '-' && argv[i][1] == 'f') {
      if (!strcmp(argv[i] + 2, "tptp"))
        params.input_format = eTPTP;
      else {
        wrongInput = true;
        break;
      }
    }

    // choosing exporting illustrations
    else if (argv[i][0] == '-' && !strcmp(argv[i] + 1, "gclca")) {
      params.mbGCLCaxioms = true;
    } else if (argv[i][0] == '-' && !strcmp(argv[i] + 1, "gclcp")) {
      params.mbGCLCpredicates = true;
    }

    // choosing to print the proof on the terminal
    else if (argv[i][0] == '-' && argv[i][1] == 't') {
      params.show = true;
    }

    // choosing exporting to proof assistants
    else if (argv[i][0] == '-' && argv[i][1] == 'v') {
      if (!strcmp(argv[i] + 2, "rocq") || !strcmp(argv[i] + 2, "coq"))
        params.mbRocq = true;
      else if (!strcmp(argv[i] + 2, "rocqplain") || !strcmp(argv[i] + 2, "coqplain"))
        params.mbRocqPlain = true;
      else if (!strcmp(argv[i] + 2, "mizar"))
        params.mbMizar = true;
      else if (!strcmp(argv[i] + 2, "isa")) {
        params.mbIsa = true;
        if (argc > i+1 && argv[i+1][0] != '-') {
          params.sIsaLarusFolder = argv[i+1];
          i++;
          // cout << "ISA FOLDER = " << params.sIsaLarusFolder;
        }
      }
      else {
          wrongInput = true;
          break;
      }
    }

    // choosing time limit
    else if (argv[i][0] == '-' && argv[i][1] == 'l') {
      if (strlen(argv[i] + 2) == 0) {
        wrongInput = true;
        break;
      }
      params.time_limit = atoi(argv[i] + 2);
      if (params.time_limit <= 0)
        params.time_limit = DEFAULT_TIME_LIMIT;
    }

    // choosing maximal depth (for case splits)
    else if (argv[i][0] == '-' && argv[i][1] == 'n' && argv[i][2] != 'o') {
      if (strlen(argv[i] + 2) == 0) {
        wrongInput = true;
        break;
      }
      int d = atoi(argv[i] + 2);
      if (d >= 0)
        params.max_nesting_depth = d;
      else
        params.max_nesting_depth = DEFAULT_MAX_NESTING_DEPTH;
      if (d == 0)
        params.mbNeedsCaseSplits = false;
    }

    // choosing number of abduct allowed
    else if (argv[i][0] == '-' && argv[i][1] == 'b') {
      int d = atoi(argv[i] + 2);
      if (d >= 0)
        params.number_of_abducts = d;
      else
        params.number_of_abducts = DEFAULT_NUMBER_OF_ABDUCTS;
    }

    // setting flag for finding shortest proofs
    else if (argv[i][0] == '-' && argv[i][1] == 's') { // shortest proof
      params.shortest_proof = true;
    }

    // setting flag for inlining
    else if (argv[i][0] == '-' && argv[i][1] == 'i') { // inline axioms
      params.mbInlineAxioms = false;
    }

    // setting flag for disabling of simplification of generated proofs
    else if (argv[i][0] == '-' && argv[i][1] == 'd') {
      // disable simplification of proofs
      params.mbSimp = false;
    }

    // setting starting proof length for search
    else if (argv[i][0] == '-' && argv[i][1] == 'm') {
      if (strlen(argv[i] + 2) == 0) {
        wrongInput = true;
        break;
      }
      int d = atoi(argv[i] + 2);
      if (d >= 0)
        params.starting_proof_length = d;
      else
        params.starting_proof_length = DEFAULT_STARTING_PROOF_LENGTH;
    }

    // setting length step
    else if (argv[i][0] == '-' && argv[i][1] == 'k') {
      if (strlen(argv[i] + 2) == 0) {
        wrongInput = true;
        break;
      }
      int step = atoi(argv[i] + 2);
      if (step >= 1)
        params.step = step;
      else
        params.step = DEFAULT_STEP;
    }

    // setting maximal proof length for search
    else if (argv[i][0] == '-' && argv[i][1] == 'x') {
      params.exact_length = true;
    } else if (argv[i][0] == '-' && argv[i][1] == 'p') {
      if (strlen(argv[i] + 2) == 0) {
        wrongInput = true;
        break;
      }
      int d = atoi(argv[i] + 2);
      if (d >= 0)
        params.max_proof_length = d;
      else
        params.max_proof_length = DEFAULT_MAX_PROOF_LENGTH;
    }

    // setting flag for disabling negation elimination
    else if (argv[i][0] == '-' && !strcmp(argv[i] + 1, "nonegelim")) {
      params.mbNoNegElim = true;
    }

    // setting flag for disabling excluded middle
    else if (argv[i][0] == '-' && !strcmp(argv[i] + 1, "noexcludedmiddle")) {
      params.mbNoExcludedMiddle = true;
    }

    // setting time limit for hammer
    else if (argv[i][0] == '-' && argv[i][1] == 'h') {
      if (strlen(argv[i] + 2) == 0) {
        params.vampire_time_limit = DEFAULT_VAMPIRE_TIME_LIMIT;
      } else {
        params.vampire_time_limit = atoi(argv[i] + 2);
        if (params.vampire_time_limit <= 0)
          params.vampire_time_limit = DEFAULT_VAMPIRE_TIME_LIMIT;
      }
      params.msHammerInvoke = DEFAULT_HAMMER;
    }

    // setting FOL prover as a hammer
    else if (argv[i][0] == '-' && argv[i][1] == 'r') {
      if (strlen(argv[i] + 2) == 0) {
        params.msHammerInvoke = DEFAULT_HAMMER;
      } else {
        // for instance: -r"vampire --proof tptp --cores 4 --output_mode ucore # "
        // for instance: -r"tptp_to_ladr < # | prover9 2> /dev/null "
        // for instance: -r"eprover --auto -p # "
        // for instance: -r"eprover --auto-schedule # "
        // for instance: -r" "
        params.msHammerInvoke = (argv[i] + 2);
      }
    }

    else if (argv[i][0] == '-' && argv[i][1] == 'a') {
        if (strlen(argv[i] + 2) == 0)
          params.msHammerInvokeForAbducts = DEFAULT_HAMMER_FOR_ABDUCTS;
        else
          params.msHammerInvokeForAbducts = (argv[i] + 2);
    }

    // choosing proving engine
    else if (argv[i][0] == '-' && argv[i][1] == 'e') {
      if (!strcmp(argv[i] + 2, "stl"))
        params.eEngine = eSTL_ProvingEngine;
      else if (!strcmp(argv[i] + 2, "ursa"))
        params.eEngine = eURSA_ProvingEngine;
      else if (!strcmp(argv[i] + 2, "smtlia"))
        params.eEngine = eSMTLIA_ProvingEngine;
      else if (!strcmp(argv[i] + 2, "smtbv"))
        params.eEngine = eSMTBV_ProvingEngine;
      else if (!strcmp(argv[i] + 2, "smtuflia"))
        params.eEngine = eSMTUFLIA_ProvingEngine;
      else if (!strcmp(argv[i] + 2, "smtufbv"))
        params.eEngine = eSMTUFBV_ProvingEngine;

      else if (!strcmp(argv[i] + 2, "minizinc"))
        params.eEngine = eMiniZinc;
      else if (!strcmp(argv[i] + 2, "geo"))
        params.eEngine = eGEO_ProvingEngine;

      else {
        wrongInput = true;
        break;
      }
    }

    else if (argv[i][0] != '-') {
      inputFileName.assign(argv[i], strlen(argv[i]));
    }

    else if (argv[i][0] == '-' && argv[i][1] == 'u') {
      bFullHammering = true;
    }

    else if (argv[i][0] == '-' && !strcmp(argv[i] + 1, "constr")) {
        params.mbADGLibConstruction = true;
    }

    else {
      wrongInput = true;
    }
  }

  if (inputFileName == "")
    wrongInput = true;

  if (!bFullHammering && params.mbMizar && params.mbInlineAxioms) {
    cout << "Verification of proof by Mizar cannot ";
    cout << "be used along with inlining of axioms.";
    cout << endl << endl;
    return -1;
  }

  if (!bFullHammering && params.msHammerInvoke != "" && params.number_of_abducts > 0) {
    cout << "Filtering by an external FOL prover cannot be used ";
    cout << "along with abduction (because it is expected that ";
    cout << "the conjecture is not provable without abducts ";
    cout << "to be constructed).";
    cout << endl << endl;
    return -1;
  }

  if (!bFullHammering &&
      params.number_of_abducts > 0 &&
      (params.eEngine == eSTL_ProvingEngine ||
      params.eEngine == eURSA_ProvingEngine)) {
    cout << "Abducts cannot be generated by the selected proving engine.";
    cout << endl << endl;
    return -1;
  }

  if (wrongInput) {
    printHelp();
    return -1;
  }

  // the proofs (and the files of the proof assistants) are written to proofs/: made if it does not exist
  if (!params.mbNoProof) {
    std::error_code ec;
    std::filesystem::create_directories(OUTPUT_FOLDER, ec);
    if (ec)
      cout << "Warning: cannot create the folder " << OUTPUT_FOLDER << " (" << ec.message()
           << "); no proof file will be written." << endl;
  }

  Timer timer;
  Theory T;
  CLFormula theorem;
  string theoremName;
  vector<tHint> hints;
  ReturnValue rv;

  // invoke full hammering (until fix-point; no proving)
  if (bFullHammering) {
      if (params.mbNoExcludedMiddle) {
        USING_ORIGINAL_SIGNATURE_EQ = false;
        USING_ORIGINAL_SIGNATURE_NEG = false;
      } else {
        USING_ORIGINAL_SIGNATURE_EQ = true;
        USING_ORIGINAL_SIGNATURE_NEG = true;
      }
      if (params.msHammerInvoke == "")
          params.msHammerInvoke = DEFAULT_HAMMER;
      FullHammering(inputFileName, params, T, theorem, theoremName, hints);
      return 0;
  }

  params.args = "";
  for (int i = 0; i < argc; i++) {
      params.args += " ";
      params.args += argv[i];
  }

  timer.start();
  if ((rv = ReadTPTPConjecture(inputFileName, params,
                               T, theorem, theoremName, hints)) == eOK) {
    if ((rv = SetUpAxioms(params, T, theorem, theoremName)) == eOK) {

      if (params.eEngine != eSMTUFBV_ProvingEngine &&
          params.eEngine != eGEO_ProvingEngine &&
          (T.hasFunctionSymbols() || theorem.hasFunctionSymbols())) {
        cout << endl;
        cout << "Conjectures involving function symbols can be ";
        cout << "handled only by smtufbv proving engine.";
        cout << endl << endl;
        return -1;
      }

      rv = SetUpEngineAndProveConjecture(params, T, theorem, theoremName,
                                         inputFileName, hints);
    }
  }
  double elapsed_secs = timer.elapsed();
  cout << endl << "Elapsed time: " << fixed << setprecision(2) << elapsed_secs << "s" << endl;

  if (rv == eConjectureNotProved && elapsed_secs >= params.time_limit)
    rv = eTimeLimitExceeded;

  // http://www.tptp.org/TPTP/TPTPTParty/2007/PositionStatements/GeoffSutcliffe_SZS.html
  switch (rv) {
  case eBadOrMissingInputFile:
    cout << "Bad or missing input file." << endl;
    cout << "% SZS status Error" << endl;
    return -1;

  case eWrongFormatParameter:
    cout << "Unknown input format selected." << endl;
    cout << "% SZS status Inappropriate" << endl;
    return -1;

  case eErrorReadingAxioms:
    cout << "Error reading axioms." << endl;
    cout << "% SZS status Inappropriate" << endl;
    return -1;

  case eNoConjectureGiven:
    cout << "No conjecture given! " << endl;
    cout << "% SZS status Inappropriate" << endl;
    return -1;

  case eTimeLimitExceeded:
    cout << "[TIME LIMIT EXCEEDED!]" << endl;
    cout << "% SZS status TimeOut" << endl;
    return -1;

  case eConjectureProved:
    cout << "% SZS status Theorem" << endl;
    if (params.mbVerificationFailed) {
      cout << "WARNING: the proof was not accepted by the proof assistant." << endl;
      return -1;
    }
    return 0;

  case eConjectureNotProved:
    cout << "% SZS status Unknown" << endl;
    return -1;

  default:
    cout << "% SZS status Unknown" << endl;
    return -1;
  }
  return 0;
}

void printHelp() {
  cout << "Usage: larus -l<time limit> -f<format> -s ";
  cout << "-e<stl|ursa|smtlia|smtbv|geo|...> -n<max nesting> -p<max proof ";
  cout << "length> -vrocq filename \n";
  cout << endl;

  cout << "   -l<time limit>       for time limit; example: -l10; "             << endl;
  cout << "                        default: 10s"                                << endl << endl;
  cout << "   -f<format>           for input format; example -ftptp; "          << endl;
  cout << "                        default: tptp"                               << endl << endl;
  cout << "   -s                   for search for a shortest proof; example: -s;" << endl;
  cout << "                        default: no, stop at the first proof found" << endl << endl;
  cout << "   -d                   for disabling proof simplification; "        << endl;
  cout << "                        default is false"                            << endl << endl;
  cout << "   -i                   without inlining simple axioms; "            << endl;
  cout << "                        default is true"                             << endl << endl;
  cout << "   -x                   find a proof of length equal to the given "  << endl;
  cout << "                        length; default it false = length <= n"      << endl << endl;
  cout << "   -e<engine>           for proving engine (stl, ursa, "             << endl;
  cout << "                        smtlia, smtbv, smtuflia, smtufbv, minizinc, "<< endl;
  cout << "                        geo);"                                       << endl;
  cout << "                        examples: -eursa; default: smtbv"            << endl;
  cout << "                        geo: a forward-chaining prover;"             << endl;
  cout << "                        -n, -m, -k, -p do not apply; its own proof" << endl;
  cout << "                        (LaTeX, Rocq) is also written to proofs/"    << endl << endl;
  cout << "   -n<max nesting>      for maximal proof depth in which a fact "    << endl;
  cout << "                        can be used; example: -n3; default: 2"       << endl << endl;
  cout << "   -m<starting length>  for the size of the proof search to start "  << endl;
  cout << "                        with (support for smt engines only); "       << endl;
  cout << "                        example: -m4; default: 5"                    << endl << endl;
  cout << "   -k<increment>        for the step between subsequent proof "      << endl;
  cout << "                        lengths; example: -k2; default: 12 "         << endl << endl; 
  cout << "   -p<max proof length> for maximal proof length (for engines "      << endl;
  cout << "                        ursa/smt); example: -p64; default: 42"       << endl << endl;
  cout << "   -nonegelim           do not use negation elimination axiom (R & ~R => false)"
       << endl << endl;
  cout << "   -noexcludedmiddle    do not use excluded middle axiom (R | ~R)"   << endl << endl;

  cout << "   -h<time>             use a FOL prover for filtering out needed axioms " << endl;
  cout << "                       (<time> is optional, default: 18)"          << endl << endl;

  cout << "   -r<invoke>           the way the external FOL prover is invoked as "           << endl;
  cout << "                        a hammer to filter out the needed "                       << endl;
  cout << "                        axioms; '#' is to be used in place of an input file name" << endl;
  cout << "                        example: -r'vampire --mode casc --cores 0 --proof tptp --output_mode ucore #' " << endl;
  cout << "                        example: -r'tptp_to_ladr < # | prover9 2> /dev/null' "                    << endl;
  cout << "                        default:   'vampire --mode casc --cores 0 --proof tptp --output_mode ucore '# " << endl << endl;

  cout << "   -a<invoke>           the way the external prover is invoked as a hammer for abduction"         << endl << endl;

  cout << "   -u                   full-hammering - no proving, only hammering until a fixed point "         << endl;
  cout << "                        is reached; the output file name is input name plus suffix _filtered" << endl;
  cout << "                        ADGlib input: a premise cut by larus/geo instead (no external prover):" << endl;
  cout << "                        the main premises and the presupposed not_equal are kept; the"        << endl;
  cout << "                        non-degeneracy and order premises are cut (unused by the proof, then" << endl;
  cout << "                        each in turn while larus/geo still proves it); the output file has the" << endl;
  cout << "                        lemmas the last proof uses and the conjecture with the kept premises" << endl;
  cout << "                        default: false"                                                           << endl << endl;

  cout << "   -v<prover>           for generating and verifying the proof by "  << endl;
  cout << "                        an interactive theorem prover "              << endl
       << "                        (rocq, mizar, isabelle); "                   << endl
       << "                        rocqplain: Rocq without libraries "          << endl
       << "                        (rocq compile file.v); -vcoq and -vcoqplain" << endl
       << "                        are still accepted"                          << endl;
  cout << "                        examples: -vrocq; default: none"             << endl << endl;
  cout << "   -t                   for showing the proof on the terminal     "  << endl << endl;
  cout << "   -html                for writing the proof as an HTML page "      << endl;
  cout << "                        (proofs/PROOF<name>.html)"                   << endl << endl;
  cout << "   -noproof             only proving: no proof files, condensed proof"  << endl;
  cout << "                        or illustrations; default: false"            << endl << endl;
  cout << "   -b<number of abducts>number of abducts; default: 0"               << endl;
  cout << "                        (support for abducts is not implemented for" << endl;
  cout << "                        stl/ursa proving engines)"                   << endl << endl;
  cout << "   -gclca               for generating a GCLC illustration of the "  << endl;
  cout << "                        proof based on illustrations of axioms."     << endl << endl;
  cout << "   -gclcp               for generating a GCLC illustration of the"   << endl;
  cout << "                        proof based on illustrations of predicates." << endl << endl;
  cout << "Output: the proofs are written to the folder proofs/ of the current" << endl;
  cout << "directory (made if it does not exist)."                              << endl;
  cout << "For an ADGlib conjecture (one that includes ADGlib and"    << endl;
  cout << "uses only its symbols), with any engine, the LaTeX proof also has"   << endl;
  cout << "the statement in words, the figure of the premises, the condensed"    << endl;
  cout << "proof and the proof illustration (made with gclc, if in the PATH)."   << endl;
  cout << endl;
}
