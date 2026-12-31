CXX ?= c++
CXXFLAGS = -std=c++17 -Wall -Wextra -Werror -I ../../addon/discimage

SRCS = test_dmg.cpp ../../addon/discimage/dmgparser.cpp
BIN = dmg_tests

.PHONY: test clean

test: $(BIN)
	./$(BIN)

$(BIN): $(SRCS)
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS)

clean:
	rm -f $(BIN)
