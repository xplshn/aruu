#!/bin/sh
# the typesetter on documents of its own device, against the output kept beside them
# usage: run.sh troff eqn refer dpost mkfn tbl mdoc pic; UPDATE=1 writes the output anew
set -u
troff=$(realpath "$1") eqn=$(realpath "$2") refer=$(realpath "$3") dpost=$(realpath "$4") mkfn=$(realpath "$5") tbl=$(realpath "$6") mdoc=$(realpath "$7") pic=$(realpath "$8")
cd "$(dirname "$0")" || exit 1
[ "${UPDATE:-0}" = 1 ] && mkdir -p want
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "${tmp:?}"' EXIT
status=0

# want NAME: the file $tmp/NAME is the one kept under want/
want() {
	if [ "${UPDATE:-0}" = 1 ]; then
		cp "$tmp/$1" "want/$1"
	elif ! cmp -s "$tmp/$1" "want/$1"; then
		printf 'FAIL %s\n' "$1"
		status=1
		return
	fi
	printf 'ok %s\n' "$1"
}

# says WANTED MESSAGE: the run before it ended in WANTED and said MESSAGE
says() {
	got=$?
	if [ "$got" = "$1" ] && grep -q "$2" "$tmp/err"; then
		printf 'ok says %s\n' "$2"
	else
		printf 'FAIL status %s, wanted %s and %s\n' "$got" "$1" "$2"
		status=1
	fi
}

"$troff" -F font -T test doc.tr >"$tmp/doc.z" || status=1
want doc.z
"$eqn" -F font -T test <math.eqn >"$tmp/math.tr" || status=1
want math.tr
"$refer" -p refs <cite.tr >"$tmp/cite.out" 2>"$tmp/err"
says 1 'no reference matches nothing'
want cite.out
"$refer" -p refs -i -sA cite.tr >"$tmp/cite.all" 2>/dev/null
want cite.all
REFER=refs "$refer" -l -e <cite.tr >"$tmp/cite.named" 2>/dev/null
want cite.named
"$refer" -p refs -m -o cite -y by <macros.tr >"$tmp/cite.macros" 2>/dev/null
want cite.macros
"$dpost" -F font -p letter <"$tmp/doc.z" >"$tmp/doc.pdf" || status=1
want doc.pdf
"$dpost" -F font -f ps <"$tmp/doc.z" >"$tmp/doc.ps" || status=1
want doc.ps

# binary files are kept as hex bytes, so they can be read and changed
unhex() {
	for b in $(sed 's/#.*//' "$1"); do
		printf "\\$(printf %o "0x$b")"
	done
}
unhex test.ttf.hex >"$tmp/test.ttf"
"$mkfn" -o -b -t T <"$tmp/test.ttf" >"$tmp/font.ttf" || status=1
want font.ttf
"$mkfn" -b -t T -f test.afm <test.afm >"$tmp/font.afm" || status=1
want font.afm

# a manual page on a terminal, plain and with its bold and underlining
roff=../../../share/roff
"$eqn" -F $roff/font -T term <terminal.eqn |
	"$troff" -F $roff/font -M $roff/tmac -T term |
	"$dpost" -F $roff/font -f txt -d style=none >"$tmp/terminal.txt" || status=1
want terminal.txt
# what eqn says of an equation which is wrong, going on where it can, with a status of 1
for e in 'x right )' 'a above b' 'x }' '{ a' 'pile { a' 'define' '{ x mark = y }' 'x sub' '"open' \
	'define a %a%\na' 'x'; do
	printf '.EQ\n%b\n.EN\n' "$e" | "$eqn" -F $roff/font -T term >/dev/null 2>"$tmp/said"
	printf '%s ' $?
	sed 's/^.*<stdin>:[0-9]*: //' "$tmp/said" | tr '\n' ' '
	echo
done >"$tmp/wrong"
want wrong
# words of its own: a definition for a terminal only, and a file read into an equation
printf 'define k %%K sup 2%%\n' >"$tmp/included"
printf '.EQ\ninclude "%s"\ntdefine t %%typeset%%\nndefine t %%terminal%%\nk + t\n.EN\n' "$tmp/included" |
	"$eqn" -F $roff/font -T term | "$troff" -F $roff/font -T term |
	"$dpost" -F $roff/font -f txt -d style=none | grep . >"$tmp/words" || status=1
