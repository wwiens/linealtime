#!/bin/sh
# Builds and runs the calendar reader's test (no board needed).
cd "$(dirname "$0")" && cc -O1 -Wall -Wextra -Wno-unused-parameter -I.. -I../../managed_components/lvgl__lvgl -I../../main \
  -DLV_CONF_INCLUDE_SIMPLE -o cal_test cal_test.c ../../main/cal.c && ./cal_test
