/* Wren's arp, since 1.1: the OP-1 Field's, so every Wren plays the same one (Worn PK, 2026-12-28). 25 patterns by Found
 * OS's names and in its order, ten rates, one to four octaves, a gate and a hold. While it is on, the notes the pads begin
 * and end are keys pressed and let go here, so a strum's order is the order As Played keeps, and one of them sounds at a
 * time. Nothing here sends a note or reads a clock: render_vst.c asks for the next note when a step falls due.
 *
 * Copyright (C) 2026 Sample Found, under the PolyForm Shield License 1.0.0 like the rest of Wren for MPC (LICENSE.md).
 * Ported from op1f-dev's wren/arp.h, Sample Found's own code, on Worn PK's yes of 2026-12-28 to share it across every
 * version of Wren. Found OS's engine/arp.h is someone else's work, and none of it is here. */
#ifndef WREN_ARP_H
#define WREN_ARP_H
#include <stdint.h>
#include <string.h>

enum { ARP_PATTERNS = 25, ARP_RATES = 10, ARP_OCTAVES = 4, ARP_GATES = 20, ARP_KEYS = 16, ARP_SPAN = ARP_KEYS * ARP_OCTAVES };

static const char *const ARP_WORD[ARP_PATTERNS + 1] = {
    "Off", "Up", "Down", "Up Down", "Down Up", "Up Down Rpt", "Down Up Rpt", "Random", "Thumb Up", "Thumb Down",
    "Thumb Up Down", "Thumb Down Up", "Pinky Up", "Pinky Down", "Pinky Up Down", "Pinky Down Up", "Skip Up", "Skip Down",
    "Skip Up Down", "Skip Down Up", "Converge", "Diverge", "Converge Diverge", "Diverge Converge", "As Played",
    "As Played Reverse"};
