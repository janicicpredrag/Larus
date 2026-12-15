%*******************************************************************************
% Construction rules
%*******************************************************************************


%*******************************************************************************
% --- collinear rules ---
fof(collinear1, axiom, ![A,B,C] : ((collinear(A,B,C) & B != C) => (on_line(A,B,C)))).
% collinear2: removed 2026-12-06 (a form of another rule, see symmetries.p)
% collinear3: removed 2026-12-06 (a form of another rule, see symmetries.p)

%*******************************************************************************
% --- midpoint rules ---
fof(midpoint1, axiom, ![M,A,B] : ((midpoint(M,A,B)) => (M = fun_midpoint(A,B)))).
fof(midpoint2, axiom, ![M,A,B] : ((midpoint(M,A,B)) => (A = fun_symmetric(B,M)))).
% midpoint3: removed 2026-12-06 (a form of another rule, see symmetries.p)

%*******************************************************************************
% --- Betweenness rules ---
fof(between1, axiom, ![A,B,C] : ((between(A,B,C) & B!=C) => (on_line(A,B,C)))).
fof(between2, axiom, ![A,B,C] : ((between(A,B,C) & A!=C) => (on_line(B,A,C)))).
% between3: removed 2026-12-06 (a form of another rule, see symmetries.p)

%*******************************************************************************
% --- Perpendicular rules ---
fof(perp1, axiom, ![A0,A1,A3,O] : ((perpendicular(A0,A1,A0,A3) & O = fun_midpoint(A1,A3)
    & A0 != A1 & A0 != A3 & A1 != A3) => (on_circle(A0,O,A1) ))).
% perp2: removed 2026-12-06 (a form of another rule, see symmetries.p)
% perp3: removed 2026-12-06 (a form of another rule, see symmetries.p)
% perp4: removed 2026-12-06 (a form of another rule, see symmetries.p)

fof(perp5, axiom, ![A0,A1,A2,A3,O] : ((perpendicular(A0,A1,A2,A3) & O = fun_random_on_perpendicular_from(A1,A2,A3)
    & A0 != A1 & A2 != A3 & O!=A1) => (on_line(A0,A1,O) ))).
% perp6: removed 2026-12-06 (a form of another rule, see symmetries.p)
% perp7: removed 2026-12-06 (a form of another rule, see symmetries.p)
% perp8: removed 2026-12-06 (a form of another rule, see symmetries.p)
                                                                   
%*******************************************************************************
% --- Right angle rules ---
fof(right_angle1, axiom, ![A0,A1,A2,O] : ((rightAngle(A0,A1,A2) & O = fun_midpoint(A0,A2) & A0 != A2) =>
    (on_circle(A1,O,A0) ))).
fof(right_angle2, axiom, ![A0,A1,A2,O] : ((rightAngle(A0,A1,A2) & O = fun_random_on_perpendicular_from(A1,A1,A2) & A1!=O) =>
    (on_line(A0,A1,O) ))).
% right_angle3: removed 2026-12-06 (a form of another rule, see symmetries.p)

%*******************************************************************************
% --- Parallel rules ---

fof(parallel1, axiom, ![A0,A1,A2,A3,O] : ((parallel(A0,A1,A2,A3) & O = fun_random_on_parallel_from(A1,A2,A3) & A0!=A1 & A2!=A3) =>
    (on_line(A0,A1,O) ))).
% parallel2: removed 2026-12-06 (a form of another rule, see symmetries.p)
% parallel3: removed 2026-12-06 (a form of another rule, see symmetries.p)
% parallel4: removed 2026-12-06 (a form of another rule, see symmetries.p)

%*******************************************************************************
% --- congruent rules ---

fof(cong1, axiom, ![A0,A1,A3,M,P] : ((congruent(A0,A1,A0,A3) & M = fun_midpoint(A1,A3) & P = fun_random_on_segment_bisector(A1,A3))
    => (on_line(A0,M,P)))).
