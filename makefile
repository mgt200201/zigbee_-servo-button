# ===========================================================================
# TLSR8258 Zigbee 舵机开关工程
#
#   make          编译（输出到 out/TLSR8258_servoButton.bin）
#   make clean    清理
#   make flash    通过串口烧录（需要 pyserial，端口见 DOWNLOAD_PORT）
#
# 依赖：TC32 工具链 + GNU make + Python 3
# ===========================================================================

PROJECT_NAME := TLSR8258_servoButton

# 使用 make flash 时的串口
DOWNLOAD_PORT ?= COM3

# TC32 工具链前缀（不含 -elf-gcc 后缀），按实际安装路径修改
COMPILE_PREFIX ?= C:/TelinkSDK/opt/tc32/bin/tc32

# TC32 的 cc1.exe 运行时需要 bin 目录下的 DLL，这里把工具链目录加入 PATH
TOOLCHAIN_BIN := $(subst /,\,$(dir $(COMPILE_PREFIX)))
export PATH := $(TOOLCHAIN_BIN);$(PATH)

# Windows 下强制使用 cmd.exe，避免 make 误用 PATH 里的 sh/bash
ifeq ($(OS),Windows_NT)
SHELL := cmd.exe
endif

AS      = $(COMPILE_PREFIX)-elf-as
CC      = $(COMPILE_PREFIX)-elf-gcc
LD      = $(COMPILE_PREFIX)-elf-ld
NM      = $(COMPILE_PREFIX)-elf-nm
OBJCOPY = $(COMPILE_PREFIX)-elf-objcopy
OBJDUMP = $(COMPILE_PREFIX)-elf-objdump
ARCH    = $(COMPILE_PREFIX)-elf-ar
SIZE    = $(COMPILE_PREFIX)-elf-size

ifeq ($(OS),Windows_NT)
PYTHON := python
else
PYTHON := python3
endif

LIBS := -lzb_ed -ldrivers_8258

DEVICE_TYPE = -DEND_DEVICE=1
MCU_TYPE = -DMCU_CORE_8258=1
BOOT_FLAG = -DMCU_CORE_8258 -DMCU_STARTUP_8258

SDK_PATH := ./tl_zigbee_sdk
SRC_PATH := ./src
OUT_PATH := ./out
MAKE_INCLUDES := ./make
TOOLS_PATH := ./tools

TL_CHECK = $(TOOLS_PATH)/tl_check_fw.py

INCLUDE_PATHS := \
-I$(SDK_PATH)/platform \
-I$(SDK_PATH)/proj/common \
-I$(SDK_PATH)/proj \
-I$(SDK_PATH)/zigbee/common/includes \
-I$(SDK_PATH)/zigbee/zbapi \
-I$(SDK_PATH)/zigbee/bdb/includes \
-I$(SDK_PATH)/zigbee/zcl \
-I$(SDK_PATH)/zigbee/ota \
-I$(SDK_PATH)/zbhci \
-I$(SRC_PATH) \
-I$(SRC_PATH)/include \
-I$(SRC_PATH)/common \
-I./common

LS_FLAGS := $(SDK_PATH)/platform/boot/8258/boot_8258.link

GCC_FLAGS := \
-MMD -MP \
-ffunction-sections \
-fdata-sections \
-Wall \
-O2 \
-fpack-struct \
-fshort-enums \
-finline-small-functions \
-std=gnu99 \
-fshort-wchar \
-fms-extensions

GCC_FLAGS += \
$(DEVICE_TYPE) \
$(MCU_TYPE)

OBJ_SRCS :=
S_SRCS :=
ASM_SRCS :=
C_SRCS :=
S_UPPER_SRCS :=
O_SRCS :=
FLASH_IMAGE :=
ELFS :=
OBJS :=
LST :=
SIZEDUMMY :=

# All the sources participating in the build are defined here
-include $(MAKE_INCLUDES)/zdo.mk
-include $(MAKE_INCLUDES)/zcl.mk
-include $(MAKE_INCLUDES)/ss.mk
-include $(MAKE_INCLUDES)/ota.mk
-include $(MAKE_INCLUDES)/mac.mk
-include $(MAKE_INCLUDES)/gp.mk
-include $(MAKE_INCLUDES)/common.mk
-include $(MAKE_INCLUDES)/bdb.mk
-include $(MAKE_INCLUDES)/aps.mk
-include $(MAKE_INCLUDES)/af.mk
-include $(MAKE_INCLUDES)/zbhci.mk
-include $(MAKE_INCLUDES)/proj.mk
-include $(MAKE_INCLUDES)/platformS.mk
-include $(MAKE_INCLUDES)/div_mod.mk
-include $(MAKE_INCLUDES)/platform.mk
-include ./project.mk

