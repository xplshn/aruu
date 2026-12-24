# tags.sh: which of the files named noun_TAG.c build on this system. sourced by the genconfig of ARUU, of pmusl, and of
# WLDE, which takes this file with the rest of what it vendors: one resolver for all, the same bytes in each tree
#
# a file named noun_TAG.c (or noun_TAG.flags, the compiler flags a system needs), or noun_OS_ARCH.c, belongs to the
# interface "noun" and builds when its tags are active.
# a directory named for a tag (net_bsd/) holds what only that tag needs, and its files build with it. so does a group
# directory that is only a tag (cmd/linux): genconfig turns its group off where the tag is not active. a family file
# (noun_bsd.c) is what its systems share and builds beside the rest. of the others, in one directory
# one builds, the best ranked with all its tags active: noun_OS_ARCH, noun_OS, noun_PROTOCOL, noun_ARCH, noun_FEATURE
# (in the order the caller gives them), then noun_other, which builds only when no family file of the noun does. a file
# with no tag always builds. a noun the caller lists in TAG_PLURAL builds a file for every feature that is there, and says
# which in TAG_BACKENDS (a line of TAG_PREFIX_NOUN_BACKENDS(X) X(feature) ...), a noun's _other building when none is
#
# on mice, the fat libc, a noun with no mice file and a file for every kernel of a fat program (tag_fat) builds them all:
# each is the backend of its kernel, which the compiler of the fat libc joins into one program (pmusl, scripts/mice/join.sh)
# the systems are the lines of tag_system_table, a line each: NAME, the glob that the triple of the compiler matches (the
# first line that does is the system), what uname -s says of it, and the families it is in, with commas (- for none of
# either). a system is added by its line. the families: bsd is every BSD and darwin, wscons is where the console is
# wscons. the protocols are what several kernels speak: a file that speaks one is named for it, not for the first kernel
# it ran on, and every kernel of its line has it. a system joins a protocol by a line of tag_protocol_table, never by a
# test in code
# a tree with a list of kernels of its own (scripts/kernels.sh next to this file, as pmusl) says its systems with it
# instead, so that they are named in one place there; the table below is of the trees that have none
case $0 in */*) tag_dir=${0%/*} ;; *) tag_dir=. ;; esac
if [ -f "$tag_dir/kernels.sh" ]; then
        tag_system_table=$(sh "$tag_dir/kernels.sh" systems) && [ -n "$tag_system_table" ] ||
                { echo "tags.sh: $tag_dir/kernels.sh says no systems" >&2; exit 1; }
        tag_fat=$(sh "$tag_dir/kernels.sh" fat | while read -r _n _; do printf '%s ' "$_n"; done)
else
        tag_fat="linux fbsd"
        tag_system_table="
linux	*linux*	Linux	-
fbsd	*freebsd*	FreeBSD	bsd
obsd	*openbsd*	OpenBSD	bsd,wscons
nbsd	*netbsd*	NetBSD	bsd,wscons
dbsd	*dragonfly*	DragonFly	bsd
darwin	*darwin*	Darwin	bsd
mice	*-mice-*	-	-"
fi
tag_known_os=$(printf '%s\n' "$tag_system_table" | awk 'NF { printf "%s%s", sep, $1; sep = " " }')
tag_known_arch="amd64 arm64 386 arm riscv64 riscv32 mips mips64 mipsn32 ppc ppc64 s390x sh m68k microblaze or1k loongarch64 x32"
tag_known_family=$(printf '%s\n' "$tag_system_table" | awk '$4 != "-" { n = split($4, f, ","); for (i = 1; i <= n; i++) if (!(f[i] in seen)) { seen[f[i]] = 1; printf "%s%s", sep, f[i]; sep = " " } }')
# a protocol, then the systems that speak it, in the order of rank when a noun has a file for two. kqueue is not the
# bsd family: a family file builds beside the system's own, a protocol file is the one the system uses
tag_protocol_table="
evdev linux fbsd
drm linux fbsd obsd nbsd dbsd mice
kqueue fbsd obsd nbsd dbsd darwin"
tag_known_protocol=$(printf '%s\n' "$tag_protocol_table" | awk 'NF { printf "%s%s", sep, $1; sep = " " }')
# every word that is a tag, for the files that name them and the callers that tell a tag from a name
tag_known="$tag_known_os $tag_known_arch $tag_known_family $tag_known_protocol"

# OS and ARCH, from the compiler's target when the caller has not said: uname would describe the build machine, not
# the one cross compiled for. tag_why says how they were settled
tag_target() {
        if ! triple=$($CC -dumpmachine 2>/dev/null); then
                echo "tags.sh: $CC -dumpmachine failed, the target comes from uname" >&2
                triple=
        fi
        tag_why="OS and ARCH given"
        [ -n "$OS" ] && [ -n "$ARCH" ] || tag_why="from $CC's target ${triple:-, which it does not say, so uname}"
        if [ -z "$OS" ]; then
                OS=$(printf '%s\n' "$tag_system_table" | while read -r _n _g _; do
                        [ -n "$_n" ] || continue
                        case "$triple" in ($_g) echo "$_n"; break ;; esac
                done)
                if [ -z "$OS" ]; then
                        OS=$(printf '%s\n' "$tag_system_table" | while read -r _n _g _u _; do
                                [ "$_u" != "$(uname -s)" ] || { echo "$_n"; break; }
                        done)
                        [ -n "$OS" ] || OS=unknown
                fi
        fi
        if [ -z "$ARCH" ]; then
                case "${triple:-$(uname -m)}" in
                x86_64*|amd64*) ARCH=amd64 ;;
                aarch64*|arm64*) ARCH=arm64 ;;
                i?86*) ARCH=386 ;;
                riscv64*) ARCH=riscv64 ;;
                arm*) ARCH=arm ;;
                *) ARCH=unknown ;;
                esac
        fi
}

# the machines a libc names as the compiler does and tags.sh names otherwise, one a line: the libc's name, then the tag. a
# machine not in it is called the same by both
tag_machine_pairs="x86_64 amd64
aarch64 arm64
i386 386
powerpc ppc
powerpc64 ppc64"

# the tag of a machine the libc names as the compiler does (x86_64)
tag_machine() {
        printf '%s\n' "$tag_machine_pairs" | awk -v m="$1" '$1 == m { print $2; f = 1 } END { if (!f) print m }'
}

# the name the libc gives the machine of a tag: the other way of tag_machine
tag_machine_name() {
        printf '%s\n' "$tag_machine_pairs" | awk -v t="$1" '$2 == t { print $1; f = 1 } END { if (!f) print t }'
}

# the protocols the system $1 speaks
tag_protocols() {
        printf '%s\n' "$tag_protocol_table" | while read -r _p _systems; do
                case " $_systems " in *" $1 "*) printf '%s ' "$_p" ;; esac
        done
}

# is NAME one of the tags, and is it one of this system
tag_is() {
        case " $tag_known " in *" $1 "*) return 0 ;; esac
        return 1
}

tag_active() {
        case " $OS $ARCH $(tag_families "$OS") $(tag_protocols "$OS")" in *" $1 "*) return 0 ;; esac
        return 1
}

# the families the system $1 is in
tag_families() {
        printf '%s\n' "$tag_system_table" | awk -v os="$1" '$1 == os && $4 != "-" { n = split($4, f, ","); for (i = 1; i <= n; i++) printf "%s ", f[i] }'
}

# skip_STEM=1 on stdout for each tagged file under TAG_ROOTS that loses, or with TAG_PATHS its path, which tells apart
# files of one name. TAG_KINDS are the kinds of file that have tags (c and flags when it is not said, as a header or
# an assembly file of a tree that does not name them so is not one). TAG_FEATURES are the features there, best
# first, TAG_ALL_FEATURES every feature there could be (a name not in it is not a tag), both lower case
tag_resolve() {
        _kinds=${TAG_KINDS:-c flags}
        _or=
        set --
        for _k in $_kinds; do
                set -- "$@" $_or -name "*_*.$_k"
                _or=-o
        done
        find $TAG_ROOTS \( "$@" \) | sort | awk -v kinds="$_kinds" -v paths="${TAG_PATHS:-}" \
                -v os="$OS" -v arch="$ARCH" -v families="$(tag_families "$OS")" -v protocols="$(tag_protocols "$OS")" -v features="$TAG_FEATURES" \
                -v known="$tag_known $TAG_ALL_FEATURES other" \
                -v family_names="$tag_known_family" -v fat="$tag_fat" -v plural="$TAG_PLURAL" -v prefix="$TAG_PREFIX" -v out="$TAG_BACKENDS" '
        BEGIN {
                ending = kinds; gsub(/\./, "[.]", ending); gsub(/ +/, "|", ending); ending = "[.](" ending ")$"
                n = split(known, k, " ")
                for (i = 1; i <= n; i++) is_tag[k[i]] = 1
                n = split(family_names, f, " ")
                for (i = 1; i <= n; i++) is_family[f[i]] = 1
                # lower rank wins: os+arch, os, protocol, arch, feature, other. a family is not a rank: it builds beside them
                rank[os] = 2; rank[arch] = 3
                n = split(families, f, " ")
                for (i = 1; i <= n; i++) rank[f[i]] = 2.5
                n = split(protocols, f, " ")
                for (i = 1; i <= n; i++) rank[f[i]] = 2.6 + i / 100
                n = split(features, f, " ")
                for (i = 1; i <= n; i++) rank[f[i]] = 3 + i
                rank["other"] = 100
                n = split(plural, p, " ")
                for (i = 1; i <= n; i++) is_plural[p[i]] = 1
                nfat = split(fat, fats, " ")
                for (i = 1; i <= nfat; i++) is_fat[fats[i]] = 1
        }
        {
                path = $0
                stem = path; sub(/.*\//, "", stem); sub(ending, "", stem)
                dir = path; sub(/\/[^\/]*$/, "", dir)
                # a directory named for a tag (net_bsd/) holds what only that tag needs: its files build with it
                dn = dir; sub(/.*\//, "", dn)
                nd = split(dn, dp, "_")
                if (nd > 1 && (dp[nd] in is_tag) && !(dp[nd] in rank)) {
                        total++; file_stem[total] = stem; file_path[total] = path; scoped_out[total] = 1
                        next
                }
                m = split(stem, part, "_")
                ntags = 0
                while (m - ntags > 1 && ntags < 2 && (part[m - ntags] in is_tag)) ntags++
                if (ntags == 0) next
                noun = dir "/" part[1]
                for (i = 2; i <= m - ntags; i++) noun = noun "_" part[i]
                if (os == "mice" && (part[m - ntags + 1] in is_fat) && (ntags == 1 || part[m] == arch)) {
                        total++
                        file_stem[total] = stem; file_path[total] = path; file_noun[total] = noun; backend_file[total] = 1
                        covered[noun, part[m - ntags + 1]] = 1
                        next
                }
                score = 0
                for (i = m - ntags + 1; i <= m; i++) {
                        if (!(part[i] in rank)) { score = -1; break }
                        if (score == 0 || rank[part[i]] < score) score = rank[part[i]]
                }
                if (ntags == 2 && score > 0) score = 1
                total++
                file_stem[total] = stem; file_path[total] = path; file_noun[total] = noun; file_score[total] = score
                plain = noun; sub(/.*\//, "", plain)
                # what the systems of a family share builds on each, beside what is each system own
                if (ntags == 1 && (part[m] in is_family) && score > 0) {
                        built[total] = 1; shared[noun] = 1
                        next
                }
                # a plural noun builds every backend whose library was found
                if ((plain in is_plural) && score > 3 && score < 100) {
                        built[total] = 1; any[noun] = 1
                        backend[noun, score] = part[m]
                        next
                }
                if (score > 0 && (!(noun in best) || score < best[noun])) {
                        best[noun] = score; winner[noun] = total
                }
        }
        function lost(i,    ident) {
                if (paths) { print file_path[i]; return }
                ident = file_stem[i]; gsub(/[-.]/, "_", ident)
                printf "skip_%s=1\n", ident
        }
        # whether the backends of a noun are what a fat program builds of it: nothing but its _other would be built
        function joined(noun,    k) {
                if ((noun in best) && best[noun] < 100) return 0
                for (k = 1; k <= nfat; k++) if (!((noun, fats[k]) in covered)) return 0
                return nfat > 0
        }
        END {
                for (i = 1; i <= total; i++) {
                        if (backend_file[i]) { if (!joined(file_noun[i])) lost(i); continue }
                        if (built[i]) continue
                        if (scoped_out[i]) { lost(i); continue }
                        # with no backend of a plural noun, its _other builds
                        if (winner[file_noun[i]] == i && !(file_noun[i] in any) && !(file_score[i] == 100 && joined(file_noun[i])) \
                            && !(file_score[i] == 100 && (file_noun[i] in shared))) continue
                        lost(i)
                }
                if (out == "") exit
                printf "" > out
                for (noun in any) {
                        plain = noun; sub(/.*\//, "", plain)
                        line = "#define " prefix "_" toupper(plain) "_BACKENDS(X)"
                        for (r = 4; r < 100; r++)
                                if ((noun, r) in backend) line = line " X(" backend[noun, r] ")"
                        print line > out
                }
        }'
}
