#-------------------------------------------------
#
# Project created by QtCreator 2017-10-24T17:28:44
#
#-------------------------------------------------

#QT       -= core

#QT       -= gui

TARGET = larus
CONFIG   += console c++11
CONFIG   -= app_bundle

TEMPLATE = app


INCLUDEPATH += src

SOURCES += src/main.cpp \
    src/CLTheory/Formula.cpp \
    src/CLTheory/Theory.cpp \
    src/CLProof/CLProof.cpp \
    src/GeometricReasoningToolkit/CartesianCalculations.cpp \
    src/GeometricReasoningToolkit/Diagram.cpp \
    src/GeometricReasoningToolkit/TPTPSupport.cpp \
    src/ProvingEngine/SMT_Engine/Expression.cpp \
    src/ProvingEngine/SMT_Engine/SMT_ProvingEngine.cpp \
    src/ProvingEngine/URSA_Engine/URSA_ProvingEngine.cpp \
    src/ProvingEngine/STL_Engine/STL_ProvingEngine.cpp \
    src/ProvingEngine/STL_Engine/STL_FactsDatabase.cpp \
    src/ProvingEngine/GEO_Engine/Geo_ProvingEngine.cpp \
    src/ProvingEngine/GEO_Engine/GeoProofPresentation.cpp \
    src/ProvingEngine/GEO_Engine/ADGlibProverData.cpp \
    src/ProvingEngine/GEO_Engine/ADGlibProver.cpp \
    src/ProvingEngine/GEO_Engine/ADGlibPreprocessing.cpp \
    src/ProvingEngine/GEO_Engine/ADGlibRuleCompiler.cpp \
    src/ProvingEngine/GEO_Engine/ADGlibSaturation.cpp \
    src/ProvingEngine/GEO_Engine/ADGlibProofExtraction.cpp \
    src/ProvingEngine/GEO_Engine/ADGlibProof.cpp \
    src/ProvingEngine/GEO_Engine/ADGlibProofCondensed.cpp \
    src/ProvingEngine/GEO_Engine/ADGlibSpecification2Diagram.cpp \
    src/ProvingEngine/GEO_Engine/ADGlibCartesianCalculations.cpp \
    src/ProofExport/ProofExport2Rocq.cpp \
    src/ProofExport/ProofExport2RocqPlain.cpp \
    src/ProvingEngine/GEO_Engine/ADGlibGeoLarusProofConversion.cpp \
    src/ProofExport/ProofExport2Isabelle.cpp \
    src/ProofExport/ProofExport2LaTeX.cpp \
    src/ProofExport/ProofExport2GCLC.cpp \
    src/ProofExport/ProofExport2GCLC_predicates.cpp \
    src/common.cpp \
    src/import.cpp \
    src/ProofExport/ProofExport2Mizar.cpp \
    src/ProofExport/ProofExport2Text.cpp \
    src/ProofExport/ProofExport2HTML.cpp \
    src/GeometricReasoningToolkit/Declarative2Procedural.cpp \
    src/hammering.cpp
    src/import.cpp

HEADERS += \
    src/CLTheory/Formula.h \
    src/CLTheory/Theory.h \
    src/CLProof/CLProof.h \
    src/GeometricReasoningToolkit/CartesianCalculations.h \
    src/GeometricReasoningToolkit/Diagram.h \
    src/GeometricReasoningToolkit/TPTPSupport.h \
    src/ProvingEngine/FactsDatabase.h \
    src/ProvingEngine/SMT_Engine/Expression.h \
    src/ProvingEngine/SMT_Engine/SMT_ProvingEngine.h \
    src/ProvingEngine/ProvingEngine.h \
    src/ProvingEngine/URSA_Engine/URSA_ProvingEngine.h \
    src/ProvingEngine/STL_Engine/STL_FactsDatabase.h \
    src/ProvingEngine/GEO_Engine/Geo_ProvingEngine.h \
    src/ProvingEngine/GEO_Engine/GeoProofPresentation.h \
    src/ProvingEngine/GEO_Engine/ADGlibProverData.h \
    src/ProvingEngine/GEO_Engine/ADGlibProver.h \
    src/ProvingEngine/GEO_Engine/ADGlibProof.h \
    src/ProvingEngine/GEO_Engine/ADGlibProofCondensed.h \
    src/ProvingEngine/GEO_Engine/ADGlibSpecification2Diagram.h \
    src/ProvingEngine/GEO_Engine/ADGlibCartesianCalculations.h \
    src/ProvingEngine/STL_Engine/STL_ProvingEngine.h \
    src/ProofExport/ProofExport.h \
    src/ProofExport/ProofExport2Rocq.h \
    src/ProofExport/ProofExport2RocqPlain.h \
    src/ProvingEngine/GEO_Engine/ADGlibGeoLarusProofConversion.h \
    src/ProofExport/ProofExport2Isabelle.h \
    src/ProofExport/ProofExport2LaTeX.h \
    src/ProofExport/ProofExport2GCLC.h \
    src/ProofExport/ProofExport2GCLC_predicates.h \
    src/common.h \
    src/ProofExport/ProofExport2Mizar.h \
    src/ProofExport/ProofExport2Text.h \
    src/ProofExport/ProofExport2HTML.h \
    src/GeometricReasoningToolkit/Declarative2Procedural.h \
    src/ProvingEngine/GEO_Engine/ADGlibSignature.h \
    src/hammering.h \
    src/import.h

DISTFILES += \
    README.md \
    src/ProvingEngine/GEO_Engine/data/definitions.p \
    src/ProvingEngine/GEO_Engine/data/construction_rules.p \
    src/ProvingEngine/GEO_Engine/data/symmetries.p \
    src/ProvingEngine/GEO_Engine/data/pair_rules.p \
    src/ProvingEngine/GEO_Engine/data/predicates.gcl \
    src/ProvingEngine/GEO_Engine/data/embed.py
