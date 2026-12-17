// ADGlibSpecification2Diagram.h: see ADGlibSpecification2Diagram.cpp.
#ifndef ADGLIBPROVER_SPECIFICATION2DIAGRAM_H
#define ADGLIBPROVER_SPECIFICATION2DIAGRAM_H

#include <map>
#include <set>
#include <string>
#include <vector>
#include "ADGlibProver.h"
#include "ADGlibProof.h"

namespace adglib {

namespace fig {

// ---------------------------------------------------------------------------------------

struct FigureOptions {
    double timeLimit = 20;   // seconds for finding the coordinates
    unsigned seed = 1;   // the random seed
    bool verbose = false;
};

// ---------------------------------------------------------------------------------------

// The figure of the premises of a conjecture (a port of the geometricReasoningToolkit): <base>_premises.gcl,
// _construction_plan.txt, _statement.tex and <conjName>_exists.gcl in dir
class FigureMaker {
public:
    FigureOptions options;
    // "" if the figure was made, else the reason
    string make(const string& conjName, const vector<string>& vars, const vector<FormP>& premF, const FormP& goalF,
                const FigRules& rules, const string& dir, const string& base) const;
};

// ---------------------------------------------------------------------------------------

// The proof illustration of a proof, over the figure of its premises (<conjecture>_exists.gcl, a GCLC procedure over
// the points p_<x>, in dir), with the procedures draw_<predicate> of predicates.gcl: <name>_proof.gcl (the
// construction, the premises and the goal) and <name>_proof_animation.gcl (the proof step by step). A fact is drawn if
// all its points are in the figure: a predicate by its procedure, an equation by the segments of the point arguments
// of its terms. Fresh points of existential steps are not in the figure, and their facts are not drawn.
class ProofIllustration {
public:
    ProofIllustration(const Proof& proof, const string& dir) : proof(proof), dir(dir) {}
    bool write(const string& name);   // false without a figure of the premises

private:
    const Proof& proof;
    string dir;
    string conj, args;   // the procedure <conj>_exists { args }
    set<string> pts;   // its points
    map<string, int> procedures;   // draw_<pred> -> number of parameters

    bool readFigure();
    void readProcedures();
    void segments(const ProofTerm& t, set<pair<string, string>>& S, bool& ok) const;
    string draw(const ProofFact& f, int style) const;
    string head() const;
    void writeFigure(const string& file) const;
    void writeAnimation(const string& file) const;
};

// ---------------------------------------------------------------------------------------

// file and shell helpers
string shellQuoted(const string& s);   // s quoted for the shell
long fileSize(const string& file);   // the size of a file (-1: none)
string readFile(const string& file);   // the contents of a file ("" if none)
int runShell(const string& command);   // runs a shell command; its exit code
string shellOutput(const string& command);   // runs a shell command; its output

}   // namespace fig

}   // namespace adglib

#endif
