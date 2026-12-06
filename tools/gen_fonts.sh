#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Regenerates the large numeric fonts (clock, temperatures) from
# tools/Montserrat-Medium.ttf (from LVGL's scripts/built_in_font, OFL).
# Needs node; run from the project root.
set -e
for size in 48 96 180; do
  npx -y lv_font_conv --size "$size" --bpp 4 --format lvgl --no-compress \
    --font tools/Montserrat-Medium.ttf --symbols " %+-./0123456789:°" \
    --lv-include lvgl.h -o "src/ui/fonts/philo_num_$size.c"
done
