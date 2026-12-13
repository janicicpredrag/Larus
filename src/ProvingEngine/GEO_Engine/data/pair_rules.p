%*******************************************************************************
% Two-premise construction rules (the prover's figure module only, 2026-12-08; not used by the geometricReasoningToolkit).
% They are tried when no one-premise rule applies, before a point is placed at random. A line can be determined
% (through a placed point X, perpendicular or parallel to a placed segment PQ) while both points B, C that name it in
% the premises are still unknown, e.g. the tangent BC at M to the circle with centre J (foot(M,J,B,C)): then B and C
% are put on that line, through an auxiliary point O.
%*******************************************************************************

fof(pair_perp_line, axiom, ![X,P,Q,B,C,O] : ((collinear(X,B,C) & perpendicular(P,Q,B,C)
    & O = fun_random_on_perpendicular_from(X,P,Q) & P != Q & X != O) => (on_line(B,X,O) & on_line(C,X,O)))).
fof(pair_par_line, axiom, ![X,P,Q,B,C,O] : ((collinear(X,B,C) & parallel(P,Q,B,C)
    & O = fun_random_on_parallel_from(X,P,Q) & P != Q & X != O) => (on_line(B,X,O) & on_line(C,X,O)))).
