#include <initializer_list>
#include <algorithm>
#include <iostream>
#include <string>
#include <cmath>
#include <stdexcept>
#include "CartesianCalculations.h"
#include "../ProvingEngine/GEO_Engine/ADGLib_signature.h"

using namespace std;

double EPS = 0.001;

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

void perp(const Point& A, const Line& l, Line& p)
{
    if (fabs(l.b) > EPS) {
        p.a = 1;
        p.b = -l.a / l.b;
        p.c = -p.a*A.x - p.b*A.y;
    } else {
        p.a = 0;
        p.b = 1;
        p.c = -A.y;
    }
}

// -----------------------------------------------------------------------------------------------

void line(const Point& A, const Point& B, Line& l)
{
    if (fabs(A.x - B.x) <= EPS) {
        if (fabs(A.y - B.y) <= EPS) {
            // cout << endl << "(" << A.x << "," << A.y << ")";
            // cout << endl << "(" << B.x << "," << B.y << ")";
            throw runtime_error("\nLine cannot be determined!");
        } else {
            l.a = 1.00; l.b = 0.00; l.c = -(A.x);
        }
    } else if (fabs(A.y - B.y) <= EPS) {
        l.a = 0.00; l.b = 1.00; l.c = -(A.y);
    } else {
        l.a = 1.00;
        l.b = (B.x - A.x) / (A.y - B.y);
        l.c = -(A.x + l.b * (A.y));
    }
}

// -----------------------------------------------------------------------------------------------

void segment_bisector(const Point& A, const Point& B, Line& l) {
    if (fabs(2 * B.x - 2 * A.x) > EPS) {
        l.a = 1;
        l.b = (2 * B.y - 2 * A.y) / (2 * B.x - 2 * A.x);
        l.c = (A.x * A.x + A.y * A.y - B.x * B.x - B.y * B.y) / (2 * B.x - 2 * A.x);
    } else if (fabs(2 * B.y - 2 * A.y) > EPS) {
        l.a = (2 * B.x - 2 * A.x) / (2 * B.y - 2 * A.y);
        l.b = 1;
        l.c = (A.x * A.x + A.y * A.y - B.x * B.x - B.y * B.y) / (2 * B.y - 2 * A.y);
    } else{
        cout << endl << "(" << A.x << "," << A.y << ")";
        cout << endl << "(" << B.x << "," << B.y << ")";
        throw runtime_error("\nSegment bisector cannot be determined!");
    }
}

// -----------------------------------------------------------------------------------------------

void circle(const Point& A, const Point& B, Circle& c)
{
    c.x = A.x;
    c.y = A.y;
    c.r = distance(A,B);
}

// -----------------------------------------------------------------------------------------------

void med(const Point& A, const Point& B, Line& m)
{
    if (fabs(2 * B.x - 2 * A.x) > EPS) {
        m.a = 1;
        m.b = (2 * B.y - 2 * A.y) / (2 * B.x - 2 * A.x),
        m.c = (A.x * A.x + A.y * A.y - B.x * B.x - B.y * B.y) / (2 * B.x - 2 * A.x);
    } else if (fabs(2 * B.y - 2 * A.y) > EPS) {
        m.a = (2 * B.x - 2 * A.x) / (2 * B.y - 2 * A.y);
        m.b = 1;
        m.c = (A.x * A.x + A.y * A.y - B.x * B.x - B.y * B.y) / (2 * B.y - 2 * A.y);
    } else {
        throw runtime_error("No segment bisector!");
    }
}

// -----------------------------------------------------------------------------------------------

void linesIntersection(const Line& l1, const Line& l2, Point& P)
{
    double dDet = l1.a * l2.b - l1.b * l2.a;
    if (fabs(dDet) < EPS) {
        throw runtime_error("No intersection!");
    }
    P.x = (-l1.c*l2.b + l2.c*l1.b) / dDet;
    P.y = (-l2.c*l1.a + l1.c*l2.a) / dDet;
}

// -----------------------------------------------------------------------------------------------

void linesIntersection(const Point& A, const Point& B, const Point& C, const Point& D, Point& P)
{
    Line l1, l2;
    line(A, B, l1);
    line(C, D, l2);
    linesIntersection(l1, l2, P);
}

