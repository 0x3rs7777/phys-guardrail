CXX ?= c++
BASE_FLAGS := -std=c++17 -O3 -Wall -Wextra -Werror -Iinclude

# Enable -Wunused-private-field when compiling with Clang.
IS_CLANG := $(findstring clang,$(shell $(CXX) --version 2>/dev/null))
ifneq ($(IS_CLANG),)
BASE_FLAGS += -Wunused-private-field
endif

BUILD_DIR := build

.PHONY: all test test-scalar test-san bench bench-scalar clean

all: test test-scalar bench

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

test: $(BUILD_DIR)
	$(CXX) $(BASE_FLAGS) tests/test_guardrail.cpp -o $(BUILD_DIR)/test_guardrail
	./$(BUILD_DIR)/test_guardrail

test-scalar: $(BUILD_DIR)
	$(CXX) $(BASE_FLAGS) -DPHYS_GUARDRAIL_FORCE_SCALAR=1 tests/test_guardrail.cpp -o $(BUILD_DIR)/test_guardrail_scalar
	./$(BUILD_DIR)/test_guardrail_scalar

test-san: $(BUILD_DIR)
	$(CXX) -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iinclude tests/test_guardrail.cpp -o $(BUILD_DIR)/test_guardrail_san
	./$(BUILD_DIR)/test_guardrail_san

bench: $(BUILD_DIR)
	$(CXX) $(BASE_FLAGS) benchmarks/bench_guardrail.cpp -o $(BUILD_DIR)/bench_guardrail
	./$(BUILD_DIR)/bench_guardrail

bench-scalar: $(BUILD_DIR)
	$(CXX) $(BASE_FLAGS) -DPHYS_GUARDRAIL_FORCE_SCALAR=1 benchmarks/bench_guardrail.cpp -o $(BUILD_DIR)/bench_guardrail_scalar
	./$(BUILD_DIR)/bench_guardrail_scalar

clean:
	rm -rf $(BUILD_DIR)