LST_FILE := $(OUT_PATH)/$(PROJECT_NAME).lst
BIN_FILE := $(OUT_PATH)/$(PROJECT_NAME).bin
ELF_FILE := $(OUT_PATH)/$(PROJECT_NAME).elf

SIZEDUMMY += sizedummy

# ===========================================================================
# Targets
# ===========================================================================
all: main-build

-include $(OBJS:.o=.d)

# 通过串口烧录（需要 pvvx TLSRPGM 兼容下载器 + pyserial）
flash: $(BIN_FILE)
	@$(PYTHON) $(TOOLS_PATH)/TlsrPgm.py -p$(DOWNLOAD_PORT) -z11 -a-100 -s -r we 0 $(BIN_FILE)

erase-flash:
	@$(PYTHON) $(TOOLS_PATH)/TlsrPgm.py -p$(DOWNLOAD_PORT) -z11 -a-100 -s ea

reset:
	@$(PYTHON) $(TOOLS_PATH)/TlsrPgm.py -p$(DOWNLOAD_PORT) -z11 -t50 -m

main-build: secondary-outputs

$(OBJS): | pre-build

$(ELF_FILE): $(OBJS) $(USER_OBJS)
	@echo 'Building target: $@'
	@echo 'Invoking: TC32 C Linker'
	$(LD) --gc-sections -L $(SDK_PATH)/zigbee/lib/tc32 -L $(SDK_PATH)/platform/lib -T $(LS_FLAGS) -o "$(ELF_FILE)" $(OBJS) $(USER_OBJS) $(LIBS)
	@echo 'Finished building target: $@'

$(LST_FILE): $(ELF_FILE)
	@echo 'Invoking: TC32 Create Extended Listing'
	$(OBJDUMP) -x -D -l -S $(ELF_FILE) > $(LST_FILE)
	@echo 'Finished building: $@'

$(BIN_FILE): $(ELF_FILE)
	@echo 'Create Flash image (binary format)'
	@$(OBJCOPY) -v -O binary $(ELF_FILE) $(BIN_FILE)
	@$(PYTHON) $(TL_CHECK) $(BIN_FILE)

sizedummy: $(ELF_FILE)
	@echo 'Invoking: Print Size'
	@$(SIZE) -t $(ELF_FILE)

secondary-outputs: $(BIN_FILE) $(LST_FILE) $(SIZEDUMMY)

# ===========================================================================
# 目录创建 / 清理（Windows 与类 Unix 分开处理）
# ===========================================================================
ifeq ($(OS),Windows_NT)

# 生成 “if not exist <dir> mkdir <dir>” 形式的命令
MKDIR_CMD = if not exist "$(subst /,\,$(1))" mkdir "$(subst /,\,$(1))"

pre-build:
	@$(call MKDIR_CMD,$(OUT_PATH))
	@$(foreach s,$(OUT_DIR),$(call MKDIR_CMD,$(OUT_PATH)$(s)) &) echo 'Create output directories done'

clean-project:
	-@if exist "$(subst /,\,$(ELF_FILE))" del /Q "$(subst /,\,$(ELF_FILE))"
	-@if exist "$(subst /,\,$(LST_FILE))" del /Q "$(subst /,\,$(LST_FILE))"
	-@if exist "$(subst /,\,$(BIN_FILE))" del /Q "$(subst /,\,$(BIN_FILE))"
	-@if exist "$(subst /,\,$(OUT_PATH))\*.zigbee" del /Q "$(subst /,\,$(OUT_PATH))\*.zigbee"

clean:
	-@if exist "$(subst /,\,$(OUT_PATH))" rmdir /S /Q "$(subst /,\,$(OUT_PATH))"
	-@if exist "*.zigbee" del /Q "*.zigbee"

else

pre-build:
	@mkdir -p $(OUT_PATH) $(foreach s,$(OUT_DIR),$(OUT_PATH)$(s))

clean-project:
	-@rm -f $(ELF_FILE) $(LST_FILE) $(BIN_FILE) $(OUT_PATH)/*.zigbee

clean:
	-@rm -rf $(OUT_PATH) *.zigbee

endif

.PHONY: all clean clean-project flash erase-flash reset sizedummy pre-build
.SECONDARY: main-build
