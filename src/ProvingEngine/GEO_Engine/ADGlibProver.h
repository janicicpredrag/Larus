// ADGlibProver.h: the declarations shared by the files of the prover's core (namespace adglib).
#ifndef ADGLIBPROVER_H
#define ADGLIBPROVER_H

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace adglib {

using namespace std;

// ---- the syntax trees of TPTP fof formulas
struct Term {                      // variable (isVar) or function application / constant
    string name; bool isVar = false; vector<shared_ptr<Term>> args;
};
using TermP = shared_ptr<Term>;

// ---------------------------------------------------------------------------------------

struct Formula {                   // kinds: atom, eq, true, false, and, or, imp, all, ex, not
    string kind; string pred; vector<TermP> args; vector<shared_ptr<Formula>> sub; vector<string> vars;
};
using FormP = shared_ptr<Formula>;


// ---- the input: the formulas of a problem (includes resolved against -I<root>)
struct Input { string name, role; FormP f; };
extern bool READ_CNF;   // the inputs are cnf clauses (a proof: Unsatisfiable)
// "" if every predicate and function symbol and every constant of the inputs is ADGlib's (ADGlibSignature.h),
// otherwise the first one that is not, with the name of its input
string nonADGlibSymbol(const vector<Input>& in);
void conjuncts(const FormP& f, vector<FormP>& out);   // the conjuncts of a conjunction
// the conjecture ! [X..] : (P1 & ... => G): its variables, premises and goal
void splitConjecture(const FormP& f0, vector<string>& vars, vector<FormP>& prem, FormP& goal);

// ---------------------------------------------------------------------------------------

// the conjecture of a run: its variables, premises and goal
struct ConjInfo { string name; vector<string> vars; vector<FormP> prem; FormP goal; };

// ---- the prover
class Proof;   // the proof as data (ADGlibProof.h)
// the caller's export of a proof to a file (the axioms: as given to the prover, after its transformations); "" or the error
using ProofExport = string (*)(const Proof& P, const vector<pair<string, FormP>>& axioms, const string& file);

// ---------------------------------------------------------------------------------------

// the rules of the figure step (data/*.p, compiled in: RuleFiles()), parsed by the caller
struct FigRules { vector<Input> definitions, construction, pairs; };

// ---------------------------------------------------------------------------------------

struct GeoOptions {
    double timeLimit = 60;   // seconds
    bool proof = false;      // build the proof (GeoResult::proof)
    string proofFile;        // the caller's own export of the proof (exportProof) to this file
    ProofExport exportProof = nullptr;
    string figDir;           // the figure of the premises is made in this folder ("": no figure)
    bool figOnly = false;    // only the figure
    FigRules figRules;       // needed for a figure
    double sine = 0;         // SInE axiom selection: the tolerance (0: off, all the axioms; e.g. 3); incomplete
    int sineDepth = 0;       // SInE: the number of selection steps (0: until the fixpoint)
    double sineFallback = 3; // after ResourceOut or GaveUp with all the axioms: SInE with this tolerance in the
                             // remaining time (0: no fallback; not with sine > 0)
};

// ---------------------------------------------------------------------------------------

struct GeoResult {
    string status;           // the SZS status: Theorem, GaveUp, Timeout, ResourceOut, Inappropriate, ... (figOnly: "")
    double seconds = 0;      // the proving time
    string figureError;      // the figure: "" if it was made (or not asked for), else the reason
    shared_ptr<const Proof> proof;   // the proof found (options.proof), else null
};

// ---------------------------------------------------------------------------------------

// The prover. The problem: the axioms and the conjecture; name: the problem's name (the figure files are named after
// it). With all the axioms; after ResourceOut or GaveUp, the axioms selected by SInE (options.sineFallback) in the
// remaining time.
class ADGlibProver {
public:
    explicit ADGlibProver(GeoOptions o) : options(std::move(o)) {}
    GeoResult prove(vector<Input> in, const string& name) const;

private:
    GeoOptions options;
};

}   // namespace adglib

#endif