static const char *const ARP_RATE_WORD[ARP_RATES] = {"1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "1/64", "1/64T"};
static const double ARP_A_QUARTER[ARP_RATES] = {1, 1.5, 2, 3, 4, 6, 8, 12, 16, 24};   /* steps in a quarter note */

/* ---- one time round a pattern ----
 * Places in the held notes, lowest first and stacked over the octaves, `span` of them. A pattern is a way there and a way
 * back: the first, the second, there and back, or back and there. Going both ways, a note at a turn plays once, or twice
 * for the two that repeat. A thumb plays the lowest note before each of the others, a pinky the highest after each. */
enum { ARP_PLAIN, ARP_THUMB, ARP_PINKY, ARP_SKIP, ARP_MEET, ARP_RANDOM, ARP_PLAYED };
static const struct { uint8_t way, legs, twice; } ARP_SHAPE[ARP_PATTERNS] = {   /* legs: 0 there, 1 back, 2 there and back, 3 back and there */
    {ARP_PLAIN, 0, 0}, {ARP_PLAIN, 1, 0}, {ARP_PLAIN, 2, 0}, {ARP_PLAIN, 3, 0}, {ARP_PLAIN, 2, 1}, {ARP_PLAIN, 3, 1}, {ARP_RANDOM, 0, 0},
    {ARP_THUMB, 0, 0}, {ARP_THUMB, 1, 0}, {ARP_THUMB, 2, 0}, {ARP_THUMB, 3, 0},
    {ARP_PINKY, 0, 0}, {ARP_PINKY, 1, 0}, {ARP_PINKY, 2, 0}, {ARP_PINKY, 3, 0},
    {ARP_SKIP, 0, 0}, {ARP_SKIP, 1, 0}, {ARP_SKIP, 2, 0}, {ARP_SKIP, 3, 0},
    {ARP_MEET, 0, 0}, {ARP_MEET, 1, 0}, {ARP_MEET, 2, 0}, {ARP_MEET, 3, 0}, {ARP_PLAYED, 0, 0}, {ARP_PLAYED, 1, 0}};

static int arp_there(int way, int span, uint8_t *to) {   /* span 2 or more; at most 126 places, for Skip */
    int n = 0;
    if (way == ARP_MEET) {
        for (int lo = 0, hi = span - 1; lo <= hi; lo++, hi--) {
            to[n++] = (uint8_t)lo;
            if (hi != lo) to[n++] = (uint8_t)hi;
        }
        return n;
    }
    if (way == ARP_SKIP && span > 2) {   /* two up, one back, until the top plays with every note heard */
        int at = 0;
        to[n++] = 0;
        for (int up = 1;; up = !up) {
            const int next = at + (up ? 2 : -1);
            if (next >= span || (at == span - 1 && n > 2)) return n;
            to[n++] = (uint8_t)next;
            at = next;
        }
    }
    for (int i = way == ARP_THUMB ? 1 : 0, end = way == ARP_PINKY ? span - 1 : span; i < end; i++) to[n++] = (uint8_t)i;
    return n;
}

/* Writes the round and says how long it is, 248 at most. 0 for Random and the two As Played, which have none. */
static int arp_round(int pattern, int span, uint8_t out[4 * ARP_SPAN]) {
    const int way = ARP_SHAPE[pattern].way, legs = ARP_SHAPE[pattern].legs;
    uint8_t go[2 * ARP_SPAN], back[2 * ARP_SPAN];
    if (span < 1 || way == ARP_RANDOM || way == ARP_PLAYED) return 0;
    if (span > ARP_SPAN) span = ARP_SPAN;
    if (span == 1) { out[0] = 0; return 1; }
    const int m = arp_there(way, span, go);
    for (int i = 0; i < m; i++) back[i] = way == ARP_SKIP ? (uint8_t)(span - 1 - go[i]) : go[m - 1 - i];
    const uint8_t *one = legs & 1 ? back : go, *two = legs & 1 ? go : back;
    int from = 0, to = legs & 2 ? m : 0, n = 0;
    if (to && !ARP_SHAPE[pattern].twice) {
        if (two[from] == one[m - 1]) from++;
        if (to > from && two[to - 1] == one[0]) to--;
    }
    for (int i = 0; i < m + to - from; i++) {
        if (way == ARP_THUMB) out[n++] = 0;
        out[n++] = i < m ? one[i] : two[from + i - m];
        if (way == ARP_PINKY) out[n++] = (uint8_t)(span - 1);
    }
    return n;
}

/* ---- the keys and the place in the pattern ---- */
typedef struct {
    struct { uint8_t note, vel, kept; } keys[ARP_KEYS];   /* in the order they were pressed. kept: let go, and held by Hold */
    uint8_t low[ARP_KEYS];                                /* which key is lowest, next and so on */
    int n, pattern, octaves, hold;                        /* octaves 1 to 4 */
    uint8_t round[4 * ARP_SPAN];
    int steps, round_span, round_pattern;
    uint32_t position, seed;
    int renew;                                            /* the next key lets go of the kept ones first */
} arp_t;

static void arp_init(arp_t *a) {
    memset(a, 0, sizeof *a);
    a->octaves = 1;
    a->round_span = a->round_pattern = -1;
    a->seed = 7;
}
static void arp_forget(arp_t *a) { a->n = 0; a->position = 0; a->renew = 0; }

static void arp_sort(arp_t *a) {
    for (int i = 0; i < a->n; i++) {
        int j = i;
        while (j > 0 && a->keys[a->low[j - 1]].note > a->keys[i].note) { a->low[j] = a->low[j - 1]; j--; }
        a->low[j] = (uint8_t)i;
    }
    if (!a->n) a->position = 0;
}
static void arp_drop(arp_t *a, int note) {   /* the key with this note, or every kept one for -1 */
    int to = 0;
    for (int i = 0; i < a->n; i++)
        if (note < 0 ? !a->keys[i].kept : a->keys[i].note != note) a->keys[to++] = a->keys[i];
    a->n = to;
    arp_sort(a);
}
static void arp_down(arp_t *a, int note, int vel) {
    if (a->renew) { a->renew = 0; arp_drop(a, -1); }
    int i = 0;
    while (i < a->n && a->keys[i].note != note) i++;
    if (i == ARP_KEYS) return;
    a->keys[i].note = (uint8_t)note;
    a->keys[i].vel = (uint8_t)vel;
    a->keys[i].kept = 0;
    if (i == a->n) { a->n++; arp_sort(a); }
}
static void arp_up(arp_t *a, int note, int truly) {   /* truly: an end is an end, Hold or not */
    if (!a->hold || truly) { arp_drop(a, note); return; }
    for (int i = 0; i < a->n; i++) if (a->keys[i].note == note) a->keys[i].kept = 1;
}
static void arp_hold(arp_t *a, int to) {
    if (a->hold && !to) { arp_drop(a, -1); a->renew = 0; }
    a->hold = to;
}

/* The next step's note, or -1 with no key held. */
static int arp_next(arp_t *a, int *vel) {
    if (!a->n) return -1;
    const int span = a->n * a->octaves, way = ARP_SHAPE[a->pattern].way;
    uint32_t place;
    if (way == ARP_RANDOM) {
        a->seed = a->seed * 1664525u + 1013904223u;
        place = (a->seed >> 8) % (uint32_t)span;
    } else if (way == ARP_PLAYED) {
        place = a->position % (uint32_t)span;
    } else {
        if (span != a->round_span || a->pattern != a->round_pattern) {
            a->steps = arp_round(a->pattern, span, a->round);
            a->round_span = span;
            a->round_pattern = a->pattern;
        }
        place = a->round[a->position % (uint32_t)a->steps];
    }
    a->position++;
    const int octave = (int)place / a->n, at = (int)place % a->n;
    const int k = way == ARP_PLAYED ? (ARP_SHAPE[a->pattern].legs ? a->n - 1 - at : at) : a->low[at];
    const int note = a->keys[k].note + 12 * octave;
    *vel = a->keys[k].vel;
    return note > 127 ? 127 : note;
}
#endif
