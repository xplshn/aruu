CC       = cc -static
CFLAGS   = -std=c99 -Wall -Wextra -pedantic

# ninqu has to exist before any ninqu.rules build (box, dev, ...) can
# start, so it compiles with BOOTSTRAP_CC. plain $(CC) could resolve to
# an installed aruu cc that cant yet build the tool it is needed for.
# defaults to $(CC), override it alone to pick a bootstrap compiler
BOOTSTRAP_CC ?= $(CC)

# what BACKEND=auto means in the ninqu built here: auto tries the runner NINJA_TRY names first,
# internal runs ninqu's own executor. a package that ships ninqu sets internal for its default
NINQU_AUTO ?= auto

# = and not ?=: a BSD make has CPPFLAGS defined and empty, which ?= would keep
CPPFLAGS = -Ishared -D_POSIX_C_SOURCE=200809L \
            -DFEATURE_NOFORK=0 -DFEATURE_NOEXEC=0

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

NINQU ?= cmd/dev/ninqu/ninqu
# no $(filter -j%,$(MAKEFLAGS)) trick here, pass the parallelism
# directly: make JOBS=-j8 box
JOBS ?=

# every goal ninqu.rules exposes, since there is no %: FORCE catch-all
# here. a new top-level group needs a name added too
.PHONY: all default clean box dev man install install-base uninstall \
        remove fmt fmt-all lib posix linux net xsi pseudo extra codegen test

$(NINQU): $(NINQU_SRC) cmd/dev/ninqu/ninqu.h scripts/mk/config.set scripts/mk/features.h shared/libutil/nofork_list.h $(NINQU_LIB_SRC)
	$(BOOTSTRAP_CC) $(CFLAGS) $(CPPFLAGS) '-DNINQU_AUTO="$(NINQU_AUTO)"' -o $@ $(NINQU_SRC) $(NINQU_LIB_SRC)

scripts/mk/config.set: build.cfg scripts/genconfig.sh
	sh scripts/genconfig.sh config-set

scripts/mk/features.h: build.cfg scripts/genconfig.sh
	sh scripts/genconfig.sh features-h

shared/libutil/nofork_list.h: build.cfg scripts/genconfig.sh
	sh scripts/genconfig.sh nofork-list-h

# the files built for this system are the ones on disk, which no prerequisite can name: config.set is made
# again at every start and replaced only when it changed (genconfig.sh publish), so an added noun_tag.c is
# seen and a run that found the same set rebuilds nothing
all default box dev man install install-base uninstall remove \
        fmt fmt-all lib posix linux net xsi pseudo extra codegen test: $(NINQU)
	sh scripts/genconfig.sh config-set
	$(NINQU) $(JOBS) $@

clean: $(NINQU)
	$(NINQU) clean
	rm -f $(NINQU) build.ninja
	rm -rf .ninqu
