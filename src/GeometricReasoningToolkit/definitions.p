%*******************************************************************************
% --- Definitions ---


%-------------------------------------------------------------------------------
% --- Triangle and quadrilateral definitions ---

fof(triangle1, axiom, ![A,B,C] : ((triangle(A,B,C) ) =>  ~collinear(A,B,C))).
fof(isosceles1, axiom, ![A,B,C] : ((isosceles(A,B,C) ) => (~collinear(A,B,C) & cong(A,B,B,C)))).
fof(quadrilateral1, axiom, ![A,B,C,D] : ((quadrilateral(A,B,C,D) ) => (~collinear(A,B,C) & ~collinear(B,C,D) &
    ~collinear(C,D,A) & ~collinear(D,A,B) & opposite_sides(A,C,B,D) & opposite_sides(B,D,A,C)))). 
fof(parallelogram1, axiom, ![A,B,C,D] : ((parallelogram(A,B,C,D) ) => (
    ~collinear(A,B,C) & parallel(A,B,C,D) & parallel(A,D,B,C)))).
fof(rectangle1, axiom, ![A,B,C,D] : ((rectangle(A,B,C,D) ) => (
    ~collinear(A,B,C) & perpendicular(A,B,B,C) & parallelogram(A,B,C,D)))).
fof(square1, axiom, ![A,B,C,D] : ((square(A,B,C,D)) => (
    ~collinear(A,B,D) & cong(A,B,B,C) & perpendicular(A,B,B,C) & parallelogram(A,B,C,D)))).

fof(symmetric, axiom, ![M,A,B] : ((symmetric(B,A,M)) => (midpoint(M,A,B)))).
fof(circumcenter, axiom, ![A,B,C,O] : ((circumcenter(O,A,B,C)) => (cong(O,A,O,B) & cong(O,A,O,C)))).
fof(orthocenter, axiom, ![A,B,C,H] : ((orthocenter(H,A,B,C)) => (perpendicular(A,H,B,C) & perpendicular(B,H,A,C)))).


%-------------------------------------------------------------------------------
% --- Between rules ---

fof(between_strict1, axiom, ![A,B,C] : ((between_strict(A,B,C) & A != B & B != C & A != C) => (between(A,B,C)))).
fof(between4_1, axiom, ![A,B,C,D] : ((between4(A,B,C,D)) => (between(A,B,C) & between(A,C,D)))).
fof(between4_2, axiom, ![A,B,C,D] : ((between4(A,B,C,D)) => (between(A,B,D) & between(B,C,D)))).
fof(between4_3, axiom, ![A,B,C,D] : ((between4(A,B,C,D)) => (between(A,B,C) & between(B,C,D)))).
fof(between_strict4_1, axiom, ![A,B,C,D] : ((between_strict4(A,B,C,D)) => (between_strict(A,B,C) & between_strict(A,C,D)))).


%-------------------------------------------------------------------------------
% --- Perpendicular at rules ---

fof(perp_at4, axiom, ![A0,A2,A3,A4] : ((perpendicular_at(A0,A0,A2,A3,A4) & A0 != A2 & A0 != A3 & A0 != A4) =>
    (collinear(A0,A3,A4) & perpendicular(A0,A2,A3,A4)))).
fof(perp_at5, axiom, ![A0,A2,A3,A4] : ((perpendicular_at(A0,A2,A0,A3,A4) & A0 != A2 & A0 != A3 & A0 != A4) =>
    (collinear(A0,A3,A4) & perpendicular(A0,A2,A3,A4)))).
fof(perp_at6, axiom, ![A0,A2,A3,A4] : ((perpendicular_at(A0,A3,A4,A0,A2) & A0 != A2 & A0 != A3 & A0 != A4) =>
    (collinear(A0,A3,A4) & perpendicular(A0,A2,A3,A4)))).
fof(perp_at7, axiom, ![A0,A2,A3,A4] : ((perpendicular_at(A0,A3,A4,A2,A0) & A0 != A2 & A0 != A3 & A0 != A4) =>
    (collinear(A0,A3,A4) & perpendicular(A0,A2,A3,A4)))).

fof(perp_at1, axiom, ![A0,A1,A2,A3,A4] : ((perpendicular_at(A0,A1,A2,A3,A4) & A0 != A1 & A0 != A2 & A0 != A3 & A0 != A4) =>
    (collinear(A0,A1,A2) & collinear(A0,A3,A4) & perpendicular(A1,A2,A3,A4)))).
fof(perp_at2, axiom, ![A0,A1,A2,A3,A4] : ((perpendicular_at(A0,A1,A2,A3,A4) & A0 != A1 & A0 != A2) => 
    (collinear(A0,A1,A2) & perpendicular(A1,A2,A3,A4)))).
fof(perp_at3, axiom, ![A0,A1,A2,A3,A4] : ((perpendicular_at(A0,A1,A2,A3,A4) & A0 != A3 & A0 != A4) => 
    (collinear(A0,A3,A4) & perpendicular(A1,A2,A3,A4)))).


%-------------------------------------------------------------------------------
% --- Foot at rules ---

