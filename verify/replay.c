/* Replays ref.js's recorded actions with the C rules and prints every committed state,
 * one JSON object per line ("game N" lines between games). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "hb_core.h"
#include "hb_game.h"

static uint32_t rs;
static double mulberry(void) {
	rs += 0x6D2B79F5u; uint32_t t = rs;
	t = (t ^ (t >> 15)) * (t | 1u);
	t ^= t + (t ^ (t >> 7)) * (t | 61u);
	return (double)((t ^ (t >> 14))) / 4294967296.0;
}
static FILE *out;
static void snap(HbState *s) { size_t n; char *j = hb_state_to_json(s, &n); fwrite(j, 1, n, out); fputc('\n', out); free(j); }
static HKey hex(const char *s) { int q, r; sscanf(s, "%d,%d", &q, &r); return HK(q, r); }
static HbState S;

int main(int argc, char **argv) {
	FILE *in = fopen(argc > 1 ? argv[1] : "ref.ev", "r");
	out = argc > 2 ? fopen(argv[2], "w") : stdout;
	if (!in || !out) return 1;
	snprintf(hb.myId, sizeof hb.myId, "gc");
	hb.now = 1700000000000.0; hb.random = mulberry; hb.local = 1;
	hb_on_commit = snap;
	hb_state_init(&S);
	char line[4096];
	while (fgets(line, sizeof line, in)) {
		line[strcspn(line, "\n")] = 0;
		char *tok[16]; int nt = 0;
		for (char *p = strtok(line, " "); p && nt < 16; p = strtok(NULL, " ")) tok[nt++] = p;
		if (!nt) continue;
		const char *c = tok[0];
		if (!strcmp(c, "game")) { rs = (uint32_t)atoi(tok[1]); fprintf(out, "game %s\n", tok[1]); continue; }
		if (!strcmp(c, "endgame")) continue;
		if (!strcmp(c, "create")) {
			int n = atoi(tok[1]); int8_t lv[HB_MAXP];
			for (int i = 0; i < n; i++) lv[i] = !strcmp(tok[7 + i], "human") ? LV_NONE : (int8_t)level_index(tok[7 + i]);
			int map = strcmp(tok[6], "random") ? prebuilt_index(tok[6]) : -1;
			hb_create_local(&S, n, atoi(tok[2]), lv, atoi(tok[3]), "", atoi(tok[4]), atoi(tok[5]), map);
		}
		else if (!strcmp(c, "pend")) act_pend_roll(&S);
		else if (!strcmp(c, "init")) act_roll_init(&S, atoi(tok[1]));
		else if (!strcmp(c, "bot")) bot_act_sync(&S, atoi(tok[1]));
		else if (!strcmp(c, "genmap")) act_genmap(&S, tok[1]);
		else if (!strcmp(c, "todraft")) act_to_draft(&S);
		else if (!strcmp(c, "pass")) act_pass(&S);
		else if (!strcmp(c, "pick")) act_pick(&S, card_index(tok[1]));
		else if (!strcmp(c, "place")) act_place(&S, tok[1], hex(tok[2]));
		else if (!strcmp(c, "ready")) act_ready(&S, atoi(tok[1]), 1);
		else if (!strcmp(c, "orders")) { int16_t o[4]; for (int i = 0; i < 4; i++) o[i] = (int16_t)card_index(tok[2 + i]); act_orders(&S, atoi(tok[1]), o); }
		else if (!strcmp(c, "card")) act_select_card(&S, card_index(tok[1]));
		else if (!strcmp(c, "move")) act_move(&S, tok[1], hex(tok[2]));
		else if (!strcmp(c, "attack")) act_attack(&S, tok[1], hex(tok[2]));
		else if (!strcmp(c, "end")) act_end_turn(&S);
		else fprintf(stderr, "unknown event %s\n", c);
	}
	return 0;
}
