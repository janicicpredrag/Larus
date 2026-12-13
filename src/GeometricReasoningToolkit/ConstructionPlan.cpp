#include <fstream>
#include <regex>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#include "Utils.h"
#include "TPTPSupport.h"
#include "ConstructionPlan.h"
#include "../ProvingEngine/GEO_Engine/ADGLib_signature.h"
#include "../common.h"
#include "../CLTheory/Theory.h"

using namespace std;

bool SHOW_INTERMEDIATE_RESULTS = true;

// -----------------------------------------------------------------------------------------------

void printLog(const string& s)
{
    if (SHOW_INTERMEDIATE_RESULTS)
        cout << s;
}

// -----------------------------------------------------------------------------------------------

bool ConstructionPlan::ImportDeclarativeDescription(const CLFormula& theorem, Diagram& diagram) {
    mTheorem = theorem;
    cout << endl << "========================================================" << endl;
    cout <<         "  Procedural configuration -> functional configuration  " << endl;
    cout <<         "========================================================" << endl;

    cout << endl << "Reading definitions... " << endl;
    if (!ReadDefinitions("definitions.p")) {
        cout << endl << "Failed to read the definitions ... " << endl;
    }

    cout << endl << "Reading symmetries... " << endl;
    if (!ReadSymmetries("symmetries.p")) {
        cout << endl << "No symmetries read (symmetries.p missing or empty)." << endl;
    }

    cout << endl << "Reading construction rules... " << endl;
    if (!ReadConstructionRules("construction_rules.p")) {
        cout << endl << "Failed to read the construction rules... " << endl;
    }

    vector<string> variations;
    cout << endl << "Generating all subsets of the set of "
         << mTheorem.GetNumOfUnivVars() << " points: ";
    for (size_t j = 0; j < mTheorem.GetNumOfUnivVars(); j++) {
        cout << mTheorem.GetUnivVar(j) << " ";
    }
    cout << " ordered decreasing by the count...\n" << endl;
    variations = generateBinaryVariations(mTheorem.GetNumOfUnivVars());
    // a triangle given by not_collinear(X,Y,Z) is tried first as the set of free points
    for (size_t k = 0; k < mTheorem.GetPremises().GetSize(); k++) {
        const Fact& f = mTheorem.GetPremises().GetElement(k);
        if (!isNotColl(f.GetName()) || f.GetArity() != 3) continue;
        string pref(mTheorem.GetNumOfUnivVars(), '1');
        for (size_t j = 0; j < mTheorem.GetNumOfUnivVars(); j++)
            for (size_t a = 0; a < 3; a++)
                if (f.GetArg(a).ToTPTPString() == mTheorem.GetUnivVar(j)) pref[j] = '0';
        auto it = find(variations.begin(), variations.end(), pref);
        if (it != variations.end()) { variations.erase(it); variations.insert(variations.begin(), pref); }
        break;
    }

    for (size_t i = 0; i < variations.size(); i++) {
        printLog("\n\n***** Free points fixed: ");
        printLog(variations[i] + " ");

        vector<string> fixedPoints;
        for (size_t j = 0; j < variations[i].length(); j++) {
            if (variations[i][j] == '0') {
                fixedPoints.push_back(mTheorem.GetUnivVar(j));
                printLog(mTheorem.GetUnivVar(j) + " ");
            }
        }
        printLog("#");

        mInputConstruction.clear();
        mOutputConstruction.clear();
        mNDGs.clear();
        mObjCounter = 0;
        mFixed.clear();

        for (size_t j = 0; j < mTheorem.GetPremises().GetSize(); j++) {
            mInputConstruction.push_back(mTheorem.GetPremises().GetElement(j));
        }
        for (size_t j = 0; j < fixedPoints.size(); j++) {
            setFixed(fixedPoints[j]);
            mOutputConstruction.push_back(fixedPoints[j] + " = freepoint(null,null)");
        }
        cout << endl;
        printCurrentStatus();

        if (D2P()) {
            if (diagram.InstantiateConstructionPlan(theorem, GetProceduralDescription(), GetNDGs())) {
                cout << "Coordinates:" << endl;
                for(auto const& p : diagram.GetAllPoints()) {
                    printPoint(p.first, p.second);
                }
                cout << endl << "Successfully created a diagram. " << endl;
                return true;
            }
        }
    }
    cout << endl << "Transformation failed!" << endl;
    return false;
}

