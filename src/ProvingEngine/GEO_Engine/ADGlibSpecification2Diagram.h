// ADGlibSpecification2Diagram.h: see ADGlibSpecification2Diagram.cpp.
#ifndef ADGLIBGEOPROVER_SPECIFICATION2DIAGRAM_H
#define ADGLIBGEOPROVER_SPECIFICATION2DIAGRAM_H

#include <string>
#include <vector>
#include "ADGlibGeoProver.h"

namespace adglibgeoprover {

namespace fig {

extern double TIME_LIMIT;   // seconds for finding the coordinates
extern unsigned SEED;       // the random seed
extern bool VERBOSE;

// the figure of the premises: <base>_premises.gcl, _construction_plan.txt, _statement.tex and <conjName>_exists.gcl
// in dir; returns "" or the reason
string make(const string& conjName, const vector<string>& vars, const vector<FormP>& premF, const FormP& goalF,
            const FigRules& rules, const string& dir, const string& base);

// the proof illustration of THE_PROOF: <n>_proof.gcl and <n>_proof_animation.gcl in D; false without a figure
bool proofFigure(const string& D, const string& n);

// file and shell helpers
string q(const string& s);           // s quoted for the shell
long fsize(const string& f);         // the size of a file (-1: none)
string readAll(const string& f);
int sh(const string& cmd);           // runs a shell command; its exit code
string out(const string& cmd);       // runs a shell command; its output

}   // namespace fig

}   // namespace adglibgeoprover

#endif
