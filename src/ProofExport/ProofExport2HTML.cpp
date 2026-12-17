#include "ProofExport2HTML.h"
#include "CLProof/CLProof.h"
#include "CLTheory/Formula.h"
#include <cctype>
#include <string>
#include <fstream>
#include <sstream>
#include <cstdlib>

// ---------------------------------------------------------------------------------

string ProofExport2HTML::escape(const string &s) {
  string r;
  for (char c : s) {
    switch (c) {
    case '&': r += "&amp;"; break;
    case '<': r += "&lt;"; break;
    case '>': r += "&gt;"; break;
    case '"': r += "&quot;"; break;
    default: r += c;
    }
  }
  return r;
}

// ---------------------------------------------------------------------------------

// the LaTeX of the statement in words (GeoProofPresentation): text commands, math symbols and subscripts
string ProofExport2HTML::LaTeXToHTML(const string &s) {
  static const map<string, string> symbols = {
      {"perp", "&perp;"}, {"parallel", "&#8741;"}, {"nparallel", "&#8742;"}, {"neq", "&ne;"}, {"ne", "&ne;"},
      {"angle", "&ang;"}, {"circ", "&deg;"}, {"cdot", "&middot;"}, {"times", "&times;"}, {"le", "&le;"},
      {"ge", "&ge;"}, {"triangle", "&#9651;"}, {"in", "&isin;"}, {"noindent", ""}, {"quad", " "}, {"s", ""}};
  static const map<string, pair<string, string>> wrappers = {
      {"textbf", {"<strong>", "</strong>"}}, {"emph", {"<em>", "</em>"}}, {"textit", {"<em>", "</em>"}},
      {"texttt", {"<code>", "</code>"}},     {"mathit", {"<i>", "</i>"}},  {"mathrm", {"", ""}},
      {"text", {"", ""}}};
  // the argument {...} that starts at s[i] (or the single character there); i moves past it
  auto argument = [&](size_t &i) {
    if (i < s.size() && s[i] == '{') {
      int depth = 1;
      size_t start = ++i;
      while (i < s.size() && depth > 0) {
        if (s[i] == '{') depth++;
        else if (s[i] == '}') depth--;
        i++;
      }
      return s.substr(start, i - start - 1);
    }
    return i < s.size() ? s.substr(i++, 1) : string();
  };
  string r;
  bool math = false;
  for (size_t i = 0; i < s.size();) {
    char ch = s[i];
    if (ch == '$') {
      r += math ? "</span>" : "<span class=\"math\">";
      math = !math;
      i++;
    } else if (ch == '\\' && i + 1 < s.size() && s[i + 1] == '\\') {
      r += "<br>";
      i += 2;
    } else if (ch == '\\' && i + 1 < s.size() && !isalpha((unsigned char)s[i + 1])) {
      r += escape(string(1, s[i + 1]));   // \{ \} \% ...
      i += 2;
    } else if (ch == '\\') {
      size_t j = i + 1;
      while (j < s.size() && isalpha((unsigned char)s[j])) j++;
      string cmd = s.substr(i + 1, j - i - 1);
      i = j;
      if (symbols.count(cmd))
        r += symbols.at(cmd);
      else if (wrappers.count(cmd))
        r += wrappers.at(cmd).first + LaTeXToHTML(argument(i)) + wrappers.at(cmd).second;
      else if (cmd == "frac") {
        string a = argument(i), b = argument(i);
        r += LaTeXToHTML(a) + "/" + LaTeXToHTML(b);
      } else
        r += escape(cmd);
    } else if (ch == '_' || ch == '^') {
      i++;
      string a = argument(i);
      if (ch == '^' && a == "\\circ")
        r += "&deg;";
      else
        r += (ch == '_' ? "<sub>" : "<sup>") + LaTeXToHTML(a) + (ch == '_' ? "</sub>" : "</sup>");
    } else if (ch == '{' || ch == '}' || ch == '~') {
      if (ch == '~') r += "&nbsp;";
      i++;
    } else {
      r += escape(string(1, ch));
      i++;
    }
  }
  if (math) r += "</span>";
  return r;
}