want words
"$eqn" -F font -T none </dev/null >/dev/null 2>"$tmp/err"
says 1 'cannot open the device none'
"$troff" -F $roff/font -M $roff/tmac -T term -man page.1 >"$tmp/page.z" || status=1
"$dpost" -F $roff/font -f txt -d style=none <"$tmp/page.z" >"$tmp/page.txt" || status=1
want page.txt
"$dpost" -F $roff/font -f txt <"$tmp/page.z" >"$tmp/page.styled" || status=1
want page.styled
"$troff" -F $roff/font -T term colour.tr >"$tmp/colour.z" || status=1
"$dpost" -F $roff/font -f txt -d style=sgr <"$tmp/colour.z" >"$tmp/colour.sgr" || status=1
want colour.sgr

# the requests which underline, reach outside troff and list what is defined
text() {
	"$troff" -F $roff/font -T term "$@" | "$dpost" -F $roff/font -f txt -d style=none | grep .
}
printf '.ul 2\none two\nthree\nfour\n' | "$troff" -F $roff/font -T term |
	"$dpost" -F $roff/font -f txt -d style=sgr | grep . >"$tmp/under" || status=1
want under
printf 'read \\$1 \\$2\n\nrest\n' >"$tmp/answer"
printf '.rd ask one two\n.br\nafter\n' >"$tmp/rd.tr"
text "$tmp/rd.tr" <"$tmp/answer" >"$tmp/read" 2>&1 || status=1
want read
printf 'x X a\\b\n   x X indented\n' >"$tmp/raw"
printf '.cf %s\ntext\n.di d\n.cf %s\n.di\n.d\n' "$tmp/raw" "$tmp/raw" |
	"$troff" -F $roff/font -T term | grep 'x X [ai]' >"$tmp/copied" || status=1
want copied
# a diversion read before anything else is set, which once took it for a trap
printf '.di d\n\\!held\n.di\n.d\n' | text - >"$tmp/held" 2>&1 || status=1
want held
printf '.cf none\n' | "$troff" -F $roff/font -T term >/dev/null 2>"$tmp/err"
says 1 'open none'
printf '.pi grep "x T" >%s\ntext\n' "$tmp/piped" | "$troff" -F $roff/font -T term >"$tmp/unpiped" || status=1
[ ! -s "$tmp/unpiped" ] || status=1
want piped
printf '.ds a hello\n.de b\nx\n..\n.pm\n' | "$troff" -F $roff/font -T term 2>&1 >/dev/null | grep '^[ab] ' >"$tmp/names"
want names
# names of two characters: a longer one is cut without its rest being read as anything else,
# and what a preprocessor marks is kept whole. -C is how a build with every switch has it
own=$(printf '\002')
printf '.de abc\nin \\\\$1\n..\n.nr xyz 3\n.nr %slong 5\n.ab x\nafter \\n(xy \\%sn[%slong]\n.EQ\ndelim $$\n.EN\n$a sub 1$\n' "$own" "$own" "$own" |
	"$eqn" -F $roff/font -T term | "$troff" -C -F $roff/font -T term | "$dpost" -F $roff/font -f txt -d style=none |
	grep . >"$tmp/short"
want short
# the height and slant of characters, down to the matrix a page is drawn with
printf "\\\\S'20'a\\\\S'0' \\\\H'+10'b\\\\H'0' c\n" | "$troff" -F font -T test >"$tmp/shape.z" || status=1
{
	grep '^x [HS] ' "$tmp/shape.z"
	"$dpost" -F font <"$tmp/shape.z" | grep ' Tm$'
	"$dpost" -F font -f ps <"$tmp/shape.z" | grep makefont
} >"$tmp/shape"
want shape

# some of the pages, more than once and moved, and several files as one document
printf 'one\n.bp\ntwo\n.bp\nthree\n' | "$troff" -F $roff/font -T term >"$tmp/three.z"
{
	"$dpost" -F $roff/font -f txt -d style=none -o 1,3- "$tmp/three.z"
	"$dpost" -F $roff/font -f txt -d style=none -o 2 -c 2 -x .5 <"$tmp/three.z"
	"$dpost" -F $roff/font -f txt -d style=none -o -1 "$tmp/three.z" "$tmp/three.z"
} | grep . >"$tmp/pages" || status=1
want pages
printf "\\\\X'mark one 1 0 0'1\n\\\\X'link #end 100 -100'go\n.bp\n\\\\X'mark two 2 0 0'2\n.bp\n\\\\X'name end 3 0'\\\\X'mark three 3 0 1'3\n" |
	"$troff" -F font -T test >"$tmp/marks.z"
