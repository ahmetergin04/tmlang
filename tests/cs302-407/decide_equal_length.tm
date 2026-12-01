// A TM M that decides the language L = {w ϵ {a,b,c}* | #a = #b = #c}
alphabet w = { "a", "b", "c", "x"};

// R_{a,#}
ctm run_r_blank_a(w) = {
    (>, _, R.A),
    (A, head == # | head == "a", halt),
    (A, head != # & head != "a", R.A)
};

// R_{b,#}
ctm run_r_blank_b(w) = {
    (>, _, R.A),
    (A, head == # | head == "b", halt),
    (A, head != # & head != "b", R.A)
};

// R_{c,#}
ctm run_r_blank_c(w) = {
    (>, _, R.A),
    (A, head == # | head == "c", halt),
    (A, head != # & head != "c", R.A)
};

// R_{b,c,#}
ctm run_r_blank_c_b(w) = {
    (>, _, R.A),
    (A, head == # | head == "b" | head == "c", halt),
    (A, head != # & head != "b" & head != "c", R.A)
};

// L_# : move left until the head is # 
ctm run_l_blank(w) = {
    (>, _, L.A),
    (A, head == #, halt),
    (A, head != #, L.A)
};
ctm M(w) = {
    (>, _, S),
    (S, head == # | head != #, run_r_blank_a.A),
    (A, head == #, run_l_blank.run_r_blank_c_b.D),
    (A, head == "a", "x".run_l_blank.run_r_blank_b.B),
    (B, head == "b", "x".run_l_blank.run_r_blank_c.C),
    (B, head == #, halt_no),
    (C, head == "c", "x".run_l_blank.S),
    (C, head == #, halt_no),
    (D, head == #, halt_yes),
    (D, head != #, halt_no)
};

tape t1(w) = { ~, #, "a", "b", "c" };
tape t2(w) = { ~, #, "c", "a", "b", "b", "a", "c" };
tape t3(w) = { ~, #, "a", "a", "b", "c" };
tape t4(w) = { ~, #, "a", "b", "b", "c" };
tape t5(w) = { ~, # };

run(M, t1);
run(M, t2);
run(M, t3);
run(M, t4);
run(M, t5);
