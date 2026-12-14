CXX      ?= clang++
CXXFLAGS ?= -O3 -std=c++20 -Wall -Wextra -Werror
TARGET   := kagero_tsume
SRC      := src/kagero_tsume.cpp

.PHONY: all test bench clean

all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) -o $@ $<

test: $(TARGET)
	./$(TARGET) --self-test

bench: $(TARGET)
	./$(TARGET) --bench

clean:
	rm -f $(TARGET)
