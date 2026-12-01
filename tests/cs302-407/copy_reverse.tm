// f(w) = w.w^R ; (s, # w) |--M* (h, # w.w^R )
alphabet alph = {"a", "b", "x"};

// R_# : move right until the head is #
ctm run_r_blank(alph) = {
    (>, _, R.A),
    (A, head == #, halt),
    (A, head != #, R.A)
};

// L_x : move left until the head is x
ctm run_l_x(alph) = {
    (>, _, L.A),
    (A, head == "x", halt),
    (A, head != "x", L.A)
};

ctm copy_reverse(alph) = {
    (>, _, run_r_blank.L.B),
    (B, head == "a", "x".run_r_blank."a".run_l_x."a".L.B),
    (B, head == "b", "x".run_r_blank."b".run_l_x."b".L.B),
    (B, head == #, halt)
};

tape ab(alph)   = { ~, #, "a", "b" };
tape abba(alph) = { ~, #, "a", "b", "b", "a" };
tape baba(alph) = { ~, #, "b", "a", "b", "a" };
tape empty(alph) = { ~, # };

run(copy_reverse, ab);
run(copy_reverse, abba);
run(copy_reverse, baba);
run(copy_reverse, empty);