% cong2: removed 2026-12-06 (a form of another rule, see symmetries.p)
% cong3: removed 2026-12-06 (a form of another rule, see symmetries.p)
% cong4: removed 2026-12-06 (a form of another rule, see symmetries.p)
fof(cong5, axiom, ![A0,A1,A3] : ((congruent(A0,A1,A0,A3) ) => (on_circle(A1,A0,A3)))).
% cong6: removed 2026-12-06 (a form of another rule, see symmetries.p)
% cong7: removed 2026-12-06 (a form of another rule, see symmetries.p)
fof(cong8, axiom, ![A0,A1,A2,A3,T] : ((congruent(A0,A1,A2,A3) & T = fun_translate(A2,A3,A1)) => (on_circle(A0,A1,T) ))).
% cong9: removed 2026-12-06 (a form of another rule, see symmetries.p)
% cong10: removed 2026-12-06 (a form of another rule, see symmetries.p)
% cong11: removed 2026-12-06 (a form of another rule, see symmetries.p)

%*******************************************************************************
% --- cong_angles rules ---

fof(cong_angles1, axiom, ![A0,A1,A2,A3,A4,A5,O] : ((congruent_angles(A0,A1,A2,A3,A4,A5) 
    & O = fun_center_of_arc_angle(A0,A2,A3,A4,A5) & A0!=A1 & A2!=A1 & A3!=A4 & A5!=A4) 
    => (on_circle(A1,O,A0) ))).
% cong_angles2: removed 2026-12-06 (a form of another rule, see symmetries.p)
fof(cong_angles3, axiom, ![A0,A1,A2,A4,O] : ((congruent_angles(A0,A1,A2,A0,A4,A2) 
    & O = fun_center_of_arc_angle(A0,A2,A0,A4,A2) & A0!=A1 & A2!=A1 & A2!=A4 & A0!=A4 & sameSide(A0,A2,A1,A4)) 
    => (on_circle(A1,O,A0) ))).
% cong_angles4: removed 2026-12-06 (a form of another rule, see symmetries.p)
fof(cong_angles5, axiom, ![A0,A1,A2,A3,A4,A5,O] : ((congruent_angles(A0,A1,A2,A3,A4,A5) 
    & O = fun_random_on_angle_ray(A1,A2,A3,A4,A5) & A0!=A1 & A2!=A1 & A3!=A4 & A5!=A4) 
    => (on_line(A0,A1,O) ))).
% cong_angles6: removed 2026-12-06 (a form of another rule, see symmetries.p)
% cong_angles7: removed 2026-12-06 (a form of another rule, see symmetries.p)
% cong_angles8: removed 2026-12-06 (a form of another rule, see symmetries.p)
fof(cong_angles9, axiom, ![A0,A1,A2,A5,O] : ((congruent_angles(A0,A1,A2,A2,A1,A5) 
    & O = fun_random_on_angle_bisector(A0,A1,A5) & A0!=A1 & A2!=A1 & A5!=A1) 
    => (on_line(A2,A1,O) ))).
fof(cong_angles10, axiom, ![A0,A1,A2,O,M] : ((congruent_angles(A0,A1,A2,A1,A2,A0) 
    & O = fun_random_on_segment_bisector(A1,A2) & M = fun_midpoint(A1,A2) & A0!=A1 & A2!=A1) 
    => (on_line(A0,M,O) ))).

%*******************************************************************************
% --- Intersection rules ---

fof(inter_l_l1, axiom, ![A0,A1,A2,A3,A4] : ((inter_l_l(A0,A1,A2,A3,A4) & A1 != A2 & A3 != A4) 
    => (A0 = fun_inter_l_l(A1,A2,A3,A4)))).
fof(inter_c_l1, axiom, ![A0,A1,A2,A3,A4,A5] : ((inter_c_l(A0,A1,A2,A3,A4,A5) & A2 != A3 & A4 != A5) 
    => (A0 = fun_inter_c_l(A1,A2,A3,A4,A5) ))).
fof(inter_c_c1, axiom, ![A0,A1,A2,A3,A4,A5] : ((inter_c_c(A0,A1,A2,A3,A4,A5) & A2 != A3 & A4 != A5 & A3 != A5) 
    => (A0 = fun_inter_c_c(A1,A2,A3,A4,A5) ))).
fof(inter_c_c2, axiom, ![A0,A1,A2,A3,A4] : ((inter_c_c(A0,A1,A2,A3,A4,A3) & A2 != A3 & A4 != A3 & A0 != A3) 
    => (A0 = fun_inter_c_c(A1,A2,A3,A4,A3) ))).