"$dpost" -F font -o 1,3 -m 2 -x 1 -y .5 -c 3 "$tmp/marks.z" >"$tmp/marks.pdf" || status=1
want marks.pdf
# several pages on a sheet: turned for two, upright for four, and the last one not full.
# links, places and bookmarks go where their pages went
"$dpost" -F font -n 2 "$tmp/marks.z" >"$tmp/two.pdf" || status=1
want two.pdf
"$dpost" -F font -f ps -n 2 "$tmp/marks.z" >"$tmp/two.ps" || status=1
want two.ps
"$dpost" -F font -n 4 "$tmp/marks.z" >"$tmp/four.pdf" || status=1
want four.pdf
# a page of another PDF, whose objects are packed, and one written by dpost itself
unhex packed.pdf.hex >"$tmp/packed.pdf"
printf "\\\\X'pdf %s 2000 0'x\n" "$tmp/packed.pdf" | "$troff" -F font -T test >"$tmp/form.z"
"$dpost" -F font <"$tmp/form.z" >"$tmp/form.pdf" || status=1
want form.pdf
printf "\\\\X'pdf %s 0 1000'x\n" "$tmp/form.pdf" | "$troff" -F font -T test >"$tmp/again.z"
"$dpost" -F font <"$tmp/again.z" >"$tmp/again.pdf" || status=1
want again.pdf

# what a document says of itself, its links however many, and the variables of a format
"$troff" -F font -T test special.tr >"$tmp/special.z" || status=1
"$dpost" -F font -d linewidth=100 <"$tmp/special.z" >"$tmp/special.pdf" || status=1
want special.pdf
"$dpost" -F font -f ps -d linewidth=100 <"$tmp/special.z" >"$tmp/special.ps" || status=1
want special.ps

# dpost says what a format cannot do. x NAME REQUEST: a page with that \X request
x() {
	printf "\\\\X'%s'word\n" "$2" | "$troff" -F font -T test >"$tmp/$1"
}
x raw.z 'ps gsave'
"$dpost" -F font <"$tmp/raw.z" >/dev/null 2>"$tmp/err"
says 1 'a PDF cannot run PostScript'
x embed.z 'pdf other.pdf'
"$dpost" -F font -f ps <"$tmp/embed.z" >/dev/null 2>"$tmp/err"
says 1 'PostScript cannot hold the PDF other.pdf'
x odd.z 'frob'
"$dpost" -F font <"$tmp/odd.z" >/dev/null 2>"$tmp/err"
says 0 'X frob is known'
x tty.z 'tty: link https://example.org'
"$dpost" -F font <"$tmp/tty.z" >/dev/null 2>"$tmp/err"
if [ -s "$tmp/err" ]; then
	printf 'FAIL a command for another device is not passed over\n'
	status=1
fi
"$dpost" -F font -d linewidth=wide <"$tmp/odd.z" >/dev/null 2>"$tmp/err"
says 1 'linewidth takes a number'
printf "\\\\X'eps picture.eps'word\n" | "$troff" -F $roff/font -T term >"$tmp/eps.z"
"$dpost" -F $roff/font -f txt <"$tmp/eps.z" >/dev/null 2>"$tmp/err"
says 1 'text cannot show the picture picture.eps'
"$troff" -F $roff/font -M $roff/tmac -T term -rLL=50n -man page.1 >"$tmp/page.z" || status=1
"$dpost" -F $roff/font -f txt -d style=none <"$tmp/page.z" >"$tmp/narrow.txt" || status=1
want narrow.txt
# the settings of the macros, on two pages of one run cut into sheets
"$troff" -F $roff/font -M $roff/tmac -T term -rcR=0 -rD1=1 -rX=1 -rCS=1 -rCT=1 -rPO=2n -rIN=8n -rSN=1n \
	-rTS=3n -man page.1 page.1 >"$tmp/page.z" || status=1
