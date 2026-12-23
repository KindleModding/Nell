# Builds NetHack in a copy of its source tree. build.sh sets TOP, CC, FLAGS, RUN, LINK, PORTSRC, REL.
.SUFFIXES:
OBJ = o
CORE = $(patsubst src/%.c,$(OBJ)/%.o,$(filter-out src/vis_tab.c src/tile.c src/monstr.c,$(wildcard src/*.c)))
PORTOBJ = $(patsubst %.c,$(OBJ)/%.o,$(notdir $(PORTSRC)))
GEN = include/date.h include/onames.h include/pm.h
VPATH = src:util:sys/share:$(sort $(dir $(PORTSRC)))
DATA = bogusmon data engrave epitaph rumors quest.dat oracles options dungeon
all: nethack recover nhdat
$(OBJ)/%.o: %.c $(GEN) | $(OBJ)
	$(CC) $(FLAGS) $(if $(filter $(PORTOBJ),$@),$(PORTFLAGS),-w) -c $< -o $@
$(OBJ):
	mkdir -p $@
# makedefs comes first: it writes three headers that everything else includes
makedefs: util/makedefs.c src/monst.c src/objects.c
	$(CC) $(FLAGS) -w $^ $(LINK) -o $@
include/onames.h: makedefs
	cd util && $(RUN) ../makedefs -o
include/pm.h: makedefs
	cd util && $(RUN) ../makedefs -p
include/date.h: makedefs
	touch dat/gitinfo.txt; cd util && $(RUN) ../makedefs -v
BASE = $(OBJ)/alloc.o $(OBJ)/panic.o
lev_comp: $(addprefix $(OBJ)/,lev_yacc.o lev_lex.o lev_main.o decl.o drawing.o monst.o objects.o) $(BASE)
	$(CC) $(FLAGS) $^ $(LINK) -o $@
dgn_comp: $(addprefix $(OBJ)/,dgn_yacc.o dgn_lex.o dgn_main.o) $(BASE)
	$(CC) $(FLAGS) $^ $(LINK) -o $@
dlb: $(addprefix $(OBJ)/,dlb_main.o dlb.o) $(BASE)
	$(CC) $(FLAGS) $^ $(LINK) -o $@
recover: $(OBJ)/recover.o
	$(CC) $(FLAGS) $^ $(LINK) -o $@
nhdat: lev_comp dgn_comp dlb include/date.h
	cd dat && for o in d r q h s v e; do $(RUN) ../makedefs -$$o || exit 1; done
	cd dat && $(RUN) ../dgn_comp dungeon.pdf
	cd dat && for f in *.des; do $(RUN) ../lev_comp $$f || exit 1; done
	cd dat && $(RUN) ../dlb cf ../nhdat help hh cmdhelp keyhelp history opthelp wizhelp license symbols $(DATA) *.lev
nethack: $(CORE) $(OBJ)/pmatchregex.o $(PORTOBJ)
	$(CC) $(FLAGS) $^ $(LINK) $(NHLINK) -o $@
