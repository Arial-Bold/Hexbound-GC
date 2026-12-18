/* Hexbound Legends rules: the game state and every rule, translated from the PC game's
 * JavaScript (index.html) function by function. The state reads and writes the same JSON
 * the PC app keeps, so a GameCube can sit at the same table as PCs and Macs.
 *
 * Names follow the JavaScript where they can (moveOpts, doMove, diceAB ...), so the two
 * can be read side by side. verify/ runs both on the same seeded games and compares every
 * state they produce. */
#ifndef HB_CORE_H
#define HB_CORE_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "hb_data.h"

#define HB_MAXP     6
#define HB_RMAX     18
#define HB_GRID     (2 * HB_RMAX + 1)
#define HB_MAXHEX   1100
#define HB_MAXUNITS 640
#define HB_MAXARMY  64
#define HB_LOGN     60
#define HB_LOGLEN   400
#define HB_IDLEN    32
#define HB_NAMELEN  96
#define HB_MAXROWS  24
#define HB_MAXDICE  24
#define HB_MAXORDER 64

/* a hex key ("q,r" in the JavaScript), packed */
typedef int16_t HKey;
#define HK(q, r) ((HKey)(((q) + 64) << 7 | ((r) + 64)))
#define HQ(k) ((int)((k) >> 7) - 64)
#define HR(k) ((int)((k) & 127) - 64)
#define HNONE ((HKey)-1)

/* ---- an ordered hex -> value table, keeping JavaScript's key order ---- */
typedef struct {
	int n;
	HKey key[HB_MAXHEX];
	char val[HB_MAXHEX][12];       /* map: a column like "ddg" or "rrrt"; struct/deco: a kind name */
	int16_t at[HB_GRID][HB_GRID];  /* index of each hex in key[], or -1 */
} HexTab;
typedef struct {
	int n;
	HKey key[HB_MAXHEX];
	int8_t seat[HB_MAXHEX];
	int16_t at[HB_GRID][HB_GRID];
} ZoneTab;

typedef struct {
	char id[HB_IDLEN];
	int16_t card;
	int8_t o;
	double hp;       /* whole numbers in a real game; the brutal bot's look-ahead uses fractions */
	HKey k;          /* HNONE = not on the board (k:null) */
	char *extra;     /* JSON members this version doesn't know, kept as they came */
} Unit;

/* dice faces: 0 skull 'sk', 1 shield 'sh', 2 blank 'bl' */
typedef struct { int n; int8_t f[HB_MAXDICE]; } Dice;

typedef struct {
	char l[160];
	Dice a, d;
	char res[96];
	int8_t has_hit;     /* resolveHit rows carry blink, tid, w and rip */
	int8_t blink, rip;
	int16_t w;
	char tid[HB_IDLEN];
} RollRow;

typedef struct {
	int present;        /* 0 null/absent */
	double id;
	char t[160];
	int nrows; RollRow rows[HB_MAXROWS];
	int has_by; char by[HB_IDLEN];
	int ntg; char tg[HB_MAXDICE][HB_IDLEN]; int has_tg;
} Roll;

typedef struct {
	int present;
	double id;
	int init;           /* 1: faces are {n,c} initiative dice */
	Dice faces;
	int n20; int8_t seat20;
} Throw;

/* an order entry: a seat (newer rules) or {i: seat, m: marker} (classic) */
typedef struct { int8_t i, m; } OrdEnt;

typedef struct {
	int present;
	int nb; int8_t bucket[HB_MAXP][HB_MAXP]; int8_t blen[HB_MAXP];
	int bi;
	int ng; int8_t group[HB_MAXP];
	int8_t has_cur[HB_MAXP]; int16_t cur[HB_MAXP];
	int8_t has_hist[HB_MAXP]; int nhist[HB_MAXP]; int16_t hist[HB_MAXP][32];
	int tie;
} Init;

