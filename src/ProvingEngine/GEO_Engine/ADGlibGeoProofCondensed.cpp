// ADGlibGeoProofCondensed.cpp: the condensed proof, a port of our earlier Python condenser. Non-degeneracy facts
// and reformulations are hidden, equality reasoning is merged into chains a = b = c, other steps cite their lemma.
// Also: the proof in words (LaTeX). The input is the proof as data (Proof, ADGlibGeoProof.h).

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
#include "ADGlibGeoProofCondensed.h"
#include "ADGLib_signature.h"

namespace adglibgeoprover {

// non-degeneracy facts: hidden in the condensed proof
const set<string> NDG_PREDS = {string(NEG_EQ), string(NEG_COLL), string(NEG_COLL4), string(NONZERO), string(SAME_ORIENTATION), string(NEG_PARALLEL), string(NEG_PERP), string(SAME_BETWEENNESS), string(SAME_ANGLE_TYPE), string(ON_OPP_SIDES), string(ON_SAME_SIDE), string(TRIANGLE)};

namespace latex {

// ---------------------------------------------------------------------------------------

// ---- the notation of the condensed proof (in words)
map<string, int> ORDER;   // the order of the points (as in the premises): AB rather than BA
bool FAITHFUL = false;     // the points in their order (no AB = BA), full_angle as \angle[AB,CD]: for complete proofs

// ---------------------------------------------------------------------------------------

// a point name as shown: the digits at its end as a subscript (G2 as G_{2}, P137 as P_{137}), so that names written
// one after the other (P_{2}G_{2}, a segment) are not ambiguous
static string shown(const string& s) {
    size_t k = s.size();
    while (k > 0 && isdigit((unsigned char)s[k - 1])) k--;
    return k == 0 || k == s.size() ? s : s.substr(0, k) + "_{" + s.substr(k) + "}";
}

string pt(const PT& a) {   // the constants p_x and the variables A, B, X1, ... are points ("" if not a point), as shown
    if (!a.atom) return "";
    const string& s = a.s;
    if (s.size() > 2 && s.compare(0, 2, "p_") == 0 && all_of(s.begin() + 2, s.end(), isW)) { string u = s.substr(2); for (auto& c : u) c = (char)toupper((unsigned char)c); return shown(u); }
    if (!s.empty() && isupper((unsigned char)s[0]) && all_of(s.begin(), s.end(), [](char c) { return isupper((unsigned char)c) || isdigit((unsigned char)c); })) return shown(s);
    return "";
}

// ---------------------------------------------------------------------------------------

static string canon(vector<string> ps) {
    if (FAITHFUL) { string r; for (auto& p : ps) r += p; return r; }
    sort(ps.begin(), ps.end(), [](const string& x, const string& y) {
        int a = ORDER.count(x) ? ORDER[x] : 99, b = ORDER.count(y) ? ORDER[y] : 99; return a != b ? a < b : x < y; });
    string r; for (auto& p : ps) r += p; return r;
}

// ---------------------------------------------------------------------------------------

static bool allPts(const vector<PT>& a) { for (auto& x : a) if (pt(x).empty()) return false; return true; }

// ---------------------------------------------------------------------------------------

string term(const PT& t) {
    if (t.atom) {
        string p = pt(t); if (!p.empty()) return p;
        const string& s = t.s;
        const size_t nd = DEG_PREFIX.size(), nr = RATIO_PREFIX.size();
        if (s.compare(0, nd, DEG_PREFIX) == 0 && allDigits(s.substr(nd))) return s.substr(nd) + "^\\circ";
        if (s.compare(0, nr, RATIO_PREFIX) == 0) { size_t u = s.find('_', nr);
            if (u != string::npos && allDigits(s.substr(nr, u - nr)) && allDigits(s.substr(u + 1)))
                return s.substr(u + 1) == "1" ? s.substr(nr, u - nr) : "\\frac{" + s.substr(nr, u - nr) + "}{" + s.substr(u + 1) + "}"; }
        if (s == ONE) return "1";
        if (s == ZERO) return "0";
        return "\\mathit{" + esc(s) + "}";
    }
    const string& f = t.s; const vector<PT>& a = t.a;
    auto A = [&](size_t i) { return i < a.size() ? term(a[i]) : string(); };
    if ((f == DIRECTION || f == LENGTH) && allPts(a)) { vector<string> ps; for (auto& x : a) ps.push_back(pt(x)); return canon(ps); }
    if (f == FULL_ANGLE_LINES) return "\\angle(" + A(0) + "," + A(1) + ")";
    if (f == FULL_ANGLE && a.size() == 4 && FAITHFUL && allPts(a)) return "\\angle[" + pt(a[0]) + pt(a[1]) + "," + pt(a[2]) + pt(a[3]) + "]";
    if (f == FULL_ANGLE && a.size() == 4) return "\\angle(" + term(ptApp(string(DIRECTION), {a[0], a[1]})) + "," + term(ptApp(string(DIRECTION), {a[2], a[3]})) + ")";
    if (f == PLUS) return A(0) + " + " + A(1);
    if (f == INVERSE || f == NEGATE) {
        string s = A(0); static const regex simple(R"([\w^\\{}]+|\\angle\(.*\))");
        return "-" + (regex_match(s, simple) ? s : "(" + s + ")");
    }
    if (f == RATIO) return "\\frac{" + A(0) + "}{" + A(1) + "}";
    if (f == TIMES) return A(0) + "\\cdot " + A(1);
    if (f == RECIPROCAL) return "\\frac{1}{" + A(0) + "}";
    if (f == VPLUS) return A(0) + " + " + A(1);
    if (f == VEC && allPts(a) && a.size() >= 2) return "\\overrightarrow{" + pt(a[0]) + pt(a[1]) + "}";
    if (f == SIGNED_RATIO && a.size() == 4 && allPts(a)) return "\\frac{\\overline{" + pt(a[0]) + pt(a[1]) + "}}{\\overline{" + pt(a[2]) + pt(a[3]) + "}}";
    if (f == SIGNED_AREA && allPts(a)) { string r = "S_{"; for (auto& x : a) r += pt(x); return r + "}"; }
    string r = "\\mathit{" + esc(f) + "}(";
    for (size_t i = 0; i < a.size(); i++) r += (i ? ", " : "") + term(a[i]);
    return r + ")";
}

// ---------------------------------------------------------------------------------------

string words(const Fc& f) {   // a fact in words, as in the statement
    if (f.a.empty()) return f.p == "$false" || f.p == "\\bot" ? "$\\bot$" : "$\\mathit{" + esc(f.p) + "}$";   // a nullary fact
    if (f.p == "=") {
        const PT &l = f.a[0], &r = f.a[1];
        if (r.atom && r.s == DEG_90 && !l.atom && l.s == FULL_ANGLE_LINES && l.a.size() >= 2) return "$" + term(l.a[0]) + " \\perp " + term(l.a[1]) + "$";
        if (!l.atom && !r.atom && l.s == DIRECTION && r.s == DIRECTION) return "$" + term(l) + " \\parallel " + term(r) + "$";
        return "$" + term(l) + " = " + term(r) + "$";
    }
    if (f.p == "not__eq" && f.a.size() == 2) return "$" + term(f.a[0]) + " \\neq " + term(f.a[1]) + "$";   // negations as in the input
    if (f.p.compare(0, 5, "not__") == 0) { Fc g = f; g.p = f.p.substr(5); string w = words(g);
        return w.size() > 2 && w.front() == '$' && w.back() == '$' && w.find('$', 1) == w.size() - 1 ? "$\\neg " + w.substr(1) : "it is not the case that " + w; }
    vector<string> x; for (auto& t : f.a) x.push_back(term(t));
    auto m = [](const string& s) { return "$" + s + "$"; };
    auto cat = [&](size_t i, size_t j) { string r; for (size_t k = i; k < j; k++) r += x[k]; return r; };
    auto sortedCat = [&](size_t i) { vector<string> v(x.begin() + i, x.end()); if (!FAITHFUL) sort(v.begin(), v.end()); string r; for (auto& s : v) r += s; return r; };
    const string& p = f.p; size_t n = x.size();
    if (p == COLLINEAR && n == 3) return m(x[0]) + ", " + m(x[1]) + ", " + m(x[2]) + " are collinear";
    if (p == CONG && n == 4) return m(x[0] + x[1] + " = " + x[2] + x[3]);
    if (p == PERP && n == 4) return m(x[0] + x[1] + " \\perp " + x[2] + x[3]);
    if (p == PARALLEL && n == 4) return m(x[0] + x[1] + " \\parallel " + x[2] + x[3]);
    if (p == NEG_BETWEEN && n == 3) return m(x[1]) + " does not lie between " + m(x[0]) + " and " + m(x[2]);
    if (p == MIDPOINT && n == 3) return m(x[0]) + " is the midpoint of " + m(sortedCat(1));
    if (p == FOOT && n == 4) return m(x[0]) + " is the foot of the perpendicular from " + m(x[1]) + " to " + m(x[2] + x[3]);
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
    if (p == HARMONIC && n == 4) return m(x[0]) + ", " + m(x[1]) + "; " + m(x[2]) + ", " + m(x[3]) + " form a harmonic range";
    // ADGlib's non-degeneracy, order and orientation predicates (as in the paper's table of predicates)
    if (p == NEG_EQ && n == 2) return m(x[0] + " \\neq " + x[1]);
    if (p == NEG_COLL && n == 3) return m(x[0]) + ", " + m(x[1]) + ", " + m(x[2]) + " are not collinear";
    if (p == NEG_COLL4 && n == 4) return m(x[0]) + ", " + m(x[1]) + ", " + m(x[2]) + ", " + m(x[3]) + " are not all collinear";
    if (p == NEG_PARALLEL && n == 4) return m(x[0] + x[1] + " \\nparallel " + x[2] + x[3]);
    if (p == NEG_PERP && n == 4) return m(x[0] + x[1] + " \\not\\perp " + x[2] + x[3]);
    if (p == NONZERO && n == 1) return "the length " + m(x[0]) + " is not zero";
    if (p == ON_OPP_SIDES && n == 4) return m(x[2]) + ", " + m(x[3]) + " lie on opposite sides of " + m(x[0] + x[1]);
    if (p == "not_opposite_sides" && n == 4) return m(x[2]) + ", " + m(x[3]) + " do not lie on opposite sides of " + m(x[0] + x[1]);
    if (p == ON_SAME_SIDE && n == 4) return m(x[2]) + ", " + m(x[3]) + " lie on the same side of " + m(x[0] + x[1]);
    if (p == TRIANGLE && n == 3) return m(cat(0, 3)) + " is a non-degenerate triangle";
    if ((p == BETWEEN_4 || p == BETWEEN4) && n == 4) return m(x[0]) + ", " + m(x[1]) + ", " + m(x[2]) + ", " + m(x[3]) + " lie on a line in this order";
    if (p == BETWEEN_NON_STRICT && n == 3) return m(x[1]) + " lies between " + m(x[0]) + " and " + m(x[2]);
    if (n == 6 && p == SAME_ORIENTATION) return "triangles " + m(cat(0, 3)) + " and " + m(cat(3, 6)) + " have the same orientation";
    if (n == 6 && p == SAME_BETWEENNESS) return m(x[1]) + " lies between " + m(x[0]) + " and " + m(x[2]) + " exactly when " + m(x[4]) + " lies between " + m(x[3]) + " and " + m(x[5]);
    if (n == 6 && p == SAME_ANGLE_TYPE) return "angles " + m("\\angle " + x[1] + x[0] + x[2]) + " and " + m("\\angle " + x[4] + x[3] + x[5]) + " are both acute, both right or both obtuse";
    string r = "\\mathit{" + esc(p) + "}(";
    for (size_t i = 0; i < n; i++) r += (i ? ", " : "") + x[i];
    return m(r + ")");
}

// ---------------------------------------------------------------------------------------

// a chain of equal terms as shown (repetitions of the same text dropped)
vector<string> chainText(const vector<PT>& chain) {
    vector<string> r; for (auto& t : chain) { string s = term(t); if (r.empty() || r.back() != s) r.push_back(s); } return r; }

// ---------------------------------------------------------------------------------------

static string joinAnd(const vector<string>& v, const string& w = " and ") {
    string s; for (size_t i = 0; i + 1 < v.size(); i++) s += (i ? ", " : "") + v[i]; return v.size() > 1 ? s + w + v.back() : (v.empty() ? "" : v[0]); }

// ---------------------------------------------------------------------------------------

// the order of the points of facts, as they appear
static void orderOf(const vector<Fc>& fs, map<string, int>& ord) {
    function<void(const PT&)> go = [&](const PT& t) { if (t.atom) { string p = pt(t); if (!p.empty() && !ord.count(p)) { int n = (int)ord.size(); ord[p] = n; } } for (auto& x : t.a) go(x); };
    for (auto& f : fs) for (auto& t : f.a) go(t);
}

// ---------------------------------------------------------------------------------------

static string lemmaWords(const PItem& it) {   // a lemma in words, its non-degeneracy hypotheses omitted
    auto saved = ORDER; ORDER.clear();
    vector<Fc> all = it.hyps; all.insert(all.end(), it.concl.begin(), it.concl.end()); orderOf(all, ORDER);
    vector<string> hs, cs;
    for (auto& h : it.hyps) if (!NDG_PREDS.count(h.p)) hs.push_back(words(h));
    for (auto& c : it.concl) cs.push_back(words(c));
    string r = it.imp ? (hs.empty() ? "" : "if " + joinAnd(hs) + ", then ") + joinAnd(cs, it.disj ? " or " : " and ") : joinAnd(cs, it.disj ? " or " : " and ");
    ORDER = saved; return r;
}

// ---------------------------------------------------------------------------------------

// the parts of the condensed proof: the premises (H1), ... and the theorem; the lemmas used; the proof steps up to
// the box. writeCondensed and writeDocument put them in a document; a caller may also put them before its complete proof.
static string premisesList(const CProof& C) {   // (H1) ...; (H2) ...
    ORDER = C.order;
    string s;
    for (size_t j = 0; j < C.premises.size(); j++) s += (j ? "; (H" : "(H") + to_string(j + 1) + ") " + words(C.premises[j]);
    return s;
}

static string premisesText(const CProof& C) { return "{\\bfseries Premises:} " + premisesList(C) + ".\n\n\\vspace{5pt}\n"; }

// the theorem: in one sentence, then its premises, its non-degeneracy conditions and its goal (in a theorem
// environment, or after one). Only the non-degeneracy conditions the proof uses: with them, the theorem is proved.
string condensedPremisesAndGoal(const Proof& P, const CProof& C) {
    if (C.goal.empty()) return premisesText(C);
    ORDER = C.order;
    vector<string> pw, nd, g;
    for (auto& f : C.premises) pw.push_back(words(f));
    set<string> used;   // the premises the proof uses (also through a contrapositive)
    for (auto& st : P.steps) { used.insert(st.ax); if (!st.base.empty()) used.insert(st.base); }
    for (auto& it : P.items) if (it.premise && used.count(it.name)) for (auto& f : it.concl) if (NDG_PREDS.count(f.p)) nd.push_back(words(f));
    for (auto& f : C.goal) g.push_back(words(f));
    string cond = joinAnd(pw) + (nd.empty() ? "" : ", where " + joinAnd(nd));
    string s = "\\noindent{\\bfseries In words:} " + (cond.empty() ? joinAnd(g) : "If " + cond + ", then " + joinAnd(g)) + ".\\\\\n";
    s += "{\\bfseries Premises:} " + premisesList(C) + ".\\\\\n";
    if (!nd.empty()) s += "{\\bfseries Non-degeneracy} (used by the proof){\\bfseries :} " + joinAnd(nd, ", ") + ".\\\\\n";
    return s + "{\\bfseries Goal:} " + joinAnd(g) + ".\n";
}

string condensedStatement(const Proof& P, const CProof& C) {
    if (C.goal.empty()) return premisesText(C);
    return "\\begin{theorem}[" + esc(P.name) + "]\\upshape\\ \\\\\n" + condensedPremisesAndGoal(P, C) + "\\end{theorem}\n";
}

string condensedLemmas(const Proof& P, const CProof& C) {
    ORDER = C.order;
    vector<string> keep;
    for (auto& it : P.items) if (find(C.lemmas.begin(), C.lemmas.end(), it.name) != C.lemmas.end()) keep.push_back("\\item " + esc(it.name) + ": " + lemmaWords(it) + ".");
    if (keep.empty()) return "";
    string s = "\\noindent{\\bfseries Lemmas used} (non-degeneracy conditions omitted):\n\\begin{enumerate}\n";
    for (auto& k : keep) s += k + "\n";
    return s + "\\end{enumerate}\n";
}

// ---------------------------------------------------------------------------------------

string condensedSteps(const CProof& C) {
    ORDER = C.order;
    ostringstream o;
    o << "\\noindent{\\em Proof} (condensed from the complete proof of " << C.fullSteps << " steps; non-degeneracy facts, "
      << "symmetries and reformulations are omitted, equality reasoning is merged):\n\\vspace{5pt}\n\n";
    for (auto& s : C.steps) {
        string ws = words(s.fact), body = ws;
        vector<string> rend = chainText(s.chain);
        if (rend.size() > 2) {
            body = "$"; for (size_t j = 0; j < rend.size(); j++) body += (j ? " =\\allowbreak " : "") + rend[j];
            body += "$" + (("$" + rend.front() + " = " + rend.back() + "$") == ws ? string() : ", hence " + ws);
        }
        string by_ = s.merged ? "by " + s.how : "by lemma " + esc(s.how), fr;
        if (!s.cites.empty()) { fr = ", from "; for (size_t j = 0; j < s.cites.size(); j++) fr += (j ? ", " : "") + string("(") + s.cites[j] + ")"; }
        o << "\\proofstep{0}{" << body << " ({\\scriptsize " << by_ << fr << "}) }\n";
    }
    o << "\\proofstep{0}{This is the statement of the theorem. ({\\scriptsize QED})}\n\n\\begin{flushright}\n$\\Box$\n\\end{flushright}\n\n";
    return o.str();
}

// ---------------------------------------------------------------------------------------

string writeCondensed(const Proof& P, const CProof& C, const string& file) {
    return writeDocument(P, C, "", "", file);
}

// ---------------------------------------------------------------------------------------

string writeDocument(const Proof& P, const CProof& C, const string& figure, const string& complete, const string& file) {
    ostringstream o;
    o << header(P, complete.empty() ? P.author + " (condensed)" : P.author) << " \n\n" << condensedStatement(P, C) << "\n";
    if (!figure.empty())
        o << "\\IfFileExists{" << figure << "}{\\begin{center}\\input{" << figure << "}\\end{center}}{}\n\n";
    o << condensedLemmas(P, C) << "\n\\hrulefill\n\n\\newcounter{proofstepnum}\n\\setcounter{proofstepnum}{0}\n\n";
    if (!complete.empty()) o << "\\section*{Proof outline}\n\n";
    o << condensedSteps(C);
    if (!complete.empty()) o << "\\newpage\n\\section*{Full proof}\n\n\\setcounter{proofstepnum}{0}\n\n" << complete;
    o << "\\end{document}\n";
    ofstream of(file); if (!of) return "cannot write " + file;
    of << o.str(); return "";
}

}   // namespace latex

namespace condense {

using latex::term; using latex::words; using latex::replaceAll; using latex::allDigits; using latex::isW;

// ---------------------------------------------------------------------------------------

static bool isPremise(const string& name) { return name.size() > 2 && name.compare(0, 2, "h_") == 0 && allDigits(name.substr(2)); }

// ---------------------------------------------------------------------------------------

// ---- condensing
static const regex EQAX(R"(^(dir_of_coll|dir_of_coll3_.*|ang_add|ang_antisym|ang_plus90_.*|ang_90_perm|inv_.*|d\d+_plus_.*|coll_direction|r82_para_of_coll.*|eq_sub1|eq_symm|eq_reflx|.*_sub\d+|.*EqSub\d*|full_angle_lines_add|full_angle_lines_antisym|plus_90_twice|plus_90_comm|plus_comm|plus_assoc|.*_inverse|inverse_.*|plus_zero.*|deg_.*|plus_.*|times_.*|.*_comm|.*_assoc)$)");
static const regex REFORM(R"(^(len_intro|len_elim|perp_intro|perp_elim|para_intro|para_elim|ratio_l\d+_.*|r\d+_\d+_times_.*|.*_sym|sym_.*|.*_perm_\d+|.*_perm|coll_triv|length_intro|length_elim|perpendicular_intro|perpendicular_elim|parallel_intro|parallel_elim|cong_length|length_cong|perpendicular_direction|direction_perpendicular|parallel_direction|direction_parallel|.*_refl|tables_.*|mid_sym)$)");

// ---------------------------------------------------------------------------------------

static string key(const Fc& f) {   // facts that read the same are the same fact
    const char S = '\x01';
    auto two = [&](const string& k, string a, string b) { if (b < a) swap(a, b); return k + S + a + S + b; };
    if (f.p == CONG && f.a.size() == 4) return two("=", term(ptApp(string(LENGTH), {f.a[0], f.a[1]})), term(ptApp(string(LENGTH), {f.a[2], f.a[3]})));
    if ((f.p == PERP || f.p == PARALLEL) && f.a.size() == 4) return two(f.p, term(ptApp(string(DIRECTION), {f.a[0], f.a[1]})), term(ptApp(string(DIRECTION), {f.a[2], f.a[3]})));
    if (f.p == "=") {
        const PT &l = f.a[0], &r = f.a[1];
        if (!r.atom && !l.atom && l.s == DIRECTION && r.s == DIRECTION) return two(string(PARALLEL), term(l), term(r));
        if (r.atom && r.s == DEG_90 && !l.atom && l.s == FULL_ANGLE_LINES && l.a.size() >= 2) return two(string(PERP), term(l.a[0]), term(l.a[1]));
    }
    if (f.p == COLLINEAR || f.p == CONCYCLIC) { vector<string> v; for (auto& t : f.a) v.push_back(term(t)); sort(v.begin(), v.end()); string k = f.p + S + "("; for (auto& s : v) k += s + S; return k; }
    if (f.p == "=") return two("=", term(f.a[0]), term(f.a[1]));
    return string("W") + S + words(f);
}

// ---------------------------------------------------------------------------------------

// returns "" on success, else the reason
string condense(const Proof& P, CProof& C) {
    const vector<PStep>& steps = P.steps;
    if (steps.empty()) return "no steps";
    C = CProof(); C.fullSteps = steps.size();
    // the points in the order of the premises (each constant p_x as shown, also when its name has more than one letter)
    for (auto& it : P.items) if (it.premise) {
        function<void(const PT&)> go = [&](const PT& t) { if (t.atom && t.s.size() > 2 && t.s.compare(0, 2, "p_") == 0) {
            string c = latex::pt(t); if (!c.empty() && !C.order.count(c)) { int n = (int)C.order.size(); C.order[c] = n; } } for (auto& x : t.a) go(x); };
        for (auto& f : it.concl) for (auto& t : f.a) go(t);
    }
    latex::ORDER = C.order;
    // premises (H1), (H2), ... in the order of the theorem (non-degeneracy conditions are not numbered)
    map<string, string> hnum;
    for (auto& it : P.items) if (it.premise) for (auto& f : it.concl) {
        if (NDG_PREDS.count(f.p)) continue;
        C.premises.push_back(f); hnum[key(f)] = "H" + to_string(C.premises.size());
    }
    auto trivial = [&](const Fc& f) {
        if (f.p == COLLINEAR) { set<string> s; for (auto& t : f.a) s.insert(term(t)); return s.size() < 3; }
        if (f.p == CONG && f.a.size() == 4) return term(ptApp(string(LENGTH), {f.a[0], f.a[1]})) == term(ptApp(string(LENGTH), {f.a[2], f.a[3]}));
        if (f.p == "=") return term(f.a[0]) == term(f.a[1]);
        return false;
    };
    vector<string> K;
    for (auto& s : steps) {
        if (NDG_PREDS.count(s.fact.p) || trivial(s.fact)) K.push_back("ndg");
        else if (isPremise(s.ax)) K.push_back("prem");
        else if (regex_match(s.ax, EQAX)) K.push_back("eq");
        else if (regex_match(s.ax, REFORM) || s.from.empty()) K.push_back("reform");
        else K.push_back("geo");
    }
    // leaves: what a merged step rests on (premises and geometric steps)
    map<int, set<int>> memo;
    function<set<int>(int)> leaves = [&](int i) -> set<int> {
        auto it = memo.find(i); if (it != memo.end()) return it->second;
        memo[i] = {}; set<int> r;
        for (int d : steps[i].from) {
            if (K[d] == "ndg") continue;
            if (K[d] == "prem" || K[d] == "geo") r.insert(d);
            else if (K[d] == "reform" && steps[d].from.empty()) { if (hnum.count(key(steps[d].fact))) r.insert(d); }
            else { auto x = leaves(d); r.insert(x.begin(), x.end()); }
        }
        memo[i] = r; return r;
    };
    // transitivity chains
    function<vector<PT>(int, int)> chain = [&](int i, int depth) -> vector<PT> {
        const PStep& s = steps[i];
        if (depth < 200 && s.ax == "eq_sub1" && s.from.size() == 2) {
            auto a = chain(s.from[0], depth + 1), b = chain(s.from[1], depth + 1);
            if (!b.empty()) a.insert(a.end(), b.begin() + 1, b.end());
            return a;
        }
        if (depth < 200 && s.ax == "eq_symm" && s.from.size() == 1) { auto a = chain(s.from[0], depth + 1); reverse(a.begin(), a.end()); return a; }
        if (s.fact.p == "=") return {s.fact.a[0], s.fact.a[1]};
        return {};
    };
    // premises applied inline (a hypothesis of the lemma that is a premise, without being cited)
    map<string, const PItem*> lemma; for (auto& it : P.items) if (it.imp) lemma[it.name] = &it;
    auto inlinePrems = [&](int i) {
        vector<string> r; const PStep& s = steps[i];
        auto it = lemma.find(s.ax); if (it == lemma.end()) return r;
        map<string, PT> m;   // only the points are substituted (as the Python script)
        for (auto& [x, t] : s.inst) if (!latex::pt(t).empty() && t.s.compare(0, 2, "p_") == 0) m[x] = t;
        for (auto& h : it->second->hyps) { auto k = hnum.find(key(fcSubst(h, m))); if (k != hnum.end()) r.push_back(k->second); }
        return r;
    };
    map<int, string> shown; map<string, string> bykey;
    auto order = [](vector<string> cs) {
        sort(cs.begin(), cs.end()); cs.erase(unique(cs.begin(), cs.end()), cs.end());
        auto rank = [](const string& c) { return make_pair(c[0] != 'H', atoi(c.c_str() + (c[0] == 'H'))); };
        sort(cs.begin(), cs.end(), [&](const string& a, const string& b) { return rank(a) < rank(b); });
        return cs;
    };
    auto emit = [&](int i, CStep s) {
        string k = key(steps[i].fact); auto it = bykey.find(k); if (it != bykey.end()) return it->second;
        s.fact = steps[i].fact; s.cites = order(s.cites); C.steps.push_back(s); return bykey[k] = to_string(C.steps.size());
    };
    auto get = [](const map<string, string>& m, const string& k) { auto it = m.find(k); return it == m.end() ? string() : it->second; };
    function<string(int)> show = [&](int i) -> string {   // the citation of fact i: "H<k>", a step number, or "" (hidden)
        auto it = shown.find(i); if (it != shown.end()) return it->second;
        shown[i] = ""; const string& k = K[i]; const Fc& f = steps[i].fact;
        if (k == "ndg") return "";
        if (k == "prem") return shown[i] = get(hnum, key(f));
        if (bykey.count(key(f))) return shown[i] = bykey[key(f)];
        if (k == "reform" && steps[i].from.empty()) return shown[i] = get(hnum, key(f));
        if (k == "reform" || k == "eq") {
            set<int> L = leaves(i);
            for (int d : L) if (key(steps[d].fact) == key(f)) return shown[i] = show(d);
            CStep s; s.merged = true;
            for (int d : L) { string c = show(d); if (!c.empty()) s.cites.push_back(c); }
            int src = i;
            if (f.p != "=") {   // e.g. perpendicular from an angle of 90 degrees: the chain of that equality
                vector<int> eqd; for (int d : steps[i].from) if (K[d] != "ndg" && steps[d].fact.p == "=") eqd.push_back(d);
                if (eqd.size() == 1) src = eqd[0];
            }
            s.chain = chain(src, 0);
            string ws = words(f), all; for (auto& r : latex::chainText(s.chain)) all += r + " ";
            bool angle = ws.find("\\angle") != string::npos || all.find("\\angle") != string::npos || ws.find("\\perp") != string::npos || ws.find("\\parallel") != string::npos;
            s.how = angle ? "angle chasing" : "equality reasoning";
            return shown[i] = emit(i, s);
        }
        CStep s; s.how = steps[i].ax;
        for (int d : steps[i].from) { string c = show(d); if (!c.empty()) s.cites.push_back(c); }
        for (auto& c : inlinePrems(i)) s.cites.push_back(c);
        return shown[i] = emit(i, s);
    };
    // the goal: the last step (for a conjunction: the step of each conjunct)
    if (P.goal.size() <= 1) show((int)steps.size() - 1);
    else for (auto& g : P.goal) { string k = fcStr(g); int at = -1; for (size_t i = 0; i < steps.size(); i++) if (fcStr(steps[i].fact) == k) { at = (int)i; break; } show(at >= 0 ? at : (int)steps.size() - 1); }
    if (C.steps.empty()) return "nothing to show";
    for (auto& s : C.steps) if (!s.merged && find(C.lemmas.begin(), C.lemmas.end(), s.how) == C.lemmas.end()) C.lemmas.push_back(s.how);
    C.goal = P.goal;
    return "";
}

}   // namespace condense

}   // namespace adglibgeoprover
