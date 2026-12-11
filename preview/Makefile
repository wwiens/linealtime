# Renders the UI on your computer with the same LVGL the firmware uses.
#   make && ./preview 885 && python3 topng.py out_*.raw
# The argument is the minute of day to set (885 = 2:45 PM).
LV=../managed_components/lvgl__lvgl
SRC=$(shell find $(LV)/src -name '*.c') $(wildcard ../main/*.c) $(wildcard ../main/fonts/*.c) host_main.c
SRC:=$(filter-out ../main/main.c ../main/storage_nvs.c ../main/net_time.c ../main/slide_esp.c ../main/cal_esp.c ../main/cp_update.c ../main/update_esp.c,$(SRC))
OBJ=$(patsubst %.c,build/%.o,$(subst ../,,$(SRC)))
CFLAGS=-O1 -I. -I$(LV) -I../main -DLV_CONF_INCLUDE_SIMPLE -Wall -Wno-unused-parameter -DCAL_FIXTURE='"caltest/sample.ics"' $(if $(wildcard ../main/face_gift.c),-DLINEALTIME_GIFT_FACE=1)
preview: $(OBJ)
	cc -o $@ $^ -lm
build/%.o: ../%.c
	@mkdir -p $(dir $@); cc $(CFLAGS) -c $< -o $@
build/%.o: %.c
	@mkdir -p $(dir $@); cc $(CFLAGS) -c $< -o $@
clean:
	rm -rf build preview out_*.raw out_*.png