%*******************************************************************************

fof(midpoint11a, axiom, ![A1,B1,C1,M,A2,B2,C2] : ((on_line(A1,B1,C1) & midpoint(M,B1,B2) 
    & A2 = fun_symmetric(A1,M) & C2 = fun_symmetric(C1,M) & A1 != C1) 
    => (parallel(A1,C1,A2,C2)))).
fof(midpoint11b, axiom, ![A1,B1,C1,M,A2,B2,C2] : ((on_line(B1,A1,C1) & midpoint(M,B1,B2) 
    & A2 = fun_symmetric(A1,M) & C2 = fun_symmetric(C1,M) & A1 != C1 & A1 != M & B1 != M & C1 != M) 
    => (parallel(A1,C1,A2,C2)))).
fof(midpoint11c, axiom, ![A1,B1,C1,M,A2,B2,C2] : ((on_line(C1,A1,B1) & midpoint(M,B1,B2)
    & A2 = fun_symmetric(A1,M) & C2 = fun_symmetric(C1,M) & A1 != C1 & A1 != M & B1 != M & C1 != M) 
    => (parallel(A1,C1,A2,C2)))).
fof(midpoint12, axiom, ![A1,B1,C1,M,A2,B2,C2] : ((collinear(A1,B1,C1) & midpoint(M,B1,B2) 
    & A2 = fun_symmetric(A1,M) & C2 = fun_symmetric(C1,M) & A1 != C1 & A1 != M & B1 != M & C1 != M) 
    => (parallel(A1,C1,A2,C2)))).

%fof(midpoint11g, axiom, ![A1,B1,A2,B2,M] : ((midpoint(M,B1,B2) & A2 = fun_symmetric(A1,M) & A1 != M &  B1 != M) 
%    => (parallel(A1,B1,A2,B2)))).

fof(midpoint11f, axiom, ![A1,B1,C1,M,A2,B2,C2] : ((on_line(B1,A1,C1) & midpoint(M,B1,B2) 
    & A2 = fun_symmetric(A1,M) & C2 = fun_symmetric(C1,M) & A1 != C1) 
    => (collinear(B1,M,B2) & on_line(B2,A2,C2)))).

% full_angle(A,B,C,D) = K with an angle constant K (deg_<n>): the missing point lies on a line at the angle K
fof(angle_value1, axiom, ![A,B,C,D,K,X] : ((full_angle(A,B,C,D) = K & X = fun_rotate_direction(A,B,C,K)) => (on_line(D,C,X) & full_angle_val(A,B,C,D,K)))).
% angle_value2: removed 2026-12-06 (a form of another rule, see symmetries.p)
fof(angle_value3, axiom, ![A,B,C,D,K,X] : ((full_angle(A,B,C,D) = K & X = fun_rotate_direction_back(C,D,A,K)) => (on_line(B,A,X) & full_angle_val(A,B,C,D,K)))).
% angle_value4: removed 2026-12-06 (a form of another rule, see symmetries.p)

% ratio(length(A,B),length(C,D)) = K with a ratio constant K (r_<p>_<q>): the missing point lies on a circle
fof(ratio_value1, axiom, ![A,B,C,D,K,X] : ((ratio(length(A,B),length(C,D)) = K & X = fun_scaled_translate(C,D,A,K)) => (on_circle(B,A,X) & ratio_val(A,B,C,D,K)))).
fof(ratio_value2, axiom, ![A,B,C,D,K,X] : ((ratio(length(A,B),length(C,D)) = K & X = fun_scaled_translate(C,D,B,K)) => (on_circle(A,B,X) & ratio_val(A,B,C,D,K)))).
fof(ratio_value3, axiom, ![A,B,C,D,K,X] : ((ratio(length(A,B),length(C,D)) = K & X = fun_scaled_translate_inv(A,B,C,K)) => (on_circle(D,C,X) & ratio_val(A,B,C,D,K)))).
fof(ratio_value4, axiom, ![A,B,C,D,K,X] : ((ratio(length(A,B),length(C,D)) = K & X = fun_scaled_translate_inv(A,B,D,K)) => (on_circle(C,D,X) & ratio_val(A,B,C,D,K)))).
