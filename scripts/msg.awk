# msg.awk: what a build makes of .msg files, run by msg.sh. a file names messages and gives each its text in every
# locale:
#
#   files_copied(n)
#       en-us.one      {n} copied
#       en-us          {n} copied
#       es-ar-sgo.one  se ha copiado {n}
#       es-ar-sgo      se han copiado {n}
#
# a key starts with the name of its file and names the values it takes, in the order the program gives them, and each
# {name} of a text is one of them. n is the count: a key with it has a .one text besides, for a count of 1, and a text
# may leave {n} out. a line starting with # is a comment
#
#   -v locales="..."   the locales besides en-us, which every message has
#   -v mode=header     the macros of one file
#   -v mode=source     its names and english
#   -v mode=catalog -v want=LOCALE   "name<tab>text" lines of every file, for that locale
#   -v mode=say -v want=LOCALE FILE NAME VALUE...   the text of one message of one file with its values in place,
#                             english where the file has none for the locale. for a script, which builds nothing
#
# anything wrong is said with its file and line, and the status is 1

BEGIN {
    nloc = split(locales, other, " ")
    loc[0] = "en-us"
    for (i = 1; i <= nloc; i++) loc[i] = other[i]
    if (mode == "say") {
        # what follows the file is the message and its values, not files
        for (i = 2; i < ARGC; i++) {
            asked[++nasked] = ARGV[i]
            delete ARGV[i]
        }
        if (want != "en-us") loc[++nloc] = want
    }
    for (i = 0; i <= nloc; i++) known[loc[i]] = 1
    nkeys = 0
}

function die(why) {
    printf "%s:%d: %s\n", FILENAME, line_of, why | "cat >&2"
    bad = 1
    exit 1
}

# how many times what is in s
function count(s, what,    n, at) {
    n = 0
    while ((at = index(s, what)) > 0) {
        n++
        s = substr(s, at + length(what))
    }
    return n
}

# a text as a c string
function cstring(s,    i, c, out) {
    out = ""
    for (i = 1; i <= length(s); i++) {
        c = substr(s, i, 1)
        if (c == "\\" || c == "\"" || c == "?") out = out "\\"
        out = out c
    }
    return "\"" out "\""
}

# the {name}s of a text as {number}s, the count left as {n}
function numbered(s, form,    out, name) {
    out = ""
    while (match(s, /[{][a-z_]+[}]/)) {
        name = substr(s, RSTART + 1, RLENGTH - 2)
        if (name != "n") {
            if (!(name in value)) die(key ": " form " has {" name "}, which the key does not name")
            used[name] = 1
            out = out substr(s, 1, RSTART - 1) "{" value[name] "}"
        } else {
            if (!counted) die(key ": " form " has {n}, and the key takes no count")
            out = out substr(s, 1, RSTART - 1) "{n}"
        }
        s = substr(s, RSTART + RLENGTH)
    }
    if (s ~ /[{}]/) die(key ": " form " has a brace that names nothing")
    return out s
}

# one message as it goes out, by its name
function entry(name, v,    i, s, form, what) {
    if (name in seen) die(name " twice")
    seen[name] = 1
    for (i = 0; i <= nloc; i++) {
        form = loc[i] v
        if (!((loc[i], v) in text)) {
            if (mode == "say" && i) continue
            die(key ": no " form)
        }
        s = text[loc[i], v]
        if (substr(loc[i], 1, 2) == "es") {
            if (count(s, "?") != count(s, "\302\277")) die(key ": " form " has a question mark without its pair")
            if (count(s, "!") != count(s, "\302\241")) die(key ": " form " has an exclamation mark without its pair")
        }
        if (index(s, "\342\200\224")) die(key ": " form " has an em dash")
        split("", used)
        s = numbered(s, form)
        for (what in value) if (!(what in used)) die(key ": " form " leaves out {" what "}")
        out[name, loc[i]] = s
    }
    names[++nkeys] = name
    takes[name] = nvalues + (counted ? 128 : 0)
}

# the key read, with its lines
function flush(    i, v) {
    if (key == "") return
    if (counted != (("en-us", ".one") in text)) die(key ": a key takes a count {n} and has a .one text together")
    for (i = 0; i <= nloc; i++) {
        if ((loc[i], ".one") in text && !counted) die(key ": " loc[i] ".one, and the key takes no count")
    }
    entry(key, "")
    if (counted) entry(key ".one", ".one")
    macro(key)
    key = ""
}

function macro(k,    m, params, args, i) {
    m = "M_" toupper(k)
    params = ""
    args = ""
    for (i = 1; i <= nvalues; i++) {
        params = params (i > 1 ? ", " : "") valuename[i]
        args = args (i > 1 ? ", " : "") "(" valuename[i] ")"
    }
    macros[++nmacros] = k
    mname[k] = m
    mparams[k] = params
    margs[k] = args == "" ? "NULL" : "(const char *const[]){ " args " }"
    mcounted[k] = counted
    mvalues[k] = nvalues
}

