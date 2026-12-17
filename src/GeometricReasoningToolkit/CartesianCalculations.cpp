#include <initializer_list>
#include <algorithm>
#include <iostream>
#include <string>
#include <cmath>
#include <stdexcept>
#include "CartesianCalculations.h"
#include "../ProvingEngine/GEO_Engine/ADGlibSignature.h"

using namespace std;


// -----------------------------------------------------------------------------------------------

void midpoint(const Point& A, const Point& B, Point& M) {
    M.x = (A.x + B.x)/2;
    M.y = (A.y + B.y)/2;
}

// -----------------------------------------------------------------------------------------------

void reflection(const Point& O, const Point& A, Point& R) {
    R.x = (2*A.x - O.x);
    R.y = (2*A.y - O.y);
}

// -----------------------------------------------------------------------------------------------

void translation(const Point& A, const Point& X, const Point& Y, Point& P) {
    P.x = A.x + (Y.x-X.x);
    P.y = A.y + (Y.y-X.y);
}

// -----------------------------------------------------------------------------------------------

void towards(const Point& X, const Point& Y, double r, Point& P) {
    P.x = X.x + r*(Y.x-X.x);
    P.y = X.y + r*(Y.y-X.y);
}


// -----------------------------------------------------------------------------------------------

void circle(const Point& A, const Point& B, Circle& c)
{
    c.x = A.x;
    c.y = A.y;
    c.r = distance(A,B);
}


// ---------------------------------------------------------------------------------------------------------------------------

double angle_of_vector(const Point& A, const Point& B) {
    return std::atan2(A.y - B.y, A.x - B.x);
}


// -----------------------------------------------------------------------------------------------

void centerCircum(const Point& A, const Point& B, const Point& C, Point& P) {
    Line m, n;
    segmentBisector(A, B, m);
    segmentBisector(A, C, n);
    linesIntersection(m, n, P);
}

// -----------------------------------------------------------------------------------------------

void orthocenter(const Point& A, const Point& B, const Point& C, Point& P) {
    Line m1, m2, n1, n2;
    lineOf(A,B,m1);
    lineOf(A,C,m2);
    perpendicularThrough(C,m1,n1);
    perpendicularThrough(B,m2,n2);
    linesIntersection(n1, n2, P);
}

// -----------------------------------------------------------------------------------------------

double randomPointOnLine(const Line& l, Point& P)
{
    double r = (int)(100 * ((double)rand() / RAND_MAX));
    P.x = r;
    P.y = (-l.c - l.a*r)/l.b;
    return r;
}

// -----------------------------------------------------------------------------------------------

double randomPointOnCircle(const Point& O, const Point& X, Point& P)
{
    // 2026-12-06: the angle in degrees with 5 decimals, as GCLC gets it, and the exact pi
    // (with 3.14159 the toolkit's point and GCLC's differed by about 0.002)
    double deg = round(360 * ((double)rand() / RAND_MAX) * 1e5) / 1e5;
    double angle = deg * M_PI / 180;
    P.x = O.x + (X.x-O.x)*cos(angle)- (X.y-O.y)*sin(angle);
    P.y = O.y + (X.x-O.x)*sin(angle)+ (X.y-O.y)*cos(angle);
    return deg;
}


// -----------------------------------------------------------------------------------------------

// 2026-12-06: a random parameter in [lo,hi] that keeps at least minDist away from each value in avoid,
// e.g. from 0, where the new point would almost coincide with its reference point: a line through two
// nearly equal points has an ill-defined direction, so GCLC and the toolkit can compute different figures
static double randomParam(double lo, double hi, std::initializer_list<double> avoid, double minDist = 0.1)
{
    for (;;) {
        double r = lo + (hi - lo) * ((double)rand() / RAND_MAX);
        bool ok = true;
        for (double a : avoid) if (fabs(r - a) < minDist) ok = false;
        r = round(r * 1e5) / 1e5;   // GCLC gets the parameter with 5 decimals: compute with exactly that value
        if (ok) return r;
    }
}

// -----------------------------------------------------------------------------------------------

double randomOnLine(const Point& X, const Point& Y, Point& P) {
    double r = randomParam(-2, 1, {0, 1});
    P.x = X.x + r * (Y.x - X.x);
    P.y = X.y + r * (Y.y - X.y);
    return r;
}



// -----------------------------------------------------------------------------------------------

double randomOnParallelLine(const Point& A, const Point& X, const Point& Y, Point& P) {
    double r = randomParam(0, 2, {0});
    P.x = A.x + r * (Y.x - X.x);
    P.y = A.y + r * (Y.y - X.y);
    return r;
}

// -----------------------------------------------------------------------------------------------

double randomOnPerpendicularLine(const Point& A, const Point& X, const Point& Y, Point& P) {
    double r = randomParam(0, 2, {0});
    P.x = A.x + r * (-(Y.y - X.y));
    P.y = A.y + r * (Y.x - X.x);
    return r;
}

// -----------------------------------------------------------------------------------------------

double randomOnRayComplement(const Point& X, const Point& Y, Point& P) {
    Point Z;
    double r = randomParam(0, 1, {0});
    Z.x = 2*X.x - Y.x;
    Z.y = 2*X.y - Y.y;
    P.x = X.x + r * (Z.x - X.x);
    P.y = X.y + r * (Z.y - X.y);
    return r;
}

// -----------------------------------------------------------------------------------------------

