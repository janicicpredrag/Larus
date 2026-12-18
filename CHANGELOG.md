# Changelog

The main changes of Larus, reconstructed from the git history. Only `v1.0` is tagged;
the later sections group the changes by period.

## Unreleased (2026)

### Packaging and build
- Continuous integration (GitHub Actions): Linux and macOS binaries at each commit, attached to
  a release for each `v*` tag.
- Debian package (`larus_<version>_amd64.deb`, depends on z3), built, installed and tested by the CI.
- Homebrew: `brew install --HEAD jnarboux/larus/larus`.
- New build system: `make`, `make debug`, `make asan`, `make check` (smoke tests); the sources
  moved to `src/`; the StarExec scripts and the prebuilt binaries removed.

### Proving engines
- `geo` engine (`-egeo`): the ADGlib forward-chaining prover for plane geometry, with SInE axiom
  selection as a fallback, auxiliary points (P1, P2, ...) and the ADGlib signature
  (`fullAngle`, `betweenNonStrict`, `isoscelesStrict`, `triangleNdg`, ...).
- `stl` engine rewritten: simplification on the fly, deduction support.
- URSA engine: soundness of the encoding and of the search for shortest proofs fixed.
- The old SMT engine removed; the new one is now the only SMT engine.
- Proofs simplified by removing redundant case splits.
- Hints: constants and terms as justification arguments (UFBV); a hint now restricts the encoding
  of its proof step to the axiom it names.
- `-u` filters out the premises as well as the axioms.
- An unused universally quantified variable is a warning, not an error.
- The folder `proofs/` is made if it does not exist.
- A failed verification by a proof assistant is reported, with a non-zero exit status.

### Proof export
- Coq is now called Rocq: options `-vrocq` and `-vrocqplain` (`-vcoq` and `-vcoqplain` still
  accepted), proofs checked with `rocq compile`, `make rocq` for the tactics.
- HTML export (`-html`): one self-contained page per proof, with collapsible cases and, for
  ADGlib conjectures, the condensed proof, the statement in words and the figures (SVG).
- ADGlib proofs: a condensed proof before the complete one, the statement in natural language,
  the figure of the premises and an illustration of the proof (LaTeX and HTML).
- Rocq export without libraries (`-vcoqplain`); the equality steps of `geo` as proof terms.
- Rocq export: inlinable axioms declared as hints.
- Isabelle and Mizar exports for proofs without the CL2 transformation (`stl`, `geo`).

### Geometric reasoning toolkit and semantic guidance
- Semantic guidance tool (December 2025): uses a numerical model of the geometric configuration
  (a figure) to guide the proof search; it became the geometric reasoning toolkit.
- Geometric reasoning toolkit: construction of figures from declarative descriptions
  (declarative to procedural), deduction of provable constraints, intersections of lines and
  circles, angle bisectors, incenter, ratios, `between4`, checks of the correctness of
  constructions, ADGlib support and verified figures.

## 2023 – 2025

### Logic
- Function symbols (coherent logic with function symbols, CLF), for the `smtufbv` engine:
  terms, witnesses, inlining, hints, abducts.
- `fol2clf`: conversion from first-order logic to CLF.
- Abduction: Larus can look for missing hypotheses (abducts) that make the conjecture provable,
  with consistency checks.
- Hints: richer syntax (variables, built-in axioms, constraints on step numbers) and better
  error messages.

### Proving engines
- New SMT engine (end of 2022), now the default (`smtbv`), with support for the substitution
  axioms of equality.
- MiniZinc / OR-Tools engine (`-eminizinc`).
- Hammering: Prover9 as an alternative to Vampire, a hammer for abducts, a second round of
  hammering, full hammering (`-u`).
- Option `-k` for the increment of the proof length; default starting length 5.
- Option `-t` to show the proof on the terminal.
- New parser for TPTP / coherent logic.

### Proof export
- Export to Mizar, with verification by Mizar (`-vmizar`).
- Export to Isabelle, with verification (`-visa`), also with inlined axioms.
- LaTeX export: the options used to run the prover.
- Illustrations generated for CLF proofs.

### Benchmarks
- TPTP SYN problems added to the benchmarks.

## 2021 – 2022

- Generation of illustrations of proofs with GCLC, with animations; a second approach based on
  the predicate symbols (`-gclca`, `-gclcp`).
- Fixes to the maximal nesting in the URSA encoding.
- A first version of the new, more readable SMT engine (October 2022).

## v1.0 (December 2020)

First tagged version, the prover described in *Theorem Proving as Constraint Solving with
Coherent Logic* (Janičić, Narboux, JAR 2022). The prover was named CLprover until October 2020.

### Proving engines
- `stl`: forward chaining with instantiations.
- `ursa`: encoding of the proof to SAT through URSA (solved with clasp).
- SMT engines on z3: `smtlia`, `smtbv`, `smtuflia`, `smtufbv`; incremental solving and
  symmetry breaking.
- Search for any proof of length up to n, or for a shortest proof (`-s`); options for the maximal
  nesting (`-n`), the starting proof length (`-m`), the maximal proof length (`-p`) and exact
  length (`-x`).
- Hammering: filtering of the axioms by Vampire (`-h`), and filtering by reachability.
- Inlining of simple axioms, such as permutations (disabled with `-i`).
- Saturation of axioms; transformation of coherent logic to its normal form CL2 and back.
- Native equality, negation, excluded middle and `false`; negation introduction (proof by
  contradiction) and ex falso quodlibet.
- Hints: partial proofs that guide the search.
- Input in TPTP syntax, with `include`.
- SZS status following the TPTP ontology.

### Proof export
- Export to Coq, with automatic verification (`-vcoq`).
- Export to LaTeX and as text; witnesses named w, w1, w2, ...

### Benchmarks
- Euclid's Elements, collinearity transitivity, coherent logic and crafted hard problems,
  with comparisons to Vampire, E, Zenon, iProver, nanoCoP, Geo, Coq and Isabelle.