FNR == 1 {
    flush()
    if (mode != "catalog" && nfiles++) {
        line_of = FNR
        die("one file for a header or a source")
    }
    stem = FILENAME
    sub(/.*\//, "", stem)
    if (stem !~ /^[a-z0-9_]+\.msg$/) {
        line_of = FNR
        die("a file is lowercase letters, digits and _, then .msg")
    }
    sub(/\.msg$/, "", stem)
}

{ line_of = FNR }

/^[ \t]*(#|$)/ { next }

/^[^ \t]/ {
    flush()
    key = $0
    sub(/[ \t]+$/, "", key)
    split("", value)
    split("", valuename)
    split("", text)
    nvalues = 0
    counted = 0
    if (match(key, /[(].*[)]$/)) {
        list = substr(key, RSTART + 1, RLENGTH - 2)
        key = substr(key, 1, RSTART - 1)
        n = split(list, given, /[ \t]*,[ \t]*/)
        for (i = 1; i <= n; i++) {
            if (given[i] == "n") {
                if (i != 1) die(key ": n, the count, comes first")
                counted = 1
                continue
            }
            if (given[i] !~ /^[a-z_]+$/) die(key ": a value is named with lowercase letters and _")
            if (given[i] in value) die(key ": {" given[i] "} twice")
            if (nvalues == 10) die(key ": more than 10 values")
            value[given[i]] = nvalues
            valuename[++nvalues] = given[i]
        }
    }
    if (key !~ /^[a-z0-9_]+$/) die("a key is lowercase letters, digits and _")
    if (index(key, stem "_") != 1) die(key ": a key starts with " stem "_")
    next
}

{
    if (key == "") die("a text with no key")
    tag = $1
    s = $0
    sub(/^[ \t]+[^ \t]+/, "", s)
    sub(/^[ \t]+/, "", s)
    sub(/[ \t]+$/, "", s)
    v = ""
    base = tag
    if (match(tag, /\.one$/)) {
        v = ".one"
        base = substr(tag, 1, RSTART - 1)
    }
    if (mode != "say" && !(base in known)) die("no locale " tag)
    if (s == "") die(key ": " tag " has no text")
    if (index(s, "\t")) die(key ": " tag " has a tab")
    if ((base, v) in text) die(key ": " tag " twice")
    text[base, v] = s
}

# the text of message k with the values given, the count first
function say(k,    n, i, used_, s, out_, tag) {
    if (!(k in takes)) return refuse(k ": no such message")
    n = takes[k] % 128 + (takes[k] >= 128)
    if (nasked - 1 != n) return refuse(k " takes " n " values")
    used_ = 2
    if (takes[k] >= 128) {
        count_ = asked[used_++]
        if (count_ == 1) k = k ".one"
    }
    s = (k, want) in out ? out[k, want] : out[k, "en-us"]
    out_ = ""
    while (match(s, /[{]([0-9]|n)[}]/)) {
        tag = substr(s, RSTART + 1, 1)
        out_ = out_ substr(s, 1, RSTART - 1) (tag == "n" ? count_ : asked[used_ + tag])
        s = substr(s, RSTART + RLENGTH)
    }
    print out_ s
    return 0
}

function refuse(why) {
    print why | "cat >&2"
    return 1
}

function sorted(    i, j, t) {
    for (i = 2; i <= nkeys; i++) {
        t = names[i]
        for (j = i - 1; j >= 1 && names[j] > t; j--) names[j + 1] = names[j]
        names[j + 1] = t
    }
}

function lookup(name,    i) {
    for (i = 1; i <= nkeys; i++) if (names[i] == name) return i - 1
    die(name ": not found")
}

END {
    if (bad) exit 1
    flush()
    if (mode == "say") exit say(asked[1])
    if (mode == "catalog") {
        if (!(want in known) || want == "en-us") die("no catalog for " want)
        for (i = 1; i <= nkeys; i++) printf "%s\t%s\n", names[i], out[names[i], want]
        exit 0
    }
    sorted()
    domain = "msg_" stem
    guard = "MSG_" toupper(stem) "_H"
    if (mode == "header") {
        printf "/* made by msg.awk from %s.msg */\n#ifndef %s\n#define %s\n\n#include \"msg.h\"\n\n", stem, guard, guard
        printf "extern struct msg_domain %s;\n\n", domain
        for (m = 1; m <= nmacros; m++) {
            k = macros[m]
            if (mcounted[k])
                printf "#define %s(n%s%s) (n), msg_text(&%s, %d), msg_text(&%s, %d), %s\n", mname[k], mvalues[k] ? ", " : "",
                       mparams[k], domain, lookup(k ".one"), domain, lookup(k), margs[k]
            else if (mvalues[k])
                printf "#define %s(%s) msg_text(&%s, %d), %s\n", mname[k], mparams[k], domain, lookup(k), margs[k]
            else
                printf "#define %s &%s, %d\n", mname[k], domain, lookup(k)
        }
        printf "\n#endif\n"
    } else if (mode == "source") {
        if (!nkeys) die("no messages")
        printf "/* made by msg.awk from %s.msg */\n#include \"msg.h\"\n\n", stem
        printf "static const char *const keys[] = {\n"
        for (i = 1; i <= nkeys; i++) printf "    %s,\n", cstring(names[i])
        printf "};\nstatic const char *const en[] = {\n"
        for (i = 1; i <= nkeys; i++) printf "    %s,\n", cstring(out[names[i], "en-us"])
        printf "};\nstatic const unsigned char values[] = {\n"
        for (i = 1; i <= nkeys; i++) printf "    %d,\n", takes[names[i]]
        printf "};\nstatic const char *text[%d];\n\n", nkeys
        printf "struct msg_domain %s = { keys, en, values, text, %d, 0, \"%s\" };\n", domain, nkeys, stem
    } else die("no mode " mode)
}
