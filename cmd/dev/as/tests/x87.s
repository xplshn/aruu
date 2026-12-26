	.text
# the x87 conditional moves and the unordered compare that pops, with the stack register first
fcmovb %st(1), %st
fcmove %st(2), %st
fcmovbe %st(3), %st
fcmovu %st(4), %st
fcmovnb %st(5), %st
fcmovne %st(6), %st
fcmovnbe %st(7), %st
fcmovnu %st(1), %st
fucompi %st(2), %st
fucompi %st(3)
