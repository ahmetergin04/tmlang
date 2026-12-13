alphabet ab    = {"a", "b"};

// decides if the tape contains at least one a 
// at every non-blank cell, nondeterministically either check this cell
ndtm has_a(ab) = {
    (>, _, R.A),
    (A, head != #, B),
    (A, head != #, R.A),
    (A, head == #, halt_no),
    (B, head == "a", halt_yes),
    (B, head == "b", halt_no)
};

tape t_ba(ab)      = {~, #, "b", "a"};
tape t_bb(ab)      = {~, #, "b", "b", "a"};
tape t_empty_ab(ab)= {~, #};

run(has_a, t_ba);
run(has_a, t_bb);
run(has_a, t_empty_ab);
