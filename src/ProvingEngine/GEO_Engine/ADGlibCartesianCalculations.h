// ADGlibCartesianCalculations.h: see ADGlibCartesianCalculations.cpp.
#ifndef ADGLIBPROVER_CARTESIANCALCULATIONS_H
#define ADGLIBPROVER_CARTESIANCALCULATIONS_H

#include <string>

namespace adglib {

namespace cartesian {

struct Pt {
    double x = 0, y = 0;
};   // a point
struct Ln {
    double a, b, c;
};   // the line ax + by + c = 0
struct Cr {
    double x, y, r;
};   // the circle with centre (x, y) and radius r
const double EPS = 0.001;   // the tolerance of the tests

double distance(const Pt& A, const Pt& B);
void lineOf(const Pt& A, const Pt& B, Ln& l);
void perpendicularThrough(const Pt& A, const Ln& l, Ln& p);
void segmentBisector(const Pt& A, const Pt& B, Ln& m);
void linesIntersection(const Ln& l1, const Ln& l2, Pt& P);
void linesIntersection(const Pt& A, const Pt& B, const Pt& C, const Pt& D, Pt& P);
void lineCircleIntersection(const Ln& l, const Cr& c, Pt& P1, Pt& P2);
void circleCircleIntersection(const Cr& c1, const Cr& c2, Pt& P1, Pt& P2);
double angleABC(const Pt& A, const Pt& B, const Pt& C);
Pt rotatePoint(const Pt& X, const Pt& O, double th);
void footOf(const Pt& A, const Pt& B, const Pt& C, Pt& P);
Pt along(const Pt& A, const Pt& B, double r);
Pt reflectIn(const Pt& A, const Pt& B, const Pt& C);
void centerOfArcAngle(const Pt& X, const Pt& Y, const Pt& A, const Pt& B, const Pt& C, Pt& O);
double cosine(const Pt& A, const Pt& B, const Pt& C);
bool isCol(const Pt& A, const Pt& B, const Pt& C);
bool isEqual(const Pt& A, const Pt& B);
bool isBetween(const Pt& A, const Pt& B, const Pt& C);
bool onOppositeSides(const Pt& A, const Pt& B, const Pt& X, const Pt& Y);
double area(const Pt& A, const Pt& B, const Pt& C);
double angleConstant(const std::string& k);
double fullAngleDegrees(const Pt& A, const Pt& B, const Pt& C, const Pt& D);
double ratioConstant(const std::string& k);

}   // namespace cartesian

}   // namespace adglib

#endif
