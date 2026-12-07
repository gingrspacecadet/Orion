.SECONDARY:

CC := gcc
CFLAGS := -O2 -g -ggdb -MMD -MP -Wall -Wextra -Werror -Wno-unused -Iinclude -std=gnu11
LDFLAGS :=
CODAFLAGS := --target orion

BUILD := build

EXE_TARGETS := emu asm disasm objdump ld mkorionfs
IMG_TARGETS := boot kernel

.PHONY: all clean run test $(EXE_TARGETS) $(IMG_TARGETS) codac

all: codac $(EXE_TARGETS) $(IMG_TARGETS)

run: emu codac boot kernel
	@$(BUILD)/emu $(BUILD)/boot.oxe $(BUILD)/kernel.oxe image.bin

clean:
	rm -rf $(BUILD)
	$(MAKE) --no-print-directory -C vendor/coda clean

CODAC := vendor/coda/codac

codac:
	@$(MAKE) --no-print-directory -C vendor/coda

$(BUILD)/frag/%.c.o: %.c
	@mkdir -p "$(dir $@)"
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/frag/%.s.o: %.s $(BUILD)/asm
	@mkdir -p "$(dir $@)"
	$(BUILD)/asm $< $@

$(BUILD)/frag/%.coda.s: %.coda
	@mkdir -p "$(dir $@)"
	$(CODAC) $(CODAFLAGS) $< -o $@ -I $(firstword $(subst /, ,$<)) $(if $(wildcard $(firstword $(subst /, ,$<))),--include prelude:_)

$(BUILD)/frag/%.coda.o: $(BUILD)/frag/%.coda.s $(BUILD)/asm
	@mkdir -p "$(dir $@)"
	$(BUILD)/asm $< $@

define EXE_TEMPLATE

$(1)_SRC := $$(shell find $(1)/ -type f -name '*.c' 2>/dev/null | LC_ALL=C sort)
$(1)_OBJ := $$(addprefix $$(BUILD)/frag/, $$($(1)_SRC:.c=.c.o))
$(1)_DEPS := $$(addprefix $$(BUILD)/frag/, $$($(1)_SRC:.c=.c.d))

-include $$($(1)_DEPS)

$(1): $$(BUILD)/$(1)

$$(BUILD)/$(1): $$($(1)_OBJ)
	@mkdir -p "$$(dir $$@)"
	$(CC) $$^ $(LDFLAGS) -o $$@

endef

define OXE_TEMPLATE

$(1)_ASM_SRC := $$(shell find $(1)/ -type f -name '*.s' 2>/dev/null | LC_ALL=C sort)
$(1)_CODA_SRC := $$(shell find $(1)/ -type f -name '*.coda' 2>/dev/null | LC_ALL=C sort)
$(1)_ASM_OBJ := $$(addprefix $$(BUILD)/frag/, $$($(1)_ASM_SRC:.s=.s.o))
$(1)_CODA_OBJ := $$(addprefix $$(BUILD)/frag/, $$($(1)_CODA_SRC:.coda=.coda.o))
$(1)_OBJ := $$($(1)_ASM_OBJ) $$($(1)_CODA_OBJ)

$(1): $$(BUILD)/$(1).oxe

$$(BUILD)/$(1).oxe: $$($(1)_OBJ) $(BUILD)/ld $(1)/$(1).ld $(CODAC)
	@mkdir -p "$$(dir $$@)"
	$(BUILD)/ld $$($(1)_OBJ) -o $$@ -T $(1)/$(1).ld

endef

$(foreach t,$(EXE_TARGETS),$(eval $(call EXE_TEMPLATE,$(t))))
$(foreach t,$(IMG_TARGETS),$(eval $(call OXE_TEMPLATE,$(t))))

TEST_SRC := $(shell find tests/ -type f -name '*.c' 2>/dev/null | LC_ALL=C sort)
TEST_OBJ := $(addprefix $(BUILD)/frag/,$(TEST_SRC:.c=.c.o))
TEST_EMU_OBJ := $(filter-out $(BUILD)/frag/emu/main.c.o,$(emu_OBJ))

-include $(TEST_OBJ:.o=.d)

$(BUILD)/test_runner: $(TEST_EMU_OBJ) $(TEST_OBJ) tests/tests.ld
	@mkdir -p "$(dir $@)"
	$(CC) $(TEST_EMU_OBJ) $(TEST_OBJ) $(LDFLAGS) -Wl,-T,tests/tests.ld -o $@

test: $(BUILD)/test_runner
	./$(BUILD)/test_runner