double randomOnAngleRay(const Point& Q, const Point& R, const Point& A, const Point& B, const Point& C, Point& P, int sign) {
    double theta = sign * angleABC(A, B, C);   // 2026-12-05: sign -1 gives the mirrored ray
    Point X = rotatePoint(R, Q, theta);
    double r = randomParam(0, 1, {0});
    P.x = Q.x + r * (X.x - Q.x);
    P.y = Q.y + r * (X.y - Q.y);
    return r;
}

// -----------------------------------------------------------------------------------------------

double randomOnSymRay(const Point& A, const Point& B, const Point& C, Point& P) {
    return randomOnAngleRay(B,C,A,B,C,P);
}

// -----------------------------------------------------------------------------------------------

double randomOnSegmentBisector(const Point& A, const Point& B, Point& P) {
    double r = randomParam(0, 2, {0});
    P.x = (A.x+B.x)/2 + r * (-(A.y-B.y));
    P.y = (A.y+B.y)/2 + r * (A.x-B.x);
    return r;
}

// -----------------------------------------------------------------------------------------------

double randomOnAngleBisector(const Point& A, const Point& B, const Point& C, Point& P)
{
    double AB = distance(A,B);
    double CB = distance(C,B);
    double q = (AB / (AB + CB));
    Point E;
    E.x = A.x + q * (C.x - A.x);
    E.y = A.y + q * (C.y - A.y);
    double r = randomParam(0, 1, {0});
    P.x = B.x + r * (E.x - B.x);
    P.y = B.y + r * (E.y - B.y);
    return r;
}


// -----------------------------------------------------------------------------------------------

bool isCong(const Point& A, const Point& B, const Point& C, const Point& D)
{
    double d1 = distance(A,B);
    double d2 = distance(C,D);
    return (fabs(d1-d2) < EPS);
}

// -----------------------------------------------------------------------------------------------

bool isPerp(const Point& A, const Point& B, const Point& C, const Point& D)
{
    double d1 = (A.y - B.y)*(C.y - D.y);
    double d2 = (C.x - D.x)*(A.x - B.x);
    return (fabs(d1+d2) < EPS);
}

// -----------------------------------------------------------------------------------------------

bool isCyclic(const Point& A, const Point& B, const Point& C, const Point& D)
{
    double AB = distance(A, B);
    double CD = distance(C, D);
    double AC = distance(A, C);
    double BD = distance(B, D);
    double AD = distance(A, D);
    double BC = distance(B, C);
    if (fabs(AB*CD + BD*AC - AD*BC) < EPS) return true;
    if (fabs(AB*CD - BD*AC + AD*BC) < EPS) return true;
    return false;
}

// -----------------------------------------------------------------------------------------------

bool areEqAngles(const Point& A, const Point& B, const Point& C, 
                 const Point& D, const Point& E, const Point& F)
{
    if (fabs(cosine(A,B,C)-cosine(D,E,F)) < EPS) return true;
    return false;
}

// -----------------------------------------------------------------------------------------------

bool areEqAngles(const Point& A, const Point& B, const Point& C, const Point& D, 
                 const Point& E, const Point& F, const Point& G, const Point& H)
{
    Line l1, l2, l3, l4;
    lineOf(A, B, l1);
    lineOf(C, D, l2);
    lineOf(E, F, l3);
    lineOf(G, H, l4);

    double cs1 = fabs(l1.a*l2.a + l1.b*l2.b) / sqrt( (l1.a*l1.a + l1.b*l1.b) * (l2.a*l2.a + l2.b*l2.b));
    double cs2 = fabs(l3.a*l4.a + l3.b*l4.b) / sqrt( (l3.a*l3.a + l3.b*l3.b) * (l4.a*l4.a + l4.b*l4.b));
    if (fabs(cs1-cs2) < EPS) return true;
    return false;
}


// -----------------------------------------------------------------------------------------------

bool onSamePointSide(const Point& P, const Point& A, const Point& B) {
    return !isBetween(A,P,B);
}


// -----------------------------------------------------------------------------------------------

void printPoint(const string& pointName, const Point& p) 
{
    // 2026-11-20: full precision, for the numerical validation of the conjectures
    std::streamsize prec = cout.precision(17);
    cout << "Point: " << pointName << " = (" << p.x << "," << p.y << ") " << endl;
    cout.precision(prec);
}

// -----------------------------------------------------------------------------------------------

void printLine(const string& lineName, const Line& l) 
{
    cout << "Line: " << lineName << "= (" << l.a << "," << l.b << "," << l.c << ") " << endl;
}


// -----------------------------------------------------------------------------------------------

// the value of an angle constant deg_<n>, in degrees

// P = C + rot(B - A) by the given angle (counterclockwise)
void rotateDirection(const Point& A, const Point& B, const Point& C, double degrees, Point& P) {
    double t = degrees * M_PI / 180, ux = B.x - A.x, uy = B.y - A.y;
    P.x = C.x + ux * std::cos(t) - uy * std::sin(t);
    P.y = C.y + ux * std::sin(t) + uy * std::cos(t);
}

// the full angle from line AB to line CD (counterclockwise), in degrees in [0,180)

// -----------------------------------------------------------------------------------------------

// the value p/q of a ratio constant r_<p>_<q>

// P = A + k (D - C)
void scaledTranslate(const Point& C, const Point& D, const Point& A, double k, Point& P) {
    P.x = A.x + k * (D.x - C.x);
    P.y = A.y + k * (D.y - C.y);
}