// ---------------------------------------------------------------------------------

// proofs/<dir>/<x>.tkz -> the SVG drawn by gclc from proofs/<dir>/<x>.gcl, ready to be put in the page; "" if none
string ProofExport2HTML::FigureSVG(const string &tikzFile) {
  if (tikzFile.size() < 4) return "";
  string path = OUTPUT_FOLDER + tikzFile.substr(0, tikzFile.size() - 4);
  size_t slash = path.rfind('/');
  string dir = path.substr(0, slash), name = path.substr(slash + 1);
  auto quoted = [](const string &x) {
    string q = "'";
    for (char ch : x) q += ch == '\'' ? string("'\\''") : string(1, ch);
    return q + "'";
  };
  string cmd = "cd " + quoted(dir) + " && gclc " + quoted(name + ".gcl") + " -svg > " + quoted(name + "_svg.log") + " 2>&1";
  if (system(cmd.c_str()) != 0) return "";
  ifstream in(path + ".svg");
  if (!in.good()) return "";
  stringstream buf;
  buf << in.rdbuf();
  string svg = buf.str();
  size_t start = svg.find("<svg");
  if (start == string::npos) return "";
  svg = svg.substr(start);
  // the size comes from the page (CSS), the drawing keeps its viewBox
  size_t end = svg.find('>');
  string tag = svg.substr(0, end);
  for (const string attr : {"width=\"", "height=\""}) {
    size_t a = tag.find(attr);
    if (a != string::npos) {
      size_t b = tag.find('"', a + attr.size());
      tag.erase(a, b - a + 1);
    }
  }
  return tag + " class=\"figure\" role=\"img\"" + svg.substr(end);
}

// ---------------------------------------------------------------------------------

void ProofExport2HTML::OutputFigure(ofstream &outfile, const string &tikzFile, const string &caption) {
  if (tikzFile.empty()) return;
  string svg = FigureSVG(tikzFile);
  if (svg.empty()) {
    outfile << "<p class=\"just\">(" << escape(caption) << ": gclc could not draw it as SVG.)</p>\n";
    return;
  }
  outfile << "<figure>\n" << svg << "\n<figcaption>" << escape(caption) << "</figcaption>\n</figure>\n";
}

// ---------------------------------------------------------------------------------

void ProofExport2HTML::modifyWitnessName(string w) {
  string s = "w";
  unsigned counter = mWitnesses.size();
  while (mSymbolsTaken.find(s) != mSymbolsTaken.end())
    s = "w" + to_string(counter++);
  mWitnesses[w] = s;
  mSymbolsTaken.insert(s);
}

// ---------------------------------------------------------------------------------

string ProofExport2HTML::beautify(string w) {
  if (mWitnesses.find(w) != mWitnesses.end())
    return escape(mWitnesses.find(w)->second);
  if (mPointConstants.empty())
    return escape(w);
  // the points' constants, also inside terms: each identifier that is a point's constant -> the variable (p_a -> A)
  string r, id;
  auto flush = [&]() {
    auto it = mPointConstants.find(id);
    if (it != mPointConstants.end()) {
      string s = it->second.substr(2);
      for (char &c : s) c = (char)toupper((unsigned char)c);
      r += s;
    } else
      r += id;
    id.clear();
  };
  for (char c : w) {
    if (isalnum((unsigned char)c) || c == '_') id += c;
    else { flush(); r += c; }
  }
  flush();
  return escape(r);
}

// ---------------------------------------------------------------------------------

void ProofExport2HTML::OutputCLFormula(ofstream & /*outfile*/, const CLFormula & /*cl*/,
                                       const string & /*name*/) {}

// ---------------------------------------------------------------------------------