"$dpost" -F $roff/font -f txt -d style=none <"$tmp/page.z" >"$tmp/settings.txt" || status=1
want settings.txt
# tables on a terminal, and for a device which draws lines
"$tbl" tables.tr >"$tmp/tables.roff" || status=1
"$troff" -F $roff/font -T term "$tmp/tables.roff" >"$tmp/tables.z" || status=1
"$dpost" -F $roff/font -f txt -d style=none <"$tmp/tables.z" >"$tmp/tables.txt" || status=1
want tables.txt
"$troff" -F font -T test "$tmp/tables.roff" >"$tmp/tables.drawn" || status=1
want tables.drawn
# pictures, as the requests which draw them and as a terminal shows them
"$pic" pictures.pic >"$tmp/pictures.tr" || status=1
want pictures.tr
"$troff" -F $roff/font -M $roff/tmac -T term <"$tmp/pictures.tr" >"$tmp/pictures.z" || status=1
"$dpost" -F $roff/font -f txt -d style=none <"$tmp/pictures.z" >"$tmp/pictures.txt" || status=1
want pictures.txt
printf '.PS\nbox\n' | "$pic" >/dev/null 2>"$tmp/err"
says 1 'does not end with .PE'
printf '.PS\nwheel\n.PE\n' | "$pic" >/dev/null 2>"$tmp/err"
says 1 'wheel begins no statement'
printf '.PS\nbox at Nowhere\n.PE\n' | "$pic" >/dev/null 2>"$tmp/err"
says 1 'nothing is labelled Nowhere'
# a page in the mdoc macros
"$mdoc" mdoc.1 >"$tmp/mdoc.man" || status=1
want mdoc.man
"$tbl" "$tmp/mdoc.man" | "$troff" -F $roff/font -M $roff/tmac -T term -man >"$tmp/page.z" || status=1
"$dpost" -F $roff/font -f txt -d style=none <"$tmp/page.z" >"$tmp/mdoc.txt" || status=1
want mdoc.txt
# the same page for paper, with the device of share/roff which needs no option
"$troff" -F $roff/font -M $roff/tmac -man <"$tmp/mdoc.man" >"$tmp/paper.z" 2>"$tmp/err" || status=1
"$dpost" -F $roff/font <"$tmp/paper.z" >"$tmp/paper.pdf" 2>>"$tmp/err" || status=1
if [ ! -s "$tmp/err" ] && grep -q 'BaseFont /Times-Roman' "$tmp/paper.pdf" && grep -q '^%%EOF' "$tmp/paper.pdf"; then
	printf 'ok a page for paper\n'
else
	printf 'FAIL a page for paper\n'
	status=1
fi
# the font of the terminal is kept as mkfn writes it
"$mkfn" -c 24 >"$tmp/term.font" || status=1
if cmp -s "$tmp/term.font" $roff/font/devterm/R; then
	printf 'ok font of the terminal\n'
else
	printf 'FAIL share/roff/font/devterm/R is not what mkfn -c 24 writes\n'
	status=1
fi