enum { TF_ROUND = 1, TF_STAGE = 2, TF_ORDERS = 4, TF_ORDER = 8, TF_IDX = 16, TF_SEAT = 32, TF_MARKER = 64,
       TF_CARD = 128, TF_ATTACKING = 256, TF_MOVED = 512, TF_ATK = 1024, TF_INIT = 2048 };
enum { ST_NONE, ST_ORDERS, ST_INIT, ST_PLAY };

typedef struct {
	int present;        /* s.turn is an object (else null) */
	int fl;             /* which fields exist */
	int round;
	int stage;
	int8_t has_orders[HB_MAXP]; int16_t orders[HB_MAXP][4];   /* markers 1,2,3,X -> card index or -1 */
	int norder; int order_obj; OrdEnt order[HB_MAXORDER];
	int idx, seat;
	int marker;          /* 0 = null */
	int card;            /* -1 = null */
	int attacking;
	uint8_t moved[HB_MAXUNITS];
	uint8_t atk[HB_MAXUNITS];
	Init init;
	char *extra;
} Turn;

typedef struct {
	int present;
	int kind;            /* 0 'leave', 1 'atk' */
	/* leave */
	char uid[HB_IDLEN]; HKey dest;
	int nsteps; HKey steps[64][2];
	int nstrikers; char strikers[16][HB_IDLEN];
	/* atk */
	char by[HB_IDLEN];
	int nlist; char list[16][HB_IDLEN];
	int i, melee;
	int nrows; RollRow rows[16];
	int A, D;
	int has_ar, has_dr; Dice ar, dr;   /* ar/dr null when has_* is 1 and n == -1 */
	int step;            /* 0 'atk', 1 'def' */
	double t0;
	int has_atkfields;
	char *extra;
} Pend;

enum { PH_LOBBY, PH_MAP, PH_DRAFT, PH_DEPLOY, PH_BATTLE, PH_OVER };
enum { LV_NONE = -1, LV_BEGINNER, LV_EASY, LV_NORMAL, LV_HARD, LV_BRUTAL };

typedef struct {
	int present;
	char id[64];
	char name[HB_NAMELEN];
	char *extra;
} Seat;

typedef struct {
	/* scalar fields: the has_* flags record whether the JSON had the key at all */
	double v, rev, born, updated;
	char code[16], host[64], w[64];
	int phase;
	int n, budget, R;
	char rules[16]; int has_rules;
	int manual; int has_manual;          /* manual: true/false */
	char turnOrder[16]; int has_turnOrder;
	Seat seats[HB_MAXP];
	HexTab map, strc, deco;
	int has_struct, has_deco;
	ZoneTab zones;
	int has_army; int8_t has_armyseat[HB_MAXP]; int narmy[HB_MAXP]; int16_t army[HB_MAXP][HB_MAXARMY];
	int nunits; Unit units[HB_MAXUNITS];
	int draft_present; int draft_step; int8_t draft_passed[HB_MAXP]; char *draft_extra;
	int deploy_present; int deploy_seat; int8_t deploy_ready[HB_MAXP]; int deploy_has_ready; char *deploy_extra;
	Turn turn;
	int nlog; char log[HB_LOGN][HB_LOGLEN];
	Roll roll; int has_roll;
	int winner; int has_winner;          /* winner: -2 = null */
	int has_bots; int8_t bots[HB_MAXP];  /* LV_NONE = no bot in that seat */
	char mapName[96]; int mapName_state; /* 0 absent, 1 null, 2 string */
	Pend pend; int has_pend;
	Throw lastThrow; int has_lastThrow;
	int ninit; int8_t initRank[HB_MAXP]; int has_initRank;
	char *extra;                         /* unknown top-level members, as JSON text */
} HbState;

/* ---- context: what the JavaScript keeps in globals ---- */
typedef struct {
	char myId[64];
	int local;            /* LOCAL */
	double now;           /* Date.now() */
	double (*random)(void); /* Math.random() */
	void (*on_wound_sel)(const char *uid); /* ui.sel cleared when the selected figure dies (UI hook) */
} HbCtx;
extern HbCtx hb;
extern int hb_R;          /* the global R */

