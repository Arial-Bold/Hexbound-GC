/* Reads every state the JavaScript wrote and writes it back: what crossplay relies on. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hb_core.h"
static HbState S;
int main(int argc, char **argv) {
	FILE *in = fopen(argv[1], "r"), *out = fopen(argv[2], "w");
	static char line[1 << 22]; hb_state_init(&S);
	while (fgets(line, sizeof line, in)) {
		size_t n = strlen(line); if (n && line[n - 1] == '\n') line[--n] = 0;
		if (!strncmp(line, "game ", 5)) { fprintf(out, "%s\n", line); continue; }
		int r = hb_state_from_json(&S, line, n);
		if (r) fprintf(stderr, "read error %d\n", r);
		size_t m; char *j = hb_state_to_json(&S, &m); fwrite(j, 1, m, out); fputc('\n', out); free(j);
	}
	return 0;
}
