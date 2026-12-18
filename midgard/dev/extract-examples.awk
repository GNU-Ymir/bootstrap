# Extracts the fenced code blocks of midgard's doc comments (`/** ... */`) into standalone
# compilable .yr files, one per block, and prints a manifest line for each on stdout:
#
#     <generated file>\t<source file>\t<line of the opening fence>\t<checked|skipped>
#
# A bare ``` fence (or ```ymir / ```yr) is checked; a fence with any other info string is an
# opt-out marker for blocks that are not meant to compile (pseudo code, error fragments,
# shell transcripts, ...) and is only counted. A ```ymir COND fence is checked when the version
# condition COND, as an #if writes it, holds for the target (always without VERSIONS).
#
# Blocks are wrapped so that a bare sequence of statements is a valid program: top level
# declarations found in the block are hoisted out, the rest goes into a `__test` body (which,
# unlike `fn main`, needs no `throws` annotation). The documented module itself is injected, and
# `use std::io;` too when the block calls print/println and does not import it already, since doc
# examples elide the imports the reader is expected to have. Neither is injected twice: gyc
# reports an unused `use` as a fatal diagnostic.
#
# Required variables: OUTDIR (where the .yr files are written), IMPORT (the module path a reader
# would `use` to reach the documented symbols, injected into every block), INJECTED (the comment
# marking that injected line, so the caller can drop it again), PREFIX (a filename stem
# identifying the source file). Optional: VERSIONS, the versions set for the target the examples are
# compiled for, space separated: a block in a part of the file an `#if` leaves out is then skipped.

BEGIN {
    nversions = split(VERSIONS, given, " ")
    for (k = 1; k <= nversions; k++) ACTIVE[given[k]] = 1
}

function tokenize(s,   i, c, name) {
    ntok = 0; tpos = 0
    delete toks
    i = 1
    while (i <= length(s)) {
        c = substr(s, i, 1)
        if (c ~ /[ \t\r]/) { i++; continue }
        if (c == "/" && substr(s, i + 1, 1) == "/") break
        if (c ~ /[A-Za-z_]/) {
            name = ""
            while (i <= length(s) && substr(s, i, 1) ~ /[A-Za-z0-9_]/) { name = name substr(s, i, 1); i++ }
            toks[ntok++] = name
            continue
        }
        toks[ntok++] = c; i++
    }
}

function peek() { return tpos < ntok ? toks[tpos] : "" }

function parse_or(   v, r) {
    v = parse_and()
    while (peek() == "|") { tpos++; r = parse_and(); v = v || r }
    return v
}

function parse_and(   v, r) {
    v = parse_not()
    while (peek() == "&") { tpos++; r = parse_not(); v = v && r }
    return v
}

function parse_not() {
    if (peek() == "!") { tpos++; return !parse_not() }
    return parse_atom()
}

function parse_atom(   v, t) {
    t = peek(); tpos++
    if (t == "(") { v = parse_or(); tpos++; return v }
    return (t in ACTIVE)
}

function holds(cond) {
    tokenize(cond)
    return parse_or()
}