void ProofExport2HTML::OutputFact(ofstream &outfile, const Fact &f) {
  if (f.GetName() == "false" || f.GetName() == sBOT) {
    outfile << "&perp;";
    return;
  }
  if (f.GetName() == "true" || f.GetName() == sTOP) {
    outfile << "&top;";
    return;
  }
  outfile << "<span class=\"fact\">";
  if (f.GetName() == EQ_NATIVE_NAME)
    outfile << beautify(f.GetArg(0).ToTPTPString()) << " = " << beautify(f.GetArg(1).ToTPTPString());
  else if (f.GetName() == PREFIX_NEGATED + EQ_NATIVE_NAME)
    outfile << beautify(f.GetArg(0).ToTPTPString()) << " &ne; " << beautify(f.GetArg(1).ToTPTPString());
  else {
    size_t ns = PREFIX_NEGATED.size();
    if (f.GetName().find(PREFIX_NEGATED) == 0)
      outfile << "&not;<span class=\"pred\">" << escape(f.GetName().substr(ns)) << "</span>";
    else
      outfile << "<span class=\"pred\">" << escape(f.GetName()) << "</span>";
    if (f.GetArity() > 0) {
      outfile << "(";
      for (size_t i = 0; i < f.GetArity(); i++) {
        outfile << beautify(f.GetArg(i).ToTPTPString());
        if (i + 1 < f.GetArity())
          outfile << ", ";
      }
      outfile << ")";
    }
  }
  outfile << "</span>";
}

// ---------------------------------------------------------------------------------

void ProofExport2HTML::OutputImplication(ofstream &outfile) { outfile << " &rArr; "; }
void ProofExport2HTML::OutputAnd(ofstream &outfile) { outfile << " &and; "; }
void ProofExport2HTML::OutputOr(ofstream &outfile) { outfile << " &or; "; }

// ---------------------------------------------------------------------------------

