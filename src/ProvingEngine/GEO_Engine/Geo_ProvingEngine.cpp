// Geo_ProvingEngine.cpp (see Geo_ProvingEngine.h).
#include "ProvingEngine/GEO_Engine/Geo_ProvingEngine.h"
#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <sys/stat.h>
#include "ProvingEngine/GEO_Engine/ADGlibGeoLarusProofConversion.h"
#include "ProvingEngine/GEO_Engine/ADGlibProverData.h"
#include "ProvingEngine/GEO_Engine/ADGlibGeoProver.h"
#include "ProvingEngine/GEO_Engine/ADGlibGeoProof.h"
#include "ProvingEngine/GEO_Engine/ADGlibGeoProofCondensed.h"
#include "ProvingEngine/GEO_Engine/ADGlibSpecification2Diagram.h"

using adglibgeoprover::CProof;
using adglibgeoprover::CStep;
using adglibgeoprover::Fc;
using adglibgeoprover::PT;

// the name of the problem; the figure files are named after it
static const string CONJECTURE = "larus_conjecture";

// ---------------------------------------------------------------------------------------

// the prover called directly, on the inputs converted from Larus's structures (GeoInputs); error: "" or the reason
static adglibgeoprover::GeoResult RunGeo(const vector<adglibgeoprover::Input> &in, const adglibgeoprover::GeoOptions &o,
                                        string &error) {
  using namespace adglibgeoprover;
  try {
    return prove(in, CONJECTURE, o);
  } catch (const exception &e) {
    error = e.what();
  }
  return {};
}

// ---------------------------------------------------------------------------------------

Geo_ProvingEngine::Geo_ProvingEngine(Theory *T, proverParams &params) {
  mpT = T;
  mParams = params;
  mName = "GEO";
}

// ---------------------------------------------------------------------------------------

bool Geo_ProvingEngine::ProveFromPremises(const DNFFormula & /*formula*/, CLProof &proof) {
  if (!mParams.mbNoProof)
    mkdir(OUTPUT_FOLDER.c_str(), 0755);
  if (mParams.show)
    cout << "--- The problem given to larus/geo:" << endl << GeoTPTPProblem(mpT, proof) << endl;
  adglibgeoprover::GeoOptions options;
  options.timeLimit = mParams.time_limit;
  options.proof = !mParams.mbNoProof;  // the proof is built (as data) and exported only through Larus's classes
  // the figure of the premises is made in the same run (one run per process)
  if (mParams.mbADGlib && !mParams.mbNoProof) {
    string dir = OUTPUT_FOLDER + FigureDir(proof.GetTheoremName());
    mkdir(dir.c_str(), 0755);
    options.figDir = dir;
    options.figRules = GeoFigRules();
    mFigureMade = true;
  }
  string e;
  adglibgeoprover::GeoResult r = RunGeo(GeoInputs(mpT, proof), options, e);
  string status = e.empty() ? r.status : "Error: " + e;
  bool proved = status == "Theorem";
  if (proved)   // (as the other engines)
    cout << "proof FOUND! (" << r.seconds << " s)" << endl;
  else
    cout << "proof not found (" << status << ")" << endl;
  if (mParams.mbNoProof)
    return proved;
  if (proved && !adglibgeoprover::HAVE_PROOF)
    cout << "larus/geo: the proof was not extracted" << endl;
  else if (proved) {
    const adglibgeoprover::Proof &gp = adglibgeoprover::THE_PROOF;
    string conversionError = GeoProofToCLProof(*mpT, mPremises, gp, proof);
    mLarusProof = conversionError.empty();
    if (!mLarusProof)
      cout << "larus/geo: the proof is not converted for Larus's exports (" << conversionError << ")" << endl;
  }
  return proved;
}

// ---------------------------------------------------------------------------------------

static string TextTerm(const PT &t);

// ---------------------------------------------------------------------------------------

static string TextApp(const string &f, const vector<PT> &args) {
  string s = f + "(";
  for (size_t i = 0; i < args.size(); i++) s += (i ? ", " : "") + TextTerm(args[i]);
  return s + ")";
}

// ---------------------------------------------------------------------------------------

// the points p_x as X
static string TextTerm(const PT &t) {
  if (!t.atom) return TextApp(t.s, t.a);
  if (t.s.size() > 2 && t.s.compare(0, 2, "p_") == 0) {
    string u = t.s.substr(2);
    for (auto &c : u) c = (char)toupper((unsigned char)c);
    return u;
  }
  return t.s;
}

// ---------------------------------------------------------------------------------------

static string TextFact(const Fc &f) {
  if (f.p == "=" && f.a.size() == 2) return TextTerm(f.a[0]) + " = " + TextTerm(f.a[1]);
  if (f.p == "$false") return "false";
  return TextApp(f.p, f.a);
}

// ---------------------------------------------------------------------------------------

// the condensed proof as plain text
static string CondensedText(const CProof &c) {
  ostringstream o;
  o << "Condensed proof (from the complete proof of " << c.fullSteps
    << " steps; non-degeneracy facts, symmetries and reformulations are omitted, equality reasoning is merged):" << endl;
  o << "Premises:";
  for (size_t j = 0; j < c.premises.size(); j++) o << (j ? ";" : "") << " (H" << j + 1 << ") " << TextFact(c.premises[j]);
  o << "." << endl;
  for (size_t i = 0; i < c.steps.size(); i++) {
    const CStep &s = c.steps[i];
    string body = TextFact(s.fact);
    if (s.chain.size() > 2) {
      string ch;
      for (size_t j = 0; j < s.chain.size(); j++) {
        string t = TextTerm(s.chain[j]);
        if (j == 0 || t != TextTerm(s.chain[j - 1])) ch += (ch.empty() ? "" : " = ") + t;
      }
      body = ch + (ch == body ? "" : ", hence " + body);
    }
    o << "  " << i + 1 << ". " << body << " (by " << (s.merged ? s.how : "lemma " + s.how);
    for (size_t j = 0; j < s.cites.size(); j++) o << (j ? ", " : ", from ") << "(" << s.cites[j] << ")";
    o << ")" << endl;
  }
  o << "  This is the statement of the theorem. (QED)" << endl;
  return o.str();
}