// -----------------------------------------------------------------------------------------------

void lineCircleIntersection(const Line& l, const Circle& c, Point& P1, Point& P2)
{
    double lc = l.c + l.a * c.x + l.b * c.y;
    if (fabs(l.a) > EPS) {
        double d = l.a * l.a * c.r * c.r + l.b * l.b * c.r * c.r - l.a * l.a * lc * lc;
        if (d < 0) {
            throw runtime_error("No intersection!");
        }
        P1.y = (-l.b * lc + fabs(l.a) * sqrt(d)) / (l.a * l.a + l.b * l.b) + c.y;
        P1.x = -(lc + l.b * (P1.y - c.y)) / l.a + c.x;
        P2.y = (-l.b * lc - fabs(l.a) * sqrt(d)) / (l.a * l.a + l.b * l.b) + c.y;
        P2.x = -(lc + l.b * (P2.y - c.y)) / l.a + c.x;
    } else {
        double d = l.a * l.a * c.r * c.r + l.b * l.b * c.r * c.r - l.b * l.b * lc * lc;
        if (d < 0) {
            throw runtime_error("No intersection!");
        }
        P1.x = (-l.a * lc + fabs(l.b) * sqrt(d)) / (l.a * l.a + l.b * l.b) + c.x;
        P1.y = -(lc + l.a * (P1.x - c.x)) / l.b + c.y;
        P2.x = (-l.a * lc - fabs(l.b) * sqrt(d)) / (l.a * l.a + l.b * l.b) + c.x;
        P2.y = -(lc + l.a * (P2.x - c.x)) / l.b + c.y;
    }
}

// -----------------------------------------------------------------------------------------------

