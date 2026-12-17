#ifndef _CARTESIAN
#define _CARTESIAN

#include <string>
#include "../ProvingEngine/GEO_Engine/ADGlibCartesianCalculations.h"

using namespace std;

// The points, lines and circles and the functions without random choices are the prover core's
// (ProvingEngine/GEO_Engine/ADGlibCartesianCalculations); here are the toolkit's own functions.
using Point = adglib::cartesian::Pt;
using Line = adglib::cartesian::Ln;
using Circle = adglib::cartesian::Cr;
using namespace adglib::cartesian;

void midpoint(const Point& A, const Point& B, Point& M);
void reflection(const Point& O, const Point& A, Point& R);
void translation(const Point& A, const Point& X, const Point& Y, Point& P);
void towards(const Point& X, const Point& Y, double r, Point& P);
void circle(const Point& A, const Point& B, Circle& c);

double angle_of_vector(const Point& A, const Point& B);

void centerCircum(const Point& A, const Point& B, const Point& C, Point& P);
void orthocenter(const Point& A, const Point& B, const Point& C, Point& P);

double randomPointOnLine(const Line& l, Point& P);
double randomOnLine(const Point& X, const Point& Y, Point& P);
double randomPointOnCircle(const Point& O, const Point& X, Point& P);
double randomOnParallelLine(const Point& A, const Point& X, const Point& Y, Point& P);
double randomOnPerpendicularLine(const Point& A, const Point& X, const Point& Y, Point& P);
double randomOnSegmentBisector(const Point& A, const Point& B, Point& P);
double randomOnAngleBisector(const Point& A, const Point& B, const Point& C, Point& P);
double randomOnRayComplement(const Point& X, const Point& Y, Point& P);
double randomOnAngleRay(const Point& Q, const Point& R, const Point& A, const Point& B, const Point& C, Point& P, int sign = 1);
void rotateDirection(const Point& A, const Point& B, const Point& C, double degrees, Point& P);
void scaledTranslate(const Point& C, const Point& D, const Point& A, double k, Point& P);
double randomOnSymRay(const Point& A, const Point& B, const Point& C, Point& P);

bool isCong(const Point& A, const Point& B, const Point& C, const Point& D);
bool isPerp(const Point& A, const Point& B, const Point& C, const Point& D);
bool isCyclic(const Point& A, const Point& B, const Point& C, const Point& D);
bool areEqAngles(const Point& A, const Point& B, const Point& C, 
                 const Point& D, const Point& E, const Point& F);
bool areEqAngles(const Point& A, const Point& B, const Point& C, const Point& D, 
                const Point& E, const Point& F, const Point& G, const Point& H);
bool onSamePointSide(const Point& P, const Point& A, const Point& B);

void printPoint(const string& pointName, const Point& p);
void printLine(const string& lineName, const Line& l);

#endif
