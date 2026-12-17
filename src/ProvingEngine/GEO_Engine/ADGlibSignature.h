#ifndef _ADGLIBSIGNATURE
#define _ADGLIBSIGNATURE
#include <string_view>

using namespace std;

inline constexpr string_view COLLINEAR = "collinear";
inline constexpr string_view BETWEEN = "between";
inline constexpr string_view BETWEEN_STRICT = "between_strict";
inline constexpr string_view BETWEEN4 = "between4";
inline constexpr string_view BETWEEN_4 = "between_4";   // an older name of between4
inline constexpr string_view BETWEEN_NON_STRICT = "betweenNonStrict";
inline constexpr string_view BETWEEN_STRICT4 = "between_strict4";
inline constexpr string_view CONG = "congruent";
inline constexpr string_view CONG_ANGLES = "congruent_angles";
inline constexpr string_view MIDPOINT = "midpoint";
inline constexpr string_view SYMMETRIC = "symmetric";
inline constexpr string_view FOOT = "foot";
inline constexpr string_view PERP = "perpendicular";
inline constexpr string_view PERP_AT = "perpendicular_at";
inline constexpr string_view PARALLEL = "parallel";
inline constexpr string_view RIGHT_ANGLE = "rightAngle";
inline constexpr string_view TRIANGLE = "triangleNdg";
inline constexpr string_view ISOSCELES = "isoscelesStrict";
inline constexpr string_view QUADRILATERAL = "quadrilateral";
inline constexpr string_view PARALLELOGRAM = "parallelogram";
inline constexpr string_view RECTANGLE = "rectangle";
inline constexpr string_view SQUARE = "square";
inline constexpr string_view CIRCUMCENTER = "circumcenter";
inline constexpr string_view INCENTER = "incenter";
inline constexpr string_view ORTHOCENTER = "orthocenter";
inline constexpr string_view BARYCENTER = "barycenter";
inline constexpr string_view N_POINT = "n_point";
inline constexpr string_view ANGLE_BISECTOR_FOOT = "angle_bisector_foot";

inline constexpr string_view ON_OPP_SIDES = "oppositeSides";
inline constexpr string_view ON_SAME_SIDE = "sameSide";
inline constexpr string_view ON_SAME_POINT_SIDE = "same_point_side";
inline constexpr string_view NOT_EQ = "nneqnative";   // TODO: to avoid =
inline constexpr string_view NOT_COLL = "nnncollinear";
inline constexpr string_view NOT_PERP = "nnnperpendicular";
// ADGlib names of the negative (non-degeneracy) predicates; stored as NOT_EQ, NOT_COLL, NOT_PERP
inline constexpr string_view NEG_EQ = "not_equal";
inline constexpr string_view NEG_COLL = "not_collinear";
inline constexpr string_view NEG_PERP = "not_perpendicular";
// full_angle_eq(A,B,C,D,E,F,G,H): the full angle from line AB to line CD equals that from EF to GH (mod 180);
// an NDG-like condition, checked in the diagram (made by the definitions full_angle1/2 from full-angle equations)
inline constexpr string_view FULL_ANGLE_EQ = "full_angle_eq";
// full_angle_val(A,B,C,D,K): the full angle from line AB to line CD is the constant K (deg_<n>, n degrees, mod 180);
// checked in the diagram (made by the construction rules angle_value1-4 from fullAngle(A,B,C,D) = K)
inline constexpr string_view FULL_ANGLE_VAL = "full_angle_val";
// ratio_val(A,B,C,D,K): |AB| / |CD| is the constant K (r_<p>_<q>, p/q);
// checked in the diagram (made by the construction rules ratio_value1-4 from ratio(length(A,B),length(C,D)) = K)
inline constexpr string_view RATIO_VAL = "ratio_val";
// further ADGlib non-degeneracy predicates, checked in the diagram
inline constexpr string_view NEG_PARALLEL = "not_parallel";
inline constexpr string_view NEG_COLL4 = "not_collinear4";
// ADGlib orientation facts, checked in the diagram (not used for constructing)
// sameOrientation(A,B,C,D,E,F): triangles ABC and DEF have the same orientation
// sameAngleType(X,Y,Z,U,V,W): angles YXZ and VUW are both acute, both right or both obtuse
inline constexpr string_view SAME_ORIENTATION = "sameOrientation";
inline constexpr string_view SAME_ANGLE_TYPE = "sameAngleType";
// sameBetweenness(A,B,C,D,E,F): B is strictly between A and C exactly when E is strictly between D and F
inline constexpr string_view SAME_BETWEENNESS = "sameBetweenness";
// obtuse(X,Y,Z): the angle XYZ (vertex Y) is obtuse
inline constexpr string_view OBTUSE = "obtuse";