void ProofExport2HTML::OutputPrologue(ofstream &outfile, Theory &T, const CLProof &p,
                                      proverParams & /*params*/) {
  mSymbolsTaken = T.mOccuringPredicateSymbols;
  for (const string &c : T.mConstants)
    mSymbolsTaken.insert(c);
  for (const string &c : T.mConstantsPermissible)
    mSymbolsTaken.insert(c);

  string title = escape(p.GetTheoremName());
  outfile << "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
          << "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
          << "<title>Proof of " << title << "</title>\n"
          << "<style>\n"
          << "body { font-family: system-ui, sans-serif; max-width: 60rem; margin: 2rem auto; padding: 0 1rem;"
             " line-height: 1.5; color: #1d1d1f; }\n"
          << "h1 { font-size: 1.5rem; } h2 { font-size: 1.15rem; margin-top: 1.5rem; }\n"
          << ".fact { font-family: ui-monospace, Menlo, monospace; font-size: 0.95em; }\n"
          << ".pred { color: #0b5cad; }\n"
          << "ol.steps { padding-left: 1.5rem; } ol.steps > li { margin: 0.25rem 0; }\n"
          << ".just { color: #6e6e73; font-size: 0.9em; }\n"
          << ".axiom { font-weight: 600; }\n"
          << "details.case { border-left: 3px solid #d2d2d7; padding-left: 0.75rem; margin: 0.4rem 0; }\n"
          << "details.case > summary { cursor: pointer; font-weight: 600; }\n"
          << ".qed { color: #1a7f37; font-weight: 600; }\n"
          << "pre.condensed { background: #f5f5f7; padding: 0.75rem; white-space: pre-wrap; }\n"
          << "figure { margin: 1rem 0; text-align: center; }\n"
          << "svg.figure { width: 100%; max-width: 28rem; height: auto; background: #fff; border: 1px solid #d2d2d7;"
             " border-radius: 6px; }\n"
          << "figcaption { color: #6e6e73; font-size: 0.9em; }\n"
          << ".math { font-style: italic; } .statement { background: #f5f5f7; padding: 0.75rem; border-radius: 6px; }\n"
          << "@media (prefers-color-scheme: dark) { body { background: #1d1d1f; color: #f5f5f7; }"
             " .pred { color: #6cb6ff; } pre.condensed, .statement { background: #2c2c2e; } }\n"
          << "</style>\n</head>\n<body>\n";
  outfile << "<h1>Proof of theorem " << title << "</h1>\n";

  DNFFormula fout;
  Fact factout;
  map<string, string> inst = p.GetInstantiation();
  ConjunctionFormula cf = p.GetTheorem().GetPremises();

  outfile << "<h2>Statement</h2>\n";
  if (!mIllustrations.statement.empty())
    outfile << "<p class=\"statement\">" << LaTeXToHTML(mIllustrations.statement) << "</p>\n";
  OutputFigure(outfile, mIllustrations.premisesTikZ, "Figure of the premises");
  outfile << "<p>";
  unsigned nUniv = p.GetTheorem().GetNumOfUnivVars();
  if (nUniv > 0) {
    outfile << "Consider" << (nUniv == 1 ? " an" : "") << " arbitrary ";
    for (unsigned i = 0; i < nUniv; i++) {
      outfile << "<span class=\"fact\">" << beautify(inst.find(p.GetTheorem().GetUnivVar(i))->second) << "</span>";
      if (i + 1 != nUniv)
        outfile << ", ";
    }
    outfile << (cf.GetSize() > 0 ? " such that:" : ".");
  } else if (cf.GetSize() > 0)
    outfile << "The assumptions are:";
  outfile << "</p>\n";
  if (cf.GetSize() > 0) {
    outfile << "<ol start=\"0\">\n";
    for (unsigned i = 0; i < cf.GetSize(); i++) {
      outfile << "<li>";
      T.InstantiateFact(p.GetTheorem(), cf.GetElement(i), inst, factout, false);
      OutputFact(outfile, factout);
      outfile << "</li>\n";
    }
    outfile << "</ol>\n";
  }

  outfile << "<p>The following should be proved: ";
  T.InstantiateGoal(p.GetTheorem(), inst, fout, false);
  for (unsigned i = 0; i < p.GetTheorem().GetNumOfExistVars(); i++)
    outfile << "&exist;" << escape(p.GetTheorem().GetExistVar(i)) << " ";
  OutputDNF(outfile, fout);
  outfile << "</p>\n";

  if (p.NumOfAssumptions() > cf.GetSize()) {
    outfile << "<h2>Abducts found</h2>\n<ol start=\"" << cf.GetSize() << "\">\n";
    for (size_t i = cf.GetSize(); i < p.NumOfAssumptions(); i++) {
      outfile << "<li>";
      OutputDNF(outfile, p.GetCLAssumption(i));
      outfile << "</li>\n";
    }
    outfile << "</ol>\n";
  }
  if (!mCondensed.empty())   // the condensed proof first (ADGlib conjectures)
    outfile << "<h2>Condensed proof</h2>\n<pre class=\"condensed\">" << escape(mCondensed) << "</pre>\n";
  OutputFigure(outfile, mIllustrations.proofTikZ, "Illustration of the proof");
  outfile << "<h2>" << (mCondensed.empty() ? "Proof" : "Complete proof") << "</h2>\n";
}

// ---------------------------------------------------------------------------------

void ProofExport2HTML::OutputEpilogue(ofstream &outfile) {
  outfile << "<p class=\"just\">Generated by Larus.</p>\n</body>\n</html>\n";
}

// ---------------------------------------------------------------------------------

