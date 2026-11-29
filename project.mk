OUT_DIR += /$(SRC_PATH) /$(SRC_PATH)/common /$(SRC_PATH)/hal /$(SRC_PATH)/svc /$(SRC_PATH)/zb

OBJS += \
$(OUT_PATH)/$(SRC_PATH)/common/main.o \
$(OUT_PATH)/$(SRC_PATH)/app_main.o \
$(OUT_PATH)/$(SRC_PATH)/hal/hal_battery.o \
$(OUT_PATH)/$(SRC_PATH)/hal/hal_button.o \
$(OUT_PATH)/$(SRC_PATH)/hal/hal_led.o \
$(OUT_PATH)/$(SRC_PATH)/hal/hal_servo.o \
$(OUT_PATH)/$(SRC_PATH)/svc/svc_servo.o \
$(OUT_PATH)/$(SRC_PATH)/svc/svc_pm.o \
$(OUT_PATH)/$(SRC_PATH)/zb/zb_cluster.o \
$(OUT_PATH)/$(SRC_PATH)/zb/zb_network.o

$(OUT_PATH)/$(SRC_PATH)/%.o: $(SRC_PATH)/%.c | pre-build
	@echo 'Building file: $<'
	@$(CC) $(GCC_FLAGS) $(INCLUDE_PATHS) -c -o"$@" "$<"
