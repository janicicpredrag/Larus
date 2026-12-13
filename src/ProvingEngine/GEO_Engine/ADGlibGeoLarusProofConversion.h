#ifndef GEOLARUSPROOFCONVERSION_H
#define GEOLARUSPROOFCONVERSION_H

// Between Larus and the ADGlib prover: the TPTP problem, and proofs in both directions. The point X of a theorem is
// the prover's constant p_x.

#include <map>
#include <string>
#include <vector>
#include "CLProof/CLProof.h"
#include "CLTheory/Theory.h"
#include "ProvingEngine/GEO_Engine/ADGlibGeoProof.h"

// FIGURE<name>, relative to the output folder
std::string FigureDir(const std::string &theoremName);

// the axioms of T (none if T is null) and the conjecture, in TPTP (shown with -show)
std::string GeoTPTPProblem(const Theory *T, const CLProof &proof);

// the same, as the prover's input (no text in between)
std::vector<adglibgeoprover::Input> GeoInputs(const Theory *T, const CLProof &proof);

// the rules of the figure step (data/*.p, compiled in), read by Larus's parser
adglibgeoprover::FigRules GeoFigRules();

// proof: its theorem and instantiation are set; returns "" or the reason
std::string GeoProofToCLProof(Theory &T, const std::vector<Fact> &premises, const adglibgeoprover::Proof &gp, CLProof &proof);

// linear proofs only; returns "" or the reason
std::string CLProofToGeoProof(Theory &T, const CLProof &proof, adglibgeoprover::Proof &gp);

// the complete proof of an ADGlib conjecture in geometric notation: the constants of the theorem's instantiation as
// its points (c39 -> p_a); a fact in words, as in the condensed proof but faithful ("" if it cannot be converted)
std::map<std::string, std::string> GeoPointConstants(const CLProof &proof);
std::string GeoFactWords(const Fact &f, const std::map<std::string, std::string> &constants);
// a compound term in SMT syntax (as in Larus's instantiations) in geometric notation ("" for an atom or if it cannot be parsed)
std::string GeoTermWords(const std::string &smt, const std::map<std::string, std::string> &constants);

#endif // GEOLARUSPROOFCONVERSION_H
