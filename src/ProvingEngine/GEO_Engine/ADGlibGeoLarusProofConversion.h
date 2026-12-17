#ifndef GEOLARUSPROOFCONVERSION_H
#define GEOLARUSPROOFCONVERSION_H

// Between Larus and the ADGlib prover: the TPTP problem, and proofs in both directions. The point X of a theorem is
// the prover's constant p_x.

#include <map>
#include <string>
#include <vector>
#include "CLProof/CLProof.h"
#include "CLTheory/Theory.h"
#include "ProvingEngine/GEO_Engine/ADGlibProof.h"

// the name of the problem given to the prover; the figure files are named after it
const std::string GEO_CONJECTURE = "larus_conjecture";

// FIGURE<name>, relative to the output folder
std::string FigureDir(const std::string& theoremName);

// the axioms of T (none if T is null) and the conjecture, in TPTP (shown with -show)
std::string GeoTPTPProblem(const Theory* T, const CLProof& proof);

// the same, as the prover's input (no text in between)
std::vector<adglib::Input> GeoInputs(const Theory* T, const CLProof& proof);

// the rules of the figure step (data/*.p, compiled in), read by Larus's parser
adglib::FigRules GeoFigRules();

// proof: its theorem and instantiation are set; returns "" or the reason
std::string GeoProofToCLProof(Theory& T, const std::vector<Fact>& premises, const adglib::Proof& gp, CLProof& proof);

// linear proofs only; returns "" or the reason
std::string CLProofToGeoProof(Theory& T, const CLProof& proof, adglib::Proof& gp);

// the complete proof of an ADGlib conjecture: the constants of the theorem's instantiation as its points (c39 -> p_a)
std::map<std::string, std::string> GeoPointConstants(const CLProof& proof);

#endif   // GEOLARUSPROOFCONVERSION_H
