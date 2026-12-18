# Larus

Larus is a prover for coherent logic, a fragment of first order logic. It has several proving
engines available. One is based on forward chaining and instantiations. The others are based on
a paradigm "theorem proving as constraint solving", i.e. on
encoding a proof of the theorem being proved to SAT or SMT. Encoding to SAT is performed via
the tool URSA. SAT solving is done using the embedded solver clasp (https://potassco.org/clasp/). 
Encoding to SMT use one of four SMT theories: QF_BV, QF_LIA, QF_UFBV, QF_UFLIA.
The `geo` engine is a forward-chaining prover for plane geometry, for conjectures stated with
the ADGlib library of geometric predicates.

Proofs can be exported to Rocq (formerly Coq), Isabelle, Mizar, LaTeX and HTML.

## Related publications


- Predrag Janičić, Julien Narboux. Theorem Proving as Constraint Solving with Coherent Logic. Journal of Automated Reasoning, 2022, 66 (4), pp.689-746. [⟨10.1007/s10817-022-09629-z⟩](https://link.springer.com/article/10.1007/s10817-022-09629-z) ([bib](https://hal.science/hal-03632665/bibtex), [⟨hal-03632665⟩](https://hal.science/hal-03632665).
- Salwa Tabet Gonzalez, Predrag Janičić, Julien Narboux. Automated Completion of Statements and Proofs in Synthetic Geometry: an Approach based on Constraint Solving. Automated Deduction in Geometry 2023, Sep 2023, Belgrade, Serbia ([bib](https://hal.science/hal-04226900/bibtex), [⟨hal-042226900⟩](https://hal.science/hal-04226900))
- Predrag Janičić, Julien Narboux. Automated generation of illustrated proofs in geometry and beyond. Annals of Mathematics and Artificial Intelligence, 2023, . [⟨10.1007/s10472-023-09857-y⟩](https://link.springer.com/article/10.1007/s10472-023-09857-y). ([bib](https://hal.science/hal-04230795/bibtex),[⟨hal-04230795⟩](https://hal.science/hal-04230795))
- Predrag Janičić: Theorem Proving as Constraint Solving for Coherent Logic with Function Symbols. 
Journal of Automated Reasoning, 2025, 69 (29).  [⟨0.1007/s10817-025-09742-9⟩](https://link.springer.com/article/10.1007/s10817-025-09742-9).


### License

This software is distributed under the licence GPLv3.

## Install

### macOS: Homebrew

Larus can be installed with [Homebrew](https://brew.sh). Homebrew builds it from the latest
`master` and also installs `z3`:

```bash
brew install --HEAD jnarboux/larus/larus
```

To update it to the latest `master`: `brew upgrade --fetch-HEAD larus`.

### Debian and Ubuntu: package

The continuous integration (GitHub Actions, workflow *Build*) builds a Debian package
`larus_<version>_amd64.deb` at each commit: download the artifact `larus-linux-x86_64` of a run
(this needs a GitHub account), unzip it, then install the package with `apt`, which also installs `z3`:

```bash
sudo apt install ./larus_*.deb
```

The package installs `larus` in `/usr/bin` and examples in `/usr/share/larus/examples`.
`sudo apt remove larus` uninstalls it.

### Docker

The image [`jnarboux/larus`](https://hub.docker.com/r/jnarboux/larus) on Docker Hub has Larus
with all the tools it can call, except URSA, MiniZinc, Prover9, Isabelle and Mizar: z3,
Rocq 9.1.1 (with its standard library and the Larus tactics, so `-vrocq` works in any folder),
Vampire 5.1.2 (`-h`) and GCLC (figures). `latest` follows `master`, and each tag `v*` has an image
of the same name. The image is for amd64; on Apple Silicon, Docker runs it through emulation.

To prove a problem of the current folder, with the proofs written to `proofs/` in this folder:

```bash
docker run --rm -v "$PWD":/work -u "$(id -u):$(id -g)" jnarboux/larus -estl -vrocq problem.p
```

The examples are in `/usr/share/larus/examples` in the image.
To build the image from the sources: `docker build -t larus .`

### Linux and macOS: binaries

The same runs of the continuous integration also provide the binaries alone, in the artifacts
`larus-linux-x86_64` (`larus-linux-x86_64.tar.gz`) and `larus-macos-arm64`
(`larus-macos-arm64.tar.gz`, for Apple Silicon). Put `larus` in a folder of your `PATH`.
For a tag `v*`, the package and the binaries are also attached to the GitHub release.

### Build from sources

Larus is written in C++17 and needs only a C++ compiler (g++ or clang++) and `make`:

```bash
git clone https://github.com/janicicpredrag/Larus.git
cd Larus
make
```

This builds `./larus`. Other targets:
   - `make debug`: `./larus-debug`, without optimizations;
   - `make check`: quick tests with the `stl` engine, which needs no external tool;
   - `make test`: the regression tests of `continuous-integration/` with the engines stl, smtbv,
     smtufbv and geo, the proofs checked by Rocq if it is installed (a few minutes; `JOBS=8` to run
     more at a time); the known failures are listed in `continuous-integration/known_failures.txt`;
   - `make rocq`: compiles the Rocq tactics used by `-vrocq`;
   - `make help`: the list of targets.

### Dependencies

Larus can use the following external tools : 

All of them are optional: the `stl` and `geo` engines need none.

Underlying constraint solvers:
   - URSA (http://www.matf.bg.ac.rs/~janicic/software/ursa.zip) 
   - Z3 (https://github.com/Z3Prover/z3)
   - MiniZinc (https://www.minizinc.org/)
   - OR-Tools https://developers.google.com/optimization
   
FOL provers for hammering:
   - Vampire (https://vprover.github.io/)
   - Prover9 (https://github.com/ai4reason/Prover9)
   
Proof assistants for verification of generated proofs:
   - Rocq, formerly Coq (https://rocq-prover.org/): tested with Rocq 9.1.1 and its standard
     library rocq-stdlib 9.1.0; `-vrocqplain` needs only `rocq-core`
   - Mizar (http://mizar.org/)
   - Isabelle (https://isabelle.in.tum.de/)

Illustrations and figures:
   - GCLC (https://github.com/janicicpredrag/gclc)

Larus assumes these tools are in the PATH.
URSA is invoked when the option `-eursa` is used.
Z3 is invoked when the options `-esmtbv -esmtlia -esmtufbv` are used.
MiniZinc with or-tools is invoked when the option `-eminizinc` is used.

Vampire is invoked when the option `-h` is used.
Prover9 is invoked when the option `-r` is used with appropriate prover invokation string.

Rocq (`rocq compile`) is invoked when the option `-vrocq` or `-vrocqplain` is used
(`-vcoq` and `-vcoqplain` are still accepted).
Mizar is invoked when the option `-vmizar` is used.
Isabelle is invoked when the option `-visa` is used.

GCLC is invoked for the figures of ADGlib conjectures (LaTeX and HTML exports) and when
the options `-gclca` or `-gclcp` are used.
 

## Input
 
Accepted input format is the standard TPTP FOF format, **restricted to formulas which are in coherent logic form**.

## Output

Larus reports its result as a status of the SZS ontology of TPTP:
   - `% SZS status Theorem`: a proof was found;
   - `% SZS status Unknown`: no proof was found;
   - `% SZS status TimeOut`: the time limit was reached;
   - `% SZS status Inappropriate`: wrong parameters or input (an error message says why);
   - `% SZS status Error`: the input file cannot be read.

The proofs are written to the folder `proofs/` of the current directory; Larus makes it if it
does not exist (not with `-noproof`).

## Usage 

`larus -l<time limit> -f<format> -s -e<stl|ursa|smtlia|smtbv|geo|...> -n<max nesting> -p<max proof length> -vrocq filename `

`larus` without arguments prints the list of options.

   `-l<time limit>`       for time limit; example: -l10; default: 10s

   `-f<format>`           for input format (only tptp is supported at the moment); example `-ftptp`; default: `tptp`

   `-s`                   for search for a shortest proof; example: `-s`; default: no, stop at the first proof found

   `-d`                   for disabling proof simplification; default is false

   `-i`                   without inlining simple axioms; default is true

   `-x`                   find a proof of length equal to the given length; default is false = length <= n

   `-e<engine>`           for proving engine (stl, ursa, smtlia, smtbv, smtuflia, smtufbv, minizinc, geo); 
                          when using minizinc, the solver or-tools is used;
                          geo: a forward-chaining prover for ADGlib geometry; -n, -m, -k, -p do not apply;
                          function symbols within formula can be used only with smtufbv;
                          examples: `-eursa`; default: `smtbv`

   `-n<max nesting>`      for maximal proof depth in which a fact can be used; example: `-n3`; default: `2`

   `-m<starting length>`  for the size of the proof search to start with (support for smt engines only); 
                          example: `-m4`; default: 5

   `-p<max proof length>` for maximal proof length (for engines ursa/smt); example: `-p64`; default: `42`
   
   `-k<increment>`        for the step between subsequent proof lengths; example: `-k2`; default: `12`

   `-nonegelim`           do not use negation elimination axiom (R & ~R => false)

   `-noexcludedmiddle`    do not use excluded middle axiom (R | ~R)

   `-h<time>`             use a FOL prover for filtering out needed axioms (`<time>` is optional, default: `18`)
   
   `-r<invoke>`           the way the external FOL prover is invoked as a hammer to filter out the needed 
                          axioms; '#' is to be used in place of an input file name
                          examples: -r'vampire --mode casc --cores 0 --proof tptp --output_mode ucore # ';
                          -r'tptp_to_ladr < # | prover9 2> /dev/null';
                          default:   'vampire --mode casc --cores 0 --proof tptp --output_mode ucore # '

   `-a<invoke>`           the way the external prover is invoked as a hammer for abduction 
   
   `-u`                   full-hammering - no proving, only hammering until a fixed point 
                          is reached; the output file name is input name plus suffix '_fh'
                          default: false

   `-v<prover>`           for generating and verifying the proof by an interactive theorem prover (rocq, rocqplain, mizar, isa);
                          rocqplain: a Rocq proof that needs no library; -vcoq and -vcoqplain are still accepted;
                          example: `-vrocq`; default: none

   `-t`                   for showing the proof on the terminal

   `-html`                for writing the proof as an HTML page (`proofs/PROOF<name>.html`)

   `-noproof`             only proving: no proof files, condensed proof or illustrations; default: false
 
   `-b<number of abducts>` number of abducts; default: 0
                          (support for abducts is not implemented for stl/ursa proving engines)
 
   `-gclca`               for generating a GCLC illustration of the proof based on illustrations of axioms.      
                          default is false

   `-gclcp`               for generating a GCLC illustration of the proof based on illustrations of predicates.
                          default is false

For an ADGlib conjecture (one that includes the ADGlib axioms and uses only their symbols), with
any engine, the LaTeX and HTML proofs also have the statement in words, the figure of the premises,
a condensed proof and an illustration of the proof (made with GCLC, if it is in the PATH).

## Example
 
 Running the following command in the Larus directory:
 `./larus -esmtbv -vrocq -m18 benchmarks/tptp-problems/euclid-native-eq/008_proposition_03.p`
 uses Z3 smt solver to find a proof starting by looking for a proof of length 18, then the proof is checked by Rocq.
 The proofs are written in the `proofs` subdirectory (made by Larus if it does not exist).
 
```

--------------------------------------------------------------------
--- Reading axioms and conjecture : 
--- Theorem to be proved: 
       File name:    benchmarks/tptp-problems/euclid-native-eq/008_proposition_03.p
       Theorem name: propsame_sideition_03
       Conjecture:   (! [A,B,C,D,E,F] : (? [X] : ((lt(C,D,A,B) & cong(E,F,A,B)) => ((between(E,X,F) & cong(E,X,C,D))))))
--- Input axioms : 
          Axiom 0: lemma_congruencesymmetric: (! [A,B,C,D] : ((cong(B,C,A,D)) => ((cong(A,D,B,C)))))
          Axiom 1: lemma_lessthancongruence: (! [A,B,C,D,E,F] : ((lt(A,B,C,D) & cong(C,D,E,F)) => ((lt(A,B,E,F)))))
          Axiom 2: deflessthan: (! [A,B,C,D] : (? [X] : ((lt(A,B,C,D)) => ((between(C,X,D) & cong(C,X,A,B))))))
          Axiom 3: deflessthan2: (! [A,B,C,D,X] : ((between(C,X,D) & cong(C,X,A,B)) => ((lt(A,B,C,D)))))
--- Normalization to CL2 : input size: 4
          Input Axiom: (! [A,B,C,D] : ((cong(B,C,A,D)) => ((cong(A,D,B,C)))))
          Input Axiom: (! [A,B,C,D,E,F] : ((lt(A,B,C,D) & cong(C,D,E,F)) => ((lt(A,B,E,F)))))
          Input Axiom: (! [A,B,C,D] : (? [X] : ((lt(A,B,C,D)) => ((between(C,X,D) & cong(C,X,A,B))))))
                    0. (! [A,B,C,D,X] : ((between_cong_2(A,B,C,D,X)) => ((between(C,X,D)))))
                    1. (! [A,B,C,D,X] : ((between_cong_2(A,B,C,D,X)) => ((cong(C,X,A,B)))))
                    2. (! [A,B,C,D] : (? [X] : ((lt(A,B,C,D)) => ((between_cong_2(A,B,C,D,X))))))
          Input Axiom: (! [A,B,C,D,X] : ((between(C,X,D) & cong(C,X,A,B)) => ((lt(A,B,C,D)))))
          New conjecture: (! [A,B,C,D,E,F] : (? [X] : ((lt(C,D,A,B) & cong(E,F,A,B)) => ((between_cong_0(C,D,E,F,X))))))
          Additional axioms: 
                    0. (! [C,D,E,F,X] : ((between(E,X,F) & cong(E,X,C,D)) => ((between_cong_0(C,D,E,F,X)))))
          Definitions : 
          between_cong_2(A,B,C,D,X) -> ((between(C,X,D) & cong(C,X,A,B)))
          between_cong_0(C,D,E,F,X) -> ((between(E,X,F) & cong(E,X,C,D)))
--- Adding axioms for negation elimination.
--- Adding axioms for excluded middle.
--- Reachability filtering: filtering out input axioms (input: 13)
       After filtering by reachability: output size: 13
          Axiom 0: lemma_congruencesymmetric: (! [A,B,C,D] : ((cong(B,C,A,D)) => ((cong(A,D,B,C)))))
          Axiom 1: lemma_lessthancongruence: (! [A,B,C,D,E,F] : ((lt(A,B,C,D) & cong(C,D,E,F)) => ((lt(A,B,E,F)))))
          Axiom 2: deflessthan: (! [A,B,C,D] : (? [X] : ((lt(A,B,C,D)) => ((between_cong_2(A,B,C,D,X))))))
          Axiom 3: deflessthanAuxConjDisj1: (! [A,B,C,D,X] : ((between_cong_2(A,B,C,D,X)) => ((cong(C,X,A,B)))))
          Axiom 4: deflessthanAuxConjDisj0: (! [A,B,C,D,X] : ((between_cong_2(A,B,C,D,X)) => ((between(C,X,D)))))
          Axiom 5: deflessthan2: (! [A,B,C,D,X] : ((between(C,X,D) & cong(C,X,A,B)) => ((lt(A,B,C,D)))))
          Axiom 6: propsame_sideition_03AuxGoal0: (! [C,D,E,F,X] : ((between(E,X,F) & cong(E,X,C,D)) => ((between_cong_0(C,D,E,F,X)))))
          Axiom 7: nnncongNegElim: (! [A,B,C,D] : ((cong(A,B,C,D) & nnncong(A,B,C,D)) => (($false))))
          Axiom 8: nnnltNegElim: (! [A,B,C,D] : ((lt(A,B,C,D) & nnnlt(A,B,C,D)) => (($false))))
          Axiom 9: nnnbetweenNegElim: (! [A,B,C] : ((between(A,B,C) & nnnbetween(A,B,C)) => (($false))))
          Axiom 10: congExcludedMiddle: (! [A,B,C,D] : ((cong(A,B,C,D)) | (nnncong(A,B,C,D))))
          Axiom 11: ltExcludedMiddle: (! [A,B,C,D] : ((lt(A,B,C,D)) | (nnnlt(A,B,C,D))))
          Axiom 12: betweenExcludedMiddle: (! [A,B,C] : ((between(A,B,C)) | (nnnbetween(A,B,C))))
--- Saturating for inlining. 
       Derived lemma (0): (! [A,B,C,D,X] : ((between_cong_2(A,B,C,D,X)) => ((cong(A,B,C,X)))))
       After saturation: output size: 14
          Univ axioms - to be inlined: 
          Simple implication axioms - to be inlined: 
             Axiom 0: lemma_congruencesymmetric: (! [A,B,C,D] : ((cong(B,C,A,D)) => ((cong(A,D,B,C)))))
             Axiom 3: deflessthanAuxConjDisj1: (! [A,B,C,D,X] : ((between_cong_2(A,B,C,D,X)) => ((cong(C,X,A,B)))))
             Axiom 4: deflessthanAuxConjDisj0: (! [A,B,C,D,X] : ((between_cong_2(A,B,C,D,X)) => ((between(C,X,D)))))
             Axiom 13: deflessthanAuxConjDisj1sat0: (! [A,B,C,D,X] : ((between_cong_2(A,B,C,D,X)) => ((cong(A,B,C,X)))))
          To be used explicitly in MP steps: 
             Axiom 1: lemma_lessthancongruence: (! [A,B,C,D,E,F] : ((lt(A,B,C,D) & cong(C,D,E,F)) => ((lt(A,B,E,F)))))
             Axiom 2: deflessthan: (! [A,B,C,D] : (? [X] : ((lt(A,B,C,D)) => ((between_cong_2(A,B,C,D,X))))))
             Axiom 5: deflessthan2: (! [A,B,C,D,X] : ((between(C,X,D) & cong(C,X,A,B)) => ((lt(A,B,C,D)))))
             Axiom 6: propsame_sideition_03AuxGoal0: (! [C,D,E,F,X] : ((between(E,X,F) & cong(E,X,C,D)) => ((between_cong_0(C,D,E,F,X)))))
             Axiom 7: nnncongNegElim: (! [A,B,C,D] : ((cong(A,B,C,D) & nnncong(A,B,C,D)) => (($false))))
             Axiom 8: nnnltNegElim: (! [A,B,C,D] : ((lt(A,B,C,D) & nnnlt(A,B,C,D)) => (($false))))
             Axiom 9: nnnbetweenNegElim: (! [A,B,C] : ((between(A,B,C) & nnnbetween(A,B,C)) => (($false))))
             Axiom 10: congExcludedMiddle: (! [A,B,C,D] : ((cong(A,B,C,D)) | (nnncong(A,B,C,D))))
             Axiom 11: ltExcludedMiddle: (! [A,B,C,D] : ((lt(A,B,C,D)) | (nnnlt(A,B,C,D))))
             Axiom 12: betweenExcludedMiddle: (! [A,B,C] : ((between(A,B,C)) | (nnnbetween(A,B,C))))
--- Support for case splits turned ON. 
--------------------------------------------------------------------
--- Instantiating the goal.

Looking for a proof of length: 18 (remaining time: 10.00s); 
  --proof encoding...(remaining time: 9.89s); 
  --invoking solver... reading model... (remaining time: 8.66s);  proof FOUND! 
  --proof reconstruction...(remaining time: 8.66s); 
Length of the shortest proof found: 18

The proof found size (without assumptions): 4

Done! (simplified proof length without assumptions: 4)
Verifying Rocq proof ... RocqCorrect!

Elapsed time: 1.46s
% SZS status Theorem
```

## Checking proofs using Rocq

The proofs have been tested with Rocq 9.1.1 and rocq-stdlib 9.1.0. Rocq 9.0 or later is needed:
the proofs import `Classical` from `Stdlib` and are checked with `rocq compile`.

In order to check the output using Rocq (formerly Coq) first you need to compile the Rocq tactics
necessary for checking the proofs, with `make rocq` in the root folder.

The option `-vrocq` generates a `.v` file in the `proofs` directory and compiles it with `rocq compile`.
The option `-vrocqplain` generates a proof that needs no library, neither these tactics nor
`Stdlib`; it is checked with `rocq compile` too.

## Checking proofs using Isabelle

Issue the following command in your working folder for Larus, assuming there is already a folder `proofs`:

`~/Isabelle2024/bin/isabelle mkroot proofs/LarusSession`

Then, in the newly created folder LarusSession, you might need to update the file ROOT, so its contents is:

```
session LarusSession = HOL +
  options [document = pdf, document_output = "output"]
theories
   Larus
document_files
   "root.tex"
```

Here, in this folder, the proof files (always under the name `Larus.thy`) will be generated by larus.
The above should be done just once and the system is ready for verification of Isabelle proofs.

In each particular invocation of larus, the absolute path to your Isabelle bin folder (e.g. `~/Isabelle2024/bin/`) should be given as an argument to larus, after the option `-visa`, e.g:
`./larus myexample -visa "~/Isabelle2024/bin/"`

If this folder is not given, then larus does not verify the generated proof (nor it generates the file `Larus.thy`). 
In both cases (whether or not the folder is given), if the option `-visa` is used, larus will generate a file with Isabelle proof of your theorem, in the subfolder `proofs`, under the name that contains the name of the input file. 

## Hints 

The support for hints uses hints given through the input files specifying the conjecture.
Currently, only the TPTP/fof format is supported. Hints are supported by the URSA and
SMT proving engines (`-eursa`, `-esmtbv`, ...), not by `stl` and `geo`.

The following examples illustrate the usage of hints. Let us consider the following 
TPTP/fof example:

```
fof(ax1,axiom,(! [A,B] : (p(A,B) => r(B,A)))).
fof(ax2,axiom,(! [A,B] : (p(A,B) => q(B,A)))).
fof(ax3,axiom,(! [A,B] : (r(A,B) => r(B,A)))).
fof(ax4,axiom,(! [A,B] : (r(A,B) => p(B,A)))).
fof(ax5,axiom,(! [A,B] : (q(A,B) => q(B,A)))).
fof(ax6,axiom,(! [A,B] : (q(A,B) => p(B,A)))).
fof(ch,conjecture,(! [A,B] : (p(A,B) => p(B,A)))).
```

The hints can be given within such file (the position is irrelevant).

The hint:
  `fof(hintname0, hint, r(_,_), _, _).`
imposes that a fact `r(_,_)` will be present in some step of the proof. Arguments `_` 
show that there is no constraint on the arguments in that proof step.

The hint:
  `fof(hintname0, hint, q(1,0), 5, _).`
imposes that a fact `q(1,0)` will be present in the step 5 of the proof. The arguments 
will be 0th and 1st constants introduced.

The hint:
  `fof(hintname0, hint, r(_,_), 1, _).`
imposes that a fact `r(_,_)` will be present in the step 1 of the proof.
Here the numbering includes initial assumption steps. 

The hint:
  `fof(hintname0, hint, _, _, ax2(_,_)).`
imposes that the axiom ax2 must be used in the proof, not specified in which proof step.

The hint:
  `fof(hintname0, hint, _, 3, ax2(0,1)).`
imposes that the axiom ax2 must be used in the step 3, over the 0th and the 1st
constant introduced.

The hint:
  `fof(hintname0, hint, _, 3, ax2(A,A)).`
imposes that the axiom ax2 must be used in the step 3, in such a way that the
first and the second universal variable are instantiated by the same constant.

Note that the simplification at the end may eliminate the described proof 
step if it is redundant.


## Benchmarks
 
 Scripts for running benches is file `benchmarks/run_benches.sh` and benchmarks are available  in the directory
 `benchmarks/tptp-problems/`.