fof(foot1, axiom, ![A0,A1,A2,A3] : ((foot(A0,A1,A2,A3) & A0 != A1 & A2 != A3 ) => (perpendicular_at(A0,A0,A1,A2,A3)))).
fof(foot2, axiom, ![A0,A1,A2] : ((foot(A0,A0,A1,A2) & A1 != A2 ) => (on_line(A0,A1,A2)))).


%-------------------------------------------------------------------------------


%-------------------------------------------------------------------------------
% --- ADGlib premises ---
% concyclic(X,A,B,C): X lies on the circle through A, B, C; the centre O becomes an auxiliary point
fof(concyclic1, axiom, ![X,A,B,C,O] : ((concyclic(X,A,B,C)) => (circumcenter(O,A,B,C) & cong(O,X,O,A)))).
% signed_ratio(A,B,C,D) = one (2026-12-05): B - A = D - C, i.e. ABDC is a parallelogram (A, B, C not collinear)
fof(signed_ratio_one, axiom, ![A,B,C,D] : ((signed_ratio(A,B,C,D) = one) => (parallel(A,B,C,D) & parallel(A,C,B,D)))).
% an equation of full angles (directed, modulo 180): in vertex form, equal (unsigned) angles for the construction;
% in any form, the equation itself as full_angle_eq, a condition checked in the diagram (an NDG)
fof(full_angle1, axiom, ![P,X,Y,Q,U,V] : ((full_angle(P,X,P,Y) = full_angle(Q,U,Q,V)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(P,X,P,Y,Q,U,Q,V)))).
% 2026-12-06: the same for the other placements of the common point (a full angle depends only on the two lines),
% e.g. full_angle(A,B,B,I) = full_angle(B,I,B,C), so that angle bisectors given this way are constructed
fof(full_angle1_1, axiom, ![P,Q,U,V,X,Y] : ((full_angle(P,X,P,Y) = full_angle(U,Q,Q,V)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(P,X,P,Y,U,Q,Q,V)))).
fof(full_angle1_2, axiom, ![P,Q,U,V,X,Y] : ((full_angle(P,X,P,Y) = full_angle(Q,U,V,Q)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(P,X,P,Y,Q,U,V,Q)))).
fof(full_angle1_3, axiom, ![P,Q,U,V,X,Y] : ((full_angle(P,X,P,Y) = full_angle(U,Q,V,Q)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(P,X,P,Y,U,Q,V,Q)))).
fof(full_angle1_4, axiom, ![P,Q,U,V,X,Y] : ((full_angle(X,P,P,Y) = full_angle(Q,U,Q,V)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(X,P,P,Y,Q,U,Q,V)))).
fof(full_angle1_5, axiom, ![P,Q,U,V,X,Y] : ((full_angle(X,P,P,Y) = full_angle(U,Q,Q,V)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(X,P,P,Y,U,Q,Q,V)))).
fof(full_angle1_6, axiom, ![P,Q,U,V,X,Y] : ((full_angle(X,P,P,Y) = full_angle(Q,U,V,Q)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(X,P,P,Y,Q,U,V,Q)))).
fof(full_angle1_7, axiom, ![P,Q,U,V,X,Y] : ((full_angle(X,P,P,Y) = full_angle(U,Q,V,Q)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(X,P,P,Y,U,Q,V,Q)))).
fof(full_angle1_8, axiom, ![P,Q,U,V,X,Y] : ((full_angle(P,X,Y,P) = full_angle(Q,U,Q,V)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(P,X,Y,P,Q,U,Q,V)))).
fof(full_angle1_9, axiom, ![P,Q,U,V,X,Y] : ((full_angle(P,X,Y,P) = full_angle(U,Q,Q,V)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(P,X,Y,P,U,Q,Q,V)))).
fof(full_angle1_10, axiom, ![P,Q,U,V,X,Y] : ((full_angle(P,X,Y,P) = full_angle(Q,U,V,Q)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(P,X,Y,P,Q,U,V,Q)))).
fof(full_angle1_11, axiom, ![P,Q,U,V,X,Y] : ((full_angle(P,X,Y,P) = full_angle(U,Q,V,Q)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(P,X,Y,P,U,Q,V,Q)))).
fof(full_angle1_12, axiom, ![P,Q,U,V,X,Y] : ((full_angle(X,P,Y,P) = full_angle(Q,U,Q,V)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(X,P,Y,P,Q,U,Q,V)))).
fof(full_angle1_13, axiom, ![P,Q,U,V,X,Y] : ((full_angle(X,P,Y,P) = full_angle(U,Q,Q,V)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(X,P,Y,P,U,Q,Q,V)))).
fof(full_angle1_14, axiom, ![P,Q,U,V,X,Y] : ((full_angle(X,P,Y,P) = full_angle(Q,U,V,Q)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(X,P,Y,P,Q,U,V,Q)))).
fof(full_angle1_15, axiom, ![P,Q,U,V,X,Y] : ((full_angle(X,P,Y,P) = full_angle(U,Q,V,Q)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(X,P,Y,P,U,Q,V,Q)))).
fof(full_angle2, axiom, ![A,B,C,D,E,F,G,H] : ((full_angle(A,B,C,D) = full_angle(E,F,G,H)) =>
    (full_angle_eq(A,B,C,D,E,F,G,H)))).
