# The end-to-end test tools, built on RenkuOS itself (on 32-bit x86 with the
# default gcc2 compiler, as input_server). test/e2e.sh builds them when it
# is not given built ones.
#
#   make OUT=<dir>     KeyInject, keyinj and KeyTarget in <dir> (.)

CXX ?= g++
OUT ?= .
INPUT_SERVER := /boot/system/servers/input_server
FLAGS := -O2 -Wall -Wno-multichar

all: $(OUT)/KeyInject $(OUT)/keyinj $(OUT)/KeyTarget

# a device add-on: linked against input_server for BInputServerDevice
$(OUT)/KeyInject: KeyInject.cpp
	$(CXX) $(FLAGS) -shared -fPIC -o $@ $< $(INPUT_SERVER) -lbe

$(OUT)/keyinj: keyinj.cpp
	$(CXX) $(FLAGS) -o $@ $< -lbe

$(OUT)/KeyTarget: KeyTarget.cpp
	$(CXX) $(FLAGS) -o $@ $< -lbe

.PHONY: all
