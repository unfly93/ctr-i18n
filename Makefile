HOST_CC       ?= gcc
HOST_CXX      ?= g++
PYTHON        ?= python3
BUILD_DIR     := build/host
HOST_CFLAGS   := -std=c11 -O2 -g -Wall -Wextra -Werror -Wpedantic -Iinclude -I$(BUILD_DIR)
HOST_CXXFLAGS := -std=c++17 -O2 -g -Wall -Wextra -Werror -Wpedantic -Iinclude -I$(BUILD_DIR)

TEST_IDS_H    := $(BUILD_DIR)/test_i18n_ids.h
TEST_DATA_C   := $(BUILD_DIR)/test_i18n_data.c
TEST_BIN      := $(BUILD_DIR)/test_ctr_i18n
TEST_CPP_BIN  := $(BUILD_DIR)/test_ctr_i18n_cpp

LIB_OBJS      := \
	$(BUILD_DIR)/ctr_i18n.o \
	$(BUILD_DIR)/ctr_i18n_3ds.o \
	$(BUILD_DIR)/test_i18n_data.o

.PHONY: all test test-core test-cpp test-codegen check examples clean

all: test

$(BUILD_DIR):
	@mkdir -p $@

$(TEST_IDS_H) $(TEST_DATA_C): $(wildcard tests/fixtures/locales/*.json) tools/gen_i18n.py | $(BUILD_DIR)
	$(PYTHON) tools/gen_i18n.py \
		--locales-dir tests/fixtures/locales \
		--out-ids $(TEST_IDS_H) \
		--out-data $(TEST_DATA_C) \
		--prefix TEST_STR_ \
		--langs en,zh-CN,ja \
		--symbol g_test_i18n_table

$(BUILD_DIR)/ctr_i18n.o: src/core/ctr_i18n.c include/ctr_i18n.h | $(BUILD_DIR)
	$(HOST_CC) $(HOST_CFLAGS) -c $< -o $@

$(BUILD_DIR)/ctr_i18n_3ds.o: src/3ds/ctr_i18n_3ds.c include/ctr_i18n_3ds.h include/ctr_i18n.h | $(BUILD_DIR)
	$(HOST_CC) $(HOST_CFLAGS) -c $< -o $@

$(BUILD_DIR)/test_i18n_data.o: $(TEST_DATA_C) include/ctr_i18n.h | $(BUILD_DIR)
	$(HOST_CC) $(HOST_CFLAGS) -c $< -o $@

$(TEST_BIN): tests/test_core.c $(LIB_OBJS) $(TEST_IDS_H) | $(BUILD_DIR)
	$(HOST_CC) $(HOST_CFLAGS) tests/test_core.c $(LIB_OBJS) -o $@

$(TEST_CPP_BIN): tests/test_cpp_compat.cpp $(LIB_OBJS) $(TEST_IDS_H) | $(BUILD_DIR)
	$(HOST_CXX) $(HOST_CXXFLAGS) tests/test_cpp_compat.cpp $(LIB_OBJS) -o $@

test-core: $(TEST_BIN)
	./$(TEST_BIN)

test-cpp: $(TEST_CPP_BIN)
	./$(TEST_CPP_BIN)

test-codegen:
	$(PYTHON) tests/test_codegen.py

check:
	$(PYTHON) tools/gen_i18n.py --locales-dir tests/fixtures/locales --check
	$(PYTHON) tools/gen_i18n.py --locales-dir examples/console_minimal/locales --check
	$(PYTHON) tools/gen_i18n.py --locales-dir examples/citro2d_minimal/locales --check

test: check test-core test-cpp test-codegen

examples:
	$(MAKE) -C examples/console_minimal
	$(MAKE) -C examples/citro2d_minimal

clean:
	rm -rf build
	$(MAKE) -C examples/console_minimal clean
	$(MAKE) -C examples/citro2d_minimal clean
