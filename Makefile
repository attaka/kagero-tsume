CXX      ?= clang++
CXXFLAGS ?= -O3 -std=c++20 -mcpu=apple-m2 -flto=thin -Wall -Wextra -Werror -pthread
TARGET   := kagero_tsume
SRC      := src/kagero_tsume.cpp src/proof/extractor_mate.cpp src/proof/extractor_lb.cpp src/proof/extractor_nomate.cpp src/proof/mudaai_certifier.cpp src/proof/verifier.cpp src/proof/cert_json.cpp
PROFDATA := kagero.profdata

.PHONY: all pgo test bench clean

all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ $(SRC)

pgo: $(SRC)
	$(CXX) $(CXXFLAGS) -Isrc -fprofile-instr-generate=kagero_%p.profraw -o $(TARGET).profgen $(SRC)
	LLVM_PROFILE_FILE="kagero_%p.profraw" ./$(TARGET).profgen --bench > /dev/null
	xcrun llvm-profdata merge -output=$(PROFDATA) kagero_*.profraw
	$(CXX) $(CXXFLAGS) -Wno-profile-instr-unprofiled -Isrc -fprofile-instr-use=$(PROFDATA) -o $(TARGET) $(SRC)
	rm -f $(TARGET).profgen kagero_*.profraw $(PROFDATA)

test: $(TARGET)
	./$(TARGET) --self-test

bench: $(TARGET)
	./$(TARGET) --bench

clean:
	rm -f $(TARGET) $(TARGET).profgen kagero_*.profraw $(PROFDATA)
