%*******************************************************************************
% --- Definitions ---


%-------------------------------------------------------------------------------
% --- Triangle and quadrilateral definitions ---

fof(triangle1, axiom, ![A,B,C] : ((triangleNdg(A,B,C) ) =>  ~collinear(A,B,C))).
fof(isosceles1, axiom, ![A,B,C] : ((isosceles(A,B,C) ) => (~collinear(A,B,C) & congruent(A,B,B,C)))).
fof(quadrilateral1, axiom, ![A,B,C,D] : ((quadrilateral(A,B,C,D) ) => (~collinear(A,B,C) & ~collinear(B,C,D) &
    ~collinear(C,D,A) & ~collinear(D,A,B) & oppositeSides(A,C,B,D) & oppositeSides(B,D,A,C)))). 
fof(parallelogram1, axiom, ![A,B,C,D] : ((parallelogram(A,B,C,D) ) => (
    ~collinear(A,B,C) & parallel(A,B,C,D) & parallel(A,D,B,C)))).
fof(rectangle1, axiom, ![A,B,C,D] : ((rectangle(A,B,C,D) ) => (
    ~collinear(A,B,C) & perpendicular(A,B,B,C) & parallelogram(A,B,C,D)))).
fof(square1, axiom, ![A,B,C,D] : ((square(A,B,C,D)) => (
    ~collinear(A,B,D) & congruent(A,B,B,C) & perpendicular(A,B,B,C) & parallelogram(A,B,C,D)))).

fof(symmetric, axiom, ![M,A,B] : ((symmetric(B,A,M)) => (midpoint(M,A,B)))).
fof(circumcenter, axiom, ![A,B,C,O] : ((circumcenter(O,A,B,C)) => (congruent(O,A,O,B) & congruent(O,A,O,C)))).
fof(orthocenter, axiom, ![A,B,C,H] : ((orthocenter(H,A,B,C)) => (perpendicular(A,H,B,C) & perpendicular(B,H,A,C)))).


%-------------------------------------------------------------------------------
% --- Between rules ---

fof(between_strict1, axiom, ![A,B,C] : ((between_strict(A,B,C) & A != B & B != C & A != C) => (between(A,B,C)))).
fof(between4_1, axiom, ![A,B,C,D] : ((between4(A,B,C,D)) => (between(A,B,C) & between(A,C,D)))).
fof(between4_2, axiom, ![A,B,C,D] : ((between4(A,B,C,D)) => (between(A,B,D) & between(B,C,D)))).
fof(between4_3, axiom, ![A,B,C,D] : ((between4(A,B,C,D)) => (between(A,B,C) & between(B,C,D)))).
% 2026-12-06: ADGlib's name between_4 (the toolkit's between4): the same rules
fof(between_4_1, axiom, ![A,B,C,D] : ((between_4(A,B,C,D)) => (between(A,B,C) & between(A,C,D)))).
fof(between_4_2, axiom, ![A,B,C,D] : ((between_4(A,B,C,D)) => (between(A,B,D) & between(B,C,D)))).
fof(between_4_3, axiom, ![A,B,C,D] : ((between_4(A,B,C,D)) => (between(A,B,C) & between(B,C,D)))).
fof(between_strict4_1, axiom, ![A,B,C,D] : ((between_strict4(A,B,C,D)) => (between_strict(A,B,C) & between_strict(A,C,D)))).


%-------------------------------------------------------------------------------
% --- Perpendicular at rules ---

fof(perp_at4, axiom, ![A0,A2,A3,A4] : ((perpendicular_at(A0,A0,A2,A3,A4) & A0 != A2 & A0 != A3 & A0 != A4) =>
    (collinear(A0,A3,A4) & perpendicular(A0,A2,A3,A4)))).
% perp_at5: removed 2026-12-06 (a form of another rule, see symmetries.p)
% perp_at6: removed 2026-12-06 (a form of another rule, see symmetries.p)
% perp_at7: removed 2026-12-06 (a form of another rule, see symmetries.p)

fof(perp_at1, axiom, ![A0,A1,A2,A3,A4] : ((perpendicular_at(A0,A1,A2,A3,A4) & A0 != A1 & A0 != A2 & A0 != A3 & A0 != A4) =>
    (collinear(A0,A1,A2) & collinear(A0,A3,A4) & perpendicular(A1,A2,A3,A4)))).
fof(perp_at2, axiom, ![A0,A1,A2,A3,A4] : ((perpendicular_at(A0,A1,A2,A3,A4) & A0 != A1 & A0 != A2) => 
    (collinear(A0,A1,A2) & perpendicular(A1,A2,A3,A4)))).
% perp_at3: removed 2026-12-06 (a form of another rule, see symmetries.p)


%-------------------------------------------------------------------------------
% --- Foot at rules ---

fof(foot1, axiom, ![A0,A1,A2,A3] : ((foot(A0,A1,A2,A3) & A0 != A1 & A2 != A3 ) => (perpendicular_at(A0,A0,A1,A2,A3)))).
fof(foot2, axiom, ![A0,A1,A2] : ((foot(A0,A0,A1,A2) & A1 != A2 ) => (on_line(A0,A1,A2)))).


%-------------------------------------------------------------------------------


%-------------------------------------------------------------------------------
% --- ADGlib premises ---
% concyclic(X,A,B,C): X lies on the circle through A, B, C; the centre O becomes an auxiliary point
fof(concyclic1, axiom, ![X,A,B,C,O] : ((concyclic(X,A,B,C)) => (circumcenter(O,A,B,C) & congruent(O,X,O,A)))).
% signedRatio(A,B,C,D) = one (2026-12-05): B - A = D - C, i.e. ABDC is a parallelogram (A, B, C not collinear)
fof(signed_ratio_one, axiom, ![A,B,C,D] : ((signedRatio(A,B,C,D) = one) => (parallel(A,B,C,D) & parallel(A,C,B,D)))).
% 2026-12-06: full-angle equations are matched in all their equivalent forms (symmetries.p), so each rule
% below is written in one form only; the first rule that matches some form is applied
% equal base angles: the apex is on the perpendicular bisector (X not on PQ)
fof(full_angle_isosceles, axiom, ![P,Q,X] : ((full_angle(P,X,P,Q) = full_angle(Q,P,Q,X)) =>
    (congruent(X,P,X,Q) & full_angle_eq(P,X,P,Q,Q,P,Q,X)))).
% inscribed angles over the same chord PQ: X, P, Q, R are concyclic
fof(full_angle_inscribed, axiom, ![P,Q,R,X] : ((full_angle(X,P,X,Q) = full_angle(R,P,R,Q)) =>
    (concyclic(X,P,Q,R) & full_angle_eq(X,P,X,Q,R,P,R,Q)))).
% an equation of full angles (directed, modulo 180): in vertex form, equal (unsigned) angles for the construction;
% in any form, the equation itself as full_angle_eq, a condition checked in the diagram (an NDG)
fof(full_angle1, axiom, ![P,X,Y,Q,U,V] : ((full_angle(P,X,P,Y) = full_angle(Q,U,Q,V)) =>
    (congruent_angles(X,P,Y,U,Q,V) & full_angle_eq(P,X,P,Y,Q,U,Q,V)))).
fof(full_angle2, axiom, ![A,B,C,D,E,F,G,H] : ((full_angle(A,B,C,D) = full_angle(E,F,G,H)) =>
    (full_angle_eq(A,B,C,D,E,F,G,H)))).
