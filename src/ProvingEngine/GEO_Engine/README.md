# The proving engine `geo` (the ADGlib prover)

`larus -egeo problem.p` proves with the ADGlib prover, a forward-chaining coherent-logic prover with equality and
function symbols.

- The prover's core, in the namespace `adglibgeoprover` (so that its names do not clash with Larus's); each file with
  its header. The core has no parser and reads no files: it is given the axioms and the conjecture as syntax trees
  (`Input`, `Formula`) and gives the proof as data (`THE_PROOF`). The same files are used by GCLC; this folder has the
  master copy. Larus exports proofs only through its own classes (the hook `PROOF_EXPORT` stays empty):
  - `ADGlibGeoProver.cpp/.h`: the prover (rules, saturation, the entry point `prove(inputs, name, GeoOptions)`) and
    the construction of the proof after a successful search (the firings replayed in a congruence closure with a
    proof forest, the proof of the goal extracted backwards); the header has the declarations shared by the core;
  - `ADGlibGeoProof.cpp/.h`: the proof as data (`Proof`: terms, facts, listed axioms, steps), the LaTeX notation of
    proofs, and the hook `PROOF_EXPORT`;
  - `ADGlibGeoProofCondensed.cpp/.h`: the condensed proof: the condenser (from the proof as data) and the proof in
    words (LaTeX);
  - `ADGlibSpecification2Diagram.cpp/.h`: the figure of the premises (a port of `src/GeometricReasoningToolkit`) and
    the proof illustration (the premises and the goal drawn on it), both as GCLC files;
  - `ADGLib_signature.h`: the ADGlib names (a copy of `src/GeometricReasoningToolkit/ADGLib_signature.h`);
  - `ADGlibProverData.cpp/.h`: the compiled-in rule files (generated, see `data/`);
  - `data/`: the rule files of the figure module (`definitions.p`, `construction_rules.p`, `symmetries.p`,
    `pair_rules.p`) and the drawing procedures of the proof illustration (`predicates.gcl`). They are compiled in:
    `ADGlibProverData.cpp` is generated from them by `data/embed.py`, so the binary needs no data folder. After
    changing a file in `data/`, run `make geo-data` (then build).
- Only in Larus:
  - `ADGlibGeoLarusProofConversion.cpp/.h`: between Larus and the prover: the problem (`GeoInputs`: Larus's parsed
    axioms and conjecture converted into the core's syntax trees; `GeoTPTPProblem`: the same as TPTP text, shown with
    `-show`), the figure rules (`GeoFigRules`: the files of `data/` read by Larus's parser), proofs in both directions
    (with the shared conventions: points `p_<x>`, negations, equality axioms), the folder of the figure files.
  - `Geo_ProvingEngine.cpp/.h`: the engine geo (it calls `prove` directly, with the converted inputs and the figure
    rules), and, for ADGlib conjectures with any engine, the condensed proof (`CondenseCLProof`, before the complete
    proof in the LaTeX and text exports) and the illustrations (`PrepareIllustrations`: the statement in words, the
    figure of the premises and the proof illustration, drawn as TikZ by `gclc`, if it is in the PATH).
- The engine:
  - It gives the prover Larus's axioms as read and the conjecture, converted from Larus's structures (no text). With
    `-h`, the axioms are first filtered by the external prover. There is no CL2 normalization and no added negation,
    excluded-middle or equality axioms: `SetUpAxioms` returns right after the filtering.
  - It converts the prover's proof into Larus's `CLProof` (`ADGlibGeoLarusProofConversion`), so that Larus's exports
    apply. The proof is in terms of the given axioms: case splits on disjunctive axioms, contrapositives of lemmas
    (as case splits on excluded middle) and `A => C | $false` axioms are converted.
  - The equality steps are renamed to Larus's convention: `eq_refl`, `eq_sym`, `eq_trans` and `<symbol>EqSub<i>`.

Output, in `proofs/`:
- No files of the engine's own: the proof is converted into Larus's `CLProof` and exported by Larus only:
  `PROOF<name>pGEO0.tex`, plus `-vcoq` and the other export options.
- For an ADGlib conjecture: the figure files in `FIGURE<name>/` (`larus_conjecture_*`: the construction plan, the
  figure of the premises, the statement in words, the proof illustration and its animation, as GCLC files and TikZ).

Not supported yet:
- conversion into a `CLProof`: an excluded middle with other cases, and a contrapositive of a lemma with existential
  conclusions; then the proof is reported as not converted;
- the condensed proof of a proof with case splits or by contradiction.

The prover keeps its state in global variables, so there is one run per process. Larus runs the engine once, on the
whole conjecture; conjunctive goals are not split.
