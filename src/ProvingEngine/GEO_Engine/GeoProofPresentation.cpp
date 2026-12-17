// GeoProofPresentation.cpp (see GeoProofPresentation.h).
#include "ProvingEngine/GEO_Engine/GeoProofPresentation.h"
#include <cctype>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include "ProvingEngine/GEO_Engine/ADGlibGeoLarusProofConversion.h"
#include "ProvingEngine/GEO_Engine/ADGlibProverData.h"
#include "ProvingEngine/GEO_Engine/ADGlibProver.h"
#include "ProvingEngine/GEO_Engine/ADGlibProofCondensed.h"
#include "ProvingEngine/GEO_Engine/ADGlibSpecification2Diagram.h"

using adglib::CondensedProof;
using adglib::CondensedStep;
using adglib::ProofFact;
using adglib::ProofTerm;

// ---------------------------------------------------------------------------------------

static string TextTerm(const ProofTerm &t);

// ---------------------------------------------------------------------------------------

static string TextApp(const string &f, const vector<ProofTerm> &args) {
  string s = f + "(";
  for (size_t i = 0; i < args.size(); i++) s += (i ? ", " : "") + TextTerm(args[i]);
  return s + ")";
}

// ---------------------------------------------------------------------------------------

// the points p_x as X
static string TextTerm(const ProofTerm &t) {
  if (!t.isAtom) return TextApp(t.symbol, t.args);
  if (t.symbol.size() > 2 && t.symbol.compare(0, 2, "p_") == 0) {
    string u = t.symbol.substr(2);
    for (auto &c : u) c = (char)toupper((unsigned char)c);
    return u;
  }
  return t.symbol;
}

// ---------------------------------------------------------------------------------------

static string TextFact(const ProofFact &f) {
  if (f.predicate == "=" && f.args.size() == 2) return TextTerm(f.args[0]) + " = " + TextTerm(f.args[1]);
  if (f.predicate == "$false") return "false";
  return TextApp(f.predicate, f.args);
}

// ---------------------------------------------------------------------------------------

// the condensed proof as plain text
static string CondensedText(const CondensedProof &c) {
  ostringstream o;
  o << "Condensed proof (from the complete proof of " << c.fullSteps
    << " steps; non-degeneracy facts, symmetries and reformulations are omitted, equality reasoning is merged):" << endl;
  o << "Premises:";
  for (size_t j = 0; j < c.premises.size(); j++) o << (j ? ";" : "") << " (H" << j + 1 << ") " << TextFact(c.premises[j]);
  o << "." << endl;
  for (size_t i = 0; i < c.steps.size(); i++) {
    const CondensedStep &s = c.steps[i];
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

string GeoProofPresentation::Condense(CondensedLaTeX &latex, string &text, string &msg) {
  adglib::Proof gp;
  string e = CLProofToGeoProof(mTheory, mProof, gp);
  if (!e.empty()) return e;
  gp.name = mProof.GetTheoremName();
  gp.author = "Larus prover";
  try {
    CondensedProof cp;
    e = adglib::ProofCondenser(gp).condense(cp);
    if (!e.empty()) return e;
    msg = gp.name + ": " + to_string(cp.fullSteps) + " steps -> " + to_string(cp.steps.size());
    adglib::CondensedProofWriter writer(gp, cp);
    latex.statement = writer.premisesAndGoal();
    latex.lemmas = writer.lemmas();
    latex.steps = writer.steps();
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
  string s = adglib::fig::readFile(f), r;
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
  using adglib::fig::shellQuoted;
  string log = gclFile.substr(0, gclFile.size() - 4) + "_gclc.log";
  string tkz = dir + "/" + gclFile.substr(0, gclFile.size() - 4) + ".tkz";
  adglib::fig::runShell("cd " + shellQuoted(dir) + " && gclc " + shellQuoted(gclFile) + " -tikz > " + shellQuoted(log) + " 2>&1");
  if (adglib::fig::fileSize(tkz) <= 0) return "gclc did not draw " + gclFile;
  RelabelAux(tkz);
  return "";
}

// ---------------------------------------------------------------------------------------

string GeoProofPresentation::Illustrate(bool figureMade, Illustrations &illustrations) {
  using adglib::fig::fileSize;
  using adglib::fig::readFile;
  string rel = FigureDir(mProof.GetTheoremName()), dir = OUTPUT_FOLDER + rel, report;
  string file = dir + "/" + GEO_CONJECTURE;
  mkdir(OUTPUT_FOLDER.c_str(), 0755);
  mkdir(dir.c_str(), 0755);
  if (!figureMade && fileSize(file + "_premises.gcl") < 0) {
    adglib::GeoOptions options;
    options.figDir = dir;
    options.figOnly = true;
    options.figRules = GeoFigRules();
    string e;
    try {
      e = adglib::ADGlibProver(options).prove(GeoInputs(nullptr, mProof), GEO_CONJECTURE).figureError;
    } catch (const exception &ex) {
      e = ex.what();
    }
    if (!e.empty()) report += "figure: " + e + "; ";
  }
  if (fileSize(file + "_statement.tex") >= 0) illustrations.statement = readFile(file + "_statement.tex");
  if (fileSize(file + "_premises.gcl") >= 0) {
    string e = FigureToTikZ(dir, GEO_CONJECTURE + "_premises.gcl");
    if (e.empty()) illustrations.premisesTikZ = rel + "/" + GEO_CONJECTURE + "_premises.tkz";
    report += "figure of the premises: " + (e.empty() ? "ok" : e) + "; ";
  } else
    report += "no figure of the premises; ";
  // the proof illustration (with the drawing procedures predicates.gcl)
  if (!illustrations.premisesTikZ.empty()) {
    adglib::Proof gp;
    string e = CLProofToGeoProof(mTheory, mProof, gp);
    if (e.empty()) {
      ofstream(dir + "/predicates.gcl") << adglib::RuleFiles().at("predicates.gcl");
      if (!adglib::fig::ProofIllustration(gp, dir).write(GEO_CONJECTURE)) e = "no figure of the premises";
    }
    if (e.empty()) e = FigureToTikZ(dir, GEO_CONJECTURE + "_proof.gcl");
    if (e.empty()) illustrations.proofTikZ = rel + "/" + GEO_CONJECTURE + "_proof.tkz";
    report += "proof illustration: " + (e.empty() ? "ok" : e);
  }
  return report + " (" + dir + ")";
}
