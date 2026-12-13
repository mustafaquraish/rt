CC        = g++
INCLUDE   = src
OBJ       = build
SRC       = src
SRCS      = $(SRC)/main.cc
SRCS     += $(filter-out $(SRC)/gpu/%,$(wildcard $(SRC)/*/*.cc))
SRCS     += $(wildcard $(SRC)/*/*/*.cc)
DEPDIR   := $(OBJ)/deps
DEPFILES  = $(patsubst $(SRC)/%.cc,$(DEPDIR)/%.d,$(SRCS))
OBJS      = $(patsubst $(SRC)/%.cc,$(OBJ)/%.o,$(SRCS))
DEPFLAGS  = -MT $@ -MMD -MP -MF $(DEPDIR)/$*.d
EXE       = raytrace
CFLAGS    = -ggdb3 -I$(INCLUDE) -std=c++17
LDLIBS    = -lm -lpng
MODE      = "Debug"

.PHONY: all run clean release debug

all: release

UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Linux)
	OPENMP += -fopenmp
endif
ifeq ($(UNAME_S),Darwin)
	PREFIX ?= $(if $(filter arm64,$(shell uname -m)),/opt/homebrew,/usr/local)
	CFLAGS += -I$(PREFIX)/include
	OPENMP += -Xpreprocessor -fopenmp
	LDLIBS += -L$(PREFIX)/lib -L$(PREFIX)/opt/libomp/lib -lomp
	METAL ?= 1
endif
METAL ?= 0

ifeq ($(METAL),1)
	SRCS += $(SRC)/gpu/pack.cc
	OBJS += $(OBJ)/gpu/metal.o
	DEPFILES += $(DEPDIR)/gpu/metal.d $(DEPDIR)/gpu/trace.d
	LDLIBS += -framework Foundation -framework Metal
$(OBJ)/main.o: CFLAGS += -DRT_HAS_METAL

# Inline shared C++ headers and embed the result. Metal compiles it at runtime;
# neither an external shader file nor the offline Metal toolchain is needed.
$(OBJ)/gpu/trace.inc: $(SRC)/gpu/trace.metal
	@mkdir -p $(@D) $(DEPDIR)/gpu
	@$(CC) -E -P -x c++ -I$(SRC) -DRT_METAL -MMD -MP -MF $(DEPDIR)/gpu/trace.d -MT $@ $< -o $(OBJ)/gpu/trace.msl
	@xxd -i < $(OBJ)/gpu/trace.msl > $@

$(OBJ)/gpu/metal.o: $(SRC)/gpu/metal.mm $(OBJ)/gpu/trace.inc
	@echo "($(MODE)) Compiling $@"
	@$(CC) -MMD -MP -MF $(DEPDIR)/gpu/metal.d $(CFLAGS) -I$(OBJ) -fobjc-arc -c $< -o $@
endif

# Recompile the dispatch point when switching between CPU-only and Metal.
$(OBJ)/main.o: $(OBJ)/.metal-$(METAL)
$(OBJ)/.metal-$(METAL): | $(OBJ)
	@rm -f $(OBJ)/.metal-0 $(OBJ)/.metal-1
	@touch $@

$(DEPFILES):
	@mkdir -p "$(@D)"
	
$(EXE): $(OBJS) | $(BIN)
	@echo "($(MODE)) Building final executable $@"
	@$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(OBJ)/%.o : $(SRC)/%.cc $(DEPDIR)/%.d | $(DEPDIR)
	@echo "($(MODE)) Compiling $@"
	@mkdir -p "$(@D)"
	@$(CC) $(DEPFLAGS) $(CFLAGS) -c $< -o $@ 

$(OBJ):
	@mkdir -p $@

$(DEPDIR): 
	@mkdir -p $@


# No compiler optimizations enabled, use default flags.
debug: $(EXE)

# Optimize in release mode
release: MODE = "Release"
release: CFLAGS += -O3 -ffast-math $(OPENMP) -ftree-vectorize -flto -march=native
release: LDLIBS += $(OPENMP)
release: $(EXE)

clean:
	rm -rf $(OBJ) $(EXE)

include $(wildcard $(DEPFILES))
