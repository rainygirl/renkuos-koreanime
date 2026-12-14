# Builds on RenkuOS itself. On 32-bit x86 use the primary compiler (gcc2, the
# plain `g++`): input_server, which loads the add-on, is a gcc2 program.
#
#   make            build the input method and koreanime-setup
#   make install    install them and the Hanja dictionary for this user and
#                   switch to Korean
#   make uninstall  remove them again
#   make test       run the composer's and the Hanja lookup's tests (any
#                   machine with a C++ compiler)
#
# A package puts the dictionary, data/hanja.txt, in data/koreanime/hanja.txt
# (beside add-ons/), where the input method looks for it, and beside it its
# binary form, hanja.dic, which the input method reads and prefers. The
# binary form is made by build/compile-hanja (tools/compile-hanja.cpp).

CXX ?= g++
BUILD := build
ADDON := $(BUILD)/KoreanIME
SETUP := $(BUILD)/koreanime-setup
INDICATOR := $(BUILD)/KoreanIndicator
COMPILE_HANJA := $(BUILD)/compile-hanja
HANJA_DIC := $(BUILD)/hanja.dic
INPUT_SERVER := /boot/system/servers/input_server
PRIVATE_HEADERS := /boot/system/develop/headers/private

METHODS_DIR := $(HOME)/config/non-packaged/add-ons/input_server/methods
INDICATOR_DIR := $(HOME)/config/non-packaged/add-ons/koreanime
BIN_DIR := $(HOME)/config/non-packaged/bin
DATA_DIR := $(HOME)/config/non-packaged/data/koreanime

METHOD_SOURCES := src/Hangul.cpp src/Hanja.cpp src/HanjaWindow.cpp \
	src/KoreanInputMethod.cpp

.PHONY: all install uninstall test clean

all: $(ADDON) $(SETUP) $(INDICATOR) $(HANJA_DIC)

# Linked against input_server, which provides BInputServerMethod.
$(ADDON): $(METHOD_SOURCES) src/Hangul.h src/Hanja.h src/HanjaWindow.h \
		src/Icons.h src/Indicator.h
	mkdir -p $(BUILD)
	$(CXX) -O2 -Wall -Wno-multichar -shared -fPIC -Isrc -o $@ \
		$(METHOD_SOURCES) $(INPUT_SERVER) -lbe

# Loaded by Deskbar: shows the mode, scaled with the Deskbar.
$(INDICATOR): src/KoreanIndicator.cpp src/Indicator.h
	mkdir -p $(BUILD)
	$(CXX) -O2 -Wall -Wno-multichar -shared -fPIC -Isrc -o $@ $< -lbe

$(SETUP): src/KoreanSetup.cpp
	mkdir -p $(BUILD)
	$(CXX) -O2 -Wall -Wno-multichar -I$(PRIVATE_HEADERS)/locale -o $@ $< -lbe

$(COMPILE_HANJA): tools/compile-hanja.cpp src/Hanja.cpp src/Hanja.h \
		src/Hangul.cpp src/Hangul.h
	mkdir -p $(BUILD)
	$(CXX) -O2 -Wall -Isrc -o $@ tools/compile-hanja.cpp src/Hanja.cpp \
		src/Hangul.cpp

$(HANJA_DIC): data/hanja.txt $(COMPILE_HANJA)
	$(COMPILE_HANJA) data/hanja.txt $@

install: all
	mkdir -p $(METHODS_DIR) $(BIN_DIR) $(INDICATOR_DIR) $(DATA_DIR)
	cp data/hanja.txt $(DATA_DIR)/hanja.txt
	cp $(HANJA_DIC) $(DATA_DIR)/hanja.dic
	cp $(INDICATOR) $(INDICATOR_DIR)/KoreanIndicator
	cp $(ADDON) $(METHODS_DIR)/KoreanIME
	cp $(SETUP) $(BIN_DIR)/koreanime-setup
	$(BIN_DIR)/koreanime-setup

uninstall:
	rm -f $(METHODS_DIR)/KoreanIME $(BIN_DIR)/koreanime-setup \
		$(INDICATOR_DIR)/KoreanIndicator $(DATA_DIR)/hanja.txt \
		$(DATA_DIR)/hanja.dic

test: $(BUILD)/hangul_test
	$(BUILD)/hangul_test

$(BUILD)/hangul_test: test/HangulTest.cpp src/Hangul.cpp src/Hangul.h \
		src/Hanja.cpp src/Hanja.h
	mkdir -p $(BUILD)
	$(CXX) -O2 -Wall -Isrc -o $@ test/HangulTest.cpp src/Hangul.cpp \
		src/Hanja.cpp

clean:
	rm -rf $(BUILD)