// further ADGlib predicates (for the condensed proofs, in words)
inline constexpr string_view CONCYCLIC = "concyclic";
inline constexpr string_view HARMONIC = "harmonic";
inline constexpr string_view SIMILAR_TRIANGLES = "similarTriangles";
inline constexpr string_view SIMILAR_TRIANGLES_DIRECTLY = "similarTrianglesDirectly";
inline constexpr string_view SIMILAR_TRIANGLES_OPPOSITELY = "similarTrianglesOppositely";
inline constexpr string_view CONGRUENT_TRIANGLES = "congruentTriangles";
inline constexpr string_view CONGRUENT_TRIANGLES_DIRECTLY = "congruentTrianglesDirectly";
inline constexpr string_view CONGRUENT_TRIANGLES_OPPOSITELY = "congruentTrianglesOppositely";
inline constexpr string_view NEG_BETWEEN = "not_between";
inline constexpr string_view NONZERO = "nonzero";
// the prefix of the ADGlib names of negative predicates (not_equal, not_collinear, ...)
inline constexpr string_view NEG_PREFIX = "not_";

// ADGlib function symbols and constants
inline constexpr string_view DIRECTION = "direction";
inline constexpr string_view LENGTH = "length";
inline constexpr string_view FULL_ANGLE = "fullAngle";
inline constexpr string_view FULL_ANGLE_LINES = "fullAngleLines";
inline constexpr string_view PLUS = "plus";
inline constexpr string_view INVERSE = "inverse";
inline constexpr string_view NEGATE = "negate";
inline constexpr string_view RATIO = "ratio";
inline constexpr string_view TIMES = "times";
inline constexpr string_view RECIPROCAL = "reciprocal";
inline constexpr string_view VEC = "vec";
inline constexpr string_view VPLUS = "vplus";
inline constexpr string_view SIGNED_RATIO = "signedRatio";
inline constexpr string_view SIGNED_AREA = "signedAreaTriangle";
inline constexpr string_view ONE = "one";
inline constexpr string_view ZERO = "zero";
inline constexpr string_view DEG_90 = "deg_90";
// the prefixes of the angle constants deg_<n> (n degrees) and the ratio constants r_<p>_<q> (p/q)
inline constexpr string_view DEG_PREFIX = "deg_";
inline constexpr string_view RATIO_PREFIX = "r_";

inline constexpr string_view ON_LINE = "on_line";
inline constexpr string_view ON_CIRCLE = "on_circle";

inline constexpr string_view FREEPOINT = "freepoint";
inline constexpr string_view INTER_L_L = "intersection_line_line";
inline constexpr string_view INTER_C_L = "intersection_circle_line";
inline constexpr string_view INTER_C_C = "intersection_circle_circle";
inline constexpr string_view FUN_RAND_INTER_C_L = "fun_random_intersection_circle_line";
inline constexpr string_view FUN_RAND_INTER_C_C = "fun_random_intersection_circle_circle";
inline constexpr string_view FOURTH_VERTEX_OF_PARALLELOGRAM = "fourth_vertex_of_parallelogram";
inline constexpr string_view FUN_MIDPOINT = "fun_midpoint";
inline constexpr string_view FUN_SYMMETRIC = "fun_symmetric";
inline constexpr string_view FUN_FOOT = "fun_foot";
inline constexpr string_view FUN_TRANSLATE = "fun_translate";
inline constexpr string_view FUN_CENTER_OF_ARC_ANG = "fun_center_of_arc_angle";
inline constexpr string_view FUN_RAND_ON_LINE = "fun_random_on_line";
inline constexpr string_view FUN_RAND_ON_CIRCLE = "fun_random_on_circle";
inline constexpr string_view FUN_RAND_ON_PERP_FROM = "fun_random_on_perpendicular_from";
inline constexpr string_view FUN_RAND_ON_PARALLEL = "fun_random_on_parallel_from";
inline constexpr string_view FUN_RAND_ON_SEG_BIS = "fun_random_on_segment_bisector";
inline constexpr string_view FUN_RAND_ON_RAY_COMPL = "fun_random_on_ray_complement";
inline constexpr string_view FUN_RAND_ON_ANG_BIS = "fun_random_on_angle_bisector";
inline constexpr string_view FUN_RAND_ON_SYM_RAY = "fun_random_on_symmetric_ray";
inline constexpr string_view FUN_RAND_ON_ANG_RAY = "fun_random_on_angle_ray";
// fun_rotate_direction(A,B,C,K) = C + rot_K(B-A): the line through C at the angle K from line AB;
// fun_rotate_direction_back(A,B,C,K) = C + rot_-K(B-A): the line through C from which AB is at the angle K
inline constexpr string_view FUN_ROT_DIR = "fun_rotate_direction";
inline constexpr string_view FUN_ROT_DIR_BACK = "fun_rotate_direction_back";
// fun_scaled_translate(C,D,A,K) = A + K (D-C): a point at the distance K |CD| from A (K = r_<p>_<q>, p/q);
// fun_scaled_translate_inv(C,D,A,K) = A + (D-C) / K
inline constexpr string_view FUN_SCALED = "fun_scaled_translate";
inline constexpr string_view FUN_SCALED_INV = "fun_scaled_translate_inv";

