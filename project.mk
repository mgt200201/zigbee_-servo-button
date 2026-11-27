OUT_DIR += /$(SRC_PATH) /$(SRC_PATH)/common /$(SRC_PATH)/hal

OBJS += \
$(OUT_PATH)/$(SRC_PATH)/common/main.o \
$(OUT_PATH)/$(SRC_PATH)/app_main.o \
$(OUT_PATH)/$(SRC_PATH)/hal/hal_button.o \
$(OUT_PATH)/$(SRC_PATH)/hal/hal_servo.o

$(OUT_PATH)/$(SRC_PATH)/%.o: $(SRC_PATH)/%.c
	@echo 'Building file: $<'
	@$(CC) $(GCC_FLAGS) $(INCLUDE_PATHS) -c -o"$@" "$<"
