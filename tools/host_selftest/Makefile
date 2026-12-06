# Host-only selftest for app/src/main/jni/src/Hardening.cpp.
# Not part of the APK build.

CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter
SRC_DIR  := ../../app/src/main/jni/src
CPPFLAGS := -DRXP_HOST_BUILD -I$(SRC_DIR)
LDLIBS   := -lpthread

all: rxp_selftest

rxp_selftest: rxp_selftest.cpp $(SRC_DIR)/Hardening.cpp $(SRC_DIR)/Hardening.h $(SRC_DIR)/HardeningRules.inc
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) rxp_selftest.cpp $(SRC_DIR)/Hardening.cpp -o $@ $(LDLIBS)

test: rxp_selftest
	./rxp_selftest

clean:
	rm -f rxp_selftest

.PHONY: all test clean
