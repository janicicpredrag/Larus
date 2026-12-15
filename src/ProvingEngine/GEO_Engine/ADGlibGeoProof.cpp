// ADGlibGeoProof.cpp: a proof as data (terms and facts are trees of names; the points of the theorem are the
// constants p_<x>).

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "ADGlibGeoProof.h"
#include "ADGLib_signature.h"

namespace adglibgeoprover {

Proof THE_PROOF; bool HAVE_PROOF = false;   // the proof found in this run (used by the pipeline)
string (*PROOF_EXPORT)(const Proof& P, const string& file) = nullptr;

// ---------------------------------------------------------------------------------------


// ---------------------------------------------------------------------------------------

PT ptApp(const string& f, vector<PT> a) { PT t; t.atom = false; t.s = f; t.a = std::move(a); return t; }

// ---------------------------------------------------------------------------------------

string ptStr(const PT& t) { if (t.atom) return t.s; string r = t.s + "("; for (size_t i = 0; i < t.a.size(); i++) r += (i ? "," : "") + ptStr(t.a[i]); return r + ")"; }

// ---------------------------------------------------------------------------------------

string fcStr(const Fc& f) {   // a canonical text of a fact (to identify the same fact)
    if (f.p == "=" && f.a.size() == 2) return ptStr(f.a[0]) + "=" + ptStr(f.a[1]);
    string r = f.p + "("; for (size_t i = 0; i < f.a.size(); i++) r += (i ? "," : "") + ptStr(f.a[i]); return r + ")";
}

// ---------------------------------------------------------------------------------------

PT ptSubst(const PT& t, const map<string, PT>& m) {
    if (t.atom) { auto it = m.find(t.s); return it == m.end() ? t : it->second; }
    PT r = t; for (auto& x : r.a) x = ptSubst(x, m); return r;
}

// ---------------------------------------------------------------------------------------

Fc fcSubst(const Fc& f, const map<string, PT>& m) { Fc g = f; for (auto& x : g.a) x = ptSubst(x, m); return g; }

// ---------------------------------------------------------------------------------------

// from the parsed input formulas (FormP): terms, literals, and a lemma's hypotheses and conclusions
PT ptOf(const TermP& t) { PT r; r.s = t->name; if (!t->args.empty()) { r.atom = false; for (auto& a : t->args) r.a.push_back(ptOf(a)); } return r; }

// ---------------------------------------------------------------------------------------

bool fcOf(const FormP& f, Fc& r) {
    if (f->kind == "atom") { r.p = f->pred; r.a.clear(); for (auto& a : f->args) r.a.push_back(ptOf(a)); return true; }
    if (f->kind == "eq") { r.p = "="; r.a = {ptOf(f->args[0]), ptOf(f->args[1])}; return true; }
    if (f->kind == "not" && f->sub[0]->kind == "eq") { r.p = string(NEG_EQ); r.a = {ptOf(f->sub[0]->args[0]), ptOf(f->sub[0]->args[1])}; return true; }
    if (f->kind == "not" && f->sub[0]->kind == "atom") { fcOf(f->sub[0], r); r.p = string(NEG_PREFIX) + r.p; return true; }
    return false;
}

// ---------------------------------------------------------------------------------------

void fcsOf(const FormP& f, vector<Fc>& out, bool& disj) {   // the facts of a conjunction (of disjunctions, existentials)
    if (f->kind == "and") { for (auto& g : f->sub) fcsOf(g, out, disj); return; }
    if (f->kind == "or") { disj = true; for (auto& g : f->sub) fcsOf(g, out, disj); return; }
    if (f->kind == "ex" || f->kind == "all") { fcsOf(f->sub[0], out, disj); return; }
    Fc x; if (fcOf(f, x)) out.push_back(x);
}

// ---------------------------------------------------------------------------------------

void itemOf(const FormP& f0, PItem& it) {
    FormP f = f0; while (f->kind == "all" || f->kind == "ex") f = f->sub[0];
    bool d = false;
    if (f->kind == "imp") { it.imp = true; fcsOf(f->sub[0], it.hyps, d); d = false; fcsOf(f->sub[1], it.concl, d); it.disj = d; }
    else { fcsOf(f, it.concl, d); it.disj = d; }
}

namespace latex {

// ---------------------------------------------------------------------------------------

bool isW(char c) { return isalnum((unsigned char)c) || c == '_'; }

// ---------------------------------------------------------------------------------------

bool allDigits(const string& s) { return !s.empty() && s.find_first_not_of("0123456789") == string::npos; }

// ---------------------------------------------------------------------------------------

string replaceAll(string s, const string& a, const string& b) { for (size_t p = 0; (p = s.find(a, p)) != string::npos; p += b.size()) s.replace(p, a.size(), b); return s; }

// ---------------------------------------------------------------------------------------

string esc(const string& s) { return replaceAll(s, "_", "\\_"); }

// ---------------------------------------------------------------------------------------

string formula(const FormP& f, bool top) {   // an axiom
    auto term = [&](const TermP& t, auto&& self) -> string { if (t->args.empty()) return t->name; string s = t->name + "(";
        for (size_t i = 0; i < t->args.size(); i++) { s += (i ? ", " : "") + self(t->args[i], self); } return s + ")"; };
    if (f->kind == "all") { string q; FormP g = f; while (g->kind == "all") { for (auto& v : g->vars) q += "\\forall " + v + " \\; "; g = g->sub[0]; }
        return q + "( " + formula(g, false) + "\\;)"; }
    if (f->kind == "ex") { string q; for (auto& v : f->vars) q += "\\exists " + v + " \\; "; return q + "( " + formula(f->sub[0], false) + " )"; }
    if (f->kind == "imp") return formula(f->sub[0], false) + " \\Rightarrow " + formula(f->sub[1], false);
    if (f->kind == "and" || f->kind == "or") { string s; for (size_t i = 0; i < f->sub.size(); i++) s += (i ? (f->kind == "and" ? "\\wedge " : " \\vee ") : "") + formula(f->sub[i], false); return s; }
    if (f->kind == "eq") return esc(term(f->args[0], term) + " = " + term(f->args[1], term)) + (top ? "\\;" : "");
    if (f->kind == "atom" && f->pred == "not__eq" && f->args.size() == 2)   // negations as in the input
        return esc(term(f->args[0], term)) + " \\neq " + esc(term(f->args[1], term)) + (top ? "\\;" : "");
    if (f->kind == "atom" && f->pred.compare(0, 5, "not__") == 0) {
        auto g = make_shared<Formula>(*f); g->pred = f->pred.substr(5); return "\\neg " + formula(g, top); }
    if (f->kind == "atom") { string s = f->pred + "("; for (size_t i = 0; i < f->args.size(); i++) s += (i ? ", " : "") + term(f->args[i], term);
        return esc(f->args.empty() ? f->pred : s + ")") + (top ? "\\;" : ""); }
    if (f->kind == "true") { return "\\top"; } if (f->kind == "false") return "\\bot";
    return f->kind;
}

// ---------------------------------------------------------------------------------------

// the beginning of a LaTeX document of a proof
string header(const Proof& P, const string& author) {
    return "\\documentclass{article}\n\\usepackage{argoclp}\n\\usepackage{tikz}\n\\usepackage{fancyvrb}\n\\usepackage{amssymb}\n\n\\newtheorem{theorem}{Theorem}\n\n\\begin{document}\n\n"
           "\\title{Proof of theorem ,," + esc(P.name) + "``}\n\\author{" + author + "}\n\\maketitle\n\n\\noindent \n";
}

}   // namespace latex

}   // namespace adglibgeoprover
