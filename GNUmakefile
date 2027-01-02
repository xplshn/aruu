CC       ?= cc -static
CFLAGS   ?= -std=c99 -Wall -Wextra -pedantic

# ninqu has to exist before any ninqu.rules build can start, so it compiles
# with BOOTSTRAP_CC, which a cross build points at the host's compiler
BOOTSTRAP_CC ?= $(CC)

# what BACKEND=auto means in the ninqu built here: auto tries the runner NINJA_TRY names first,
# internal runs ninqu's own executor. a package that ships ninqu sets internal for its default
NINQU_AUTO ?= auto

CPPFLAGS ?= -Ishared -D_POSIX_C_SOURCE=200809L \
            -DFEATURE_NOFORK=0 -DFEATURE_NOEXEC=0
# NOEXEC cannot be on the bootstrap compile, but it can
# be on when one compiles aruu-box with ninqu included

NINQU_LIB_SRC =\
        shared/libutil/ealloc.c\
        shared/libutil/reallocarray.c\
        shared/libutil/eprintf.c\
        shared/libutil/strlcpy.c\
        shared/libutil/strlcat.c\
        shared/libutil/estrlcpy.c\
        shared/libutil/estrlcat.c\
        shared/libutil/strtonum.c\
        shared/libutil/fshut.c\
        shared/libutil/mkdirp.c\
        shared/libutil/recurse_dir.c\
        shared/libutil/wexec.c

NINQU_SRC =\
        cmd/dev/ninqu/main.c\
        cmd/dev/ninqu/strlist.c\
        cmd/dev/ninqu/kv.c\
        cmd/dev/ninqu/sexpr.c\
        cmd/dev/ninqu/gate.c\
        cmd/dev/ninqu/registry.c\
        cmd/dev/ninqu/fs.c\
        cmd/dev/ninqu/cmdlog.c\
        cmd/dev/ninqu/exec.c\
        cmd/dev/ninqu/backend.c\
        cmd/dev/ninqu/parse.c\
        cmd/dev/ninqu/expand.c\
        cmd/dev/ninqu/schedule.c\
        cmd/dev/ninqu/query.c\
        cmd/dev/ninqu/resolve.c\
        cmd/dev/ninqu/ninja.c

# map make's -j to ninqu's -j flag
NINQU ?= cmd/dev/ninqu/ninqu
JOBS  ?= $(filter -j%,$(MAKEFLAGS))

# rebuild the config first so a build.cfg edit lands before ninqu
# compiles. ninqu does this lazily too, this saves a shell startup
$(NINQU): $(NINQU_SRC) cmd/dev/ninqu/ninqu.h scripts/mk/config.set scripts/mk/features.h shared/libutil/nofork_list.h $(NINQU_LIB_SRC)
	$(BOOTSTRAP_CC) $(CFLAGS) $(CPPFLAGS) '-DNINQU_AUTO="$(NINQU_AUTO)"' -o $@ $(NINQU_SRC) $(NINQU_LIB_SRC)

# FORCE has no rule, thus making any pattern
# that depends on it be always outdated
.PHONY: FORCE
FORCE:

# ninqu generates build.ninja if ninja/samu is available and execs that
# instead of running its own backend, but you can use make backend=internal
# to force the internal one to be used anyways
#
# the files built for this system are the ones on disk, which no prerequisite can name: config.set is made
# again at every start and replaced only when it changed (genconfig.sh publish), so an added noun_tag.c is
# seen and a run that found the same set rebuilds nothing
%: $(NINQU) FORCE
	sh scripts/genconfig.sh config-set
	$(NINQU) $(JOBS) $@

clean: $(NINQU)
	$(NINQU) clean
	rm -f $(NINQU) build.ninja
	rm -rf .ninqu

scripts/mk/config.set: build.cfg scripts/genconfig.sh
	sh scripts/genconfig.sh config-set

scripts/mk/features.h: build.cfg scripts/genconfig.sh
	sh scripts/genconfig.sh features-h

shared/libutil/nofork_list.h: build.cfg scripts/genconfig.sh
	sh scripts/genconfig.sh nofork-list-h

# keep the % pattern rule from rebuilding these as stale targets. make
# remakes its own makefiles by running the rule on this file name, and
# on Makefile when one sits next to it
GNUmakefile: ;
Makefile: ;
ninqu.rules: ;
cmd/dev/ninqu/ninqu.h: ;
cmd/dev/ninqu/main.c: ;
cmd/dev/ninqu/strlist.c: ;
cmd/dev/ninqu/kv.c: ;
cmd/dev/ninqu/sexpr.c: ;
cmd/dev/ninqu/gate.c: ;
cmd/dev/ninqu/registry.c: ;
cmd/dev/ninqu/fs.c: ;
cmd/dev/ninqu/cmdlog.c: ;
cmd/dev/ninqu/exec.c: ;
cmd/dev/ninqu/backend.c: ;
cmd/dev/ninqu/parse.c: ;
cmd/dev/ninqu/expand.c: ;
cmd/dev/ninqu/schedule.c: ;
cmd/dev/ninqu/query.c: ;
cmd/dev/ninqu/resolve.c: ;
cmd/dev/ninqu/ninja.c: ;
build.cfg: ;
scripts/genconfig.sh: ;