/* ---- js-compatible helpers ---- */
double js_round(double x);
double js_hypot2(double a, double b);
typedef double (*JsCmp)(const void *a, const void *b, void *ctx);
void js_sort(void *base, int n, size_t sz, JsCmp cmp, void *ctx);
int rnd(int n);
const char *face_name(int f);

/* ---- helpers (HELPERS) ---- */
static inline int dist_qr(int aq, int ar, int bq, int br) {
	int a = aq - bq, b = ar - br, c = aq + ar - bq - br;
	return ((a < 0 ? -a : a) + (b < 0 ? -b : b) + (c < 0 ? -c : c)) / 2;
}
static inline int hdist(HKey a, HKey b) { return dist_qr(HQ(a), HR(a), HQ(b), HR(b)); }
int inBoard(int q, int r);
void ht_clear(HexTab *t);
int ht_find(const HexTab *t, HKey k);
const char *ht_get(const HexTab *t, HKey k);
void ht_set(HexTab *t, HKey k, const char *v);
void ht_del(HexTab *t, HKey k);
void zt_clear(ZoneTab *t);
int zt_get(const ZoneTab *t, HKey k);      /* -1 when absent */
void zt_set(ZoneTab *t, HKey k, int seat);
void zt_del(ZoneTab *t, HKey k);
int ground(const HbState *s, HKey k);
int topT(const HbState *s, HKey k);        /* 0 when no hex */
int hasTree(const HbState *s, HKey k);
const char *structAt(const HbState *s, HKey k);
int structIs(const HbState *s, HKey k, const char *t);
int unitAt(const HbState *s, HKey k);       /* index or -1 */
int unit_by_id(const HbState *s, const char *id);
static inline int has_ab(const HbState *s, const Unit *u, int a) { (void)s; return (hb_cards[u->card].abm >> a) & 1; }
static inline int cardHas(int c, int a) { return (hb_cards[c].abm >> a) & 1; }
int isBase(const HbState *s, const Unit *u);
void roll_dice(int n, Dice *out);
void hb_log(HbState *s, const char *fmt, ...);
const char *seatName(const HbState *s, int i);
int pts(const HbState *s, int seat);
int card_index(const char *id);
int level_index(const char *name);
extern const char *const hb_level_key[5], *const hb_level_name[5];
int classic(const HbState *s);
int maxRounds(const HbState *s);
int isBot(const HbState *s, int i);

/* ---- maps ---- */
void genMap(HbState *s, HexTab *m, const char *kind);
void genStruct(HbState *s, const char *kind, const HexTab *map, HexTab *st);
void autoZones(HbState *s, int need);
void growZone(HbState *s, int seat, int aq, int ar, int need);
int zoneAnchor(const HbState *s, int seat, int *q, int *r);
void normStruct(HbState *s);
int structOk(const HbState *s, HKey k, const char *t);
void applyPrebuilt(HbState *s, int id);
void dryZones(HbState *s);
int prebuilt_index(const char *id);
int board_size_index(int R);

/* ---- state & phases ---- */
void hb_state_init(HbState *s);
void hb_state_free(HbState *s);
void hb_state_copy(HbState *dst, const HbState *src);
void newState(HbState *s, const char *code, const char *host, int n, int budget, int R);
void commit_begin(HbState *s);
void commit_end(HbState *s);
void startDraft(HbState *s);
int draftSeat(const HbState *s);
int budgetFor(const HbState *s, int seat);
int canAfford(const HbState *s, int seat);
void normDraft(HbState *s);
void draftPick(HbState *s, int cid);
void draftPass(HbState *s);
void finishDraft(HbState *s);
int deploySeats(const HbState *s, int *out);
void nextDeploy(HbState *s);
void setReady(HbState *s, int seat, int on);
void autoDeploy(HbState *s, int seat);
void startBattle(HbState *s);
int aliveSeats(const HbState *s, int *out);
void newRound(HbState *s);
int cardsAlive(const HbState *s, int seat, int16_t *out);
int needOrders(const HbState *s, int *out);
void submitOrders(HbState *s, int seat, const int16_t ord[4]);
int keptOrder(const HbState *s, int *out);
void startOrderPlay(HbState *s, const int *ranked, int n);
int rollInit(HbState *s, int seat);
void endTurn(HbState *s);
void nextTurn(HbState *s);
void checkWin(HbState *s);
void endByPoints(HbState *s);
void raiseDead(HbState *s, int seat);