# Follow the version directives of the line, `live` telling whether the code they enclose is compiled for the target
function directive(line,   cond, v) {
    if (line ~ /^[ \t]*#if[ \t(!]/) {
        cond = line; sub(/^[ \t]*#if/, "", cond)
        vdepth++
        outer[vdepth] = live
        v = holds(cond)
        taken[vdepth] = v
        live = outer[vdepth] && v
    } else if (line ~ /^[ \t]*#else[ \t]+if[ \t(!]/) {
        cond = line; sub(/^[ \t]*#else[ \t]+if/, "", cond)
        v = !taken[vdepth] && holds(cond)
        if (v) taken[vdepth] = 1
        live = outer[vdepth] && v
    } else if (line ~ /^[ \t]*#else([ \t\r]|$)/) {
        live = outer[vdepth] && !taken[vdepth]
        taken[vdepth] = 1
    } else if (line ~ /^[ \t]*#end([ \t\r]|$)/) {
        live = outer[vdepth]
        vdepth--
    }

    if (nversions == 0) live = 1
}

# Follow the comment openings and closings of s from its position i, nested as the lexer nests them,
# a backslash escaping the character after it; returns the depth reached from depth d
function comment_depth(s, i, d,   c) {
    while (i <= length(s) && d > 0) {
        c = substr(s, i, 2)
        if (substr(c, 1, 1) == "\\") i += 2
        else if (c == "/*") { d++; i += 2 }
        else if (c == "*/") { d--; i += 2 }
        else i++
    }
    return d
}

function reset_block() {
    nlines = 0
    delete lines
}

function flush_line(l) {
    lines[nlines++] = l
}

function is_decl_start(l) {
    return l ~ /^(pub |prv |use |mod |in |impl |fn |async |class |record |enum |trait |def |static |extern|import |aka |macro |union |lazy |template |__test|@|#\[)/
}

function uses_io(l) {
    return l ~ /(^|[^A-Za-z0-9_.])e?print(ln)?[ \t]*\(/
}

function imports(l, m) {
    return l ~ ("^[ \t]*use[ \t]+" m "[ \t]*;")
}

function imports_io(l) {
    return l ~ /^[ \t]*use[ \t].*(^|[^A-Za-z0-9_])io([^A-Za-z0-9_]|$)/
}

# The braces l opens less the ones it closes, those of its string and char literals and of its line comment left out;
# nopen is set to the number of braces it opens
function count_braces(l,   i, c, n, q) {
    n = 0; q = ""; nopen = 0
    for (i = 1; i <= length(l); i++) {
        c = substr(l, i, 1)
        if (q != "") {
            if (c == "\\") i++
            else if (c == q) q = ""
        }
        else if (c == "\"" || c == "'") q = c
        else if (c == "/" && substr(l, i + 1, 1) == "/") break
        else if (c == "{") { n++; nopen++ }
        else if (c == "}") n--
    }
    return n
}

function emit_block(src, startline,   i, out, l, depth, indecl, opened, ndecl, nbody, dl, bl, needsio, hasio, hasimport) {
    out = sprintf("%s/%s_%d.yr", OUTDIR, PREFIX, startline)

    ndecl = 0; nbody = 0; indecl = 0; depth = 0; opened = 0
    for (i = 0; i < nlines; i++) {
        l = lines[i]
        if (!indecl && is_decl_start(l)) {
            indecl = 1; depth = 0; opened = 0
        }
        if (indecl) {
            dl[ndecl++] = l
            depth += count_braces(l)
            if (nopen > 0) opened = 1
            if ((opened && depth <= 0) || (!opened && l ~ /;[ \t]*(\/\/.*)?$/)) indecl = 0
        } else {
            bl[nbody++] = l
        }
    }

    needsio = 0; hasio = (IMPORT == "std::io"); hasimport = 0
    for (i = 0; i < nlines; i++) {
        if (uses_io(lines[i])) needsio = 1
        if (imports_io(lines[i])) hasio = 1
        if (IMPORT != "" && imports(lines[i], IMPORT)) hasimport = 1
    }

    printf("// extracted from %s:%d by dev/check-examples.sh - do not edit\n", src, startline) > out
    if (needsio && !hasio) print "use std::io;" > out
    if (IMPORT != "" && !hasimport) printf("use %s; %s\n", IMPORT, INJECTED) > out
    for (i = 0; i < ndecl; i++) print dl[i] > out
    print "" > out
    print "__test {" > out
    for (i = 0; i < nbody; i++) print "    " bl[i] > out
    print "}" > out
    close(out)

    printf("%s\t%s\t%d\tchecked\n", out, src, startline)
}

FNR == 1 { indoc = 0; incode = 0; reset_block(); vdepth = 0; live = 1 }

{
    line = $0

    if (!indoc) {
        directive(line)
        if ((at = index(line, "/**")) > 0) {
            cdepth = comment_depth(line, at + 3, 1)
            indoc = cdepth > 0
        }
        next
    }

    stripped = line
    sub(/^[ \t]*\*[ ]?/, "", stripped)

    cdepth = comment_depth(line, 1, cdepth)
    if (cdepth == 0) {
        indoc = 0; incode = 0; reset_block()
        next
    }

    if (stripped ~ /^```/) {
        if (!incode) {
            info = stripped
            sub(/^`+[ \t]*/, "", info)
            gsub(/[ \t\r]+$/, "", info)
            incode = 1
            fence_line = FNR
            checked = (info == "" || info == "ymir" || info == "yr")
            if (info ~ /^(ymir|yr)[ \t]+/) {
                cond = info; sub(/^(ymir|yr)[ \t]+/, "", cond)
                checked = (nversions == 0) || holds(cond)
            }
            reset_block()
        } else {
            incode = 0
            if (checked && live) emit_block(FILENAME, fence_line)
            else printf("-\t%s\t%d\tskipped\n", FILENAME, fence_line)
            reset_block()
        }
        next
    }

    if (incode) flush_line(stripped)
}
