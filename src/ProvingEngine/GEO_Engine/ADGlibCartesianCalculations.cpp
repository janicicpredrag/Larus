// ADGlibCartesianCalculations.cpp: points, lines and circles in coordinates for the figure step (a port of a part of the
// geometricReasoningToolkit's CartesianCalculations.cpp, with the changes noted at the functions).

#include <cmath>
#include <stdexcept>
#include <string>
#include "ADGlibCartesianCalculations.h"
#include "ADGlibSignature.h"

namespace adglib {

namespace cartesian {

using namespace std;

double distance(const Pt& A, const Pt& B) {
    return sqrt((A.x - B.x) * (A.x - B.x) + (A.y - B.y) * (A.y - B.y));
}

// ---------------------------------------------------------------------------------------

void lineOf(const Pt& A, const Pt& B, Ln& l) {
    if (fabs(A.x - B.x) <= EPS) {
        if (fabs(A.y - B.y) <= EPS) throw runtime_error("Line cannot be determined!");
        l = {1, 0, -A.x};
    } else if (fabs(A.y - B.y) <= EPS)
        l = {0, 1, -A.y};
    else {
        l.a = 1;
        l.b = (B.x - A.x) / (A.y - B.y);
        l.c = -(A.x + l.b * A.y);
    }
}

// ---------------------------------------------------------------------------------------

void perpendicularThrough(const Pt& A, const Ln& l, Ln& p) {
    if (fabs(l.b) > EPS) {
        p.a = 1;
        p.b = -l.a / l.b;
        p.c = -p.a * A.x - p.b * A.y;
    } else {
        p.a = 0;
        p.b = 1;
        p.c = -A.y;
    }
}

// ---------------------------------------------------------------------------------------

void segmentBisector(const Pt& A, const Pt& B, Ln& m) {
    if (fabs(2 * B.x - 2 * A.x) > EPS) {
        m.a = 1;
        m.b = (2 * B.y - 2 * A.y) / (2 * B.x - 2 * A.x);
        m.c = (A.x * A.x + A.y * A.y - B.x * B.x - B.y * B.y) / (2 * B.x - 2 * A.x);
    } else if (fabs(2 * B.y - 2 * A.y) > EPS) {
        m.a = (2 * B.x - 2 * A.x) / (2 * B.y - 2 * A.y);
        m.b = 1;
        m.c = (A.x * A.x + A.y * A.y - B.x * B.x - B.y * B.y) / (2 * B.y - 2 * A.y);
    } else
        throw runtime_error("No segment bisector!");
}

// ---------------------------------------------------------------------------------------

void linesIntersection(const Ln& l1, const Ln& l2, Pt& P) {
    double d = l1.a * l2.b - l1.b * l2.a;
    if (fabs(d) < EPS) throw runtime_error("No intersection!");
    P.x = (-l1.c * l2.b + l2.c * l1.b) / d;
    P.y = (-l2.c * l1.a + l1.c * l2.a) / d;
}

// ---------------------------------------------------------------------------------------

void linesIntersection(const Pt& A, const Pt& B, const Pt& C, const Pt& D, Pt& P) {
    Ln l1, l2;
    lineOf(A, B, l1);
    lineOf(C, D, l2);
    linesIntersection(l1, l2, P);
}

// ---------------------------------------------------------------------------------------

void lineCircleIntersection(const Ln& l, const Cr& c, Pt& P1, Pt& P2) {
    double lc = l.c + l.a * c.x + l.b * c.y;
    if (fabs(l.a) > EPS) {
        double d = l.a * l.a * c.r * c.r + l.b * l.b * c.r * c.r - l.a * l.a * lc * lc;
        if (d < 0) throw runtime_error("No intersection!");
        P1.y = (-l.b * lc + fabs(l.a) * sqrt(d)) / (l.a * l.a + l.b * l.b) + c.y;
        P1.x = -(lc + l.b * (P1.y - c.y)) / l.a + c.x;
        P2.y = (-l.b * lc - fabs(l.a) * sqrt(d)) / (l.a * l.a + l.b * l.b) + c.y;
        P2.x = -(lc + l.b * (P2.y - c.y)) / l.a + c.x;
    } else {
        double d = l.a * l.a * c.r * c.r + l.b * l.b * c.r * c.r - l.b * l.b * lc * lc;
        if (d < 0) throw runtime_error("No intersection!");
        P1.x = (-l.a * lc + fabs(l.b) * sqrt(d)) / (l.a * l.a + l.b * l.b) + c.x;
        P1.y = -(lc + l.a * (P1.x - c.x)) / l.b + c.y;
        P2.x = (-l.a * lc - fabs(l.b) * sqrt(d)) / (l.a * l.a + l.b * l.b) + c.x;
        P2.y = -(lc + l.a * (P2.x - c.x)) / l.b + c.y;
    }
}

// ---------------------------------------------------------------------------------------

void circleCircleIntersection(const Cr& c1, const Cr& c2, Pt& P1, Pt& P2) {
    double x1 = c1.x, y1 = c1.y, r1 = c1.r, x2 = c2.x, y2 = c2.y, r2 = c2.r;
    double d = distance({x1, y1}, {x2, y2});
    if (r1 >= r2) {
        if (d < r1 - r2 || d > r1 + r2) throw runtime_error("No intersection!");
    } else if (d < r2 - r1 || d > r1 + r2)
        throw runtime_error("No intersection!");
    if ((x1 - x2) * (x1 - x2) + (y1 - y2) * (y1 - y2) < EPS) throw runtime_error("No intersection!");
    d = r1 * r1 - r2 * r2 + (x2 * x2 + y2 * y2) - (x1 * x1 + y1 * y1);
    double a, b, c, e, f;
    if (fabs(x1 - x2) < EPS) {
        e = d / (2 * y2 - 2 * y1);
        f = (2 * x1 - 2 * x2) / (2 * y2 - 2 * y1);
        a = 1 + f * f;
        b = 2 * e * f - 2 * x1 - 2 * f * y1;
        c = e * e - 2 * e * y1 + x1 * x1 + y1 * y1 - r1 * r1;
        double disc = max(0.0, b * b - 4 * a * c);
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
        double disc = max(0.0, b * b - 4 * a * c);
        P1.y = (-b - sqrt(disc)) / (2 * a);
        P1.x = e + f * P1.y;
        P2.y = (-b + sqrt(disc)) / (2 * a);
        P2.x = e + f * P2.y;
    }
}

// ---------------------------------------------------------------------------------------

double angleABC(const Pt& A, const Pt& B, const Pt& C) {
    double a = atan2(C.y - B.y, C.x - B.x) - atan2(A.y - B.y, A.x - B.x);
    if (a > M_PI)
        a -= 2 * M_PI;
    else if (a <= -M_PI)
        a += 2 * M_PI;
    return a;
}

// ---------------------------------------------------------------------------------------

Pt rotatePoint(const Pt& X, const Pt& O, double th) {
    double rx = X.x - O.x, ry = X.y - O.y;
    return {rx * cos(th) - ry * sin(th) + O.x, rx * sin(th) + ry * cos(th) + O.y};
}

// ---------------------------------------------------------------------------------------

void footOf(const Pt& A, const Pt& B, const Pt& C, Pt& P) {
    Ln l, p;
    lineOf(B, C, l);
    perpendicularThrough(A, l, p);
    linesIntersection(l, p, P);
}

// ---------------------------------------------------------------------------------------

// the point A + r (B - A)
Pt along(const Pt& A, const Pt& B, double r) {
    return {A.x + r * (B.x - A.x), A.y + r * (B.y - A.y)};
}

// ---------------------------------------------------------------------------------------

// the reflection of A in the line BC (A + 2 (F - A), F the foot of A on BC)
Pt reflectIn(const Pt& A, const Pt& B, const Pt& C) {
    Pt F;
    footOf(A, B, C, F);
    return {2 * F.x - A.x, 2 * F.y - A.y};
}

// ---------------------------------------------------------------------------------------

void centerOfArcAngle(const Pt& X, const Pt& Y, const Pt& A, const Pt& B, const Pt& C, Pt& O) {
    Pt Z = rotatePoint(Y, X, angleABC(A, B, C) - M_PI / 2);   // the toolkit used 3.14159/2; GCLC computes with phi-90
    Ln l1, l2;
    lineOf(X, Z, l1);
    segmentBisector(X, Y, l2);
    linesIntersection(l1, l2, O);
}

// ---------------------------------------------------------------------------------------

double cosine(const Pt& A, const Pt& B, const Pt& C) {
    return ((A.x - B.x) * (C.x - B.x) + (A.y - B.y) * (C.y - B.y)) / (distance(A, B) * distance(C, B));
}

// ---------------------------------------------------------------------------------------

bool isCol(const Pt& A, const Pt& B, const Pt& C) {
    return fabs((B.y - A.y) * (C.x - B.x) - (C.y - B.y) * (B.x - A.x)) < EPS;
}

// ---------------------------------------------------------------------------------------

bool isEqual(const Pt& A, const Pt& B) {
    return distance(A, B) < EPS;
}

// ---------------------------------------------------------------------------------------

bool isBetween(const Pt& A, const Pt& B, const Pt& C) {   // strict, as between in ADGlib
    if (!isCol(A, B, C) || isEqual(A, B) || isEqual(B, C)) return false;
    return ((A.x <= B.x && B.x <= C.x) || (A.x >= B.x && B.x >= C.x)) &&
           ((A.y <= B.y && B.y <= C.y) || (A.y >= B.y && B.y >= C.y));
}

// ---------------------------------------------------------------------------------------

bool onOppositeSides(const Pt& A, const Pt& B, const Pt& X, const Pt& Y) {
    double sx = (B.x - A.x) * (X.y - A.y) - (B.y - A.y) * (X.x - A.x),
           sy = (B.x - A.x) * (Y.y - A.y) - (B.y - A.y) * (Y.x - A.x);
    return sx * sy < 0;
}

// ---------------------------------------------------------------------------------------

double area(const Pt& A, const Pt& B, const Pt& C) {
    return fabs(A.x * (B.y - C.y) + B.x * (C.y - A.y) + C.x * (A.y - B.y));
}

// ---------------------------------------------------------------------------------------

double angleConstant(const string& k) {
    const size_t nd = DEG_PREFIX.size();
    if (k.rfind(DEG_PREFIX, 0) != 0 || k.size() == nd || k.find_first_not_of("0123456789", nd) != string::npos)
        throw runtime_error("not an angle constant: " + k);
    return stod(k.substr(nd));
}

// ---------------------------------------------------------------------------------------

double fullAngleDegrees(const Pt& A, const Pt& B, const Pt& C, const Pt& D) {
    double ux = B.x - A.x, uy = B.y - A.y, vx = D.x - C.x, vy = D.y - C.y;
    double a = fmod(atan2(ux * vy - uy * vx, ux * vx + uy * vy) * 180 / M_PI, 180.0);
    return a < 0 ? a + 180 : a;
}

// ---------------------------------------------------------------------------------------

double ratioConstant(const string& k) {
    const size_t nr = RATIO_PREFIX.size();
    size_t u = k.find('_', nr);
    if (k.rfind(RATIO_PREFIX, 0) != 0 || u == string::npos) throw runtime_error("not a ratio constant: " + k);
    string p = k.substr(nr, u - nr), q = k.substr(u + 1);
    if (p.empty() || q.empty() || p.find_first_not_of("0123456789") != string::npos ||
        q.find_first_not_of("0123456789") != string::npos || stod(q) == 0)
        throw runtime_error("not a ratio constant: " + k);
    return stod(p) / stod(q);
}

}   // namespace cartesian

}   // namespace adglib