# what cannot be done is said, and the status says so
printf '.de X\nA\\\\$1\n..\n.X \\\\$1\n' | "$troff" -F font -T test >/dev/null 2>"$tmp/err"
says 1 'inside one another'
# a font description which asks for what cannot be is said with its line, and the
# rest is used as far as it can be
mkdir -p "$tmp/devbad" && printf 'fonts 1 R\nres 720\nhor 1\nvert 1\nunitwidth 10\n' >"$tmp/devbad/DESC"
# font STATUS PATTERN LINES
font() {
	printf "name R\nspacewidth 20\nchar a 50 0 a\nchar b 50 0 b\n$3\n" >"$tmp/devbad/R"
	echo abab | "$troff" -F "$tmp" -T bad >/dev/null 2>"$tmp/err"
	says "$1" "$2"
}
font 1 'devbad/R:5: a rule which matches nothing' 'gsub liga 1 +a'
font 1 'devbad/R:5: a rule of no possible length' 'gsub liga 0'
font 1 'devbad/R:5: the rule ends too soon' 'gsub liga 3 -a -b'
font 1 'devbad/R:5: a number is expected' 'kern a b x'
font 1 'too many features' "$(for i in $(seq 200); do printf 'gsub f%d 2 -a +b\\n' $i; done)"
# a ligature the font lacks the glyph of, many of them, and a rule which only grows
# are no reason to say anything
usable() {
	printf "name R\nspacewidth 20\nchar a 50 0 a\nchar b 50 0 b\n$2\n" >"$tmp/devbad/R"
	if echo abab | "$troff" -F "$tmp" -T bad >/dev/null 2>"$tmp/err" && [ ! -s "$tmp/err" ]; then
		printf 'ok %s\n' "$1"
	else
		printf 'FAIL %s\n' "$1"
		status=1
	fi
}
usable 'a ligature of no glyph' 'char f 40 0 f\nligatures ab 0'
usable 'many ligatures' "ligatures $(for i in $(seq 700); do printf 'ab '; done)0"
usable 'a rule which only grows' 'gsub liga 9 -a +b +b +b +b +b +b +b +b'
printf 'fonts 1 R\nres 720\nhor 1\nvert 1\nunitwidth 0\n' >"$tmp/devbad/DESC"
font 1 'unitwidth, hor and vert are needed' ''
head -c 200 "$tmp/test.ttf" | "$mkfn" -o >/dev/null 2>"$tmp/err"
says 1 'cut short or damaged'
"$mkfn" </dev/null >/dev/null 2>"$tmp/err"
says 1 'not an afm font'
echo '.so nofile' | "$troff" -F font -T test >/dev/null 2>"$tmp/err"
says 1 'nofile'
printf '.TS\nl.\nx\n' | "$tbl" >/dev/null 2>"$tmp/err"
says 1 'does not end with .TE'
printf '.TS\nnobox;\nl.\nx\n.TE\n' | "$tbl" >/dev/null 2>"$tmp/err"
says 1 'no table option is called nobox'
printf '.TS\nq.\nx\n.TE\n' | "$tbl" >/dev/null 2>"$tmp/err"
says 1 'which is no kind of column'
printf '.TS\nl.\nx\n.T&\nl l.\ny\n.TE\n' | "$tbl" >/dev/null 2>"$tmp/err"
says 1 'cannot add columns'
printf '.TS\nl.\nx\ty\n.TE\n' | "$tbl" >/dev/null 2>"$tmp/err"
says 0 'no column is left for y'
printf '.TS\nl -.\nx\ty\n.TE\n' | "$tbl" >/dev/null 2>"$tmp/err"
says 0 'y is in the place of a rule'
printf '.ll 8n\n.TS\nexpand;\nl l.\naaaaa\tbbbbb\n.TE\n' | "$tbl" | "$troff" -F $roff/font -T term >/dev/null 2>"$tmp/err"
says 0 'pressed together'
echo text | "$troff" -F font -T none >/dev/null 2>"$tmp/err"
says 1 'cannot open the device'
i=0
while [ $i -lt 40 ]; do
	echo ".di d$i"
	i=$((i + 1))
done | "$troff" -F font -T test >/dev/null 2>"$tmp/err"
says 1 'nested diversions'
"$dpost" -F font -p folio </dev/null >/dev/null 2>"$tmp/err"
says 1 'no paper is called folio'
"$dpost" -F $roff/font -f txt -n 2 </dev/null >/dev/null 2>"$tmp/err"
says 1 'cannot put several pages on a sheet'
head -c 200 "$tmp/packed.pdf" >"$tmp/cut.pdf"
printf "\\\\X'pdf %s'x\n" "$tmp/cut.pdf" | "$troff" -F font -T test >"$tmp/cut.z"
"$dpost" -F font <"$tmp/cut.z" >/dev/null 2>"$tmp/err"
says 1 'it is no PDF, or is cut short'
# bad NAME COMMANDS: a description which asks for what cannot be done
bad() {
	printf "x T test\nx res 240 24 40\nx init\n$2\n" | "$dpost" -F font >/dev/null 2>"$tmp/err"
	says 1 "$1"
}
bad 'no font is mounted at 7' 'p1\nf7'
bad 'unknown command Y' 'p1\nY'
bad 'the font has no glyph none' 'x font 1 R\np1\nf1\ns10\nCnone'
bad 'a number is missing' 'p1\nH'
# a font mounted over the one in use takes its place
printf 'x T test\nx res 240 24 40\nx init\nx font 1 R\np1\nf1\ns10\nx font 1 B\nH48\nV40\nca\n' |
	"$dpost" -F font -f ps 2>&1 | grep ' f$\| w$' >"$tmp/remount" || status=1
want remount
"$dpost" -F $roff/font -f pdf <"$tmp/page.z" >/dev/null 2>"$tmp/err"
says 1 'have no shapes for a PDF'
exit $status
