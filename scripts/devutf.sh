#!/bin/sh
# devutf.sh AFMDIR MKFN DIR: describes in DIR/devutf the fonts every PDF reader has, from the
# metrics Adobe publishes for them (the AFM files of the Core 14 fonts)
set -eu
[ $# = 3 ] || { echo "usage: devutf.sh AFMDIR MKFN DIR" >&2; exit 2; }
afm=$1 mkfn=$2 out=$3/devutf
mkdir -p "$out"

# notice AFM: the terms of the metrics, which every file made from them carries
notice() {
	sed -n 's/\r$//; s/^Comment Copyright/# Copyright/p' "$1"
	cat <<'END'
# Modified: made a font description for troff by mkfn, from the AFM file of the font.
#
# This file and the 14 PostScript(R) AFM files it accompanies may be used, copied, and
# distributed for any purpose and without charge, with or without modification, provided
# that all copyright notices are retained; that the AFM files are not distributed without
# this file; that all modifications to this file or any of the AFM files are prominently
# noted in the modified file(s); and that this paragraph is not modified. Adobe Systems
# has no responsibility or obligation to support the use of the AFM files.
END
}

# font NAME AFM [mkfn options]
font() {
	name=$1 src=$afm/$2.afm
	shift 2
	{
		notice "$src"
		"$mkfn" -a -b -r 720 -t "$name" "$@" <"$src"
	} >"$out/$name"
}

font R Times-Roman
font I Times-Italic
font B Times-Bold
font BI Times-BoldItalic
font H Helvetica
font HI Helvetica-Oblique
font HB Helvetica-Bold
font HBI Helvetica-BoldOblique
for name in CW CR C; do
	font $name Courier
done
font CI Courier-Oblique
font CB Courier-Bold
font CBI Courier-BoldOblique
font S Symbol -s
font ZD ZapfDingbats -s
{
	notice "$afm/Times-Roman.afm"
	printf '%s\n' 'fonts 10 R I B BI CW CR CI CB S ZD' 'sizes 10 0' 'res 720' 'hor 1' 'vert 1' 'unitwidth 10'
} >"$out/DESC"