// -----------------------------------------------------------------------------------------------

bool ConstructionPlan::D2P() {
    printLog("\nTrying to transform input constraints to location constraints ...\n");

    while(true) {
        printCurrentStatus();

        if (mInputConstruction.empty())
            break;

        if (CompressPairOfLocationConstraintsToFunctionalForm()) {
            printLog("\nCompression successful: \n");
            continue;
        }

        // Try single input constraints
        ProcessResult singleStatus = TryProcessSingleInputConstraint();
        if (singleStatus == ProcessResult::Overconstrained) {
            return false;
        } else if (singleStatus == ProcessResult::ProgressMade) {
            continue; // Restarts the while loop
        }

        // if the above failed, take randomly one points that is not fully constrained
        if (PickPartiallyLocatedPoint(false)) // Do not allow "in other constraints"
            continue; // Restarts the while loop

        // if the above failed, take randomly one points that is not fully constrained
        if (PickPartiallyLocatedPoint(true)) // Do allow "in other constraints"
            continue; // Restarts the while loop

        break;
    }

    if (mInputConstruction.empty()) {
        for (unsigned i = 0; i < mTheorem.GetNumOfUnivVars(); i++) {
            if (!isFixed(mTheorem.GetUnivVar(i))) {
                cout << endl << "\nThe system is underconstrained. No output construction plan!";
                return false;
            }
        }
        cout << endl << "\nSuccessfully created a construction plan" << endl;
        printCurrentStatus();
        return true;
    } else {
        cout << endl << "\nDon't know to handle remaining constraints!";
        return false;
    }
}

// -----------------------------------------------------------------------------------------------

