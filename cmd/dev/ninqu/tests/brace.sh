# {a,b} in a glob is a word for each choice, in the order written, nested too
. "$LIB"
touch a.c b.c c.c d.h
cat > ninqu.rules <<'X'
(rule ONE (glob "{c,a}.c") (out "$(STEM).o") (exec cc $(MATCH)))
(rule TWO (glob "{a,{b,d}}.{c,h}") (out "two/$(BASESTEM)$(EXT).o") (exec cc $(MATCH)))
(rule THREE (dep "glob:{b,c}.c") (out three) (exec echo $(IN)))
(group all ONE TWO THREE)
X
expect all <<'X'
a.o: cc a.c
c.o: cc c.c
two/a.c.o: cc a.c
two/b.c.o: cc b.c
two/d.h.o: cc d.h
three: echo b.c c.c
X
