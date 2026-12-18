# Larus build. Run `make help` for the available targets.

# --- Build mode ---
# Each mode has its own objects and binary, so switching never mixes them.
MODE ?= release

CXX      ?= g++
CXXFLAGS ?=
LDFLAGS  ?=
LDLIBS   := -pthread

BASE_FLAGS := -std=c++17 -Wall -Wextra -Isrc

ifeq ($(MODE),release)
  # NDEBUG stays off: the assertions guard proof reconstruction.
  MODE_FLAGS :=  -O3
  TARGET     := larus
else ifeq ($(MODE),debug)
  MODE_FLAGS := -O0 -g
  TARGET     := larus-debug
else ifeq ($(MODE),asan)
  MODE_FLAGS := -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined
  LDFLAGS    += -fsanitize=address,undefined
  TARGET     := larus-asan
else
  $(error Unknown MODE '$(MODE)': use release, debug or asan)
endif

# --- Layout ---
# Objects live in build/obj. The rest of build/ belongs to Qt Creator.
BUILD_ROOT := build/obj
OBJDIR     := $(BUILD_ROOT)/$(MODE)
SRCDIR     := src
TOOLKIT    := GeometricReasoningToolkit

# --- Source files (relative to src/) ---
SOURCES := main.cpp \
           common.cpp \
           import.cpp \
           hammering.cpp \
           CLTheory/Formula.cpp \
           CLTheory/Theory.cpp \
           CLProof/CLProof.cpp \
           ProvingEngine/SMT_Engine/Expression.cpp \
           ProvingEngine/SMT_Engine/SMT_ProvingEngine.cpp \
           ProvingEngine/URSA_Engine/URSA_ProvingEngine.cpp \
           ProvingEngine/STL_Engine/STL_ProvingEngine.cpp \
           ProvingEngine/STL_Engine/STL_FactsDatabase.cpp \
           ProvingEngine/GEO_Engine/Geo_ProvingEngine.cpp \
           ProvingEngine/GEO_Engine/GeoProofPresentation.cpp \
           ProvingEngine/GEO_Engine/ADGlibProverData.cpp \
           ProvingEngine/GEO_Engine/ADGlibProver.cpp \
           ProvingEngine/GEO_Engine/ADGlibPreprocessing.cpp \
           ProvingEngine/GEO_Engine/ADGlibRuleCompiler.cpp \
           ProvingEngine/GEO_Engine/ADGlibSaturation.cpp \
           ProvingEngine/GEO_Engine/ADGlibProofExtraction.cpp \
           ProvingEngine/GEO_Engine/ADGlibProof.cpp \
           ProvingEngine/GEO_Engine/ADGlibProofCondensed.cpp \
           ProvingEngine/GEO_Engine/ADGlibSpecification2Diagram.cpp \
           ProvingEngine/GEO_Engine/ADGlibCartesianCalculations.cpp \
           ProofExport/ProofExport2Rocq.cpp \
           ProofExport/ProofExport2RocqPlain.cpp \
           ProvingEngine/GEO_Engine/ADGlibGeoLarusProofConversion.cpp \
           ProofExport/ProofExport2Isabelle.cpp \
           ProofExport/ProofExport2LaTeX.cpp \
           ProofExport/ProofExport2GCLC.cpp \
           ProofExport/ProofExport2GCLC_predicates.cpp \
           ProofExport/ProofExport2Mizar.cpp \
           ProofExport/ProofExport2Text.cpp \
           ProofExport/ProofExport2HTML.cpp \
           $(TOOLKIT)/Declarative2Procedural.cpp \
           $(TOOLKIT)/CartesianCalculations.cpp \
           $(TOOLKIT)/TPTPSupport.cpp \
           $(TOOLKIT)/Diagram.cpp

OBJECTS := $(SOURCES:%.cpp=$(OBJDIR)/%.o)
DEPS    := $(OBJECTS:%.o=%.d)

# Engines exercised by `make check`; stl needs no external solver.
ENGINES ?= stl

# --- Targets ---
.PHONY: all debug asan toolkit rocq coq check test clean help geo-data

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(OBJECTS) -o $@ $(LDFLAGS) $(LDLIBS)

$(OBJDIR)/%.o: $(SRCDIR)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(BASE_FLAGS) $(MODE_FLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

-include $(DEPS)

debug:
	$(MAKE) MODE=debug

asan:
	$(MAKE) MODE=asan

toolkit:
	$(MAKE) -C $(SRCDIR)/$(TOOLKIT)

# The rule files of the geo engine's figure module (src/ProvingEngine/GEO_Engine/data) compiled into Larus: run after
# changing one of them (it rewrites ADGlibProverData.cpp).
geo-data:
	python3 $(SRCDIR)/ProvingEngine/GEO_Engine/data/embed.py

# Compiles only the tactics; generated proofs in proofs/ are left alone.
rocq:
	rocq compile -R proofs src -q proofs/general_tactics.v

# the former name of the target
coq: rocq

check: all
	sh continuous-integration/check.sh ./$(TARGET) $(ENGINES)

# The regression tests (continuous-integration/run_tests.sh); JOBS runs at a time.
JOBS ?= 4
test: all
	sh continuous-integration/run_tests.sh -j $(JOBS) -l ./$(TARGET)

clean:
	rm -rf $(BUILD_ROOT) larus larus-debug larus-asan $(SRCDIR)/$(TOOLKIT)/geometricReasoningToolkit

help:
	@echo "make            build ./larus (optimized)"
	@echo "make debug      build ./larus-debug"
	@echo "make asan       build ./larus-asan (address + UB sanitizers)"
	@echo "make toolkit    build the geometric reasoning toolkit"
	@echo "make rocq       compile the Rocq tactics needed by -vrocq"
	@echo "make geo-data   compile the changed rule files of the geo figures (GEO_Engine/data) into Larus"
	@echo "make check      run the smoke tests (ENGINES=\"stl smtbv\" to choose)"
	@echo "make test       run the regression tests of continuous-integration/ (JOBS=4)"
	@echo "make clean      remove objects and binaries"
