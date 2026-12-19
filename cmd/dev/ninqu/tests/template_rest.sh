# the last parameter, written NAME..., takes every argument left over: words are spliced where it stands
# alone, forms too, so a template can be given the clauses of its rule
. "$LIB"
touch dep.txt
cat > ninqu.rules <<'X'
(template COMPILE (NAME FLAGS...)
  (rule $(NAME) (out "$(NAME).o") (exec cc $(FLAGS) -c -o $(OUT))))
(use COMPILE a)
(use COMPILE b -Ix -Dy)
(template R (NAME CLAUSES...)
  (rule $(NAME) (out "$(NAME).txt") (exec echo $(IN) $(NAME)) $(CLAUSES)))
(use R plain)
(use R withdep (dep dep.txt))
(template S (NAME CL FLAGS...)
  (rule $(NAME) (out "$(NAME)") (exec cc $(FLAGS) -o $(OUT) $(IN)) $(CL)))
(use S s1 ((gate on) (dep dep.txt)) -Ia -Db)
(use S s2 ((gate unset)))
(use R off (gate unset) (dep dep.txt))
(set on 1)
(group all a b plain withdep off s1 s2)
X
expect all <<'X'
a.o: cc -c -o a.o
b.o: cc -Ix -Dy -c -o b.o
plain.txt: echo plain
withdep.txt: echo dep.txt withdep
s1: cc -Ia -Db -o s1 dep.txt
X
cat > ninqu.rules <<'X'
(template T (X) (rule R (exec echo "a$(X)")))
(use T ((f)))
X
fails "can only stand alone" all
cat > ninqu.rules <<'X'
(template T (R... X) (rule R))
X
fails "nothing follows the rest parameter" all
