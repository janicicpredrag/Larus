// ADGlibProof.cpp: a proof as data (terms and facts are trees of names; the points of the theorem are the
// constants p_<x>).

#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "ADGlibProof.h"
#include "ADGlibSignature.h"

namespace adglib {

// ---------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------

// ---- terms

ProofTerm ProofTerm::application(const string& f, vector<ProofTerm> args) {
    ProofTerm t;
    t.isAtom = false;
    t.symbol = f;
    t.args = std::move(args);
    return t;
}

ProofTerm ProofTerm::fromInput(const TermP& t) {
    ProofTerm r;
    r.symbol = t->name;
    if (!t->args.empty()) {
        r.isAtom = false;
        for (auto& a : t->args) r.args.push_back(fromInput(a));
    }
    return r;
}

string ProofTerm::text() const {
    if (isAtom) return symbol;
    string r = symbol + "(";
    for (size_t i = 0; i < args.size(); i++) r += (i ? "," : "") + args[i].text();
    return r + ")";
}

ProofTerm ProofTerm::substitute(const map<string, ProofTerm>& m) const {
    if (isAtom) {
        auto it = m.find(symbol);
        return it == m.end() ? *this : it->second;
    }
    ProofTerm r = *this;
    for (auto& x : r.args) x = x.substitute(m);
    return r;
}

// ---- facts

string ProofFact::key() const {
    if (predicate == "=" && args.size() == 2) return args[0].text() + "=" + args[1].text();
    string r = predicate + "(";
    for (size_t i = 0; i < args.size(); i++) r += (i ? "," : "") + args[i].text();
    return r + ")";
}

ProofFact ProofFact::substitute(const map<string, ProofTerm>& m) const {
    ProofFact g = *this;
    for (auto& x : g.args) x = x.substitute(m);
    return g;
}

bool ProofFact::fromInput(const FormP& f, ProofFact& r) {
    using T = ProofTerm;
    if (f->kind == "atom") {
        r.predicate = f->pred;
        r.args.clear();
        for (auto& a : f->args) r.args.push_back(T::fromInput(a));
        return true;
    }
    if (f->kind == "eq") {
        r.predicate = "=";
        r.args = {T::fromInput(f->args[0]), T::fromInput(f->args[1])};
        return true;
    }
    if (f->kind == "not" && f->sub[0]->kind == "eq") {
        r.predicate = string(NEG_EQ);
        r.args = {T::fromInput(f->sub[0]->args[0]), T::fromInput(f->sub[0]->args[1])};
        return true;
    }
    if (f->kind == "not" && f->sub[0]->kind == "atom") {
        fromInput(f->sub[0], r);
        r.predicate = string(NEG_PREFIX) + r.predicate;
        return true;
    }
    return false;
}

void ProofFact::fromInput(const FormP& f, vector<ProofFact>& out, bool& disjunctive) {
    if (f->kind == "and") {
        for (auto& g : f->sub) fromInput(g, out, disjunctive);
        return;
    }
    if (f->kind == "or") {
        disjunctive = true;
        for (auto& g : f->sub) fromInput(g, out, disjunctive);
        return;
    }
    if (f->kind == "ex" || f->kind == "all") {
        fromInput(f->sub[0], out, disjunctive);
        return;
    }
    ProofFact x;
    if (fromInput(f, x)) out.push_back(x);
}

// ---- the proof

vector<ProofFact> Proof::premiseFacts() const {
    vector<ProofFact> r;
    for (auto& it : lemmas)
        if (it.isPremise) r.insert(r.end(), it.conclusions.begin(), it.conclusions.end());
    return r;
}

set<string> Proof::usedLemmaNames() const {
    set<string> used;
    for (auto& st : steps) {
        used.insert(st.lemma);
        if (!st.baseLemma.empty()) used.insert(st.baseLemma);
    }
    return used;
}

const ProofLemma* Proof::lemma(const string& name) const {
    for (auto& it : lemmas)
        if (it.name == name) return &it;
    return nullptr;
}

int Proof::stepOf(const ProofFact& f) const {
    string k = f.key();
    for (size_t i = 0; i < steps.size(); i++)
        if (steps[i].fact.key() == k) return (int)i;
    return -1;
}

string Proof::latexHeader(const string& author) const {
    return "\\documentclass{article}\n\\usepackage{argoclp}\n\\usepackage{tikz}\n\\usepackage{fancyvrb}\n\\usepackage{"
           "amssymb}\n\n\\newtheorem{theorem}{Theorem}\n\n\\begin{document}\n\n"
           "\\title{Proof of theorem ,," +
           latex::esc(name) + "``}\n\\author{" + author + "}\n\\maketitle\n\n\\noindent \n";
}

bool Proof::isPremiseName(const string& n) {
    return n.size() > 2 && n[0] == 'h' && n[1] == '_' && isdigit((unsigned char)n[2]);
}

// ---- lemmas

void ProofLemma::readFrom(const FormP& f0) {
    FormP f = f0;
    while (f->kind == "all" || f->kind == "ex") f = f->sub[0];
    bool d = false;
    if (f->kind == "imp") {
        isImplication = true;
        ProofFact::fromInput(f->sub[0], premises, d);
        d = false;
        ProofFact::fromInput(f->sub[1], conclusions, d);
        isDisjunctive = d;
    } else {
        ProofFact::fromInput(f, conclusions, d);
        isDisjunctive = d;
    }
}

namespace latex {

// ---------------------------------------------------------------------------------------

bool isWordChar(char c) {
    return isalnum((unsigned char)c) || c == '_';
}

// ---------------------------------------------------------------------------------------

bool allDigits(const string& s) {
    return !s.empty() && s.find_first_not_of("0123456789") == string::npos;
}

// ---------------------------------------------------------------------------------------

string replaceAll(string s, const string& a, const string& b) {
    for (size_t p = 0; (p = s.find(a, p)) != string::npos; p += b.size()) s.replace(p, a.size(), b);
    return s;
}

// ---------------------------------------------------------------------------------------

string esc(const string& s) {
    return replaceAll(s, "_", "\\_");
}

// ---------------------------------------------------------------------------------------

string formula(const FormP& f, bool top) {   // an axiom
    auto term = [&](const TermP& t, auto&& self) -> string {
        if (t->args.empty()) return t->name;
        string s = t->name + "(";
        for (size_t i = 0; i < t->args.size(); i++) {
            s += (i ? ", " : "") + self(t->args[i], self);
        }
        return s + ")";
    };
    if (f->kind == "all") {
        string q;
        FormP g = f;
        while (g->kind == "all") {
            for (auto& v : g->vars) q += "\\forall " + v + " \\; ";
            g = g->sub[0];
        }
        return q + "( " + formula(g, false) + "\\;)";
    }
    if (f->kind == "ex") {
        string q;
        for (auto& v : f->vars) q += "\\exists " + v + " \\; ";
        return q + "( " + formula(f->sub[0], false) + " )";
    }
    if (f->kind == "imp") return formula(f->sub[0], false) + " \\Rightarrow " + formula(f->sub[1], false);
    if (f->kind == "and" || f->kind == "or") {
        string s;
        for (size_t i = 0; i < f->sub.size(); i++)
            s += (i ? (f->kind == "and" ? "\\wedge " : " \\vee ") : "") + formula(f->sub[i], false);
        return s;
    }
    if (f->kind == "eq") return esc(term(f->args[0], term) + " = " + term(f->args[1], term)) + (top ? "\\;" : "");
    if (f->kind == "atom" && f->pred == "not__eq" && f->args.size() == 2)   // negations as in the input
        return esc(term(f->args[0], term)) + " \\neq " + esc(term(f->args[1], term)) + (top ? "\\;" : "");
    if (f->kind == "atom" && f->pred.compare(0, 5, "not__") == 0) {
        auto g = make_shared<Formula>(*f);
        g->pred = f->pred.substr(5);
        return "\\neg " + formula(g, top);
    }
    if (f->kind == "atom") {
        string s = f->pred + "(";
        for (size_t i = 0; i < f->args.size(); i++) s += (i ? ", " : "") + term(f->args[i], term);
        return esc(f->args.empty() ? f->pred : s + ")") + (top ? "\\;" : "");
    }
    if (f->kind == "true") {
        return "\\top";
    }
    if (f->kind == "false") return "\\bot";
    return f->kind;
}

// ---------------------------------------------------------------------------------------

}   // namespace latex

}   // namespace adglib
