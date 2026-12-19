# a name with a reference in it is looked up after the reference is expanded, in a variable or a map key
. "$LIB"
touch a.c b.c
cat > ninqu.rules <<'X'
(set cls_a om)
(set cls_b base)
(set N 2)
(set V2 two)
(map FLAGS (om "-O3 -m") (base ""))
(rule R
  (glob "*.c")
  (out "$(STEM).o")
  (exec cc $(FLAGS:$(cls_$(STEM))) -x $(V$(N)) -c $(MATCH)))
(group all R)
X
expect all <<'X'
a.o: cc -O3 -m -x two -c a.c
b.o: cc -x two -c b.c
X
