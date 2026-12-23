UNAME_S  := $(shell uname -s)
UNAME_M  := $(shell uname -m)

CXX      ?= clang++
ifeq ($(UNAME_S)-$(UNAME_M),Darwin-arm64)
ARCHFLAGS ?= -mcpu=apple-m2 -flto=thin
else
ARCHFLAGS ?=
endif
CXXFLAGS ?= -O3 -std=c++20 $(ARCHFLAGS) -Wall -Wextra -Werror -pthread
ifeq ($(UNAME_S),Darwin)
LLVM_PROFDATA ?= xcrun llvm-profdata
else
LLVM_PROFDATA ?= llvm-profdata
endif
TARGET   := kagero_tsume
SRC      := src/kagero_tsume.cpp src/proof/extractor_mate.cpp src/proof/extractor_lb.cpp src/proof/extractor_nomate.cpp src/proof/mudaai_certifier.cpp src/proof/verifier.cpp src/proof/cert_json.cpp src/proof/nominal.cpp src/proof/completeness.cpp src/proof/completeness_walk.cpp src/proof/completeness_cert.cpp
PROFDATA := kagero.profdata

.PHONY: all pgo test test-self test-phase2 test-phase3 test-phase4 test-cli test-oracle bench clean

all: $(TARGET)

$(TARGET): $(SRC) $(wildcard src/*.hpp src/proof/*.hpp)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ $(SRC)

pgo: $(SRC)
	$(CXX) $(CXXFLAGS) -Isrc -fprofile-instr-generate=kagero_%p.profraw -o $(TARGET).profgen $(SRC)
	LLVM_PROFILE_FILE="kagero_%p.profraw" ./$(TARGET).profgen --bench > /dev/null
	$(LLVM_PROFDATA) merge -output=$(PROFDATA) kagero_*.profraw
	$(CXX) $(CXXFLAGS) -Wno-profile-instr-unprofiled -Isrc -fprofile-instr-use=$(PROFDATA) -o $(TARGET) $(SRC)
	rm -f $(TARGET).profgen kagero_*.profraw $(PROFDATA)

PROOF_SRC   := $(filter src/proof/%.cpp,$(SRC))
PHASE2      := a b c d e f
PHASE2_BINS := $(addprefix build_test/test_phase2,$(PHASE2))
PHASE3      := a b c
PHASE3_BINS := $(addprefix build_test/test_phase3,$(PHASE3))
PHASE4      := a b c
PHASE4_BINS := $(addprefix build_test/test_phase4,$(PHASE4))
TEST_CXXFLAGS ?= -O2 -std=c++20 -Wall -Wextra -Werror -pthread

# `make test` runs all self-contained checks; external comparisons in phase2b/2f
# are explicitly skipped only when KAGERO_ORACLE_BIN is unset or empty.
# Use `make test-oracle` to require the external oracle and both comparisons.
test: test-self test-phase2 test-phase3 test-phase4 test-cli test-ghi

test-self: $(TARGET)
	./$(TARGET) --self-test

# src/proof/*.cpp is compiled once into objects shared by all phase2 test binaries.
PROOF_OBJ   := $(patsubst src/proof/%.cpp,build_test/proof/%.o,$(PROOF_SRC))

build_test/proof/%.o: src/proof/%.cpp
	@mkdir -p build_test/proof
	$(CXX) $(TEST_CXXFLAGS) -MMD -MP -Isrc -c -o $@ $<

build_test/test_phase2%: tests/test_phase2%.cpp tests/test_assert.hpp $(PROOF_OBJ)
	@mkdir -p build_test
	$(CXX) $(TEST_CXXFLAGS) -MMD -MP -Isrc -Itests -o $@ $< $(PROOF_OBJ)

build_test/test_phase3%: tests/test_phase3%.cpp tests/test_assert.hpp $(PROOF_OBJ)
	@mkdir -p build_test
	$(CXX) $(TEST_CXXFLAGS) -MMD -MP -Isrc -Itests -o $@ $< $(PROOF_OBJ)

build_test/test_phase4%: tests/test_phase4%.cpp tests/test_assert.hpp $(PROOF_OBJ)
	@mkdir -p build_test
	$(CXX) $(TEST_CXXFLAGS) -MMD -MP -Isrc -Itests -o $@ $< $(PROOF_OBJ)

-include $(PROOF_OBJ:.o=.d) $(PHASE2_BINS:=.d) $(PHASE3_BINS:=.d) $(PHASE4_BINS:=.d)

test-phase2: $(PHASE2_BINS)
	@set -e; for t in $(PHASE2_BINS); do echo "== $$t"; KAGERO_SKIP_ORACLE=1 ./$$t; done

test-oracle: build_test/test_phase2b build_test/test_phase2f
	@set -e; for t in $^; do echo "== $$t"; KAGERO_SKIP_ORACLE=0 ./$$t; done

test-phase3: $(PHASE3_BINS)
	@set -e; for t in $(PHASE3_BINS); do echo "== $$t"; ./$$t; done

test-phase4: $(PHASE4_BINS)
	@set -e; for t in $(PHASE4_BINS); do echo "== $$t"; ./$$t; done

# Brute-force reference for test_surplus_tiebreak.py; shares no code with the engine.
build_test/surplus_oracle: tests/surplus_oracle.cpp
	@mkdir -p build_test
	$(CXX) $(TEST_CXXFLAGS) -o $@ $<

test-cli: $(TARGET) build_test/surplus_oracle
	python3 tests/test_cli_args.py --bin ./$(TARGET) --skip-self-test
	python3 tests/test_phase4_cli.py --bin ./$(TARGET)
	python3 tests/test_unique_4t.py --bin ./$(TARGET)
	python3 tests/test_unique_root_dominance.py --bin ./$(TARGET)
	python3 tests/test_surplus_tiebreak.py --bin ./$(TARGET)

# GHI / hand-dominance counterexample cores (independent oracle + kagero), PHASE6_SPEC.md item 8.
test-ghi: $(TARGET)
	python3 scripts/verify_counterexamples.py --with-kagero

bench: $(TARGET)
	./$(TARGET) --bench

clean:
	rm -f $(TARGET) $(TARGET).profgen kagero_*.profraw $(PROFDATA)
	rm -rf build_test