ProcessResult ConstructionPlan::TryProcessSingleInputConstraint() {
    ProcessResult r = ProcessResult::NoProgress;
    for (size_t i = 0; i < mInputConstruction.size(); ) {
        Fact currentFact = mInputConstruction[i];
        printLog("\n -----> Processing:  " + currentFact.ToString() + "\n");

        printLog("Is the constraint a NDG condition? ");
        if (isNonConstructive(currentFact.GetName())) {
            printLog(" Yes, just move to NDGs.\n");
            mNDGs.insert(normalizeNotEq(currentFact));
            mInputConstruction.erase(mInputConstruction.begin() + i);
            r = ProcessResult::ProgressMade;
            continue;
        }
        // 2026-12-06: an equality of angles whose points are all fixed is not overconstrained: it is checked in the
        // diagram (e.g. the third angle bisector through the incentre given by two of them)
        if (currentFact.GetName() == CONG_ANGLES && AreAllArgumentsFixed(currentFact, 0)) {
            printLog(" Yes (congruent angles with all points fixed), move to NDGs.\n");
            mNDGs.insert(currentFact);
            mInputConstruction.erase(mInputConstruction.begin() + i);
            r = ProcessResult::ProgressMade;
            continue;
        }
        printLog("No;   ");

        printLog("\nDoes constraint gives a point by functional term with fixed points? ");
        // only X = f(...) with a point X on the left defines a point (not an equation between terms)
        bool isEqFunctional = currentFact.GetName() == EQ_NATIVE_NAME && !currentFact.GetArg(0).IsCompound() &&
                              (currentFact.GetArg(1).ToTPTPString() == "freepoint(null, null)" || AreAllArgumentsFixed(currentFact.GetArg(1), 0));

        bool isInterFunctional = (currentFact.GetName() == INTER_L_L || currentFact.GetName() == INTER_C_L || currentFact.GetName() == INTER_C_C) &&
                                 AreAllArgumentsFixed(currentFact, 1);

        if (isEqFunctional || isInterFunctional) {
            printLog("Yes, functional term, just move to output.\n");
            setFixed(currentFact.GetArg(0).ToTPTPString());
            mOutputConstruction.push_back(currentFact);
            mInputConstruction.erase(mInputConstruction.begin() + i);
            return ProcessResult::ProgressMade;
        }
        printLog("No;   ");

        printLog("Is the fact overconstrained? ");
        if (IsOverconstrained(currentFact)) {
            return ProcessResult::Overconstrained;
        }
        printLog("No;   ");

        printLog("\nTry to apply definitions/construction rules. ");
        STLFactsDatabase dbase(&mGeometryTheory);
        dbase.AddFact(currentFact);
        vector<Fact> forms = SymmetricForms(currentFact);
        string sConstant;
        for (size_t j = 0; j < currentFact.GetArity(); j++) {
            mGeometryTheory.AddConstant(currentFact.GetArg(j).ToTPTPString());
            // also the points inside a compound argument (e.g. full_angle(A,B,A,D)), so that
            // a definition whose premise has terms with variables can bind them
            if (currentFact.GetArg(j).IsCompound())
                for (const auto& c : currentFact.GetArg(j).TermNonCompoundArguments())
                    mGeometryTheory.AddConstant(c);
        }
        while (mGeometryTheory.MakeNextConstantPermissible(sConstant)) {}

        if (forms.size() <= 1) {
            if (ApplyRule(true, eOnePremiseNoNewVars, dbase)) {
                printLog("\n\n");
                mInputConstruction.erase(mInputConstruction.begin() + i);
                return ProcessResult::ProgressMade;
            }

            if (ApplyRule(false, eOnePremiseNoNewVars, dbase) ||
                ApplyRule(false, eOnePremiseNewVars, dbase)) {
                printLog("\n\n");
                mInputConstruction.erase(mInputConstruction.begin() + i);
                return ProcessResult::ProgressMade;
            }
        } else {
            // 2026-12-06: the fact has symmetries: rules outermost (file order), then its equivalent forms;
            // the first rule that matches some form is applied, so the fact gives exactly one result
            vector<STLFactsDatabase> dbs;
            dbs.reserve(forms.size());
            for (const Fact& g : forms) { dbs.emplace_back(&mGeometryTheory); dbs.back().AddFact(g); }
            bool applied = false;
            // only the rules with a premise of the same kind as the fact can match one of its forms
            auto relevant = [&](const Rule& rule) {
                for (size_t k = 0; k < rule.mConstraints.GetSize(); k++)
                    if (rule.mConstraints.GetElement(k).GetName() == currentFact.GetName()) return true;
                return false;
            };
            for (const Rule& rule : mDefinitions) {
                if (!relevant(rule)) continue;
                for (auto& db : dbs)
                    if (ApplyRule(true, eOnePremiseNoNewVars, db, &rule)) { applied = true; break; }
                if (applied) break;
            }
            for (RuleKind kind : {eOnePremiseNoNewVars, eOnePremiseNewVars}) {
                if (applied) break;
                for (const Rule& rule : mConstructionRules) {
                    if (!relevant(rule)) continue;
                    for (auto& db : dbs)
                        if (ApplyRule(false, kind, db, &rule)) { applied = true; break; }
                    if (applied) break;
                }
            }
            if (applied) {
                printLog("\n\n");
                mInputConstruction.erase(mInputConstruction.begin() + i);
                return ProcessResult::ProgressMade;
            }
        }

        printLog("No progress;   \n\n");
        ++i; // Only increment if we didn't erase anything
    }

    return r;
}

// -----------------------------------------------------------------------------------------------

bool ConstructionPlan::IsOverconstrained(const Fact& f) {
    assert(f.GetName() != EQ_NATIVE_NAME);

    if (isNonConstructive(f.GetName()))
        return false;

    if (f.GetArg(1).ToTPTPString() == "freepoint(null, null)"
        && isFixed(f.GetArg(0).ToTPTPString()))
        return true;

    if (AreAllArgumentsFixed(f,0)) {
        printLog("The system seems to be OVERCONSTRAINED:\n");
        printLog("   Constraint (with all points fixed) critical:  " + f.ToString() + "\n\n");
        return true;
    }
    return false;
}

// -----------------------------------------------------------------------------------------------

bool ConstructionPlan::PickPartiallyLocatedPoint(bool bNotInOtherConstraints)
{
    for (vector<Fact>::iterator it = mInputConstruction.begin(); it != mInputConstruction.end(); )  {
        string P = it->GetArg(0).ToTPTPString();
        Fact output;
        if ((it->GetName() == ON_LINE || it->GetName() == ON_CIRCLE)
            && isFixed(it->GetArg(1).ToTPTPString())
            && isFixed(it->GetArg(2).ToTPTPString())
            && !isFixed(P)
            && (!bNotInOtherConstraints ||
                !InOtherConstraints(*it,P))
            && WeaklyConstrainedPointToRandom(*it, output)) {

            printLog("\n\nWeakly constrained points " + P + " randomized: \n");
            printLog("     " + it->ToString() + " -> " + output.ToString() + "\n");

            it = mInputConstruction.erase(it);
            setFixed(P);
            mOutputConstruction.push_back(output);
            if (SHOW_INTERMEDIATE_RESULTS) {
                cout << "After randomization: " << endl;
                printCurrentStatus();
            }
            return true;
        } else {
            it++;
        }
    }
    return false;
}

