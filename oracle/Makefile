CXX ?= c++
CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Werror -pedantic
ASAN_FLAGS := -std=c++20 -O1 -g -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer

SRC := src/tsume_oracle.cpp
BIN := tsume_oracle
BIN_ASAN := tsume_oracle_asan

.PHONY: all asan self-test self-test-asan test clean

all: $(BIN)

$(BIN): $(SRC)
	$(CXX) $(CXXFLAGS) -o $@ $<

asan: $(BIN_ASAN)

$(BIN_ASAN): $(SRC)
	$(CXX) $(ASAN_FLAGS) -o $@ $<

self-test: $(BIN)
	./$(BIN) --self-test

self-test-asan: $(BIN_ASAN)
	./$(BIN_ASAN) --self-test

test: $(BIN) $(BIN_ASAN)
	./scripts/run_all.sh

clean:
	rm -f $(BIN) $(BIN_ASAN)
	rm -rf results/*.json
