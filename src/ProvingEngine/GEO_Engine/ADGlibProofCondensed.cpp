// ADGlibProofCondensed.cpp: the condensed proof, a port of our earlier Python condenser. Non-degeneracy facts
// and reformulations are hidden, equality reasoning is merged into chains a = b = c, other steps cite their lemma.
// Also: the proof in words (LaTeX). The input is the proof as data (Proof, ADGlibProof.h).

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include "ADGlibProofCondensed.h"
#include "ADGlibSignature.h"

namespace adglib {

using latex::allDigits;
using latex::esc;
using latex::isWordChar;
using latex::replaceAll;

// non-degeneracy facts: hidden in the condensed proof
static const set<string> NDG_PREDICATES = {string(NEG_EQ),       string(NEG_COLL),         string(NEG_COLL4),
                                           string(NONZERO),      string(SAME_ORIENTATION), string(NEG_PARALLEL),
                                           string(NEG_PERP),     string(SAME_BETWEENNESS), string(SAME_ANGLE_TYPE),
                                           string(OBTUSE),       string(ON_OPP_SIDES), string(ON_SAME_SIDE),     string(TRIANGLE)};

// =======================================================================================
// ProofNotation: terms and facts in words

// a point name as shown: the digits at its end as a subscript (G2 as G_{2}, P137 as P_{137}), so that names written
// one after the other (P_{2}G_{2}, a segment) are not ambiguous
string ProofNotation::shown(const string& s) {   // (TPTP variables may have underscores: X_A)
    size_t k = s.size();
    while (k > 0 && isdigit((unsigned char)s[k - 1])) k--;
    string name = replaceAll(s.substr(0, k), "_", "\\_");
    return k == 0 || k == s.size() ? name + s.substr(k) : name + "_{" + s.substr(k) + "}";
}

string ProofNotation::pointName(const ProofTerm& a) {
    if (!a.isAtom) return "";
    const string& s = a.symbol;
    if (s.size() > 2 && s.compare(0, 2, "p_") == 0 && all_of(s.begin() + 2, s.end(), isWordChar)) {
        string u = s.substr(2);
        for (auto& c : u) c = (char)toupper((unsigned char)c);
        return shown(u);
    }
    if (!s.empty() && isupper((unsigned char)s[0]) && all_of(s.begin(), s.end(), [](char c) {
            return isupper((unsigned char)c) || isdigit((unsigned char)c) || c == '_';
        }))
        return shown(s);
    return "";
}

string ProofNotation::inOrder(vector<string> ps) const {
    auto rank = [&](const string& x) {
        auto it = order.find(x);
        return it == order.end() ? 99 : it->second;
    };
    sort(ps.begin(), ps.end(), [&](const string& x, const string& y) {
        int a = rank(x), b = rank(y);
        return a != b ? a < b : x < y;
    });
    string r;
    for (auto& p : ps) r += p;
    return r;
}

bool ProofNotation::allPoints(const vector<ProofTerm>& a) {
    for (auto& x : a)
        if (ProofNotation::pointName(x).empty()) return false;
    return true;
}

string ProofNotation::term(const ProofTerm& t) const {
    if (t.isAtom) {
        string p = pointName(t);
        if (!p.empty()) return p;
        const string& s = t.symbol;
        const size_t nd = DEG_PREFIX.size(), nr = RATIO_PREFIX.size();
        if (s.compare(0, nd, DEG_PREFIX) == 0 && allDigits(s.substr(nd))) return s.substr(nd) + "^\\circ";
        if (s.compare(0, nr, RATIO_PREFIX) == 0) {
            size_t u = s.find('_', nr);
            if (u != string::npos && allDigits(s.substr(nr, u - nr)) && allDigits(s.substr(u + 1)))
                return s.substr(u + 1) == "1" ? s.substr(nr, u - nr)
                                              : "\\frac{" + s.substr(nr, u - nr) + "}{" + s.substr(u + 1) + "}";
        }
        if (s == ONE) return "1";
        if (s == ZERO) return "0";
        return "\\mathit{" + esc(s) + "}";
    }
    const string& f = t.symbol;
    const vector<ProofTerm>& a = t.args;
    auto A = [&](size_t i) { return i < a.size() ? term(a[i]) : string(); };
    if ((f == DIRECTION || f == LENGTH) && allPoints(a)) {
        vector<string> ps;
        for (auto& x : a) ps.push_back(pointName(x));
        return inOrder(ps);
    }
    if (f == FULL_ANGLE_LINES) return "\\angle(" + A(0) + "," + A(1) + ")";
    if (f == FULL_ANGLE && a.size() == 4)
        return "\\angle(" + term(ProofTerm::application(string(DIRECTION), {a[0], a[1]})) + "," +
               term(ProofTerm::application(string(DIRECTION), {a[2], a[3]})) + ")";
    if (f == PLUS) return A(0) + " + " + A(1);
    if (f == INVERSE || f == NEGATE) {
        string s = A(0);
        static const regex simple(R"([\w^\\{}]+|\\angle\(.*\))");
        return "-" + (regex_match(s, simple) ? s : "(" + s + ")");
    }
    if (f == RATIO) return "\\frac{" + A(0) + "}{" + A(1) + "}";
    if (f == TIMES) return A(0) + "\\cdot " + A(1);
    if (f == RECIPROCAL) return "\\frac{1}{" + A(0) + "}";
    if (f == VPLUS) return A(0) + " + " + A(1);
    if (f == VEC && allPoints(a) && a.size() >= 2) return "\\overrightarrow{" + pointName(a[0]) + pointName(a[1]) + "}";
    if (f == SIGNED_RATIO && a.size() == 4 && allPoints(a))
        return "\\frac{\\overline{" + pointName(a[0]) + pointName(a[1]) + "}}{\\overline{" + pointName(a[2]) +
               pointName(a[3]) + "}}";
    if (f == SIGNED_AREA && allPoints(a)) {
        string r = "S_{";
        for (auto& x : a) r += pointName(x);
        return r + "}";
    }
    string r = "\\mathit{" + esc(f) + "}(";
    for (size_t i = 0; i < a.size(); i++) r += (i ? ", " : "") + term(a[i]);
    return r + ")";
}

string ProofNotation::words(const ProofFact& f) const {   // a fact in words, as in the statement
    if (f.args.empty())
        return f.predicate == "$false" || f.predicate == "\\bot"
                   ? "$\\bot$"
                   : "$\\mathit{" + esc(f.predicate) + "}$";   // a nullary fact
    if (f.predicate == "=") {
        const ProofTerm &l = f.args[0], &r = f.args[1];
        if (r.isAtom && r.symbol == DEG_90 && !l.isAtom && l.symbol == FULL_ANGLE_LINES && l.args.size() >= 2)
            return "$" + term(l.args[0]) + " \\perp " + term(l.args[1]) + "$";
        if (!l.isAtom && !r.isAtom && l.symbol == DIRECTION && r.symbol == DIRECTION)
            return "$" + term(l) + " \\parallel " + term(r) + "$";
        return "$" + term(l) + " = " + term(r) + "$";
    }
    if (f.predicate == "not__eq" && f.args.size() == 2)
        return "$" + term(f.args[0]) + " \\neq " + term(f.args[1]) + "$";   // negations as in the input
    if (f.predicate.compare(0, 5, "not__") == 0) {
        ProofFact g = f;
        g.predicate = f.predicate.substr(5);
        string w = words(g);
        return w.size() > 2 && w.front() == '$' && w.back() == '$' && w.find('$', 1) == w.size() - 1
                   ? "$\\neg " + w.substr(1)
                   : "it is not the case that " + w;
    }
    vector<string> x;
    for (auto& t : f.args) x.push_back(term(t));
    auto m = [](const string& s) { return "$" + s + "$"; };
    auto cat = [&](size_t i, size_t j) {
        string r;
        for (size_t k = i; k < j; k++) r += x[k];
        return r;
    };
    auto sortedCat = [&](size_t i) {
        vector<string> v(x.begin() + i, x.end());
        sort(v.begin(), v.end());
        string r;
        for (auto& s : v) r += s;
        return r;
    };
    const string& p = f.predicate;
    size_t n = x.size();
    if (p == COLLINEAR && n == 3) return m(x[0]) + ", " + m(x[1]) + ", " + m(x[2]) + " are collinear";
    if (p == CONG && n == 4) return m(x[0] + x[1] + " = " + x[2] + x[3]);
    if (p == PERP && n == 4) return m(x[0] + x[1] + " \\perp " + x[2] + x[3]);
    if (p == PARALLEL && n == 4) return m(x[0] + x[1] + " \\parallel " + x[2] + x[3]);
    if (p == NEG_BETWEEN && n == 3) return m(x[1]) + " does not lie between " + m(x[0]) + " and " + m(x[2]);
    if (p == MIDPOINT && n == 3) return m(x[0]) + " is the midpoint of " + m(sortedCat(1));
    if (p == FOOT && n == 4)
        return m(x[0]) + " is the foot of the perpendicular from " + m(x[1]) + " to " + m(x[2] + x[3]);
    if (p == CIRCUMCENTER && n == 4) return m(x[0]) + " is the circumcenter of " + m(sortedCat(1));
    if (p == CONCYCLIC && n == 4) return m(x[0]) + ", " + m(x[1]) + ", " + m(x[2]) + ", " + m(x[3]) + " are concyclic";
    if (p == BETWEEN && n == 3) return m(x[1]) + " lies strictly between " + m(x[0]) + " and " + m(x[2]);
    if (p == PARALLELOGRAM && n == 4) return m(cat(0, 4)) + " is a parallelogram";
    if (p == ISOSCELES && n == 3) return m(x[0] + x[1] + " = " + x[1] + x[2]);
    if (n == 6) {
        string tri = "triangles " + m(cat(0, 3)) + " and " + m(cat(3, 6)) + " are ";
        if (p == SIMILAR_TRIANGLES) return tri + "similar";
        if (p == SIMILAR_TRIANGLES_DIRECTLY) return tri + "directly similar";
        if (p == SIMILAR_TRIANGLES_OPPOSITELY) return tri + "oppositely similar";
        if (p == CONGRUENT_TRIANGLES) return tri + "congruent";
        if (p == CONGRUENT_TRIANGLES_DIRECTLY) return tri + "directly congruent";
        if (p == CONGRUENT_TRIANGLES_OPPOSITELY) return tri + "oppositely congruent";
    }
    if (p == SQUARE && n == 4) return m(cat(0, 4)) + " is a square";
    if (p == RECTANGLE && n == 4) return m(cat(0, 4)) + " is a rectangle";
    if (p == QUADRILATERAL && n == 4) return m(cat(0, 4)) + " is a quadrilateral";
    if (p == RIGHT_ANGLE && n == 3) return m("\\angle " + cat(0, 3)) + " is a right angle";
    if (p == HARMONIC && n == 4)
        return m(x[0]) + ", " + m(x[1]) + "; " + m(x[2]) + ", " + m(x[3]) + " form a harmonic range";
    // ADGlib's non-degeneracy, order and orientation predicates (as in the paper's table of predicates)
    if (p == NEG_EQ && n == 2) return m(x[0] + " \\neq " + x[1]);
    if (p == NEG_COLL && n == 3) return m(x[0]) + ", " + m(x[1]) + ", " + m(x[2]) + " are not collinear";
    if (p == NEG_COLL4 && n == 4)
        return m(x[0]) + ", " + m(x[1]) + ", " + m(x[2]) + ", " + m(x[3]) + " are not all collinear";
    if (p == NEG_PARALLEL && n == 4) return m(x[0] + x[1] + " \\nparallel " + x[2] + x[3]);
    if (p == NEG_PERP && n == 4) return m(x[0] + x[1] + " \\not\\perp " + x[2] + x[3]);
    if (p == NONZERO && n == 1) return "the length " + m(x[0]) + " is not zero";
    if (p == ON_OPP_SIDES && n == 4) return m(x[2]) + ", " + m(x[3]) + " lie on opposite sides of " + m(x[0] + x[1]);
    if (p == "not_opposite_sides" && n == 4)
        return m(x[2]) + ", " + m(x[3]) + " do not lie on opposite sides of " + m(x[0] + x[1]);
    if (p == ON_SAME_SIDE && n == 4) return m(x[2]) + ", " + m(x[3]) + " lie on the same side of " + m(x[0] + x[1]);
    if (p == TRIANGLE && n == 3) return m(cat(0, 3)) + " is a non-degenerate triangle";
    if ((p == BETWEEN_4 || p == BETWEEN4) && n == 4)
        return m(x[0]) + ", " + m(x[1]) + ", " + m(x[2]) + ", " + m(x[3]) + " lie on a line in this order";
    if (p == BETWEEN_NON_STRICT && n == 3) return m(x[1]) + " lies between " + m(x[0]) + " and " + m(x[2]);
    if (n == 6 && p == SAME_ORIENTATION)
        return "triangles " + m(cat(0, 3)) + " and " + m(cat(3, 6)) + " have the same orientation";
    if (n == 6 && p == SAME_BETWEENNESS)
        return m(x[1]) + " lies between " + m(x[0]) + " and " + m(x[2]) + " exactly when " + m(x[4]) +
               " lies between " + m(x[3]) + " and " + m(x[5]);
    if (n == 6 && p == SAME_ANGLE_TYPE)
        return "angles " + m("\\angle " + x[1] + x[0] + x[2]) + " and " + m("\\angle " + x[4] + x[3] + x[5]) +
               " are both acute, both right or both obtuse";
    if (n == 3 && p == OBTUSE) return "angle " + m("\\angle " + x[0] + x[1] + x[2]) + " is obtuse";
    string r = "\\mathit{" + esc(p) + "}(";
    for (size_t i = 0; i < n; i++) r += (i ? ", " : "") + x[i];
    return m(r + ")");
}

vector<string> ProofNotation::chainText(const vector<ProofTerm>& chain) const {
    vector<string> r;
    for (auto& t : chain) {
        string s = term(t);
        if (r.empty() || r.back() != s) r.push_back(s);
    }
    return r;
}

string CondensedProofWriter::joinAnd(const vector<string>& v, const string& w) {
    string s;
    for (size_t i = 0; i + 1 < v.size(); i++) s += (i ? ", " : "") + v[i];
    return v.size() > 1 ? s + w + v.back() : (v.empty() ? "" : v[0]);
}

// the order of the points of facts, as they appear
void CondensedProofWriter::pointOrder(const vector<ProofFact>& fs, map<string, int>& ord) {
    function<void(const ProofTerm&)> go = [&](const ProofTerm& t) {
        if (t.isAtom) {
            string p = ProofNotation::pointName(t);
            if (!p.empty() && !ord.count(p)) {
                int n = (int)ord.size();
                ord[p] = n;
            }
        }
        for (auto& x : t.args) go(x);
    };
    for (auto& f : fs)
        for (auto& t : f.args) go(t);
}

// a lemma in words (its points in their order in the lemma), its non-degeneracy hypotheses omitted
string CondensedProofWriter::lemmaWords(const ProofLemma& it) {
    map<string, int> ord;
    vector<ProofFact> all = it.premises;
    all.insert(all.end(), it.conclusions.begin(), it.conclusions.end());
    pointOrder(all, ord);
    ProofNotation N(ord);
    vector<string> hs, cs;
    for (auto& h : it.premises)
        if (!NDG_PREDICATES.count(h.predicate)) hs.push_back(N.words(h));
    for (auto& c : it.conclusions) cs.push_back(N.words(c));
    string join = joinAnd(cs, it.isDisjunctive ? " or " : " and ");
    return it.isImplication && !hs.empty() ? "if " + joinAnd(hs) + ", then " + join : join;
}

// =======================================================================================
// CondensedProofWriter: the condensed proof in LaTeX

string CondensedProofWriter::premisesList() const {
    string s;
    for (size_t j = 0; j < C.premises.size(); j++)
        s += (j ? "; (H" : "(H") + to_string(j + 1) + ") " + notation.words(C.premises[j]);
    return s;
}

string CondensedProofWriter::premisesText() const {
    return "{\\bfseries Premises:} " + premisesList() + ".\n\n\\vspace{5pt}\n";
}

// only the non-degeneracy conditions the proof uses: with them, the theorem is proved
string CondensedProofWriter::premisesAndGoal() const {
    if (C.goal.empty()) return premisesText();
    vector<string> pw, nd, g;
    for (auto& f : C.premises) pw.push_back(notation.words(f));
    set<string> used = P.usedLemmaNames();
    for (auto& it : P.lemmas)
        if (it.isPremise && used.count(it.name))
            for (auto& f : it.conclusions)
                if (NDG_PREDICATES.count(f.predicate)) nd.push_back(notation.words(f));
    for (auto& f : C.goal) g.push_back(notation.words(f));
    string cond = joinAnd(pw) + (nd.empty() ? "" : ", where " + joinAnd(nd));
    string s = "\\noindent{\\bfseries In words:} " +
               (cond.empty() ? joinAnd(g) : "If " + cond + ", then " + joinAnd(g)) + ".\\\\\n";
    s += "{\\bfseries Premises:} " + premisesList() + ".\\\\\n";
    if (!nd.empty())
        s += "{\\bfseries Non-degeneracy} (used by the proof){\\bfseries :} " + joinAnd(nd, ", ") + ".\\\\\n";
    return s + "{\\bfseries Goal:} " + joinAnd(g) + ".\n";
}

string CondensedProofWriter::statement() const {
    if (C.goal.empty()) return premisesText();
    return "\\begin{theorem}[" + esc(P.name) + "]\\upshape\\ \\\\\n" + premisesAndGoal() + "\\end{theorem}\n";
}

string CondensedProofWriter::lemmas() const {
    vector<string> keep;
    for (auto& it : P.lemmas)
        if (find(C.lemmas.begin(), C.lemmas.end(), it.name) != C.lemmas.end())
            keep.push_back("\\item " + esc(it.name) + ": " + lemmaWords(it) + ".");
    if (keep.empty()) return "";
    string s = "\\noindent{\\bfseries Lemmas used} (non-degeneracy conditions omitted):\n\\begin{enumerate}\n";
    for (auto& k : keep) s += k + "\n";
    return s + "\\end{enumerate}\n";
}

string CondensedProofWriter::steps() const {
    ostringstream o;
    o << "\\noindent{\\em Proof} (condensed from the complete proof of " << C.fullSteps
      << " steps; non-degeneracy facts, "
      << "symmetries and reformulations are omitted, equality reasoning is merged):\n\\vspace{5pt}\n\n";
    for (auto& s : C.steps) {
        string ws = notation.words(s.fact), body = ws;
        vector<string> rend = notation.chainText(s.chain);
        if (rend.size() > 2) {
            body = "$";
            for (size_t j = 0; j < rend.size(); j++) body += (j ? " =\\allowbreak " : "") + rend[j];
            body += "$" + (("$" + rend.front() + " = " + rend.back() + "$") == ws ? string() : ", hence " + ws);
        }
        string by_ = s.merged ? "by " + s.how : "by lemma " + esc(s.how), fr;
        if (!s.cites.empty()) {
            fr = ", from ";
            for (size_t j = 0; j < s.cites.size(); j++) fr += (j ? ", " : "") + string("(") + s.cites[j] + ")";
        }
        o << "\\proofstep{0}{" << body << " ({\\scriptsize " << by_ << fr << "}) }\n";
    }
    o << "\\proofstep{0}{This is the statement of the theorem. ({\\scriptsize "
         "QED})}\n\n\\begin{flushright}\n$\\Box$\n\\end{flushright}\n\n";
    return o.str();
}

string CondensedProofWriter::writeDocument(const string& file, const string& figure, const string& complete) const {
    ostringstream o;
    o << P.latexHeader(complete.empty() ? P.author + " (condensed)" : P.author) << " \n\n" << statement() << "\n";
    if (!figure.empty())
        o << "\\IfFileExists{" << figure << "}{\\begin{center}\\input{" << figure << "}\\end{center}}{}\n\n";
    o << lemmas() << "\n\\hrulefill\n\n\\newcounter{proofstepnum}\n\\setcounter{proofstepnum}{0}\n\n";
    if (!complete.empty()) o << "\\section*{Proof outline}\n\n";
    o << steps();
    if (!complete.empty()) o << "\\newpage\n\\section*{Full proof}\n\n\\setcounter{proofstepnum}{0}\n\n" << complete;
    o << "\\end{document}\n";
    ofstream of(file);
    if (!of) return "cannot write " + file;
    of << o.str();
    return "";
}

// =======================================================================================
// ProofCondenser

// the lemmas of equality reasoning (merged) and of reformulations (hidden)
static const regex EQUALITY_LEMMAS(
    R"(^(dir_of_coll|dir_of_coll3_.*|ang_add|ang_antisym|ang_plus90_.*|ang_90_perm|inv_.*|d\d+_plus_.*|coll_direction|r82_para_of_coll.*|eq_sub1|eq_symm|eq_reflx|.*_sub\d+|.*EqSub\d*|full_angle_lines_add|full_angle_lines_antisym|plus_90_twice|plus_90_comm|plus_comm|plus_assoc|.*_inverse|inverse_.*|plus_zero.*|deg_.*|plus_.*|times_.*|.*_comm|.*_assoc)$)");
static const regex REFORMULATION_LEMMAS(
    R"(^(len_intro|len_elim|perp_intro|perp_elim|para_intro|para_elim|ratio_l\d+_.*|r\d+_\d+_times_.*|.*_sym|sym_.*|.*_perm_\d+|.*_perm|coll_triv|length_intro|length_elim|perpendicular_intro|perpendicular_elim|parallel_intro|parallel_elim|cong_length|length_cong|perpendicular_direction|direction_perpendicular|parallel_direction|direction_parallel|.*_refl|tables_.*|mid_sym)$)");

string ProofCondenser::factKey(const ProofFact& f) const {
    const char S = '\x01';
    auto two = [&](const string& k, string a, string b) {
        if (b < a) swap(a, b);
        return k + S + a + S + b;
    };
    auto T = [&](const ProofTerm& t) { return notation.term(t); };
    if (f.predicate == CONG && f.args.size() == 4)
        return two("=", T(ProofTerm::application(string(LENGTH), {f.args[0], f.args[1]})),
                   T(ProofTerm::application(string(LENGTH), {f.args[2], f.args[3]})));
    if ((f.predicate == PERP || f.predicate == PARALLEL) && f.args.size() == 4)
        return two(f.predicate, T(ProofTerm::application(string(DIRECTION), {f.args[0], f.args[1]})),
                   T(ProofTerm::application(string(DIRECTION), {f.args[2], f.args[3]})));
    if (f.predicate == "=") {
        const ProofTerm &l = f.args[0], &r = f.args[1];
        if (!r.isAtom && !l.isAtom && l.symbol == DIRECTION && r.symbol == DIRECTION)
            return two(string(PARALLEL), T(l), T(r));
        if (r.isAtom && r.symbol == DEG_90 && !l.isAtom && l.symbol == FULL_ANGLE_LINES && l.args.size() >= 2)
            return two(string(PERP), T(l.args[0]), T(l.args[1]));
    }
    if (f.predicate == COLLINEAR || f.predicate == CONCYCLIC) {
        vector<string> v;
        for (auto& t : f.args) v.push_back(T(t));
        sort(v.begin(), v.end());
        string k = f.predicate + S + "(";
        for (auto& s : v) k += s + S;
        return k;
    }
    if (f.predicate == "=") return two("=", T(f.args[0]), T(f.args[1]));
    return string("W") + S + notation.words(f);
}

// the points in the order of the premises (each constant p_x as shown, also when its name has more than one letter)
void ProofCondenser::orderPoints() {
    map<string, int>& order = C.pointOrder;
    function<void(const ProofTerm&)> go = [&](const ProofTerm& t) {
        if (t.isAtom && t.symbol.size() > 2 && t.symbol.compare(0, 2, "p_") == 0) {
            string c = ProofNotation::pointName(t);
            if (!c.empty() && !order.count(c)) {
                int n = (int)order.size();
                order[c] = n;
            }
        }
        for (auto& x : t.args) go(x);
    };
    for (auto& f : P.premiseFacts())
        for (auto& t : f.args) go(t);
    notation = ProofNotation(order);
}

// premises (H1), (H2), ... in the order of the theorem (non-degeneracy conditions are not numbered)
void ProofCondenser::numberPremises() {
    for (auto& f : P.premiseFacts()) {
        if (NDG_PREDICATES.count(f.predicate)) continue;
        C.premises.push_back(f);
        premiseLabel[factKey(f)] = "H" + to_string(C.premises.size());
    }
}

bool ProofCondenser::isTrivial(const ProofFact& f) const {
    auto T = [&](const ProofTerm& t) { return notation.term(t); };
    if (f.predicate == COLLINEAR) {
        set<string> s;
        for (auto& t : f.args) s.insert(T(t));
        return s.size() < 3;
    }
    if (f.predicate == CONG && f.args.size() == 4)
        return T(ProofTerm::application(string(LENGTH), {f.args[0], f.args[1]})) ==
               T(ProofTerm::application(string(LENGTH), {f.args[2], f.args[3]}));
    if (f.predicate == "=") return T(f.args[0]) == T(f.args[1]);
    return false;
}

void ProofCondenser::classifySteps() {
    for (auto& s : steps) {
        if (NDG_PREDICATES.count(s.fact.predicate) || isTrivial(s.fact))
            kind.push_back(Kind::Hidden);
        else if (Proof::isPremiseName(s.lemma))
            kind.push_back(Kind::Premise);
        else if (regex_match(s.lemma, EQUALITY_LEMMAS))
            kind.push_back(Kind::Equality);
        else if (regex_match(s.lemma, REFORMULATION_LEMMAS) || s.from.empty())
            kind.push_back(Kind::Reformulation);
        else
            kind.push_back(Kind::Geometric);
    }
}

set<int> ProofCondenser::leaves(int i) {
    auto it = leavesMemo.find(i);
    if (it != leavesMemo.end()) return it->second;
    leavesMemo[i] = {};
    set<int> r;
    for (int d : steps[i].from) {
        if (kind[d] == Kind::Hidden) continue;
        if (kind[d] == Kind::Premise || kind[d] == Kind::Geometric)
            r.insert(d);
        else if (kind[d] == Kind::Reformulation && steps[d].from.empty()) {
            if (premiseLabel.count(factKey(steps[d].fact))) r.insert(d);
        } else {
            auto x = leaves(d);
            r.insert(x.begin(), x.end());
        }
    }
    leavesMemo[i] = r;
    return r;
}

vector<ProofTerm> ProofCondenser::equalityChain(int i, int depth) const {
    const ProofStep& s = steps[i];
    if (depth < 200 && s.lemma == "eq_sub1" && s.from.size() == 2) {
        auto a = equalityChain(s.from[0], depth + 1), b = equalityChain(s.from[1], depth + 1);
        if (!b.empty()) a.insert(a.end(), b.begin() + 1, b.end());
        return a;
    }
    if (depth < 200 && s.lemma == "eq_symm" && s.from.size() == 1) {
        auto a = equalityChain(s.from[0], depth + 1);
        reverse(a.begin(), a.end());
        return a;
    }
    if (s.fact.predicate == "=") return {s.fact.args[0], s.fact.args[1]};
    return {};
}

vector<string> ProofCondenser::inlinePremises(int i) const {
    vector<string> r;
    const ProofStep& s = steps[i];
    const ProofLemma* L = P.lemma(s.lemma);
    if (!L || !L->isImplication) return r;
    map<string, ProofTerm> m;   // only the points are substituted (as the Python script)
    for (auto& [x, t] : s.instance)
        if (!ProofNotation::pointName(t).empty() && t.symbol.compare(0, 2, "p_") == 0) m[x] = t;
    for (auto& h : L->premises) {
        auto k = premiseLabel.find(factKey(h.substitute(m)));
        if (k != premiseLabel.end()) r.push_back(k->second);
    }
    return r;
}

// the citations without repetitions: first the premises H1, H2, ..., then the steps, in their order
vector<string> ProofCondenser::sortCitations(vector<string> cs) {
    sort(cs.begin(), cs.end());
    cs.erase(unique(cs.begin(), cs.end()), cs.end());
    auto rank = [](const string& c) { return make_pair(c[0] != 'H', atoi(c.c_str() + (c[0] == 'H'))); };
    sort(cs.begin(), cs.end(), [&](const string& a, const string& b) { return rank(a) < rank(b); });
    return cs;
}

string ProofCondenser::lookup(const map<string, string>& m, const string& k) {
    auto it = m.find(k);
    return it == m.end() ? string() : it->second;
}

// adds the step for fact i (unless a step with the same key was added) and returns its number
string ProofCondenser::emit(int i, CondensedStep s) {
    string k = factKey(steps[i].fact);
    auto it = stepByKey.find(k);
    if (it != stepByKey.end()) return it->second;
    s.fact = steps[i].fact;
    s.cites = sortCitations(s.cites);
    C.steps.push_back(s);
    return stepByKey[k] = to_string(C.steps.size());
}

string ProofCondenser::cite(int i) {
    auto it = citation.find(i);
    if (it != citation.end()) return it->second;
    citation[i] = "";
    const Kind k = kind[i];
    const ProofFact& f = steps[i].fact;
    if (k == Kind::Hidden) return "";
    if (k == Kind::Premise) return citation[i] = lookup(premiseLabel, factKey(f));
    if (stepByKey.count(factKey(f))) return citation[i] = stepByKey[factKey(f)];
    if (k == Kind::Reformulation && steps[i].from.empty()) return citation[i] = lookup(premiseLabel, factKey(f));
    if (k == Kind::Reformulation || k == Kind::Equality) {
        set<int> L = leaves(i);
        for (int d : L)
            if (factKey(steps[d].fact) == factKey(f)) return citation[i] = cite(d);
        CondensedStep s;
        s.merged = true;
        for (int d : L) {
            string c = cite(d);
            if (!c.empty()) s.cites.push_back(c);
        }
        int src = i;
        if (f.predicate != "=") {   // e.g. perpendicular from an angle of 90 degrees: the chain of that equality
            vector<int> eqd;
            for (int d : steps[i].from)
                if (kind[d] != Kind::Hidden && steps[d].fact.predicate == "=") eqd.push_back(d);
            if (eqd.size() == 1) src = eqd[0];
        }
        s.chain = equalityChain(src, 0);
        string ws = notation.words(f), all;
        for (auto& r : notation.chainText(s.chain)) all += r + " ";
        bool angle = ws.find("\\angle") != string::npos || all.find("\\angle") != string::npos ||
                     ws.find("\\perp") != string::npos || ws.find("\\parallel") != string::npos;
        s.how = angle ? "angle chasing" : "equality reasoning";
        return citation[i] = emit(i, s);
    }
    CondensedStep s;
    s.how = steps[i].lemma;
    for (int d : steps[i].from) {
        string c = cite(d);
        if (!c.empty()) s.cites.push_back(c);
    }
    for (auto& c : inlinePremises(i)) s.cites.push_back(c);
    return citation[i] = emit(i, s);
}

string ProofCondenser::condense(CondensedProof& out) {
    if (steps.empty()) return "no steps";
    C.fullSteps = steps.size();
    orderPoints();
    numberPremises();
    classifySteps();
    // the goal: the last step (for a conjunction: the step of each conjunct)
    if (P.goal.size() <= 1)
        cite((int)steps.size() - 1);
    else
        for (auto& g : P.goal) {
            int at = P.stepOf(g);
            cite(at >= 0 ? at : (int)steps.size() - 1);
        }
    if (C.steps.empty()) return "nothing to show";
    for (auto& s : C.steps)
        if (!s.merged && find(C.lemmas.begin(), C.lemmas.end(), s.how) == C.lemmas.end()) C.lemmas.push_back(s.how);
    C.goal = P.goal;
    out = C;
    return "";
}

}   // namespace adglib
