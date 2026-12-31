test: test_e2
	./test_e2
test_e2: test_e2.cpp ../../src/E2Bus.cpp ../../src/E2Bus.h Arduino.h
	$(CXX) -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -I. -I../../src -o $@ test_e2.cpp ../../src/E2Bus.cpp
clean:
	rm -rf test_e2 test_e2.dSYM
