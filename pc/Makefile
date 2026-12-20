# (PC test builds) the GameCube program on a PC, with the GX emulator:  make -f pc/Makefile
LIBOGC2 ?= /home/claude/ref/libogc2
CC = gcc
CFLAGS = -O2 -g $(PROF) -DHW_DOL -ffp-contract=off -Ipc/include -Ipc/include/ogc -Ipc -Isource -Isource/net -Wall -Wno-unused -Wno-misleading-indentation
SRC = source/main.c source/ui.c source/game.c source/game_net.c source/netws.c source/board3d.c source/dice3d.c source/audio.c source/assets.c source/gfx.c source/ui_assets.c source/ui_buttons.c source/ui_font_display.c source/input.c source/settings.c \
      source/osk.c source/gckbd.c source/dolload.c source/net/storage_bg.c source/rules/hb_rules.c source/rules/hb_bots.c source/rules/hb_game.c source/rules/hb_json.c \
      source/rules/hb_data.c pc/gxemu.c pc/audio_pc.c pc/storage_pc.c pc/net_pc.c pc/testhost.c $(LIBOGC2)/libogc/gu.c
pc/testhost: $(SRC) $(wildcard source/*.h source/rules/*.h pc/*.h)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(PROF) -lm -lpthread
