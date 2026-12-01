// Clean-up TM : (s, # w ) |--* (h, # )
alphabet bits = {"0", "1"};
state_set st = {"s", "q_f", "q_b1","q_b2"};
transition_func clean (st, bits) = {
    ("s", #) |-- ("q_f", #, ->),
    ("q_f", #) |-- ("q_b1", #, <-),
    ("q_f", "0") |-- ("q_f", "0", ->),
    ("q_f", "1") |-- ("q_f", "1", ->),
    ("q_b1", #) |-- (halt, #, <>),
    ("q_b1", "0") |-- ("q_b2", #, <>),
    ("q_b1", "1") |-- ("q_b2", #, <>),
    ("q_b2", #) |-- ("q_b1", #, <-)
};

tm clean_up(st, bits, "s", clean, {halt} );  

// write the symbol under the head
transition_func d_write_blank ({"s"}, bits) = {
    ("s", "0") |-- (halt, #, <>),
    ("s", "1") |-- (halt, #, <>),
    ("s", #) |-- (halt, #, <>)
};
tm write_blank({"s"}, bits, "s", d_write_blank, {halt});
// go R while head is #
ctm run_r_blank(bits) = {
    (>, _, R.A),
    (A, head == #, halt),
    (A, head != #, R.A)
};
ctm clean_up_ctm(bits) = {
    (>, _, run_r_blank.L.B),
    (B, head != #, write_blank.L.B),
    (B, head == #, halt)
};

tape mix(bits) = { ~, #, "1", "0", "0", "1"};
tape ones(bits) = { ~, #, "1", "1", "1", "1"};
tape zeros(bits) = { ~, #, "0", "0", "0", "0"};
tape empty(bits) = { ~, # };

run(clean_up, mix);
run(clean_up, ones);
run(clean_up, zeros);
run(clean_up, empty);

run(clean_up_ctm, mix);
run(clean_up_ctm, ones);
run(clean_up_ctm, zeros);