void ProofExport2HTML::OutputProof(ofstream &outfile, const CLProof &p, unsigned level) {
  if (level > 0) {
    // a subproof: its assumption, as the title of a collapsible block
    outfile << "<details class=\"case\" open>\n<summary>" << mCaseLabel << " ";
    if (p.NumOfCLAssumptions() > 0) {
      for (size_t i = 0; i < p.NumOfCLAssumptions(); i++) {
        OutputDNF(outfile, p.GetCLAssumption(i));
        if (i + 1 < p.NumOfCLAssumptions())
          outfile << ", ";
      }
    } else {
      for (size_t i = 0; i < p.NumOfAssumptions(); i++) {
        OutputFact(outfile, p.GetAssumption(i));
        if (i + 1 < p.NumOfAssumptions())
          outfile << ", ";
      }
    }
    outfile << ":</summary>\n";
  }
  outfile << "<ol class=\"steps\">\n";

  for (size_t i = 0; i < (size_t)p.NumOfMPs(); i++) {
    const auto &mp = p.GetMP(i);
    outfile << "<li>";
    const vector<pair<string, string>> &new_witnesses = mp.new_witnesses;
    if (!new_witnesses.empty()) {
      outfile << "Let ";
      for (size_t j = 0; j < new_witnesses.size(); j++) {
        modifyWitnessName(new_witnesses[j].second);
        outfile << "<span class=\"fact\">" << beautify(new_witnesses[j].second) << "</span>";
        if (j + 1 != new_witnesses.size())
          outfile << ", ";
      }
      outfile << " be such that ";
    }
    OutputDNF(outfile, mp.conclusion);
    outfile << " <span class=\"just\">(";
    if (!mp.CLfrom.empty()) {
      outfile << "from ";
      for (size_t j = 0; j < mp.CLfrom.size(); j++) {
        OutputDNF(outfile, mp.CLfrom[j]);
        outfile << (j + 1 < mp.CLfrom.size() ? ", " : " ");
      }
    }
    outfile << "using axiom <span class=\"axiom\">" << escape(mp.axiomName) << "</span>";
    const vector<pair<string, string>> &instantiation = mp.instantiation;
    if (instantiation.size() > new_witnesses.size()) {
      outfile << "; instantiation: ";
      size_t n = instantiation.size() - new_witnesses.size();
      for (size_t j = 0; j < n; j++) {
        outfile << "<span class=\"fact\">" << SMT2Bracketed(beautify(instantiation[j].first)) << " &#8614; "
                << SMT2Bracketed(beautify(instantiation[j].second)) << "</span>";
        if (j + 1 != n)
          outfile << ", ";
      }
    }
    outfile << ")</span></li>\n";
  }
  OutputProofEndGeneric(outfile, p.GetProofEnd(), level);

  outfile << "</ol>\n";
  if (level > 0)
    outfile << "</details>\n";
}

// ---------------------------------------------------------------------------------

void ProofExport2HTML::OutputProofEnd(ofstream &outfile, const CaseSplit *cs, unsigned level) {
  outfile << "<li>Consider the cases:\n";
  for (size_t i = 0; i < cs->GetNumOfCases(); i++) {
    mCaseLabel = "Case " + to_string(i + 1) + ":";
    OutputProof(outfile, cs->GetSubproof(i), level + 1);
  }
  outfile << "<span class=\"qed\">Proved by case split.</span></li>\n";
}

// ---------------------------------------------------------------------------------

void ProofExport2HTML::OutputProofEnd(ofstream &outfile, const ByAssumption * /*ba*/,
                                      unsigned /*level*/) {
  outfile << "<li><span class=\"qed\">Proved by assumption.</span></li>\n";
}

// ---------------------------------------------------------------------------------

void ProofExport2HTML::OutputProofEnd(ofstream &outfile, const EFQ * /*efq*/, unsigned /*level*/) {
  outfile << "<li><span class=\"qed\">Contradiction.</span></li>\n";
}

// ---------------------------------------------------------------------------------

void ProofExport2HTML::OutputProofEnd(ofstream &outfile, const ByNegIntro *bni, unsigned level) {
  outfile << "<li>Proof by contradiction:\n";
  mCaseLabel = "Assume";
  OutputProof(outfile, bni->GetSubproof(), level + 1);
  outfile << "<span class=\"qed\">Hence the negation of ";
  OutputFact(outfile, bni->GetAssumption());
  outfile << " holds.</span></li>\n";
}