// -----------------------------------------------------------------------------------------------

bool ConstructionPlan::ReadDefinitions(const string& fileName) {
    CLFormula thm;
    Theory t;
    string thmname;
    if (ReadTPTPConjecture(fileName, t, thm, thmname)
        != eNoConjectureGiven)
        return false;

    mDefinitions.clear();
    for (size_t i = 0; i < t.mCLaxioms.size(); i++) {
        Rule r;
        r.ReadFromCLAxiom(t.mCLaxioms[i]);
        mDefinitions.push_back(r);
    }
    return true;
}

// -----------------------------------------------------------------------------------------------

bool ConstructionPlan::ReadConstructionRules(const string& fileName) {
    CLFormula thm;
    string thmname;
    if (ReadTPTPConjecture(fileName, mConstructionsTheory, thm, thmname)
        != eNoConjectureGiven)
        return false;

    mConstructionRules.clear();
    for (size_t i = 0; i < mConstructionsTheory.mCLaxioms.size(); i++) {
        Rule r;
        r.ReadFromCLAxiom(mConstructionsTheory.mCLaxioms[i]);
        mConstructionRules.push_back(r);
    }
    return true;
}

// -----------------------------------------------------------------------------------------------

unsigned ConstructionPlan::mObjCounter = 0;

// -----------------------------------------------------------------------------------------------

bool ConstructionPlan::FixityConditionsHold(const set<string>& fixedPoints) {
    for (const auto& var: fixedPoints) {
        if (isNumericConstant(var))   // deg_<n>, r_<p>_<q>: not points, always known
            continue;
        if (!isFixed(var))
            return false;
    }
    return true;
}

// -----------------------------------------------------------------------------------------------

bool ConstructionPlan::CompressPairOfLocationConstraintsToFunctionalForm() {
    for (size_t i = 0; i < mInputConstruction.size(); ++i) {
        Fact& f1 = mInputConstruction[i];

        // Check if f1 is a valid candidate
        if (((f1.GetName() == ON_LINE) || (f1.GetName() == ON_CIRCLE))
            && !isFixed(f1.GetArg(0).ToTPTPString())
            && isFixed(f1.GetArg(1).ToTPTPString())
            && isFixed(f1.GetArg(2).ToTPTPString())) {

            string P = f1.GetArg(0).ToTPTPString();

            for (size_t j = 0; j < mInputConstruction.size(); ++j) {
                if (i == j) continue;

                Fact& f2 = mInputConstruction[j];
                if (((f2.GetName() == ON_LINE) || (f2.GetName() == ON_CIRCLE))
                    && f2.GetArg(0).ToTPTPString() == P
                    && isFixed(f2.GetArg(1).ToTPTPString())
                    && isFixed(f2.GetArg(2).ToTPTPString())) {

                    Fact resultFact;
                    if (CombineTwoLocationConstraintsToFunctionalForm(P, f1, f2, resultFact)) {
                        setFixed(P);
                        mOutputConstruction.push_back(resultFact);

                        // Erase the higher index first to keep the lower index valid
                        if (i > j) {
                            mInputConstruction.erase(mInputConstruction.begin() + i);
                            mInputConstruction.erase(mInputConstruction.begin() + j);
                        } else {
                            mInputConstruction.erase(mInputConstruction.begin() + j);
                            mInputConstruction.erase(mInputConstruction.begin() + i);
                        }
                        return true; // Exit immediately to reset the loop in D2P()
                    }
                }
            }
        }
    }
    return false;
}

// -----------------------------------------------------------------------------------------------

