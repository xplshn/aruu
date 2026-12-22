# a parameter written (NAME DEFAULT) may be left out, and an argument that is empty and stands alone is dropped
. "$LIB"
cat > ninqu.rules <<'X'
(template OBJ (NAME (FLAGS -O1) (LANG c))
  (rule $(NAME)
    (out "$(NAME).o")
    (exec cc $(FLAGS) -x $(LANG) -o $(OUT))))
(use OBJ one)
(use OBJ two -O2)
(use OBJ three -O3 asm)
(use OBJ four "")
(group all one two three four)
X
expect all <<'X'
one.o: cc -O1 -x c -o one.o
two.o: cc -O2 -x c -o two.o
three.o: cc -O3 -x asm -o three.o
four.o: cc -x c -o four.o
X
cat > ninqu.rules <<'X'
(template T (A (B 1)) (rule R (exec echo $(A) $(B))))
(use T)
X
fails "takes 1 to 2 argument(s), got 0" all
cat > ninqu.rules <<'X'
(template T ((B 1) A) (rule R (exec echo $(A) $(B))))
X
fails "follows one with" all
