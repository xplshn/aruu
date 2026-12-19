# tags.sh: which of the files named noun_TAG.c build on this system. sourced by the genconfig of aruu, and by WLDE's,
# which takes this file with the rest of what it vendors: one resolver for both
#
# a file named noun_TAG.c (or noun_TAG.flags, the compiler flags a system needs), or noun_OS_ARCH.c, belongs to the interface "noun" and builds when its tags are active.
# a directory named for a tag (net_bsd/) holds what only that tag needs, and its files build with it. so does a group
# directory that is only a tag (cmd/linux): genconfig turns its group off where the tag is not active. a family file
# (noun_bsd.c) is what its systems share and builds beside the rest. of the others, in one directory
# one builds, the best ranked with all its tags active: noun_OS_ARCH, noun_OS, noun_PROTOCOL, noun_ARCH, noun_FEATURE
# (in the order the caller gives them), then noun_other, which builds only when no family file of the noun does. a file with no tag
# always builds. a noun the caller lists in TAG_PLURAL builds a file for every feature that is there, and says which
# in TAG_BACKENDS (a line of TAG_PREFIX_NOUN_BACKENDS(X) X(feature) ...), a noun's _other building when none is
#
# the systems are the lines of tag_system_table: linux, fbsd, obsd, nbsd, dbsd (DragonFly), darwin, and mice, the fat libc. the
# families: bsd is every BSD and darwin, wscons is where the console is wscons. the protocols are what several kernels speak: a file
# that speaks one is named for it, not for the first kernel it ran on, and every kernel of its line has it. a system
# joins a protocol by a line of tag_protocol_table, never by a test in code
# the systems, a line each: NAME, the glob that the triple of the compiler matches (the first line that does is the system),
# what uname -s says of it, and the families it is in, with commas (- for none of either). a system is added by its line
tag_system_table="
linux	*linux*	Linux	-
fbsd	*freebsd*	FreeBSD	bsd
obsd	*openbsd*	OpenBSD	bsd,wscons
nbsd	*netbsd*	NetBSD	bsd,wscons
dbsd	*dragonfly*	DragonFly	bsd
darwin	*darwin*	Darwin	bsd
mice	*-mice-*	-	-"
tag_known_os=$(printf '%s\n' "$tag_system_table" | awk 'NF { printf "%s%s", sep, $1; sep = " " }')
tag_known_arch="amd64 arm64 386 arm riscv64 riscv32 mips mips64 mipsn32 ppc ppc64 s390x sh m68k microblaze or1k loongarch64 x32"
tag_known_family=$(printf '%s\n' "$tag_system_table" | awk '$4 != "-" { n = split($4, f, ","); for (i = 1; i <= n; i++) if (!(f[i] in seen)) { seen[f[i]] = 1; printf "%s%s", sep, f[i]; sep = " " } }')
# a protocol, then the systems that speak it, in the order of rank when a noun has a file for two. kqueue is not the
# bsd family: a family file builds beside the system's own, a protocol file is the one the system uses
tag_protocol_table="
evdev linux fbsd
drm linux fbsd obsd nbsd dbsd
kqueue fbsd obsd nbsd dbsd darwin"

# OS and ARCH, from the compiler's target when the caller has not said: uname would describe the build machine, not
# the one cross compiled for. tag_why says how they were settled
tag_target() {
        triple=$($CC -dumpmachine 2>/dev/null || :)
        tag_why="OS and ARCH given"
        [ -n "$OS" ] && [ -n "$ARCH" ] || tag_why="from $CC's target ${triple:-, which it does not say, so uname}"
        if [ -z "$OS" ]; then
                OS=$(printf '%s\n' "$tag_system_table" | while read -r _n _g _; do
                        [ -n "$_n" ] || continue
                        case "$triple" in $_g) echo "$_n"; break ;; esac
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

# the protocols, in the table's order
tag_known_protocols() {
        printf '%s\n' "$tag_protocol_table" | while read -r _p _systems; do
                [ -z "$_p" ] || printf '%s ' "$_p"
        done
}

# the protocols the system $1 speaks
tag_protocols() {
        printf '%s\n' "$tag_protocol_table" | while read -r _p _systems; do
                case " $_systems " in *" $1 "*) printf '%s ' "$_p" ;; esac
        done
}

# is NAME one of the tags, and is it one of this system
tag_is() {
        case " $tag_known_os $tag_known_arch $tag_known_family $(tag_known_protocols)" in *" $1 "*) return 0 ;; esac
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

# skip_STEM=1 on stdout for each tagged file under TAG_ROOTS that loses. TAG_FEATURES are the features there, best
# first, TAG_ALL_FEATURES every feature there could be (a name not in it is not a tag), both lower case
tag_resolve() {
        find $TAG_ROOTS \( -name '*_*.c' -o -name '*_*.flags' \) | sort | awk \
                -v os="$OS" -v arch="$ARCH" -v families="$(tag_families "$OS")" -v protocols="$(tag_protocols "$OS")" -v features="$TAG_FEATURES" \
                -v known="$tag_known_os $tag_known_arch $tag_known_family $(tag_known_protocols)$TAG_ALL_FEATURES other" \
                -v family_names="$tag_known_family" -v plural="$TAG_PLURAL" -v prefix="$TAG_PREFIX" -v out="$TAG_BACKENDS" '
        BEGIN {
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
        }
        {
                path = $0
                stem = path; sub(/.*\//, "", stem); sub(/\.(c|flags)$/, "", stem)
                dir = path; sub(/\/[^\/]*$/, "", dir)
                # a directory named for a tag (net_bsd/) holds what only that tag needs: its files build with it
                dn = dir; sub(/.*\//, "", dn)
                nd = split(dn, dp, "_")
                if (nd > 1 && (dp[nd] in is_tag) && !(dp[nd] in rank)) {
                        total++; file_stem[total] = stem; scoped_out[total] = 1
                        next
                }
                m = split(stem, part, "_")
                ntags = 0
                while (m - ntags > 1 && ntags < 2 && (part[m - ntags] in is_tag)) ntags++
                if (ntags == 0) next
                noun = dir "/" part[1]
                for (i = 2; i <= m - ntags; i++) noun = noun "_" part[i]
                score = 0
                for (i = m - ntags + 1; i <= m; i++) {
                        if (!(part[i] in rank)) { score = -1; break }
                        if (score == 0 || rank[part[i]] < score) score = rank[part[i]]
                }
                if (ntags == 2 && score > 0) score = 1
                total++
                file_stem[total] = stem; file_noun[total] = noun; file_score[total] = score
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
        END {
                for (i = 1; i <= total; i++) {
                        if (built[i]) continue
                        if (scoped_out[i]) { ident = file_stem[i]; gsub(/[-.]/, "_", ident); printf "skip_%s=1\n", ident; continue }
                        # with no backend of a plural noun, its _other builds
                        if (winner[file_noun[i]] == i && !(file_noun[i] in any) \
                            && !(file_score[i] == 100 && (file_noun[i] in shared))) continue
                        ident = file_stem[i]; gsub(/[-.]/, "_", ident)
                        printf "skip_%s=1\n", ident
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
