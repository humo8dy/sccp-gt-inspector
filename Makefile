# Makefile for sccp-gt-inspector
#
#   make            build the Linux CLI into build/sccp-gt-inspector
#   make test       build and run core parser / analysis / export tests
#   make model-test build and run portable GUI model-layer tests
#   make gui        build the optional 127.0.0.1 web GUI; not part of 'all'
#   make gui-test   build and run the web-GUI request-layer tests
#   make demo       run the CLI against synthetic sample data
#   make install    install only the CLI under $(PREFIX)/bin (default /usr/local)
#   make clean      remove the Makefile build/ directory

CXX      ?= g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -O2
CPPFLAGS := -Iinclude
PREFIX   ?= /usr/local

BUILD_DIR := build
BIN       := $(BUILD_DIR)/sccp-gt-inspector
TEST_BIN  := $(BUILD_DIR)/test_runner

LIB_OBJS  := $(BUILD_DIR)/gt_inspector.o $(BUILD_DIR)/gt_analysis.o $(BUILD_DIR)/gt_export.o
APP_OBJS  := $(BUILD_DIR)/cli.o $(BUILD_DIR)/main.o
TEST_OBJ  := $(BUILD_DIR)/test_runner.o

HEADERS   := include/gt_inspector.hpp include/cli.hpp

.PHONY: all test demo install clean

all: $(BIN)

$(BIN): $(LIB_OBJS) $(APP_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(TEST_BIN): $(LIB_OBJS) $(TEST_OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(BUILD_DIR)/gt_inspector.o: src/gt_inspector.cpp $(HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

$(BUILD_DIR)/gt_analysis.o: src/gt_analysis.cpp $(HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

$(BUILD_DIR)/gt_export.o: src/gt_export.cpp $(HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

$(BUILD_DIR)/cli.o: src/cli.cpp $(HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

$(BUILD_DIR)/main.o: src/main.cpp $(HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

$(BUILD_DIR)/test_runner.o: tests/test_runner.cpp $(HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

$(BUILD_DIR):
	mkdir -p $@

test: $(TEST_BIN)
	./$(TEST_BIN)

demo: $(BIN)
	./$(BIN) --file data/sample_gt.txt --offset-bytes 4 --extract-mtp3 --prefixes data/sample_prefixes.csv --no-color

install: $(BIN)
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 0755 $(BIN) $(DESTDIR)$(PREFIX)/bin/sccp-gt-inspector

clean:
	rm -rf $(BUILD_DIR)

# ---------------------------------------------------------------------------
# Optional localhost GUI. Not part of 'all': the CLI targets above are unchanged.
# ---------------------------------------------------------------------------

GUI_BIN       := $(BUILD_DIR)/sccp-gt-gui
GUI_TEST_BIN  := $(BUILD_DIR)/test_gui
GUI_OBJS      := $(BUILD_DIR)/gui_server.o $(BUILD_DIR)/gui_assets.o $(BUILD_DIR)/gui_main.o $(BUILD_DIR)/cli.o
GUI_TEST_OBJS := $(BUILD_DIR)/gui_server.o $(BUILD_DIR)/gui_assets.o $(BUILD_DIR)/test_gui.o $(BUILD_DIR)/cli.o
GUI_HEADERS   := include/gui_server.hpp include/gui_assets.hpp

.PHONY: gui gui-test

gui: $(GUI_BIN)

gui-test: $(GUI_TEST_BIN)
	./$(GUI_TEST_BIN)

$(GUI_BIN): $(LIB_OBJS) $(GUI_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(GUI_TEST_BIN): $(LIB_OBJS) $(GUI_TEST_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(BUILD_DIR)/gui_server.o: src/gui_server.cpp $(HEADERS) $(GUI_HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

$(BUILD_DIR)/gui_assets.o: src/gui_assets.cpp $(GUI_HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

$(BUILD_DIR)/gui_main.o: src/gui_main.cpp $(HEADERS) $(GUI_HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

$(BUILD_DIR)/test_gui.o: tests/test_gui.cpp $(HEADERS) $(GUI_HEADERS) | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

# ---------------------------------------------------------------------------
# Portable model layer tests (shared by the Win32 GUI; no platform code).
# ---------------------------------------------------------------------------

MODEL_TEST_BIN  := $(BUILD_DIR)/test_model
MODEL_TEST_OBJS := $(LIB_OBJS) $(BUILD_DIR)/cli.o $(BUILD_DIR)/gt_model.o $(BUILD_DIR)/test_model.o

.PHONY: model-test

model-test: $(MODEL_TEST_BIN)
	./$(MODEL_TEST_BIN)

$(MODEL_TEST_BIN): $(MODEL_TEST_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(BUILD_DIR)/gt_model.o: src/gt_model.cpp $(HEADERS) include/gt_model.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

$(BUILD_DIR)/test_model.o: tests/test_model.cpp $(HEADERS) include/gt_model.hpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<
