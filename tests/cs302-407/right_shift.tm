// Left Shift Machine LS : (s , # w # ) |--RS * (h, w # )
alphabet bits = {"0", "1"};
state_set st_h = {"s", "q0", "q1","q_read"}; // state set for tm print_h

// write the symbol under the head
transition_func d_write_blank ({"s"}, bits) = {
    ("s", "0") |-- (halt, #, <>),
    ("s", "1") |-- (halt, #, <>),
    ("s", #) |-- (halt, #, <>)
};
// print the content of head during the condition check
transition_func d_print_h (st_h, bits) = {
    // go back left onto head 
    ("s", "0") |-- ("q_read", "0", <-),
    ("s", "1") |-- ("q_read", "1", <-),
    ("s", #)   |-- ("q_read", #,   <-),

    // read head, remember it in the state, step right
    ("q_read", "0") |-- ("q0", "0", ->),
    ("q_read", "1") |-- ("q1", "1", ->),

    // overwrite the cell with the remembered symbol and halt
    ("q0", "0") |-- (halt, "0", <>),
    ("q0", "1") |-- (halt, "0", <>),
    ("q0", #)   |-- (halt, "0", <>),
    ("q1", "0") |-- (halt, "1", <>),
    ("q1", "1") |-- (halt, "1", <>),
    ("q1", #)   |-- (halt, "1", <>)
};

tm write_blank({"s"}, bits, "s", d_write_blank, {halt});

tm print_h(st_h,bits, "s", d_print_h, {halt});

// go R while head is #
ctm run_r_blank(bits) = {
    (>, _, R.A),
    (A, head == #, halt),
    (A, head != #, R.A)
};
ctm rs(bits) = {
    (>, _, run_r_blank.L.B),
    (B, head != #, R.print_h.L.L.B),
    (B, head == #, R.write_blank.L.halt)
};

tape mix(bits) = { ~, #, "1", "0", "0", "1"};
tape ones(bits) = { ~, #, "1", "1", "1", "1"};
tape zeros(bits) = { ~, #, "0", "0", "0", "0"};
tape empty(bits) = { ~, # };

run(rs, mix);
run(rs, ones);
run(rs, zeros);
run(rs, empty);
