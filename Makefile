CXX      ?= clang++
CXXFLAGS ?= -O3 -std=c++20 -mcpu=apple-m2 -flto=thin -Wall -Wextra -Werror -pthread
TARGET   := kagero_tsume
SRC      := src/kagero_tsume.cpp
PROFDATA := kagero.profdata

PROOF_SRC   := $(wildcard src/proof/*.cpp)
PROOF_HDR   := $(wildcard src/proof/*.hpp)
PHASE2_TEST := build/phase2_test
ADV_DIR     ?= tests/data/adversarial_47
SAN_FLAGS   ?= -O1 -g -std=c++20 -Wall -Wextra -Werror -pthread \
               -fsanitize=address,undefined -fno-omit-frame-pointer

PHASE2A_TEST := build/test_phase2a
ADV_DRIVER   := build/adversarial_driver
V1_MANIFEST  ?= reference/docs/phase2_adversarial_dataset/manifest.json

.PHONY: all pgo test test-phase2 phase2a-test adversarial-driver test-asan test-all bench clean

all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) -o $@ $<

pgo: $(SRC)
	$(CXX) $(CXXFLAGS) -fprofile-instr-generate=kagero_%p.profraw -o $(TARGET).profgen $<
	LLVM_PROFILE_FILE="kagero_%p.profraw" ./$(TARGET).profgen --bench > /dev/null
	xcrun llvm-profdata merge -output=$(PROFDATA) kagero_*.profraw
	$(CXX) $(CXXFLAGS) -fprofile-instr-use=$(PROFDATA) -o $(TARGET) $<
	rm -f $(TARGET).profgen kagero_*.profraw $(PROFDATA)

test: $(TARGET)
	./$(TARGET) --self-test

$(PHASE2_TEST): tests/phase2_test.cpp $(PROOF_SRC) $(PROOF_HDR)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/phase2_test.cpp $(PROOF_SRC)

test-phase2: $(PHASE2_TEST)
	./$(PHASE2_TEST) $(ADV_DIR)

$(PHASE2A_TEST): tests/test_phase2a.cpp $(PROOF_SRC) $(PROOF_HDR)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Isrc -Isrc/proof -o $@ tests/test_phase2a.cpp $(PROOF_SRC)

phase2a-test: $(PHASE2A_TEST)
	./$(PHASE2A_TEST)

$(ADV_DRIVER): tests/adversarial_driver.cpp $(PROOF_SRC) $(PROOF_HDR)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -Isrc -Isrc/proof -o $@ tests/adversarial_driver.cpp $(PROOF_SRC)

adversarial-driver: $(ADV_DRIVER)
	./$(ADV_DRIVER) $(V1_MANIFEST)

build/kagero_tsume_asan: $(SRC)
	@mkdir -p build
	$(CXX) $(SAN_FLAGS) -o $@ $<

build/phase2_test_asan: tests/phase2_test.cpp $(PROOF_SRC) $(PROOF_HDR)
	@mkdir -p build
	$(CXX) $(SAN_FLAGS) -Isrc -o $@ tests/phase2_test.cpp $(PROOF_SRC)

test-asan: build/kagero_tsume_asan build/phase2_test_asan
	./build/kagero_tsume_asan --self-test
	./build/phase2_test_asan $(ADV_DIR)

test-all: test test-phase2

bench: $(TARGET)
	./$(TARGET) --bench

clean:
	rm -f $(TARGET) $(TARGET).profgen kagero_*.profraw $(PROFDATA) \
	      $(PHASE2_TEST) $(PHASE2A_TEST) $(ADV_DRIVER) \
	      build/kagero_tsume_asan build/phase2_test_asan
