CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -O2 -Iinc
LDFLAGS ?=
BUILD := build

APP_SRC := src/battery.c src/led.c src/app_fsm.c src/hal_mock.c src/main.c
TEST_SRC := src/battery.c src/led.c src/app_fsm.c tests/test_power_led.c

.PHONY: all test run clean

all: $(BUILD)/power_led $(BUILD)/test_power_led

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/power_led: $(APP_SRC) | $(BUILD)
	$(CC) $(CFLAGS) $(APP_SRC) -o $@ $(LDFLAGS)

$(BUILD)/test_power_led: $(TEST_SRC) | $(BUILD)
	$(CC) $(CFLAGS) $(TEST_SRC) -o $@ $(LDFLAGS)

test: $(BUILD)/test_power_led
	./$(BUILD)/test_power_led

run: $(BUILD)/power_led
	./$(BUILD)/power_led

clean:
	rm -rf $(BUILD)