/* ---- movement & combat ---- */
typedef struct { HKey k; int16_t c10; int16_t p; } MoveNode;   /* c10: cost x10 (roads cost half) */
typedef struct {
	int n; MoveNode node[HB_MAXHEX];   /* `best`, in insertion order; node[0] is the start */
	int16_t at[HB_GRID][HB_GRID];
	int ndest; int16_t dest[HB_MAXHEX]; /* indexes into node[], in key order of `out` */
} MoveOpts;
void moveOpts(const HbState *s, int ui, MoveOpts *mo);
int pathTo(const MoveOpts *mo, HKey k, HKey *out);
int canHit(const HbState *s, const Unit *a, const Unit *t);
int atkLeft(const HbState *s, int ui);
/* targetsFor: up to n hexes, with what each means: 1 attack, 2 mend */
typedef struct { int n; HKey k[HB_MAXUNITS]; int8_t what[HB_MAXUNITS]; } Targets;
void targetsFor(const HbState *s, int ui, Targets *t);
void wound(HbState *s, int ui, int n, const char *why);
void diceAB(const HbState *s, const Unit *u, HKey uk, const Unit *t, HKey tk, int moved, int *A, int *D);
int doMove(HbState *s, const char *uid, HKey dest);           /* inside a commit */
int doAttack(HbState *s, const char *uid, HKey tk);
void finishMove(HbState *s, int ui, HKey dest, HKey (*steps)[2], int nsteps, RollRow *rows, int nrows, int nStrike);
void resolveHit(HbState *s, int ui, int ti, const Dice *ar, const Dice *dr, int melee, RollRow *row);
int manualOn(const HbState *s);
void pendSetup(HbState *s);
int pendRoller(const HbState *s);
void pendRoll(HbState *s);

/* ---- bots ---- */
void botDraftPick(HbState *s, int seat, int lvl, int *out);    /* -1 = pass */
void botDeploy(HbState *s, int seat);
typedef struct { HKey k; double sc; } Spot;
int bestSpot(const HbState *s, int ui, int lvl, Spot *out);
void botOrders(HbState *s, int seat, int lvl, int16_t out[4], int *ok);
int botPickCard(HbState *s, int seat, int lvl);
double attackScore(const HbState *s, const Unit *u, HKey uk, const Unit *t, int moved, int lvl);
double woundValue(const Unit *t);

/* ---- JSON ---- */
int hb_state_from_json(HbState *s, const char *json, size_t len);
char *hb_state_to_json(const HbState *s, size_t *len);   /* malloc'd */
/* reading any JSON (the network's messages) */
typedef struct HbJson HbJson;
HbJson *hbj_parse(const char *text, size_t len);   /* NULL if it isn't JSON */
void hbj_free(HbJson *v);
HbJson *hbj_get(const HbJson *obj, const char *key);
HbJson *hbj_at(const HbJson *arr, int i);
int hbj_len(const HbJson *arr_or_obj);
const char *hbj_key(const HbJson *obj, int i);
const char *hbj_str(const HbJson *v);              /* NULL if not a string */
double hbj_num(const HbJson *v, double dflt);
bool hbj_true(const HbJson *v);
bool hbj_null(const HbJson *v);
const char *hbj_raw(const HbJson *v, size_t *len); /* the value's own text */

#endif