bool ConstructionPlan::CombineTwoLocationConstraintsToFunctionalForm(const string& P, const Fact& fact1, const Fact& fact2, Fact& result) {
    Fact f1, f2;
    // Move _circle to f2 to avoid considering two cases
    if ((fact1.GetName()==ON_CIRCLE && fact2.GetName()!=ON_CIRCLE)) {
        f1 = fact2;
        f2 = fact1;
    } else {
        f1 = fact1;
        f2 = fact2;
    }

    if (f1.GetName() == ON_LINE) {
        if (f2.GetName() == ON_LINE) {
            result = Fact(string(INTER_L_L) + "(" + P + "," +
                          f2.GetArg(1).ToTPTPString() + "," + f2.GetArg(2).ToTPTPString() + "," +
                          f1.GetArg(1).ToTPTPString() + "," + f1.GetArg(2).ToTPTPString() + ")");
            return true;
        } else if (f2.GetName() == ON_CIRCLE) {
            string P2 = "AUXP"+itos(mObjCounter++);
            result = Fact(string(INTER_C_L) + "(" + P + ", " +
                          P2 + "," +
                          f2.GetArg(1).ToTPTPString() + "," + f2.GetArg(2).ToTPTPString() + "," +
                          f1.GetArg(1).ToTPTPString() + "," + f1.GetArg(2).ToTPTPString() + ")");
            if (f2.GetArg(2).ToTPTPString()==f1.GetArg(1).ToTPTPString() ||
                f2.GetArg(2).ToTPTPString()==f1.GetArg(2).ToTPTPString()) {
                mNDGs.insert(string(NOT_EQ) + "(" + P + ", " + f2.GetArg(2).ToTPTPString() + ")");
            }
            return true;
        }
    } else { // if (f1.GetName() == ON_CIRCLE)
        string P2 = "AUXP"+itos(mObjCounter++);
        result = Fact(string(INTER_C_C) + "(" + P + ", " + P2 + "," +
                      f1.GetArg(1).ToTPTPString() + "," + f1.GetArg(2).ToTPTPString() + "," +
                      f2.GetArg(1).ToTPTPString() + "," + f2.GetArg(2).ToTPTPString() + ")");
        if (f2.GetArg(2).ToTPTPString()==f1.GetArg(2).ToTPTPString()) {
            mNDGs.insert(string(NOT_EQ) + "(" + P + ", " + f1.GetArg(2).ToTPTPString() + ")");
        }
        return true;
    }
    return false;
}

//---------------------------------------------------------------------

bool ConstructionPlan::InOtherConstraints(const Fact& fact, const string& P) {
    for (const auto& constraint : mInputConstruction)  {
        if (!(fact == constraint)) {
            for (size_t i = 0; i < constraint.GetArity(); i++) {
                if (constraint.GetArg(i).ToTPTPString() == P)
                    return true;
            }
        }
    }
    return false;
}

//---------------------------------------------------------------------

bool ConstructionPlan::WeaklyConstrainedPointToRandom(const Fact& fact_input, Fact& fact_output) {
    // If there are points with one constraint only, use random such points
    if (fact_input.GetName() == ON_LINE) {
        string P = fact_input.GetArg(0).ToTPTPString();
        fact_output = Fact(fact_input.GetArg(0).ToTPTPString() + "= " + string(FUN_RAND_ON_LINE)+ "(" +
                           fact_input.GetArg(1).ToTPTPString() + "," +
                           fact_input.GetArg(2).ToTPTPString() + ")");
        return true;

    } else if (fact_input.GetName() == ON_CIRCLE) {
        string P = fact_input.GetArg(0).ToTPTPString();
        fact_output = Fact(fact_input.GetArg(0).ToTPTPString() + "= " + string(FUN_RAND_ON_CIRCLE)+ "(" +
                           fact_input.GetArg(1).ToTPTPString() + "," +
                           fact_input.GetArg(2).ToTPTPString() + ")");
        return true;
    }
    return false;
}

//---------------------------------------------------------------------

void ConstructionPlan::printCurrentStatus()
{
    cout << endl << "* Current status:" << endl;
    cout << "-- Input premises:" << endl;
    for (auto jt = mInputConstruction.begin(); jt != mInputConstruction.end(); jt++)
        cout << "     " << *jt << endl;
    cout << "-- Output construction plan:" << endl;
    for (auto jt = mOutputConstruction.begin(); jt != mOutputConstruction.end(); jt++)
        cout << "     " << *jt << endl;
    cout << "-- NDGs:" << endl;
    for (auto jt = mNDGs.begin(); jt != mNDGs.end(); jt++)
        cout << "     " << *jt << endl;
    cout << "-- Fixed points :" << endl;
    cout << "     ";
    for (const auto& elem : mFixed)
        cout << elem << " ";
    cout << endl << "-----------------" << endl;
}

// -----------------------------------------------------------------------------------------------

bool ConstructionPlan::isFixed(const string& point) const {
    return mFixed.find(point) != mFixed.end();
}