// ---------------------------------------------------------------------------------------

string CondenseCLProof(Theory &T, const CLProof &proof, CondensedLaTeX &latex, string &text, string &msg) {
  adglibgeoprover::Proof gp;
  string e = CLProofToGeoProof(T, proof, gp);
  if (!e.empty()) return e;
  gp.name = proof.GetTheoremName();
  gp.author = "Larus prover";
  try {
    CProof cp;
    e = adglibgeoprover::condense::condense(gp, cp);
    if (!e.empty()) return e;
    msg = gp.name + ": " + to_string(cp.fullSteps) + " steps -> " + to_string(cp.steps.size());
    latex.statement = adglibgeoprover::latex::condensedPremisesAndGoal(gp, cp);
    latex.lemmas = adglibgeoprover::latex::condensedLemmas(gp, cp);
    latex.steps = adglibgeoprover::latex::condensedSteps(cp);
    text = CondensedText(cp);
    return "";
  } catch (const exception &ex) {
    return string("error: ") + ex.what();
  }
}

// ---------------------------------------------------------------------------------------

// in the TikZ figure, a label $<letters><digits>$ (such as the auxiliary points P1, P2, ...) becomes
// $<letters>_{<digits>}$, as the points are shown in the proofs
static void RelabelAux(const string &f) {
  string s = adglibgeoprover::fig::readAll(f), r;
  for (size_t i = 0; i < s.size();) {
    if (s[i] == '$') {
      size_t j = i + 1;
      while (j < s.size() && isalpha((unsigned char)s[j])) j++;
      size_t k = j;
      while (k < s.size() && isdigit((unsigned char)s[k])) k++;
      if (j > i + 1 && k > j && k < s.size() && s[k] == '$') {
        r += s.substr(i, j - i) + "_{" + s.substr(j, k - j) + "}$";
        i = k + 1;
        continue;
      }
    }
    r += s[i++];
  }
  if (r != s) { ofstream o(f); o << r; }
}

// ---------------------------------------------------------------------------------------

// dir/<x>.gcl -> dir/<x>.tkz by gclc; "" or the reason
static string FigureToTikZ(const string &dir, const string &gclFile) {
  using adglibgeoprover::fig::q;
  string log = gclFile.substr(0, gclFile.size() - 4) + "_gclc.log";
  string tkz = dir + "/" + gclFile.substr(0, gclFile.size() - 4) + ".tkz";
  adglibgeoprover::fig::sh("cd " + q(dir) + " && gclc " + q(gclFile) + " -tikz > " + q(log) + " 2>&1");
  if (adglibgeoprover::fig::fsize(tkz) <= 0) return "gclc did not draw " + gclFile;
  RelabelAux(tkz);
  return "";
}

// ---------------------------------------------------------------------------------------

string PrepareIllustrations(Theory &T, const CLProof &proof, bool figureMade, Illustrations &illustrations) {
  using adglibgeoprover::fig::fsize;
  using adglibgeoprover::fig::readAll;
  string rel = FigureDir(proof.GetTheoremName()), dir = OUTPUT_FOLDER + rel, report;
  string file = dir + "/" + CONJECTURE;
  mkdir(OUTPUT_FOLDER.c_str(), 0755);
  mkdir(dir.c_str(), 0755);
  if (!figureMade && fsize(file + "_premises.gcl") < 0) {
    adglibgeoprover::GeoOptions options;
    options.figDir = dir;
    options.figOnly = true;
    options.figRules = GeoFigRules();
    string e;
    adglibgeoprover::GeoResult r = RunGeo(GeoInputs(nullptr, proof), options, e);
    if (e.empty()) e = r.figureError;
    if (!e.empty()) report += "figure: " + e + "; ";
  }
  if (fsize(file + "_statement.tex") >= 0) illustrations.statement = readAll(file + "_statement.tex");
  if (fsize(file + "_premises.gcl") >= 0) {
    string e = FigureToTikZ(dir, CONJECTURE + "_premises.gcl");
    if (e.empty()) illustrations.premisesTikZ = rel + "/" + CONJECTURE + "_premises.tkz";
    report += "figure of the premises: " + (e.empty() ? "ok" : e) + "; ";
  } else
    report += "no figure of the premises; ";
  // the proof illustration (with the drawing procedures predicates.gcl)
  if (!illustrations.premisesTikZ.empty()) {
    adglibgeoprover::Proof gp;
    string e = CLProofToGeoProof(T, proof, gp);
    if (e.empty()) {
      ofstream(dir + "/predicates.gcl") << adglibgeoprover::RuleFiles().at("predicates.gcl");
      adglibgeoprover::THE_PROOF = gp;
      adglibgeoprover::HAVE_PROOF = true;
      if (!adglibgeoprover::fig::proofFigure(dir, CONJECTURE)) e = "no figure of the premises";
    }
    if (e.empty()) e = FigureToTikZ(dir, CONJECTURE + "_proof.gcl");
    if (e.empty()) illustrations.proofTikZ = rel + "/" + CONJECTURE + "_proof.tkz";
    report += "proof illustration: " + (e.empty() ? "ok" : e);
  }
  return report + " (" + dir + ")";
}
