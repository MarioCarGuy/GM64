BUILD_DIR = build
SOURCE_DIR = src

include $(N64_INST)/include/n64.mk

N64_ROM_TITLE = "Garrys Mod 64"

OBJS = $(BUILD_DIR)/main.o

all: gm64.z64

gm64.z64: $(BUILD_DIR)/gm64.elf

$(BUILD_DIR)/gm64.elf: $(OBJS)

clean:
	rm -rf $(BUILD_DIR) *.z64

.PHONY: all clean

-include $(wildcard $(BUILD_DIR)/*.d)