// -----------------------------------------------------------------------------------------------

void ConstructionPlan::setFixed(const string& point) {
    mFixed.insert(point);
}


// ---------------------------------------------------------------------------------------

bool ConstructionPlan::AreAllArgumentsFixed(const Term& t, size_t startIndex) const {
    for (size_t i = startIndex; i < t.NumArgs(); ++i) {
        if (!isFixed(t.GetArg(i))) {
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------------------

bool ConstructionPlan::AreAllArgumentsFixed(const Fact& fact, size_t startIndex) const {
    for (size_t i = startIndex; i < fact.GetArity(); ++i) {
        if (!isFixed(fact.GetArg(i).ToTPTPString())) {
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------------------

bool ConstructionPlan::ApplyRule(bool bDefs, RuleKind eRruleKind, STLFactsDatabase& db, const Rule* onlyRule)
{
    DNFFormula output;
    ConjunctionFormula from;
    vector<unsigned> fromSteps;
    vector<pair<string, string>> ordered_instantiation;
    map<string, string> instantiation;

    const vector<Rule>& rules = (bDefs ? mDefinitions : mConstructionRules);

    for (const auto& rule : rules) {
        if (onlyRule && &rule != onlyRule)
            continue;

        if (eRruleKind == eOnePremiseNoNewVars) {
            if (rule.mConstraints.GetSize() > 1 || rule.mDefPoints.size() != 0)
                continue;
        } else if (eRruleKind == eOnePremiseNewVars) {
            if (rule.mConstraints.GetSize() > 1 || rule.mDefPoints.size() == 0)
                continue;
        } else if (eRruleKind == eMorePremisesNoNewVars) {
            if (rule.mConstraints.GetSize() <= 1 || rule.mDefPoints.size() != 0)
                continue;
        } else if (eRruleKind == eMorePremisesNewVars) {
            if (rule.mConstraints.GetSize() <= 1 || rule.mDefPoints.size() == 0)
                continue;
        }
        // printLog("Trying rule: " + rule.mName + ";");
        ordered_instantiation.clear();
        instantiation.clear();   // no bindings left over from a rule tried before
        CLFormula clf(rule.mConstraints, rule.mCLFormula.GetGoal());
        clf.TakeUnivVars(rule.mCLFormula);

        if (db.ApplyAxiom(clf, from, output, ordered_instantiation)) {

            // only the variables of the matched premises are bound; the others (e.g. the centre O in
            // concyclic(X,A,B,C) => circumcenter(O,A,B,C) & ...) become new auxiliary points in Instantiate
            for(const auto& p : ordered_instantiation) {
                if (rule.mConstraintVars.count(p.first) && rule.mDefPoints.find(p.first)==rule.mDefPoints.end())
                    instantiation[p.first] = p.second;
            }
            Rule r = rule.Instantiate(instantiation);

            set<string> fixed_temp = mFixed;
            unsigned objc = mObjCounter;

            // reject the rule if it would redefine an already constructed point
            bool bRedefines = false;
            for (size_t i = 0; i < r.mOutput.GetSize(); i++) {
                const Fact& f = r.mOutput.GetElement(i);
                if (f.GetName() == EQ_NATIVE_NAME && isFixed(f.GetArg(0).ToTPTPString()))
                    bRedefines = true;
            }
            if (bRedefines)
                continue;

            for(auto& ap: r.mDefPoints)
                setFixed(ap);

            // cout << endl << "Needed points: ";
            // for(const auto& p : r.mNeededPoints)
            //     cout << p << ";";

            if (bDefs || FixityConditionsHold(r.mNeededPoints)) {
                ostringstream oss;
                oss << "Derived " << r.mOutput << " by rule " << rule.mName << endl;
                printLog(oss.str());
                for (size_t i = 0; i < r.mOutput.GetSize(); i++) {
                    if (r.mOutput.GetElement(i).GetName() == EQ_NATIVE_NAME) {
                        mOutputConstruction.push_back(r.mOutput.GetElement(i));
                        setFixed(r.mOutput.GetElement(i).GetArg(0).ToTPTPString());
                    }
                    else {
                        mInputConstruction.push_back(r.mOutput.GetElement(i));
                    }
                }
                for (size_t i = 0; i < r.mDefs.GetSize(); i++)
                    mOutputConstruction.push_back(r.mDefs.GetElement(i));
                for (size_t i = 0; i < r.mNDG.GetSize(); i++)
                    mNDGs.insert(r.mNDG.GetElement(i));
                return true;

            } else {
                mFixed = fixed_temp;
                mObjCounter = objc;
            }
        }
    }
    return false;
}

// -----------------------------------------------------------------------------------------------

// -----------------------------------------------------------------------------------------------
// 2026-12-06: symmetries of facts

// the kind of a fact for symmetries: its name, or for an equation the names of the two sides
// ('full_angle=full_angle', 'full_angle=_' for a constant on the right); its points in order (inside terms too)
static string symmetryKind(const Fact& f, vector<string>& points, vector<pair<string,unsigned>>& shape)
{
    points.clear(); shape.clear();
    string kind;
    for (size_t i = 0; i < f.GetArity(); i++) {
        const Term& t = f.GetArg(i);
        if (t.IsCompound()) {
            if (t.NumFunctionSymbols() != 1) return "";
            shape.push_back({t.GetFunctionSymbol(0), (unsigned)t.NumArgs()});
            for (unsigned k = 0; k < t.NumArgs(); k++) points.push_back(t.GetArg(k));
        } else {
            shape.push_back({"", 1});
            points.push_back(t.ToTPTPString());
        }
    }
    if (f.GetName() == EQ_NATIVE_NAME && f.GetArity() == 2)
        kind = (shape[0].first.empty() ? "_" : shape[0].first) + "=" + (shape[1].first.empty() ? "_" : shape[1].first);
    else {
        for (auto& s : shape) if (!s.first.empty()) return "";
        kind = f.GetName();
    }
    return kind;
}

bool ConstructionPlan::ReadSymmetries(const string& fileName)
{
    mSymmetryGroups.clear();
    ifstream in(fileName);
    if (!in) return false;
    stringstream ss; ss << in.rdbuf();
    string text, line;
    while (getline(ss, line)) {                       // drop comments
        size_t p = line.find('%');
        text += (p == string::npos ? line : line.substr(0, p)) + "\n";
    }
    map<string, vector<vector<unsigned>>> gens;
    regex re("symmetry\\(\\s*'([^']*)'\\s*,\\s*\\[([^\\]]*)\\]\\s*\\)");
    for (sregex_iterator it(text.begin(), text.end(), re), end; it != end; ++it) {
        vector<unsigned> perm;
        stringstream ps((*it)[2].str());
        string x;
        while (getline(ps, x, ',')) perm.push_back((unsigned)stoul(x));
        gens[(*it)[1].str()].push_back(perm);
    }
    // the group generated by the permutations (closure under composition), the identity first
    for (auto& [kind, gs] : gens) {
        size_t n = gs[0].size();
        vector<unsigned> id(n);
        for (unsigned k = 0; k < n; k++) id[k] = k;
        vector<vector<unsigned>> group = {id};
        set<vector<unsigned>> seen = {id};
        for (size_t q = 0; q < group.size(); q++)
            for (auto& g : gs) {
                if (g.size() != n) continue;
                vector<unsigned> h(n);
                for (unsigned k = 0; k < n; k++) h[k] = group[q][g[k]];
                if (seen.insert(h).second) group.push_back(h);
            }
        mSymmetryGroups[kind] = group;
        cout << "   symmetries of " << kind << ": " << group.size() << " forms" << endl;
    }
    return !mSymmetryGroups.empty();
}

vector<Fact> ConstructionPlan::SymmetricForms(const Fact& f) const
{
    vector<string> points;
    vector<pair<string,unsigned>> shape;
    string kind = symmetryKind(f, points, shape);
    auto it = mSymmetryGroups.find(kind);
    if (kind.empty() || it == mSymmetryGroups.end() || it->second[0].size() != points.size())
        return {f};
    vector<Fact> forms;
    set<string> seen;
    for (const auto& perm : it->second) {
        Fact g = f;
        size_t k = 0;
        for (size_t i = 0; i < shape.size(); i++) {
            Term t;
            if (shape[i].first.empty())
                t.ReadTPTPString(points[perm[k++]]);
            else {
                string s = shape[i].first + "(";
                for (unsigned a = 0; a < shape[i].second; a++)
                    s += (a ? "," : "") + points[perm[k++]];
                t.ReadTPTPString(s + ")");
            }
            g.SetArg(i, t);
        }
        if (seen.insert(g.ToString()).second)
            forms.push_back(g);
    }
    return forms;
}