void circleCircleIntersection(const Circle& c1, const Circle& c2, Point& P1, Point& P2)
{
    double x1, x2, y1, y2, r1, r2, a, b, c, d, e, f;

    x1 = c1.x;
    y1 = c1.y;
    r1 = c1.r;
    x2 = c2.x;
    y2 = c2.y;
    r2 = c2.r;
    Point o1, o2;
    o1.x = x1;
    o1.y = y1;
    o2.x = x2;
    o2.y = y2;

    d = distance(o1, o2);
    if (r1 >= r2) {
        if ((d < r1 - r2) || (d > r1 + r2)) {
            throw runtime_error("No intersection!");
        }
    } else {
        if ((d < r2 - r1) || (d > r1 + r2)) {
        throw runtime_error("No intersection!");        }
    }

    if ((x1 - x2) * (x1 - x2) + (y1 - y2) * (y1 - y2) < EPS) {
        throw runtime_error("No intersection!");
    } else {
        d = r1 * r1 - r2 * r2 + (x2 * x2 + y2 * y2) - (x1 * x1 + y1 * y1);
        if (fabs(x1 - x2) < EPS) {
            e = d / (2 * y2 - 2 * y1);
            f = (2 * x1 - 2 * x2) / (2 * y2 - 2 * y1);
            a = 1 + f * f;
            b = 2 * e * f - 2 * x1 - 2 * f * y1;
            c = e * e - 2 * e * y1 + x1 * x1 + y1 * y1 - r1 * r1;
            // the line through both intersections is y = e + f x; the second coordinate of each point is
            // taken at that point's own x (previously at the centres' x1, x2, which gave wrong points)
            double disc = std::max(0.0, b * b - 4 * a * c);
            P1.x = (-b - sqrt(disc)) / (2 * a);
            P1.y = e + f * P1.x;
            P2.x = (-b + sqrt(disc)) / (2 * a);
            P2.y = e + f * P2.x;
        } else {
            e = d / (2 * x2 - 2 * x1);
            f = (2 * y1 - 2 * y2) / (2 * x2 - 2 * x1);
            a = 1 + f * f;
            b = 2 * e * f - 2 * y1 - 2 * f * x1;
            c = e * e - 2 * e * x1 + x1 * x1 + y1 * y1 - r1 * r1;
            // the line through both intersections is x = e + f y (see above)
            double disc = std::max(0.0, b * b - 4 * a * c);
            P1.y = (-b - sqrt(disc)) / (2 * a);
            P1.x = e + f * P1.y;
            P2.y = (-b + sqrt(disc)) / (2 * a);
            P2.x = e + f * P2.y;
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------------------

double angle_of_vector(const Point& A, const Point& B) {
    return std::atan2(A.y - B.y, A.x - B.x);
}

// -----------------------------------------------------------------------------------------------

double calculate_angle_ABC(const Point& A, const Point& B, const Point& C) {
    double angle_BA = angle_of_vector(A, B);
    double angle_BC = angle_of_vector(C, B);
    double angle = angle_BC - angle_BA;
    if (angle > M_PI) {
        angle -= 2 * M_PI;
    } else if (angle <= -M_PI) {
        angle += 2 * M_PI;
    }
    return angle;
}

// -----------------------------------------------------------------------------------------------

Point rotate_point(const Point& X, const Point& O, double theta) {
    double rx = X.x - O.x;
    double ry = X.y - O.y;
    double cos_theta = std::cos(theta);
    double sin_theta = std::sin(theta);
    double new_rx = rx * cos_theta - ry * sin_theta;
    double new_ry = rx * sin_theta + ry * cos_theta;
    Point P;
    P.x = new_rx + O.x;
    P.y = new_ry + O.y;
    return P;
}

// -----------------------------------------------------------------------------------------------

void foot(const Point& A, const Point& B, const Point& C, Point& P) {
    Line l, p;
    line(B, C, l);
    perp(A, l, p);
    linesIntersection(l, p, P);
}

// -----------------------------------------------------------------------------------------------

void centerCircum(const Point& A, const Point& B, const Point& C, Point& P) {
    Line m, n;
    med(A, B, m);
    med(A, C, n);
    linesIntersection(m, n, P);
}

// -----------------------------------------------------------------------------------------------

void orthocenter(const Point& A, const Point& B, const Point& C, Point& P) {
    Line m1, m2, n1, n2;
    line(A,B,m1);
    line(A,C,m2);
    perp(C,m1,n1);
    perp(B,m2,n2);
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

void centerOfArcAngle(const Point& X, const Point& Y,
                      const Point& A, const Point& B, const Point& C, Point& O) {
    double phi = calculate_angle_ABC(A, B, C);
    double phi1 = phi - 3.14159/2;
    Point Z = rotate_point(Y, X, phi1);
    Line l1, l2;
    line(X, Z, l1);
    segment_bisector(X,Y,l2);
    linesIntersection(l1, l2, O);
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
    double theta = sign * calculate_angle_ABC(A, B, C);   // 2026-12-05: sign -1 gives the mirrored ray
    Point X = rotate_point(R, Q, theta);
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

double distance(const Point& A, const Point& B)
{
    return sqrt((A.x - B.x)*(A.x - B.x)+(A.y - B.y)*(A.y - B.y));
}

// -----------------------------------------------------------------------------------------------

double cos(const Point& A, const Point& B, const Point& C)
{
    double sc = (A.x-B.x)*(C.x-B.x) + (A.y-B.y)*(C.y-B.y);
    return sc/(distance(A,B)*distance(C,B));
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
    if (fabs(cos(A,B,C)-cos(D,E,F)) < EPS) return true;
    return false;
}

// -----------------------------------------------------------------------------------------------

bool areEqAngles(const Point& A, const Point& B, const Point& C, const Point& D, 
                 const Point& E, const Point& F, const Point& G, const Point& H)
{
    Line l1, l2, l3, l4;
    line(A, B, l1);
    line(C, D, l2);
    line(E, F, l3);
    line(G, H, l4);

    double cs1 = fabs(l1.a*l2.a + l1.b*l2.b) / sqrt( (l1.a*l1.a + l1.b*l1.b) * (l2.a*l2.a + l2.b*l2.b));
    double cs2 = fabs(l3.a*l4.a + l3.b*l4.b) / sqrt( (l3.a*l3.a + l3.b*l3.b) * (l4.a*l4.a + l4.b*l4.b));
    if (fabs(cs1-cs2) < EPS) return true;
    return false;
}

// -----------------------------------------------------------------------------------------------

bool isCol(const Point& A, const Point& B, const Point& C)
{
    double d1 = (B.y - A.y)*(C.x - B.x);
    double d2 = (C.y - B.y)*(B.x - A.x);
    return (fabs(d1-d2) < EPS);
}

// -----------------------------------------------------------------------------------------------

bool isBetween(const Point& A, const Point& B, const Point& C)
{
    if (!isCol(A,B,C))
        return false;
    // 2026-12-06: strict, as between in ADGlib: B differs from A and from C (with free points on a grid,
    // a constructed point can fall exactly on an endpoint, e.g. a circle-line intersection)
    if (isEqual(A,B) || isEqual(B,C))
        return false;
    return (((A.x <= B.x && B.x <= C.x) || (A.x >= B.x && B.x >= C.x)) &&
            ((A.y <= B.y && B.y <= C.y) || (A.y >= B.y && B.y >= C.y)));
}

// -----------------------------------------------------------------------------------------------

bool isEqual(const Point& A, const Point& B)
{
    return (distance(A, B) < EPS);
}

// -----------------------------------------------------------------------------------------------

bool onOppositeSides(const Point& A, const Point& B, const Point& X, const Point& Y) {
    // 2026-12-05: by the signs of the oriented areas ABX and ABY; the former version intersected the
    // lines AB and XY and failed ("No intersection!") whenever XY is parallel to AB
    double sx = (B.x - A.x) * (X.y - A.y) - (B.y - A.y) * (X.x - A.x);
    double sy = (B.x - A.x) * (Y.y - A.y) - (B.y - A.y) * (Y.x - A.x);
    return sx * sy < 0;
}

// -----------------------------------------------------------------------------------------------

bool onSamePointSide(const Point& P, const Point& A, const Point& B) {
    return !isBetween(A,P,B);
}

// -----------------------------------------------------------------------------------------------

double area(const Point& A, const Point& B, const Point& C)
{
    return fabs(A.x*(B.y-C.y) + B.x*(C.y-A.y) + C.x*(A.y-B.y));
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



// -----------------------------------------------------------------------------------------------

// the value of an angle constant deg_<n>, in degrees
double angleConstant(const std::string& k) {
    const size_t n = DEG_PREFIX.size();
    if (k.rfind(DEG_PREFIX, 0) != 0 || k.size() == n || k.find_first_not_of("0123456789", n) != std::string::npos)
        throw std::runtime_error("not an angle constant: " + k);
    return std::stod(k.substr(n));
}

// P = C + rot(B - A) by the given angle (counterclockwise)
void rotateDirection(const Point& A, const Point& B, const Point& C, double degrees, Point& P) {
    double t = degrees * M_PI / 180, ux = B.x - A.x, uy = B.y - A.y;
    P.x = C.x + ux * std::cos(t) - uy * std::sin(t);
    P.y = C.y + ux * std::sin(t) + uy * std::cos(t);
}

// the full angle from line AB to line CD (counterclockwise), in degrees in [0,180)
double fullAngleDegrees(const Point& A, const Point& B, const Point& C, const Point& D) {
    double ux = B.x - A.x, uy = B.y - A.y, vx = D.x - C.x, vy = D.y - C.y;
    double a = std::atan2(ux * vy - uy * vx, ux * vx + uy * vy) * 180 / M_PI;
    a = std::fmod(a, 180.0);
    return a < 0 ? a + 180 : a;
}

// -----------------------------------------------------------------------------------------------

// the value p/q of a ratio constant r_<p>_<q>
double ratioConstant(const std::string& k) {
    const size_t n = RATIO_PREFIX.size();
    size_t u = k.find('_', n);
    if (k.rfind(RATIO_PREFIX, 0) != 0 || u == std::string::npos)
        throw std::runtime_error("not a ratio constant: " + k);
    std::string p = k.substr(n, u - n), q = k.substr(u + 1);
    if (p.empty() || q.empty() || p.find_first_not_of("0123456789") != std::string::npos
        || q.find_first_not_of("0123456789") != std::string::npos || std::stod(q) == 0)
        throw std::runtime_error("not a ratio constant: " + k);
    return std::stod(p) / std::stod(q);
}

// P = A + k (D - C)
void scaledTranslate(const Point& C, const Point& D, const Point& A, double k, Point& P) {
    P.x = A.x + k * (D.x - C.x);
    P.y = A.y + k * (D.y - C.y);
}
