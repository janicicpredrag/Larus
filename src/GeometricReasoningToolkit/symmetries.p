% Symmetries of facts (2026-12-06), read by the geometricReasoningToolkit.
% A fact matches a rule also in every equivalent form, obtained from it by the permutations of its points
% given here and by the permutations they generate; the first rule (in file order) that matches some form
% is applied, so a fact gives one result. The points of a fact are numbered from 0 in their order, inside
% terms too; a permutation [p0,p1,...] puts point p_i of the fact at position i.

% full_angle(A,B,C,D) = full_angle(E,F,G,H): directed angles (mod 180) between the lines AB, CD, EF, GH,
% i.e. theta(AB) + theta(GH) = theta(CD) + theta(EF); 128 equivalent forms
symmetry('full_angle=full_angle', [1,0,2,3,4,5,6,7]).   % line AB as BA
symmetry('full_angle=full_angle', [0,1,3,2,4,5,6,7]).   % line CD as DC
symmetry('full_angle=full_angle', [0,1,2,3,5,4,6,7]).   % line EF as FE
symmetry('full_angle=full_angle', [0,1,2,3,4,5,7,6]).   % line GH as HG
symmetry('full_angle=full_angle', [6,7,2,3,4,5,0,1]).   % AB and GH exchanged
symmetry('full_angle=full_angle', [0,1,4,5,2,3,6,7]).   % CD and EF exchanged
symmetry('full_angle=full_angle', [2,3,0,1,6,7,4,5]).   % angle(CD,AB) = angle(GH,EF)

% full_angle(A,B,C,D) = K with an angle constant K: the lines AB and CD as unordered pairs; 4 forms
symmetry('full_angle=_', [1,0,2,3,4]).
symmetry('full_angle=_', [0,1,3,2,4]).

% perpendicular(A,B,C,D): the lines AB and CD; 8 forms
symmetry('perpendicular', [1,0,2,3]).
symmetry('perpendicular', [0,1,3,2]).
symmetry('perpendicular', [2,3,0,1]).

% parallel(A,B,C,D): the lines AB and CD; 8 forms
symmetry('parallel', [1,0,2,3]).
symmetry('parallel', [0,1,3,2]).
symmetry('parallel', [2,3,0,1]).

% collinear(A,B,C): any order of the three points; 6 forms
symmetry('collinear', [1,0,2]).
symmetry('collinear', [0,2,1]).

% midpoint(M,A,B): the endpoints A and B swapped; 2 forms
symmetry('midpoint', [0,2,1]).

% between(A,B,C): B between A and C, the endpoints swapped; 2 forms
symmetry('between', [2,1,0]).

% congruent(A,B,C,D): |AB| = |CD|, each segment reversed, the segments swapped; 8 forms
symmetry('congruent', [1,0,2,3]).
symmetry('congruent', [0,1,3,2]).
symmetry('congruent', [2,3,0,1]).

% congruent_angles(A,B,C,D,E,F): unsigned angle ABC = DEF, each angle reversed, the angles swapped; 8 forms
symmetry('congruent_angles', [2,1,0,3,4,5]).
symmetry('congruent_angles', [0,1,2,5,4,3]).
symmetry('congruent_angles', [3,4,5,0,1,2]).

% rightAngle(A,B,C): the right angle at B, A and C swapped; 2 forms
symmetry('rightAngle', [2,1,0]).

% perpendicular_at(O,A,B,C,D): AB and CD perpendicular at O, each line reversed, the lines swapped; 8 forms
symmetry('perpendicular_at', [0,2,1,3,4]).
symmetry('perpendicular_at', [0,1,2,4,3]).
symmetry('perpendicular_at', [0,3,4,1,2]).