inline constexpr string_view FUN_RATIO2_m1 = "fun_ratio2_m1";
inline constexpr string_view FUN_RATIO1_m2 = "fun_ratio1_m2";
inline constexpr string_view FUN_RATIO1_2 = "fun_ratio1_2";
inline constexpr string_view FUN_RATIO2_1 = "fun_ratio2_1";
inline constexpr string_view FUN_RATIO3_2 = "fun_ratio3_2";
inline constexpr string_view FUN_RATIO2_3 = "fun_ratio2_3";
inline constexpr string_view FUN_RATIO2_m3 = "fun_ratio2_m3";

// the ADGlib signature: the predicate and function symbols of ADGlib.ax and ADGlib_definitions.ax, and the
// predicates obtuse and sameAngleType (no axioms: conditions on the configuration, checked in the diagram)
inline constexpr string_view ADGLIB_SYMBOLS[] = {"between",
                                                 "between_4",
                                                 "circumcenter",
                                                 "collinear",
                                                 "concyclic",
                                                 "congruent",
                                                 "congruentTriangles",
                                                 "congruentTrianglesDirectly",
                                                 "congruentTrianglesOppositely",
                                                 "direction",
                                                 "foot",
                                                 "fullAngle",
                                                 "fullAngleLines",
                                                 "harmonic",
                                                 "inverse",
                                                 "isoscelesStrict",
                                                 "length",
                                                 "midpoint",
                                                 "negate",
                                                 "nonzero",
                                                 "not_between",
                                                 "not_collinear",
                                                 "not_collinear4",
                                                 "not_equal",
                                                 "not_opposite_sides",
                                                 "not_parallel",
                                                 "not_perpendicular",
                                                 "obtuse",
                                                 "oppositeSides",
                                                 "parallel",
                                                 "parallelogram",
                                                 "perpendicular",
                                                 "plus",
                                                 "quadrilateral",
                                                 "ratio",
                                                 "reciprocal",
                                                 "rectangle",
                                                 "rightAngle",
                                                 "sameAngleType",
                                                 "sameBetweenness",
                                                 "sameOrientation",
                                                 "sameSide",
                                                 "signedAreaTriangle",
                                                 "signedRatio",
                                                 "similarTriangles",
                                                 "similarTrianglesDirectly",
                                                 "similarTrianglesOppositely",
                                                 "square",
                                                 "times",
                                                 "triangleNdg",
                                                 "vec",
                                                 "vplus"};

// the ADGlib constants: one, zero, vzero, deg_<n> (n degrees), r_<p>_<q> (ratio p/q), l_<p>_<q> (length p/q)
inline bool IsADGlibConstant(string_view s) {
    if (s == "one" || s == "zero" || s == "vzero") return true;
    auto digits = [](string_view d) {
        if (d.empty()) return false;
        for (char c : d)
            if (c < '0' || c > '9') return false;
        return true;
    };
    if (s.substr(0, 4) == "deg_") return digits(s.substr(4));
    if (s.substr(0, 2) == "r_" || s.substr(0, 2) == "l_") {
        size_t u = s.find('_', 2);
        return u != string_view::npos && digits(s.substr(2, u - 2)) && digits(s.substr(u + 1));
    }
    return false;
}

// a symbol of ADGlib: a predicate or function symbol of its signature, or one of its constants
inline bool IsADGlibSymbol(string_view s) {
    for (string_view a : ADGLIB_SYMBOLS)
        if (a == s) return true;
    return IsADGlibConstant(s);
}

#endif
