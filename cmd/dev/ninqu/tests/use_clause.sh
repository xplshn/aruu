# a template used inside a rule applies its forms as the clauses of that rule
. "$LIB"
mkdir d1 d2
touch d1/a.c d2/b.c
cat > ninqu.rules <<'X'
(template COMPILE (OUTDIR INCS...)
  (dep $(MATCH))
  (out "$(OUTDIR)/$(STEM).o")
  (exec cc $(INCS) -c -o $(OUT) $(MATCH)))
(rule ONE (glob "d1/*.c") (use COMPILE o1 -Id1))
(rule TWO (glob "d2/*.c") (use COMPILE o2))
(group all ONE TWO)
X
expect all <<'X'
o1/d1/a.o: cc -Id1 -c -o o1/d1/a.o d1/a.c
o2/d2/b.o: cc -c -o o2/d2/b.o d2/b.c
X
