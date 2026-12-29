/* Offline test for Render: loads the plugin the way a host does and checks what the device cannot
 * tell us quickly. Built with -DHOST_TEST, which swaps the ALSA port for a recorder, and run under
 * ASan and UBSan by vst/build.sh before anything is built for the device.
 *
 * The chords themselves are held to render.html by tools/parity.py, chord for chord. This holds the
 * plugin to what it does with them:
 *   - every note on every pad is in the chosen key and scale, across every scale, key and genre, and
 *     E Dorian carries C sharp and never C natural;
 *   - the same knob positions give the same chords, in a fresh instance too; a Rows dial changes its
 *     own four pads and nothing else, steps through different rows, and wraps round when they run out;
 *   - a chord's size follows Size, and Bass adds a bass note or does not;
 *   - Genre moves Size and Bass to the genre's own and reports it, stops moving one once it has been
 *     set by hand, and never moves anything on a restore;
 *   - every parameter has a name and a display; a voicing step is render.html's padInvert, a full
 *     set of them is an octave, and the name says how far it has been moved;
 *   - a class change reaches MPC through audioMasterAutomate, at the middle of its frame's share, and a
 *     host's write to a class is answered with the plugin's own value;
 *   - the knobs read back exactly what was set, and a Q-Link touch is ignored and answered;
 *   - pads are read by the layout Learn took (C major from 48 here, the layout the One+ measured):
 *     every bank two octaves up or down reads right, the ambiguous corner pads follow the bank last
 *     seen, a release lets go of what its press started, and a black key plays nothing;
 *   - a pad press sends its chord at the pad's velocity, its release sends exactly those notes off, and
 *     two pads sharing a note only stop it when both let go;
 *   - Strum spaces the notes by render.html's gaps in the order Direction gives, Humanize stays inside
 *     render.html's bounds, a release mid-strum stops what sounds and lets what waits play for as long
 *     as the pad was held, and striking a pad again cancels what its last strike had waiting;
 *   - the plugin's own output coming back in is dropped rather than firing chords of its own, a real
 *     press on a note the last chord used is not mistaken for that echo, and a runaway burst is capped;
 *   - before Learn (0.6) nothing plays, and Key, Scale, the pads' names and Bank read blank and the
 *     bands are gray;
 *   - Learn (0.5, a button since 0.6): in every key and scale and in three registers, a sweep of pads 1
 *     to 8 plays nothing, sets Key and Scale and turns the button off, and then all sixteen pads read
 *     right and notes outside the layout play nothing; a press that is not the next pad up starts the
 *     sweep again; a sweep of a scale Render lacks, or one that does not span an octave, is refused and
 *     says why; turning Learn off mid-sweep goes back to playing; a learned layout follows the pad banks
 *     up and down and Bank shows pad 1's note there; a project restores its learned layout and never
 *     comes back listening;
 *   - Render versions (0.7), SUS, COLOR and FLIP:
 *       - the parameters are 0.6's fifty, unchanged in name, place, starting value and automation, then 0.7's;
 *       - with no version set every pad is exactly 0.6's (notes, names, bands, every display, a press), against 0.6's
 *         own build from git 17a3451, over 1,701 grids;
 *       - every version of every chord Render deals is versions.h's own result for that chord, and the true shape its
 *         name says, held against shapes written here (Found OS's render_versions(), ported), with its notes out of the
 *         key named after a middot and every name inside MPC's 23 bytes;
 *       - a tap steps the held pad and plays it again at its press velocity; past a family's last it goes back as
 *         dealt; another family starts at its first; with several held, the last pressed while held, else the first
 *         held; with none held nothing happens; a release keeps the version; the cells' looks follow;
 *       - a row's new take puts its own four back, Genre, Size, Bass and Deviation every pad, and nothing else does,
 *         a restore least of all, in either order;
 *       - a project saved with versions reopens on them, in index order and in reverse;
 *   - since 1.1: a row's new take puts its own voicings back and nothing else does; a new instance starts on Strum
 *     Tight; and the arp (see arp_all below).
 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <time.h>

typedef struct AEffect AEffect;
typedef intptr_t (*audioMasterCallback)(AEffect *, int32_t, int32_t, intptr_t, void *, float);
struct AEffect {
    int32_t magic;
    intptr_t (*dispatcher)(AEffect *, int32_t, int32_t, intptr_t, void *, float);
    void (*process)(AEffect *, float **, float **, int32_t);
    void (*setParameter)(AEffect *, int32_t, float);
    float (*getParameter)(AEffect *, int32_t);
    int32_t numPrograms, numParams, numInputs, numOutputs, flags;
    intptr_t resvd1, resvd2;
    int32_t initialDelay, realQualities, offQualities;
    float ioRatio;
    void *object, *user;
    int32_t uniqueID, version;
    void (*processReplacing)(AEffect *, float **, float **, int32_t);
    void (*processDoubleReplacing)(AEffect *, double **, double **, int32_t);
    char future[56];
};
typedef struct { int32_t type, byteSize, deltaFrames, flags; char data[16]; } VstEvent;
typedef struct {
    int32_t type, byteSize, deltaFrames, flags, noteLength, noteOffset;
    unsigned char midiData[4];
    char detune, noteOffVelocity, reserved1, reserved2;
} VstMidiEvent;
typedef struct { int32_t numEvents; intptr_t reserved; VstEvent *events[64]; } VstEvents;
typedef struct { int on, note, vel; unsigned long long at; } sent_t;

enum { effClose = 1, effGetParamDisplay = 7, effGetParamName = 8, effSetSampleRate = 10, effProcessEvents = 25 };
enum {
    P_ROW0 = 0, P_GENRE = 4, P_SIZE, P_DEV, P_BASS, P_HUM, P_STRUM, P_DIR, P_VL, P_SCALE, P_KEY, P_OCT,
    P_VOICE0 = 15, P_CLASS0 = 31, P_LEARN = 47, P_MAPROOT, P_MAPSCALE,
    /* since 0.7, appended: each pad's version, the SUS, COLOR and FLIP taps, and the three cells' looks */
    P_VER0 = 50, P_FAM0 = 66, P_CELL0 = 69,
    /* since 1.1, appended: the arp */
    P_ARP = 72, P_RATE, P_OCTS, P_GATE, P_HOLD, NPARAMS = 77, NPARAMS_10 = 72, NPARAMS_06 = 50
};
#define ROW_TAKES 20

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static struct { int index; float value; } g_auto[4096];
static int g_nauto;
/* MPC's own copy of one instance's values, which is what a project saves: what MPC last set, or what the plugin last
 * reported through audioMasterAutomate (MPC kept a touch's ignored 0.0 and saved it). */
static AEffect *g_watch;
static float g_mpc[128];
/* The host's clock, for the arp: NULL-like (0) until a test turns it on, as a host that keeps no time answers. */
static struct {
    double samplePos, sampleRate, nanoSeconds, ppqPos, tempo, barStartPos, cycleStartPos, cycleEndPos;
    int32_t timeSigNumerator, timeSigDenominator, smpteOffset, smpteFrameRate, samplesToNextClock, flags;
} g_time;
static int g_time_on, g_time_asked;
static intptr_t master(AEffect *e, int32_t op, int32_t idx, intptr_t v, void *p, float o) {
    (void)v; (void)p;
    if (op == 7) { g_time_asked++; return g_time_on ? (intptr_t)&g_time : 0; }
    if (op == 0 && g_nauto < 4096) { g_auto[g_nauto].index = idx; g_auto[g_nauto].value = o; g_nauto++; }
    if (op == 0 && e && e == g_watch && idx >= 0 && idx < 128) g_mpc[idx] = o;
    return 0;
}
static void mpc_set(AEffect *f, int i, float v) { f->setParameter(f, i, v); if (f == g_watch) g_mpc[i] = v; }

static AEffect *(*entry)(audioMasterCallback);
static int (*sent)(const sent_t **);
static void (*clear)(void);
static int (*notes_of)(AEffect *, int, uint8_t *);

static float *outs[2];
static void block(AEffect *e) { e->processReplacing(e, NULL, outs, 256); }
static void blocks(AEffect *e, int n) { for (int i = 0; i < n; i++) block(e); }

static const char *display(AEffect *e, int i) {
    static char ring[8][64];   /* a ring, so one failure message can quote several displays */
    static int k;
    char *t = ring[k++ % 8];
    memset(t, 0, 64);
    e->dispatcher(e, effGetParamDisplay, i, 0, t, 0);
    return t;
}

static float zone_mid(int z, int zones) { return (z + 0.5f) / zones; }
static float voicing(int steps) { return (50 + steps) / 100.0f; }   /* one click, 0.01, per inversion */
static const int PAD_NOTE[16] = {48, 50, 52, 53, 55, 57, 59, 60, 62, 64, 65, 67, 69, 71, 72, 74};   /* C major from 48, learned below */

/* The nine scales as intervals, the page's SCALES, so "in the scale" is checked against the music
 * rather than against the plugin's own table. */
static const int SCALE[9][7] = {{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10}, {0, 1, 3, 5, 7, 8, 10},
                                {0, 2, 4, 6, 7, 9, 11}, {0, 2, 4, 5, 7, 9, 10}, {0, 1, 3, 5, 6, 8, 10}, {0, 2, 3, 5, 7, 8, 11},
                                {0, 2, 3, 5, 7, 9, 11}};
static const int GENRE_SIZE[7] = {5, 5, 4, 4, 5, 3, 3}, GENRE_BASS[7] = {0, 2, 1, 1, 2, 1, 1}, GENRE_FLOOR[7] = {0, 0, 1, 1, 0, 0, 0};

static void midi(AEffect *e, int status, int note, int vel, int delta) {
    VstMidiEvent m = {1, sizeof m, delta, 0, 0, 0, {(unsigned char)status, (unsigned char)note, (unsigned char)vel, 0}, 0, 0, 0, 0};
    VstEvents ev = {1, 0, {(VstEvent *)&m}};
    e->dispatcher(e, effProcessEvents, 0, 0, &ev, 0);
}

/* The notes sent since the last clear, split into ons and offs, each list sorted. */
static int collect(int on, int *out) {
    const sent_t *s;
    int n = sent(&s), k = 0;
    for (int i = 0; i < n; i++)
        if (s[i].on == on) out[k++] = s[i].note;
    for (int i = 1; i < k; i++)
        for (int j = i; j > 0 && out[j] < out[j - 1]; j--) { int t = out[j]; out[j] = out[j - 1]; out[j - 1] = t; }
    return k;
}

/* A chord's distinct notes, sorted. */
static int distinct(const uint8_t *m, int n, int *out) {
    int k = 0;
    for (int i = 0; i < n; i++) {
        int dup = 0;
        for (int j = 0; j < k; j++) dup |= out[j] == m[i];
        if (!dup) out[k++] = m[i];
    }
    for (int i = 1; i < k; i++)
        for (int j = i; j > 0 && out[j] < out[j - 1]; j--) { int t = out[j]; out[j] = out[j - 1]; out[j - 1] = t; }
    return k;
}

static int in_scale(int note, int key, int scale) {
    int pc = ((note - key) % 12 + 12) % 12;
    for (int d = 0; d < 7; d++) if (SCALE[scale][d] == pc) return 1;
    return 0;
}

/* Every pad's every note in the key and scale; returns how many pads broke it. */
static int off_scale_pads(AEffect *e, int key, int scale, char *first, size_t len) {
    int bad = 0;
    for (int p = 0; p < 16; p++) {
        uint8_t m[8];
        int n = notes_of(e, p, m);
        for (int k = 0; k < n; k++)
            if (!in_scale(m[k], key, scale)) {
                if (!bad) snprintf(first, len, "A%02d %s note %d", p + 1, display(e, P_VOICE0 + p), m[k]);
                bad++;
                break;
            }
    }
    return bad;
}

typedef struct { uint8_t m[16][8]; int n[16]; char name[16][32]; } snap_t;
static void snapshot(AEffect *e, snap_t *s) {
    memset(s, 0, sizeof *s);
    for (int p = 0; p < 16; p++) {
        s->n[p] = notes_of(e, p, s->m[p]);
        snprintf(s->name[p], 32, "%s", display(e, P_VOICE0 + p));
    }
}
static int same_pad(const snap_t *a, const snap_t *b, int p) {
    return a->n[p] == b->n[p] && !memcmp(a->m[p], b->m[p], a->n[p]) && !strcmp(a->name[p], b->name[p]);
}

static void set(AEffect *e, int i, int z, int zones) { e->setParameter(e, i, zone_mid(z, zones)); }

/* ---- Learn's helpers ---- */
static const char *const NOTE[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const SCALE_NAME[9] = {"Major", "Natural minor", "Dorian", "Phrygian", "Lydian", "Mixolydian",
                                          "Locrian", "Harmonic minor", "Melodic minor"};

/* The note pad p sends in Pad Perform's Notes layout, pad 1 on `root`, in scale sc. */
static int pp_note(int root, int sc, int p) { return root + p / 7 * 12 + SCALE[sc][p % 7]; }

static int reported(int index, float value) {
    for (int k = 0; k < g_nauto; k++) if (g_auto[k].index == index && g_auto[k].value == value) return 1;
    return 0;
}

/* Press a note: does it send exactly pad p's chord? Then release and let it settle past the echo
 * guard's window and the burst cap's. */
static int plays_pad(AEffect *f, int note, int p) {
    uint8_t want[8];
    int nw = notes_of(f, p, want), d[8], nd = distinct(want, nw, d);
    clear();
    midi(f, 0x90, note, 90, 0);
    int on[64], k = collect(1, on), same = k == nd;
    for (int j = 0; j < k && same; j++) same = on[j] == d[j];
    midi(f, 0x80, note, 64, 0);
    blocks(f, 20);
    return same;
}

static int plays_nothing(AEffect *f, int note) {
    const sent_t *s;
    clear();
    midi(f, 0x90, note, 90, 0);
    int n = sent(&s);
    midi(f, 0x80, note, 64, 0);
    blocks(f, 20);
    return n == 0;
}

static void sweep(AEffect *f, const int *notes, int n) {
    for (int k = 0; k < n; k++) { midi(f, 0x90, notes[k], 100, 0); midi(f, 0x80, notes[k], 64, 0); }
}

/* Learn, as MPC drives it: the button pressed (exactly 1), pads 1 to 8 played, MPC's display poll
 * (the message side's clock) taking the layout, and a block for its reports. */
static void learn(AEffect *f, int root, int sc) {
    f->setParameter(f, P_LEARN, 1.0f);
    for (int k = 0; k < 8; k++) { midi(f, 0x90, pp_note(root, sc, k), 100, 0); midi(f, 0x80, pp_note(root, sc, k), 64, 0); }
    block(f);
    display(f, P_LEARN);
    block(f);
}

/* Bank's read-out for pad 1 on `note`, in MPC's names ("Pad 1: G#2", middle C as C3). */
static const char *bank_text(int note) {
    static char t[32];
    snprintf(t, sizeof t, "Pad 1: %s%d", NOTE[note % 12], note / 12 - 2);
    return t;
}

/* ==== Render versions (0.7) =====================================================================================
 * The engine and versions.h themselves, so a version the plugin plays can be held to versions.h's own result for the
 * chord the plugin dealt. Their unused functions are the engine's, not this test's. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "engine.h"
#include "versions.h"
#pragma GCC diagnostic pop

static int (*pad_info)(AEffect *, int, eng_chord_t *, eng_t *, uint8_t *);
static void (*set_versions)(AEffect *, const uint8_t *);
static const char MIDDOT[] = " \xc2\xb7 ";

static int code_of(AEffect *f, int p) { return (int)(f->getParameter(f, P_VER0 + p) * VER_CODES); }
static int frame_of(AEffect *f, int k) { return (int)(f->getParameter(f, P_CELL0 + k) * 16); }
static int cls_of(AEffect *f, int p) { return (int)(f->getParameter(f, P_CLASS0 + p) * 6); }
/* A cell's frames, as tools/make_art.py draws them: idle, held with n versions, playing step s of n. */
static int held_frame(int n) { return 1 + n; }
static int playing_frame(int n, int s) { static const int base[5] = {0, 6, 7, 9, 12}; return base[n] + s; }
static void tap(AEffect *f, int fam) { f->setParameter(f, P_FAM0 + fam, 1.0f); block(f); }

/* A new instance as a new project gets it (every value restored once), with C major from 48 learned and the chords
 * set on A natural minor, as the main test runs. */
static AEffect *fresh_learned(void) {
    AEffect *f = entry(master);
    f->dispatcher(f, effSetSampleRate, 0, 0, NULL, 44100.0f);
    for (int i = 0; i < NPARAMS; i++)
        if (i < P_CLASS0 || (i >= P_LEARN && i < P_CELL0)) f->setParameter(f, i, f->getParameter(f, i));
    blocks(f, 2);
    learn(f, 48, 0);
    set(f, P_KEY, 9, 12);
    set(f, P_SCALE, 1, 9);
    set(f, P_STRUM, 0, 5);   /* a block chord, so a press sends it all at once */
    blocks(f, 2);
    return f;
}

/* The shapes a version may be, written here and not read from versions.h: Found OS's render_versions() table. */
static const struct { const char *name; int n, iv[5]; } SHAPE[] = {
    {"sus2", 3, {0, 2, 7}}, {"sus4", 3, {0, 5, 7}}, {"7sus4", 4, {0, 5, 7, 10}}, {"9sus4", 5, {0, 2, 5, 7, 10}},
    {"m", 3, {0, 3, 7}}, {"m6", 4, {0, 3, 7, 9}}, {"madd9", 4, {0, 2, 3, 7}}, {"m7", 4, {0, 3, 7, 10}}, {"m9", 5, {0, 2, 3, 7, 10}},
    {"mMaj7", 4, {0, 3, 7, 11}}, {"mMaj9", 5, {0, 2, 3, 7, 11}},
    {"", 3, {0, 4, 7}}, {"6", 4, {0, 4, 7, 9}}, {"add9", 4, {0, 2, 4, 7}}, {"7", 4, {0, 4, 7, 10}}, {"9", 5, {0, 2, 4, 7, 10}},
    {"maj7", 4, {0, 4, 7, 11}}, {"maj9", 5, {0, 2, 4, 7, 11}}};
#define NSHAPE ((int)(sizeof SHAPE / sizeof SHAPE[0]))
static unsigned shape_mask(int s) { unsigned m = 0; for (int k = 0; k < SHAPE[s].n; k++) m |= 1u << SHAPE[s].iv[k]; return m; }
static int shape_named(const char *t) { for (int s = 0; s < NSHAPE; s++) if (!strcmp(SHAPE[s].name, t)) return s; return -1; }
static int among(unsigned mask, const char *const *names, int n) {
    for (int k = 0; k < n; k++) if (shape_mask(shape_named(names[k])) == mask) return 1;
    return 0;
}
static int pc_named(const char *t, size_t len) {
    for (int k = 0; k < 12; k++) if (strlen(NOTE[k]) == len && !strncmp(NOTE[k], t, len)) return k;
    return -1;
}

/* A pad's name read back: its root, its shape (SHAPE's index, -1 unknown), its slash bass (-1 none), and the notes it
 * names out of the key, a bit each (-1: a name that is no note, or one named twice). */
typedef struct { int root, shape, bass, outside; } named_t;
static named_t read_name(const char *full) {
    named_t r = {-1, -1, -1, 0};
    char t[64];
    snprintf(t, sizeof t, "%s", full);
    char *dot = strstr(t, MIDDOT);
    if (dot) {
        *dot = 0;
        for (char *at = dot + strlen(MIDDOT); *at && r.outside >= 0;) {
            char *sp = strchr(at, ' ');
            size_t len = sp ? (size_t)(sp - at) : strlen(at);
            int pc = pc_named(at, len);
            r.outside = pc < 0 || (r.outside >> pc & 1) ? -1 : r.outside | 1 << pc;
            at += len;
            if (*at) at++;
        }
    }
    char *sp = strchr(t, ' ');
    if (sp) *sp = 0;   /* a voicing's " +2" */
    char *slash = strchr(t, '/');
    if (slash) { *slash = 0; r.bass = pc_named(slash + 1, strlen(slash + 1)); }
    size_t letter = t[0] && t[1] == '#' ? 2 : 1;
    r.root = pc_named(t, letter);
    r.shape = !strcmp(t + letter, "m(add9)") ? shape_named("madd9") : shape_named(t + letter);   /* Render's own spelling */
    return r;
}

/* Every chord Render deals, in every scale, genre, size, bass and deviation, round the twelve keys and on every second or
 * third take, stepped through each version each family offers it (Found OS's render_versions(), ported):
 *   - the plugin plays exactly versions.h's own result for the chord it dealt: notes, name with its notes out of the key
 *     after a middot, band, and the version it says it plays; a step past a family's count plays the chord as dealt;
 *   - and, against the shapes written above rather than versions.h: each version the true shape its name says on the
 *     dealt chord's root, in its family, never the chord dealt and never twice in a family, the bass lowest and named
 *     after a slash when it isn't the root, the root and fifth Render placed where they were, exactly its notes out of
 *     the key named, and the band following the shape; COLOR offers four, SUS and FLIP four less the chord dealt;
 *   - every name fits the 23 bytes MPC is given and never ends inside a character. */
static void versions_every_chord(void) {
    AEffect *f = entry(master);
    f->dispatcher(f, effSetSampleRate, 0, 0, NULL, 44100.0f);
    f->setParameter(f, P_MAPROOT, zone_mid(49, 129));   /* C major from 48, as a restore puts it */
    f->setParameter(f, P_MAPSCALE, zone_mid(0, 9));
    static const char *const SUS[] = {"sus2", "sus4", "7sus4", "9sus4"}, *const MAJ[] = {"", "6", "7", "9"}, *const MIN[] = {"m", "m6", "m7", "m9"};
    long versions = 0, dealt_pads = 0, named_out = 0, in_place = 0, mismatch = 0, wrong = 0, fitted = 0, trimmed = 0;
    unsigned shapes_seen = 0;
    size_t longest = 0;
    char longest_name[64] = "", first_bad[256] = "";
    uint8_t zero[16] = {0};
#define BAD(...) do { wrong++; if (!first_bad[0]) snprintf(first_bad, sizeof first_bad, __VA_ARGS__); } while (0)
    for (int sc = 0; sc < 9; sc++)
    for (int ge = 0; ge < 7; ge++)
    for (int sz = 0; sz < 3; sz++)
    for (int bs = 0; bs < 3; bs++)
    for (int dv = 0; dv < 3; dv++) {
        int key = (sc * 5 + ge * 7 + sz) % 12;
        set(f, P_GENRE, ge, 7); set(f, P_SIZE, sz, 3); set(f, P_BASS, bs, 3); set(f, P_DEV, dv, 3);
        set(f, P_SCALE, sc, 9); set(f, P_KEY, key, 12);
        unsigned in_key = 0;
        for (int i = 0; i < 7; i++) in_key |= 1u << (key + SCALE[sc][i]) % 12;
        for (int take = 0; take < ROW_TAKES; take += ge % 2 ? 3 : 2) {
            for (int r = 0; r < 4; r++) set(f, P_ROW0 + r, take, ROW_TAKES);
            set_versions(f, zero);
            uint8_t dn[16][8];
            int dnn[16], dcls[16];
            char dname[16][32];
            for (int p = 0; p < 16; p++) {
                dnn[p] = notes_of(f, p, dn[p]);
                snprintf(dname[p], 32, "%s", display(f, P_VOICE0 + p));
                dcls[p] = cls_of(f, p);
                eng_chord_t d; eng_t en; uint8_t cnt[3];
                CHECK(pad_info(f, p, &d, &en, cnt) == 0, "a pad with no version set says it plays one");
                named_t nm = read_name(dname[p]);
                unsigned dm = 0;
                for (int k = bs ? 1 : 0; k < dnn[p]; k++) dm |= 1u << (dn[p][k] - nm.root + 120) % 12;
                int t3[3];
                build_chord(ENG_SCALE[sc], d.degree, 3, t3);
                int minor = t3[1] - t3[0] == 3;
                if (cnt[VER_COLOR] != 4 || cnt[VER_SUS] != 4 - among(dm, SUS, 4) || cnt[VER_FLIP] != 4 - among(dm, minor ? MAJ : MIN, 4) ||
                    strstr(dname[p], MIDDOT))
                    BAD("%s: offers SUS %d COLOR %d FLIP %d", dname[p], cnt[0], cnt[1], cnt[2]);
                dealt_pads++;
            }
            for (int fam = 0; fam < VER_FAMILIES; fam++) {
                unsigned fam_masks[16][VER_STEPS];   /* each pad's versions in this family so far */
                for (int step = 0; step < VER_STEPS; step++) {
                    uint8_t codes[16];
                    memset(codes, 1 + fam * VER_STEPS + step, sizeof codes);
                    set_versions(f, codes);
                    for (int p = 0; p < 16; p++) {
                        uint8_t m[8];
                        int n = notes_of(f, p, m), cls = cls_of(f, p);
                        const char *name = display(f, P_VOICE0 + p);
                        eng_chord_t d; eng_t en; uint8_t cnt[3];
                        int playing = pad_info(f, p, &d, &en, cnt);
                        size_t len = strlen(name);
                        if (len > longest) { longest = len; snprintf(longest_name, sizeof longest_name, "%s", name); }
                        if (len > 23 || (len && (unsigned char)name[len - 1] == 0xc2)) BAD("%s: %zu bytes", name, len);
                        /* versions.h's own result for the chord dealt */
                        const int8_t *scale = ENG_SCALE[en.scale];
                        int root = eng_mod(en.tonic + scale[d.degree % 7], 12), first = en.bass != BASS_OFF;
                        unsigned dealt = 0;
                        for (int k = first; k < d.n; k++) dealt |= 1u << eng_mod(d.midis[k] - root, 12);
                        ver_shape_t fs[VER_FAMILIES][VER_STEPS];
                        int count = ver_family(scale, d.degree, dealt, fam, fs[fam]);
                        if (count != cnt[fam]) BAD("%s: %d versions in family %d, versions.h says %d", dname[p], cnt[fam], fam, count);
                        if (step >= count) {   /* a family with fewer: the pad as dealt */
                            if (playing || n != dnn[p] || memcmp(m, dn[p], n) || strcmp(name, dname[p]) || cls != dcls[p])
                                BAD("%s: step %d of a family of %d is not the chord as dealt (%s)", dname[p], step + 1, count, name);
                            continue;
                        }
                        versions++;
                        int want[8], wn;
                        char wname[32], out[16], full[64];
                        wn = ver_voice(&d, first, scale, en.tonic, d.degree, &fs[fam][step], want, wname, sizeof wname);
                        ver_outside(want, wn, scale, en.tonic, root, out, sizeof out);
                        for (int k = 0; k < wn; k++) want[k] = want[k] < 0 ? 0 : want[k] > 127 ? 127 : want[k];
                        qsort(want, wn, sizeof *want, cmp_int);
                        /* the name with its notes out of the key, and past MPC's 23 bytes the last of those dropped, whole */
                        size_t keep = strlen(out);
                        while (keep && strlen(wname) + strlen(MIDDOT) + keep > 23) { while (keep && out[keep - 1] != ' ') keep--; if (keep) keep--; }
                        trimmed += keep < strlen(out);
                        snprintf(full, sizeof full, keep ? "%s%s%.*s" : "%s", wname, MIDDOT, (int)keep, out);
                        int same = n == wn && playing == 1 + fam * VER_STEPS + step && !strcmp(name, full) && cls == ver_class(&fs[fam][step]);
                        for (int k = 0; k < n && same; k++) same = m[k] == want[k];
                        if (!same) {
                            if (!mismatch) printf("  first version unlike versions.h's: family %d step %d of %s: \"%s\", wants \"%s\"\n", fam, step + 1, dname[p], name, full);
                            mismatch++;
                        }
                        /* and against the shapes written above */
                        named_t dnm = read_name(dname[p]), vn = read_name(name);
                        fam_masks[p][step] = ~0u;
                        if (vn.root != dnm.root || vn.root < 0 || vn.shape < 0 || vn.outside < 0) { BAD("%s: version reads \"%s\"", dname[p], name); continue; }
                        shapes_seen |= 1u << vn.shape;
                        int fb = bs ? 1 : 0;
                        unsigned got = 0, dm = 0;
                        for (int k = fb; k < n; k++) got |= 1u << (m[k] - vn.root + 120) % 12;
                        for (int k = fb; k < dnn[p]; k++) dm |= 1u << (dn[p][k] - dnm.root + 120) % 12;
                        if (n != SHAPE[vn.shape].n + fb || got != shape_mask(vn.shape)) BAD("%s: %s is not its shape", dname[p], name);
                        if (bs && (m[0] >= m[1] || (vn.bass >= 0) != (m[0] % 12 != vn.root) || (vn.bass >= 0 && vn.bass != m[0] % 12)))
                            BAD("%s: %s's bass %d", dname[p], name, m[0]);
                        if (!bs && vn.bass >= 0) BAD("%s: %s names a bass with Bass off", dname[p], name);
                        if (got == dm) BAD("%s: %s is the chord dealt", dname[p], name);
                        for (int s2 = 0; s2 < step; s2++) if (fam_masks[p][s2] == got) BAD("%s: %s twice in one family", dname[p], name);
                        fam_masks[p][step] = got;
                        int t3[3];
                        build_chord(ENG_SCALE[sc], d.degree, 3, t3);
                        int own = t3[1] - t3[0], sus = ((got >> 2 & 1) || (got >> 5 & 1)) && !(got >> 3 & 1) && !(got >> 4 & 1);
                        if ((fam == VER_SUS && !sus) || (fam == VER_COLOR && !(got >> own & 1)) || (fam == VER_FLIP && !(got >> (7 - own) & 1)))
                            BAD("%s: %s is not in family %d", dname[p], name, fam);
                        if (cls != (sus ? CL_SUS : got >> 3 & 1 ? CL_MIN : got >> 10 & 1 ? CL_DOM : CL_MAJ)) BAD("%s: %s's band %d", dname[p], name, cls);
                        int shift = 99;
                        for (int k = fb; k < dnn[p]; k++) {
                            int pc = (dn[p][k] - dnm.root + 120) % 12, there = 0;
                            if (pc != 0 && pc != 7) continue;
                            for (int j = fb; j < n; j++) {
                                int gap = m[j] - dn[p][k];
                                if (gap != 0 && abs(gap) != 12) continue;
                                if (shift == 99) shift = gap;
                                there |= gap == shift;
                            }
                            if (!there) BAD("%s: %s moved its root or fifth", dname[p], name);
                            in_place++;
                        }
                        unsigned outside = 0;
                        for (int k = 0; k < n; k++) if (!(in_key >> m[k] % 12 & 1)) outside |= 1u << m[k] % 12;
                        if (keep == strlen(out) ? (unsigned)vn.outside != outside : ((unsigned)vn.outside & ~outside) || !vn.outside)
                            BAD("%s: %s names %x out of the key, wants %x", dname[p], name, vn.outside, outside);
                        named_out += outside != 0;
                        /* the room a voicing would need on top: " -12", which no pad's range passes */
                        fitted += keep == strlen(out) && out[0] && strlen(wname) + 4 + strlen(MIDDOT) + strlen(out) > 23;
                    }
                }
            }
        }
    }
#undef BAD
    printf("  versions: %ld of %ld dealt pads, %ld naming notes out of the key, %d shapes, longest name %zu bytes (\"%s\"), "
           "%ld with a note out of the key left off to fit, %ld more a voicing's \" -12\" would crowd\n", versions, dealt_pads, named_out,
           __builtin_popcount(shapes_seen), longest, longest_name, trimmed, fitted);
    CHECK(!mismatch, "%ld versions differ from versions.h's own result", mismatch);
    CHECK(!wrong, "%ld version checks failed, first: %s", wrong, first_bad);
    CHECK(in_place > versions, "the root and fifth were held in place only %ld times over %ld versions", in_place, versions);
    CHECK(__builtin_popcount(shapes_seen) >= NSHAPE - 2, "only %d of the %d shapes came up", __builtin_popcount(shapes_seen), NSHAPE);
    CHECK(versions > 100000 && named_out > 1000, "the sweep is too small: %ld versions, %ld naming notes", versions, named_out);
    /* a voicing turns a version as it turns a dealt chord, and the version keeps its name */
    {
        set(f, P_GENRE, 3, 7); set(f, P_SIZE, 1, 3); set(f, P_BASS, 1, 3); set(f, P_DEV, 1, 3); set(f, P_SCALE, 1, 9); set(f, P_KEY, 9, 12);
        for (int r = 0; r < 4; r++) set(f, P_ROW0 + r, 0, ROW_TAKES);
        uint8_t codes[16] = {0};
        codes[1] = 1 + VER_SUS * VER_STEPS + 1;
        set_versions(f, codes);
        uint8_t flat[8], up[8];
        int nf = notes_of(f, 1, flat);
        char name[64];
        snprintf(name, sizeof name, "%s +2", display(f, P_VOICE0 + 1));
        f->setParameter(f, P_VOICE0 + 1, voicing(2));
        int nu = notes_of(f, 1, up);
        CHECK(nu == nf && up[nu - 1] > flat[nf - 1] && !strcmp(display(f, P_VOICE0 + 1), name), "a voicing on a version reads \"%s\", wants \"%s\"",
              display(f, P_VOICE0 + 1), name);
    }
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
}

/* Does the last batch of notes sent hold exactly these offs and these ons, every on at `vel` (0: any)? */
static int sent_exactly(const uint8_t *off, int noff, const uint8_t *on, int non, int vel) {
    int d[8], nd, got[64], k, ok = 1;
    nd = distinct(off, noff, d);
    k = collect(0, got);
    ok &= k == nd;
    for (int j = 0; j < k && ok; j++) ok = got[j] == d[j];
    nd = distinct(on, non, d);
    k = collect(1, got);
    ok &= k == nd;
    for (int j = 0; j < k && ok; j++) ok = got[j] == d[j];
    const sent_t *s;
    int n = sent(&s);
    for (int i = 0; i < n && vel; i++) ok &= !s[i].on || s[i].vel == vel;
    return ok;
}

/* The taps, as Found OS's B1 to B3 on its Chords page do them: with no pad held nothing changes; a held pad steps through
 * a family's versions, sounding each at once at its own press velocity, then back as dealt, then round again; another
 * family starts at its first; a release keeps the version; with several held, the last pressed while it is held, else
 * the first held. And the three cells' looks follow: idle, the held pad's counts, the step playing. */
static void versions_taps(void) {
    AEffect *f = fresh_learned();
    int ok = 1;
    eng_chord_t d; eng_t en; uint8_t cnt[3];
    /* no pad held: nothing changes, nothing sounds, and each button is put back to 0 for its next tap */
    clear();
    g_nauto = 0;
    for (int fam = 0; fam < 3; fam++) tap(f, fam);
    for (int p = 0; p < 16; p++) ok &= code_of(f, p) == 0;
    for (int fam = 0; fam < 3; fam++) ok &= reported(P_FAM0 + fam, 0.0f) && f->getParameter(f, P_FAM0 + fam) == 0.0f && frame_of(f, fam) == 0;
    CHECK(ok && sent(&(const sent_t *){0}) == 0, "a tap with no pad held changed or sent something");

    /* A14 held at 77: SUS steps it while it sounds */
    const int p = 13, vel = 77;
    uint8_t dealt[8], before[8], now[8];
    int nd = notes_of(f, p, dealt), nb = nd, nn;
    char dealt_name[32], held_name[32];
    snprintf(dealt_name, sizeof dealt_name, "%s", display(f, P_VOICE0 + p));
    memcpy(before, dealt, sizeof before);
    clear();
    midi(f, 0x90, PAD_NOTE[p], vel, 0);
    block(f);
    pad_info(f, p, &d, &en, cnt);
    CHECK(frame_of(f, 0) == held_frame(cnt[0]) && frame_of(f, 1) == held_frame(cnt[1]) && frame_of(f, 2) == held_frame(cnt[2]),
          "A14 held: cells %d %d %d, want %d %d %d", frame_of(f, 0), frame_of(f, 1), frame_of(f, 2), held_frame(cnt[0]), held_frame(cnt[1]), held_frame(cnt[2]));
    CHECK(cnt[0] >= 3 && cnt[1] == 4 && cnt[2] >= 3, "A14 (%s) offers %d %d %d", dealt_name, cnt[0], cnt[1], cnt[2]);
    for (int step = 0; step < cnt[0]; step++) {
        clear();
        g_nauto = 0;
        tap(f, 0);
        nn = notes_of(f, p, now);
        char want[16];
        snprintf(want, sizeof want, "SUS %d", step + 1);
        CHECK(code_of(f, p) == 1 + step && !strcmp(display(f, P_VER0 + p), want) && reported(P_VER0 + p, zone_mid(1 + step, VER_CODES)),
              "SUS tap %d: A14 on version %d (%s)", step + 1, code_of(f, p), display(f, P_VER0 + p));
        CHECK(sent_exactly(before, nb, now, nn, vel), "SUS tap %d did not stop the old chord and play the new one at the press's 77", step + 1);
        CHECK(frame_of(f, 0) == playing_frame(cnt[0], step) && frame_of(f, 1) == held_frame(cnt[1]) && frame_of(f, 2) == held_frame(cnt[2]),
              "SUS tap %d: cells %d %d %d", step + 1, frame_of(f, 0), frame_of(f, 1), frame_of(f, 2));
        CHECK(strcmp(display(f, P_VOICE0 + p), dealt_name), "SUS tap %d left the pad named %s", step + 1, dealt_name);
        memcpy(before, now, sizeof before);
        nb = nn;
    }
    /* past the last: as dealt, sounding at once; the next tap starts the family again */
    clear();
    tap(f, 0);
    nn = notes_of(f, p, now);
    CHECK(code_of(f, p) == 0 && nn == nd && !memcmp(now, dealt, nd) && !strcmp(display(f, P_VOICE0 + p), dealt_name) &&
          sent_exactly(before, nb, dealt, nd, vel) && frame_of(f, 0) == held_frame(cnt[0]),
          "past SUS's last, A14 is on %d, \"%s\"", code_of(f, p), display(f, P_VOICE0 + p));
    tap(f, 0);
    CHECK(code_of(f, p) == 1, "the tap after as dealt is on %d, wants SUS's first", code_of(f, p));
    /* another family goes to its first */
    tap(f, 1);
    CHECK(code_of(f, p) == 1 + VER_COLOR * VER_STEPS && frame_of(f, 1) == playing_frame(cnt[1], 0) && frame_of(f, 0) == held_frame(cnt[0]),
          "COLOR after SUS: A14 on %d, cells %d %d", code_of(f, p), frame_of(f, 0), frame_of(f, 1));
    /* MPC's button going back to 0 is no tap */
    f->setParameter(f, P_FAM0 + 1, 0.0f);
    block(f);
    CHECK(code_of(f, p) == 1 + VER_COLOR * VER_STEPS, "a 0 on COLOR stepped A14 to %d", code_of(f, p));
    /* let go: the pad keeps its version, the cells go idle, and its own notes stop */
    nb = notes_of(f, p, before);
    snprintf(held_name, sizeof held_name, "%s", display(f, P_VOICE0 + p));
    clear();
    midi(f, 0x80, PAD_NOTE[p], 64, 0);
    block(f);
    CHECK(sent_exactly(before, nb, NULL, 0, 0) && code_of(f, p) == 1 + VER_COLOR * VER_STEPS && !strcmp(display(f, P_VOICE0 + p), held_name) &&
          frame_of(f, 0) == 0 && frame_of(f, 1) == 0 && frame_of(f, 2) == 0, "let go: A14 on %d, \"%s\", cells %d %d %d",
          code_of(f, p), display(f, P_VOICE0 + p), frame_of(f, 0), frame_of(f, 1), frame_of(f, 2));
    clear();
    tap(f, 2);
    CHECK(code_of(f, p) == 1 + VER_COLOR * VER_STEPS && sent(&(const sent_t *){0}) == 0, "a tap after the release stepped A14");
    CHECK(plays_pad(f, PAD_NOTE[p], p), "A14 pressed again does not play its version");
    blocks(f, 20);

    /* several held: the last pressed while it is held, else the first held (the lowest pad) */
    midi(f, 0x90, PAD_NOTE[1], 90, 0);    /* A02 */
    midi(f, 0x90, PAD_NOTE[4], 90, 0);    /* A05, last */
    block(f);
    tap(f, 2);
    CHECK(code_of(f, 4) == 1 + VER_FLIP * VER_STEPS && code_of(f, 1) == 0, "A02 and A05 held: FLIP stepped A02 to %d, A05 to %d", code_of(f, 1), code_of(f, 4));
    midi(f, 0x80, PAD_NOTE[4], 64, 0);
    block(f);
    tap(f, 2);
    CHECK(code_of(f, 1) == 1 + VER_FLIP * VER_STEPS && code_of(f, 4) == 1 + VER_FLIP * VER_STEPS, "A05 let go: FLIP stepped A02 to %d", code_of(f, 1));
    midi(f, 0x90, PAD_NOTE[8], 90, 0);    /* A09 */
    midi(f, 0x90, PAD_NOTE[2], 90, 0);    /* A03, last */
    midi(f, 0x80, PAD_NOTE[2], 64, 0);    /* let go: A02 and A09 held, A03 pressed last */
    block(f);
    tap(f, 0);
    CHECK(code_of(f, 1) == 1 && code_of(f, 8) == 0 && code_of(f, 2) == 0, "A03 let go: SUS stepped A02 %d, A09 %d, A03 %d (wants A02, the first held)",
          code_of(f, 1), code_of(f, 8), code_of(f, 2));
    midi(f, 0x80, PAD_NOTE[1], 64, 0);
    midi(f, 0x80, PAD_NOTE[8], 64, 0);
    blocks(f, 20);

    /* with Strum, the new version is strummed from the press's own velocity */
    set(f, P_STRUM, 2, 5);
    blocks(f, 40);
    midi(f, 0x90, PAD_NOTE[5], 40, 0);    /* A06 */
    blocks(f, 60);
    clear();
    tap(f, 1);
    blocks(f, 60);
    {
        const sent_t *s;
        int n = sent(&s), ons = 0, velok = 1;
        for (int i = 0; i < n; i++) if (s[i].on) { ons++; velok &= s[i].vel >= 40 * 0.85 * 0.88 * 0.95 - 1 && s[i].vel <= 40 * 1.05 + 1; }
        CHECK(ons == notes_of(f, 5, now) && velok, "a strummed replay sent %d notes, velocities %s", ons, velok ? "fine" : "not the press's");
    }
    midi(f, 0x80, PAD_NOTE[5], 64, 0);
    set(f, P_STRUM, 0, 5);
    blocks(f, 40);
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
}

/* A voicing turned while its pad is held is heard at once: the old notes stop and the new ones start at the press's own
 * velocity. Only for the pad turned, only while it is held, and only when a note changes. */
static void voicing_heard_while_held(void) {
    AEffect *f = fresh_learned();
    const sent_t *s;
    uint8_t before[8], now[8];
    int nb, nn;
    midi(f, 0x90, PAD_NOTE[1], 61, 0);    /* A02, then A05 last */
    midi(f, 0x90, PAD_NOTE[4], 90, 0);
    block(f);
    /* A02 alone moves, up and down, A05 sounding on */
    static const int step[] = {1, 2, 1, 0, -1};
    uint8_t other[8];
    int no = notes_of(f, 4, other);
    for (int k = 0; k < 5; k++) {
        nb = notes_of(f, 1, before);
        clear();
        f->setParameter(f, P_VOICE0 + 1, voicing(step[k]));
        block(f);
        nn = notes_of(f, 1, now);
        CHECK(nb != nn || memcmp(before, now, nn), "A02's voicing %d changed no note", step[k]);
        /* every new note struck at 61, and nothing struck that is not A02's */
        int n = sent(&s), ons = 0, ok = 1;
        for (int i = 0; i < n; i++) if (s[i].on) { ons++; ok &= s[i].vel == 61 && memchr(now, s[i].note, nn) != NULL; }
        CHECK(ons == nn && ok, "A02 held, voicing %d: %d notes struck, wants its %d at 61", step[k], ons, nn);
        /* each old note stops, unless A05 holds it too or it was struck again */
        for (int j = 0; j < nb; j++) {
            int off = 0;
            for (int i = 0; i < n; i++) off |= !s[i].on && s[i].note == before[j];
            CHECK(off || memchr(other, before[j], no), "voicing %d left note %d sounding", step[k], before[j]);
        }
    }
    /* A05 was pressed last, and turning A02 has not changed that: a tap still steps A05 */
    tap(f, 0);
    CHECK(code_of(f, 4) == 1 && code_of(f, 1) == 0, "after A02's voicing, SUS stepped A02 to %d, A05 to %d", code_of(f, 1), code_of(f, 4));
    /* another pad, not held: silent */
    clear();
    f->setParameter(f, P_VOICE0 + 7, voicing(3));
    block(f);
    CHECK(sent(&s) == 0, "a voicing turned on a pad not held sent something");
    /* a fast spin, a click a block, is not cut as an echo: the pad still sounds, on the last voicing */
    for (int k = 1; k <= 40; k++) { f->setParameter(f, P_VOICE0 + 1, voicing(k % 8)); clear(); block(f); }
    nn = notes_of(f, 1, now);
    { int n = sent(&s), ons = 0; for (int i = 0; i < n; i++) ons += s[i].on; CHECK(ons == nn, "a fast spin ended with %d notes struck, wants %d", ons, nn); }
    /* past the playable range: no note changes, nothing is struck again */
    f->setParameter(f, P_VOICE0 + 1, voicing(48));
    block(f);
    clear();
    f->setParameter(f, P_VOICE0 + 1, voicing(49));
    block(f);
    CHECK(sent(&s) == 0, "a click past the range struck the chord again");
    /* let go of both: every note struck since the start has its off, so nothing hangs */
    nb = notes_of(f, 1, before);
    clear();
    midi(f, 0x80, PAD_NOTE[4], 64, 0);
    midi(f, 0x80, PAD_NOTE[1], 64, 0);
    block(f);
    { int n = sent(&s); for (int j = 0; j < nb; j++) { int off = 0; for (int i = 0; i < n; i++) off |= !s[i].on && s[i].note == before[j]; CHECK(off, "let go: note %d hangs", before[j]); } }
    /* and with the pad up it waits for the next press */
    clear();
    f->setParameter(f, P_VOICE0 + 1, voicing(1));
    block(f);
    CHECK(sent(&s) == 0, "a voicing turned after the release sent something");
    nn = notes_of(f, 1, now);   /* a doubled bass note is struck twice, so this counts as sent, unlike plays_pad */
    clear();
    midi(f, 0x90, PAD_NOTE[1], 90, 0);
    { int got[64], k = collect(1, got), ok = k == nn; for (int j = 0; j < k && ok; j++) ok = got[j] == now[j]; CHECK(ok, "A02 pressed again does not play its new voicing"); }
    midi(f, 0x80, PAD_NOTE[1], 64, 0);
    blocks(f, 20);
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
}

/* The first tap counts on a project saved on 0.6 (the critic's probe, 2026-12-15): Akai's host contract restores only
 * what a project saved, so a 0.6 project writes parameters 0 to 49 and never SUS, COLOR or FLIP. fresh_learned() writes
 * every value once, which MPC never does, and hid a first-write guard that ate the user's first tap on each cell. Learn,
 * hold A14, tap each family once: every tap must step, and the cells' looks must be reported to MPC, not only set.
 * Not a fresh instance with no writes at all: there 0.6's own code never learns (Learn's first-write guard), which is
 * 0.6's behavior and Worn PK's call, and whether MPC writes anything to a new instance is device-tests.md's question. */
static void versions_first_tap(void) {
    {   const int as06 = 1;   /* the case, named in the messages */
        AEffect *f = entry(master);
        f->dispatcher(f, effSetSampleRate, 0, 0, NULL, 44100.0f);
        for (int i = 0; i < NPARAMS_06; i++) if (i < P_CLASS0 || i >= P_LEARN) f->setParameter(f, i, f->getParameter(f, i));
        blocks(f, 2);
        learn(f, 48, 0);
        set(f, P_KEY, 9, 12);
        set(f, P_SCALE, 1, 9);
        set(f, P_STRUM, 0, 5);
        blocks(f, 2);
        const int p = 13;
        eng_chord_t d; eng_t en; uint8_t cnt[3];
        clear();
        g_nauto = 0;
        midi(f, 0x90, PAD_NOTE[p], 90, 0);
        block(f);
        pad_info(f, p, &d, &en, cnt);
        display(f, P_CELL0);   /* MPC's display poll, the message side's clock, sends the reports */
        int looks = 1;
        for (int k = 0; k < 3; k++) looks &= frame_of(f, k) == held_frame(cnt[k]) && reported(P_CELL0 + k, f->getParameter(f, P_CELL0 + k));
        CHECK(looks, "%s: A14 held, the cells' looks were not reported to MPC (%d %d %d)", as06 ? "a 0.6 project" : "a fresh instance",
              frame_of(f, 0), frame_of(f, 1), frame_of(f, 2));
        tap(f, 0);
        CHECK(code_of(f, p) == 1, "%s: the first SUS tap left A14 on %d", as06 ? "a 0.6 project" : "a fresh instance", code_of(f, p));
        tap(f, 1);
        CHECK(code_of(f, p) == 1 + VER_COLOR * VER_STEPS, "%s: the first COLOR tap left A14 on %d", as06 ? "a 0.6 project" : "a fresh instance", code_of(f, p));
        g_nauto = 0;
        tap(f, 2);
        CHECK(code_of(f, p) == 1 + VER_FLIP * VER_STEPS, "%s: the first FLIP tap left A14 on %d", as06 ? "a 0.6 project" : "a fresh instance", code_of(f, p));
        display(f, P_CELL0);
        CHECK(frame_of(f, 2) == playing_frame(cnt[2], 0) && reported(P_CELL0 + 2, f->getParameter(f, P_CELL0 + 2)),
              "%s: FLIP playing, its cell's look was not reported to MPC", as06 ? "a 0.6 project" : "a fresh instance");
        midi(f, 0x80, PAD_NOTE[p], 64, 0);
        blocks(f, 40);
        f->dispatcher(f, effClose, 0, 0, NULL, 0);
    }
}

/* Since 1.1.1: a project reopened as MPC OS 3.11.0 does it (its log, read from an MPC One+ on 2026-12-29). MPC writes only
 * the values that differ from a new instance's, by index, then sets parameter 0 to its far end and back. A dial at its
 * starting place gets no value from the project, so its first is a false end: until 1.1.0 the way back cleared pads. */
static AEffect *reopen_diff(const float *saved, int nudge) {
    AEffect *f = entry(master);
    f->dispatcher(f, effSetSampleRate, 0, 0, NULL, 44100.0f);
    for (int i = 0; i < NPARAMS; i++)
        if ((i < P_CLASS0 || (i >= P_LEARN && i < P_CELL0) || i >= P_CELL0 + 3) && saved[i] != f->getParameter(f, i)) f->setParameter(f, i, saved[i]);
    if (nudge) {
        float v = f->getParameter(f, 0);
        f->setParameter(f, 0, v < 0.5f ? 1.0f : 0.0f);
        f->setParameter(f, 0, v);
    }
    blocks(f, 2);
    return f;
}
static int kept_all(AEffect *f, const float *saved, char names[16][32]) {
    int ok = 1;
    for (int i = 0; i < NPARAMS; i++)
        if (i < P_CLASS0 || i == P_MAPROOT || i == P_MAPSCALE || (i >= P_VER0 && i < P_FAM0) || i >= P_CELL0 + 3)
            ok &= fabsf(f->getParameter(f, i) - saved[i]) < 1e-6f;
    for (int p = 0; p < 16; p++) ok &= !strcmp(display(f, P_VOICE0 + p), names[p]);
    return ok;
}
static void reopened_as_mpc_does(void) {
    for (int moved = 0; moved < 256; moved++) {   /* any mix of the first eight dials moved, the rest where they start */
        AEffect *f = entry(master);
        f->dispatcher(f, effSetSampleRate, 0, 0, NULL, 44100.0f);
        blocks(f, 2);
        learn(f, 48, 0);
        for (int i = 0; i < 8; i++) if (moved >> i & 1) { f->setParameter(f, i, 0.3f); f->setParameter(f, i, i < 4 ? 0.63f : 0.9f); }
        for (int p = 0; p < 16; p++) { f->setParameter(f, P_VER0 + p, zone_mid(1 + p % 12, VER_CODES)); f->setParameter(f, P_VOICE0 + p, voicing(1 + p % 3)); }
        blocks(f, 2);
        float saved[NPARAMS];
        char names[16][32];
        for (int i = 0; i < NPARAMS; i++) saved[i] = f->getParameter(f, i);
        for (int p = 0; p < 16; p++) snprintf(names[p], sizeof names[p], "%s", display(f, P_VOICE0 + p));
        f->dispatcher(f, effClose, 0, 0, NULL, 0);
        AEffect *g = reopen_diff(saved, 1);
        CHECK(kept_all(g, saved, names), "reopened as MPC does, dials moved %02x: something was lost", moved);
        g->dispatcher(g, effClose, 0, 0, NULL, 0);
        if (moved & 1 && moved != 255) continue;
        for (int i = 0; i < P_VOICE0; i++) for (int to = 0; to < 2; to++) {   /* a Q-Link's touch, the dial's first value or not */
            AEffect *h = reopen_diff(saved, 0);
            float v = h->getParameter(h, i);
            h->setParameter(h, i, to);
            h->setParameter(h, i, v);
            block(h);
            CHECK(kept_all(h, saved, names), "dials moved %02x, control %d touched at %d after reopening: something was lost", moved, i, to);
            h->dispatcher(h, effClose, 0, 0, NULL, 0);
        }
    }
    /* A touch, then a turn: inside the same zone nothing goes, into another the row does, as any real turn. */
    float start[NPARAMS];
    AEffect *f = entry(master);
    for (int i = 0; i < NPARAMS; i++) start[i] = f->getParameter(f, i);
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
    for (int p = 0; p < 16; p++) { start[P_VER0 + p] = zone_mid(1 + p % 12, VER_CODES); start[P_VOICE0 + p] = voicing(1 + p % 3); }
    f = reopen_diff(start, 0);
    f->setParameter(f, P_ROW0, 1.0f);
    f->setParameter(f, P_ROW0, 0.035f);
    CHECK(code_of(f, 12) == 1 && f->getParameter(f, P_VOICE0 + 12) == voicing(1), "a touch and a click inside the first take cleared the row");
    f->setParameter(f, P_ROW0, 0.08f);
    CHECK(code_of(f, 12) == 0 && f->getParameter(f, P_VOICE0 + 12) == 0.5f && code_of(f, 11) == 12, "a real turn after a touch did not clear its row, or cleared another");
    f->setParameter(f, P_ROW0 + 1, 1.0f);
    f->setParameter(f, P_ROW0 + 1, 0.08f);
    CHECK(code_of(f, 8) == 0 && code_of(f, 7) == 8, "a touch and a turn to another take did not clear its row, or cleared another");
    /* The same end twice is one false end. A turn elsewhere ends the memory of it: going back to the start is then a turn. */
    f->setParameter(f, P_ROW0 + 2, 1.0f);
    f->setParameter(f, P_ROW0 + 2, 1.0f);
    f->setParameter(f, P_ROW0 + 2, start[P_ROW0 + 2]);
    CHECK(code_of(f, 7) == 8, "an end sent twice cleared its row");
    f->setParameter(f, P_ROW0 + 3, 1.0f);
    f->setParameter(f, P_ROW0 + 3, 0.5f);
    f->setParameter(f, P_VER0, zone_mid(1, VER_CODES));
    f->setParameter(f, P_ROW0 + 3, start[P_ROW0 + 3]);
    CHECK(code_of(f, 0) == 0, "a turn back to the start, after a false end and a turn away, did not clear its row");
    f->setParameter(f, P_VER0, zone_mid(1, VER_CODES));
    /* A touch on Size or Bass doesn't count as setting it by hand: Genre still moves both. */
    {
        AEffect *g = reopen_diff(start, 0);
        for (int i = P_SIZE; i <= P_BASS; i += P_BASS - P_SIZE) { float v = g->getParameter(g, i); g->setParameter(g, i, 1.0f); g->setParameter(g, i, v); }
        int moved = 0;
        for (int z = 0; z < 7; z++) { float a = g->getParameter(g, P_SIZE), b = g->getParameter(g, P_BASS); g->setParameter(g, P_GENRE, zone_mid(z, 7)); moved |= (a != g->getParameter(g, P_SIZE)) | (b != g->getParameter(g, P_BASS)) << 1; }
        CHECK(moved == 3, "after a touch on Size and Bass, Genre moved only %d of them (bits)", moved);
        g->dispatcher(g, effClose, 0, 0, NULL, 0);
    }
    /* A project's own 1.0 stays, and a later move back to the start is a real one. */
    f->setParameter(f, P_GENRE, 1.0f);
    CHECK(f->getParameter(f, P_GENRE) == 1.0f && code_of(f, 0) == 1, "a restored 1.0 was not kept, or cleared the pads");
    struct timespec wait = {1, 100000000};
    nanosleep(&wait, NULL);
    f->setParameter(f, P_GENRE, 0.5f);
    CHECK(code_of(f, 0) == 0, "Genre moved from a restored 1.0 back to its start kept the old versions");
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
}

/* What puts versions back, and what does not: a row's new take puts its own four back; Genre, Size, Bass and Deviation
 * put every pad back; everything else keeps them, a Q-Link touch and MPC's nudge of parameter 0 included; and a
 * restore never puts them back, whatever order MPC restores in. */
static void versions_resets(void) {
    AEffect *f = fresh_learned();
    float code_val[16];
    for (int p = 0; p < 16; p++) code_val[p] = zone_mid(1 + p % 12, VER_CODES);
#define SET_ALL() for (int p = 0; p < 16; p++) f->setParameter(f, P_VER0 + p, code_val[p])
#define KEPT(from, n) ({ int k_ = 1; for (int p = from; p < from + n; p++) k_ &= code_of(f, p) == 1 + p % 12; k_; })
#define CLEARED(from, n) ({ int c_ = 1; for (int p = from; p < from + n; p++) c_ &= code_of(f, p) == 0; c_; })
    SET_ALL();
    CHECK(KEPT(0, 16), "versions written by MPC were not taken");
    static const int keep[] = {P_HUM, P_STRUM, P_DIR, P_VL, P_OCT, P_KEY, P_SCALE};
    for (unsigned k = 0; k < sizeof keep / sizeof keep[0]; k++) {
        int i = keep[k], zones = i == P_HUM || i == P_STRUM || i == P_DIR ? 5 : i == P_VL ? 2 : i == P_OCT ? 3 : i == P_KEY ? 12 : 9;
        int z = (int)(f->getParameter(f, i) * zones);
        set(f, i, (z + 1) % zones, zones);
        CHECK(KEPT(0, 16), "param %d put versions back", i);
        set(f, i, z, zones);
    }
    f->setParameter(f, P_VOICE0 + 6, voicing(2));
    CHECK(KEPT(0, 16), "a voicing put versions back");
#define VOICED(from, n) ({ int v_ = 1; for (int p = from; p < from + n; p++) v_ &= f->getParameter(f, P_VOICE0 + p) == voicing(1 + p % 3); v_; })
#define ALL_VOICED() for (int p = 0; p < 16; p++) f->setParameter(f, P_VOICE0 + p, voicing(1 + p % 3))
    ALL_VOICED();
    f->setParameter(f, P_ROW0, 1.0f);                           /* a Q-Link touch */
    f->setParameter(f, P_ROW0, f->getParameter(f, P_ROW0));     /* MPC's nudge: parameter 0's own value written back */
    CHECK(KEPT(0, 16), "a touch or a nudge of the top Rows dial put versions back");
    CHECK(VOICED(0, 16), "a touch or a nudge of the top Rows dial put voicings back");
    for (int r = 0; r < 4; r++) {
        int h = 3 - r, z = (int)(f->getParameter(f, P_ROW0 + r) * ROW_TAKES);
        SET_ALL();
        ALL_VOICED();
        g_nauto = 0;
        set(f, P_ROW0 + r, (z + 1) % ROW_TAKES, ROW_TAKES);
        block(f);
        int sent_back = 1;
        for (int p = h * 4; p < h * 4 + 4; p++) sent_back &= reported(P_VER0 + p, zone_mid(0, VER_CODES));
        /* since 1.1 its voicings go back too, and MPC is told */
        int back = 1;
        for (int p = h * 4; p < h * 4 + 4; p++) back &= f->getParameter(f, P_VOICE0 + p) == 0.5f && reported(P_VOICE0 + p, 0.5f) && !strpbrk(display(f, P_VOICE0 + p), "+-");
        CHECK(back && VOICED(0, h * 4) && VOICED(h * 4 + 4, 12 - h * 4), "Row %d's new take: its voicings back %d, others kept %d", r + 1, back,
              VOICED(0, h * 4) && VOICED(h * 4 + 4, 12 - h * 4));
        CHECK(CLEARED(h * 4, 4) && KEPT(0, h * 4) && KEPT(h * 4 + 4, 12 - h * 4) && sent_back, "Row %d's new take: versions %d %d %d %d, others kept %d",
              r + 1, code_of(f, h * 4), code_of(f, h * 4 + 1), code_of(f, h * 4 + 2), code_of(f, h * 4 + 3), KEPT(0, h * 4) && KEPT(h * 4 + 4, 12 - h * 4));
    }
    static const int every[] = {P_GENRE, P_SIZE, P_BASS, P_DEV};
    ALL_VOICED();
    for (int k = 0; k < 4; k++) {
        int i = every[k], zones = i == P_GENRE ? 7 : 3, z = (int)(f->getParameter(f, i) * zones);
        SET_ALL();
        set(f, i, (z + 1) % zones, zones);
        CHECK(CLEARED(0, 16), "param %d left a version on", i);
        CHECK(VOICED(0, 16), "param %d put a voicing back", i);
    }
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
    /* a restore: versions first, then the controls that would put them back, each a first value */
    for (int order = 0; order < 2; order++) {
        AEffect *h = entry(master);
        h->dispatcher(h, effSetSampleRate, 0, 0, NULL, 44100.0f);
        static const int ctl[] = {P_GENRE, P_SIZE, P_BASS, P_DEV, P_ROW0, P_ROW0 + 1, P_ROW0 + 2, P_ROW0 + 3};
        if (order) for (int k = 0; k < 8; k++) h->setParameter(h, ctl[k], zone_mid(ctl[k] == P_GENRE ? 1 : ctl[k] < P_GENRE ? 5 : 2, ctl[k] == P_GENRE ? 7 : ctl[k] < P_GENRE ? ROW_TAKES : 3));
        for (int p = 0; p < 16; p++) { h->setParameter(h, P_VER0 + p, code_val[p]); h->setParameter(h, P_VOICE0 + p, voicing(1 + p % 3)); }
        if (!order) for (int k = 0; k < 8; k++) h->setParameter(h, ctl[k], zone_mid(ctl[k] == P_GENRE ? 1 : ctl[k] < P_GENRE ? 5 : 2, ctl[k] == P_GENRE ? 7 : ctl[k] < P_GENRE ? ROW_TAKES : 3));
        int kept = 1;
        for (int p = 0; p < 16; p++) kept &= code_of(h, p) == 1 + p % 12 && h->getParameter(h, P_VOICE0 + p) == voicing(1 + p % 3);
        CHECK(kept, "a restore %s the versions and voicings put them back", order ? "with the controls before" : "with the controls after");
        h->dispatcher(h, effClose, 0, 0, NULL, 0);
    }
#undef SET_ALL
#undef KEPT
#undef CLEARED
#undef VOICED
#undef ALL_VOICED
}

/* Saved and reopened: MPC keeps each parameter's value and sends it back, in index order or any other, and every pad
 * comes back on its version with the same notes, name and band; a cell's look and a tap are not restored as such. */
static void versions_saved(void) {
    AEffect *f = fresh_learned();
    block(f);
    g_watch = f;
    for (int i = 0; i < NPARAMS; i++) g_mpc[i] = f->getParameter(f, i);   /* MPC's copy so far, the restore's */
    mpc_set(f, P_GENRE, zone_mid(4, 7)); mpc_set(f, P_SIZE, zone_mid(2, 3)); mpc_set(f, P_BASS, zone_mid(2, 3)); mpc_set(f, P_DEV, zone_mid(2, 3));
    for (int r = 0; r < 4; r++) mpc_set(f, P_ROW0 + r, zone_mid(3 + 2 * r, ROW_TAKES));
    mpc_set(f, P_VOICE0 + 3, voicing(2));
    for (int p = 0; p < 16; p += 2) mpc_set(f, P_VER0 + p, zone_mid((p * 5) % 13, VER_CODES));
    midi(f, 0x90, PAD_NOTE[7], 99, 0);    /* A08 held, two FLIP taps, each a press MPC's button sends */
    block(f);
    mpc_set(f, P_FAM0 + 2, 1.0f); block(f);
    mpc_set(f, P_FAM0 + 2, 1.0f); block(f);
    midi(f, 0x80, PAD_NOTE[7], 64, 0);
    blocks(f, 20);
    CHECK(code_of(f, 7) == 2 + VER_FLIP * VER_STEPS, "A08 is on %d after two FLIP taps", code_of(f, 7));
    float val[NPARAMS];
    for (int i = 0; i < NPARAMS; i++) val[i] = g_mpc[i];   /* what MPC saves */
    g_watch = NULL;
    CHECK(val[P_FAM0 + 2] == 0.0f, "MPC would save FLIP's button pressed (%f)", val[P_FAM0 + 2]);
    snap_t want;
    snapshot(f, &want);
    for (int order = 0; order < 2; order++) {
        AEffect *h = entry(master);
        h->dispatcher(h, effSetSampleRate, 0, 0, NULL, 44100.0f);
        for (int k = 0; k < NPARAMS; k++) { int i = order ? NPARAMS - 1 - k : k; h->setParameter(h, i, val[i]); }
        block(h);
        snap_t got;
        snapshot(h, &got);
        int same = 1;
        for (int p = 0; p < 16; p++) same &= same_pad(&want, &got, p) && code_of(h, p) == code_of(f, p) && cls_of(h, p) == cls_of(f, p);
        CHECK(same, "reopened in %s order, the pads differ", order ? "reverse" : "index");
        int idle = 1;
        for (int k = 0; k < 3; k++) idle &= frame_of(h, k) == 0 && h->getParameter(h, P_FAM0 + k) == 0.0f;
        CHECK(idle, "reopened, a cell or a tap is not at rest");
        h->dispatcher(h, effClose, 0, 0, NULL, 0);
    }
    /* a tap restored as pressed is put back and steps nothing, a pad held or not */
    {
        AEffect *h = fresh_learned();
        AEffect *k = entry(master);
        k->dispatcher(k, effSetSampleRate, 0, 0, NULL, 44100.0f);
        g_nauto = 0;
        k->setParameter(k, P_FAM0, 1.0f);
        block(k);
        int none = 1;
        for (int p = 0; p < 16; p++) none &= code_of(k, p) == 0;
        CHECK(none && reported(P_FAM0, 0.0f) && k->getParameter(k, P_FAM0) == 0.0f, "a restored tap stepped a pad or stayed pressed");
        /* and a cell's look written by MPC is answered with the plugin's own */
        g_nauto = 0;
        h->setParameter(h, P_CELL0 + 1, 0.9f);
        block(h);
        CHECK(frame_of(h, 1) == 0 && reported(P_CELL0 + 1, (0 + 0.5f) / 16), "a host write to a cell's look was taken");
        k->dispatcher(k, effClose, 0, 0, NULL, 0);
        h->dispatcher(h, effClose, 0, 0, NULL, 0);
    }
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
}

/* 0.6's fifty parameters by index, as a project saved on 0.6 holds them. */
static void versions_indices(void *old) {
    static const char *const NAME06[NPARAMS_06] = {
        "Row A13-16", "Row A09-12", "Row A05-08", "Row A01-04", "Genre", "Size", "Deviation", "Bass", "Humanize", "Strum",
        "Direction", "Voice-lead", "Scale", "Key", "Octave"};
    AEffect *f = entry(master);
    int ok = f->numParams == NPARAMS;
    for (int i = 0; i < NPARAMS; i++) {
        char t[64] = {0}, w[64];
        f->dispatcher(f, effGetParamName, i, 0, t, 0);
        if (i < 15) snprintf(w, sizeof w, "%s", NAME06[i]);
        else if (i < P_CLASS0) snprintf(w, sizeof w, "A%02d Voicing", i - P_VOICE0 + 1);
        else if (i < P_LEARN) snprintf(w, sizeof w, "A%02d Class", i - P_CLASS0 + 1);
        else if (i < P_VER0) snprintf(w, sizeof w, "%s", i == P_LEARN ? "Learn" : i == P_MAPROOT ? "Bank" : "Learned Scale");
        else if (i < P_FAM0) snprintf(w, sizeof w, "A%02d Version", i - P_VER0 + 1);
        else if (i < P_CELL0) snprintf(w, sizeof w, "%s", (const char *[]){"SUS", "COLOR", "FLIP"}[i - P_FAM0]);
        else if (i < P_ARP) snprintf(w, sizeof w, "%s Cell", (const char *[]){"SUS", "COLOR", "FLIP"}[i - P_CELL0]);
        else snprintf(w, sizeof w, "Arp %s", (const char *[]){"Pattern", "Rate", "Octaves", "Gate", "Hold"}[i - P_ARP]);
        if (strcmp(t, w)) { ok = 0; printf("  param %d is \"%s\", wants \"%s\"\n", i, t, w); }
    }
    CHECK(ok, "the parameters are not 0.6's fifty followed by 0.7's and 1.1's");
    if (old) {
        AEffect *(*old_entry)(audioMasterCallback) = (AEffect * (*)(audioMasterCallback)) dlsym(old, "VSTPluginMain");
        AEffect *o = old_entry(master);
        int same = o->numParams == NPARAMS_06;
        for (int i = 0; i < NPARAMS_06; i++) {
            char a[64] = {0}, b[64] = {0};
            o->dispatcher(o, effGetParamName, i, 0, a, 0);
            f->dispatcher(f, effGetParamName, i, 0, b, 0);
            /* Strum starts at Tight since 1.1, on a new instance only: a project brings its own back */
            same &= !strcmp(a, b) && (i == P_STRUM ? f->getParameter(f, i) == zone_mid(1, 5) : o->getParameter(o, i) == f->getParameter(f, i)) &&
                    !!o->dispatcher(o, 26, i, 0, NULL, 0) == !!f->dispatcher(f, 26, i, 0, NULL, 0);   /* effCanBeAutomated */
        }
        CHECK(same, "0.6's fifty parameters differ in name, starting value or automation");
        o->dispatcher(o, effClose, 0, 0, NULL, 0);
    }
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
}

/* With no version set, 0.7 is 0.6: the same knobs give the same notes, names, bands and displays on every pad, over
 * every scale, genre, size, bass and deviation with keys, octaves, Voice-lead, takes and voicings varied, and a press
 * sends the same notes. `old` is 0.6's own offline build (git 17a3451), which vst/build.sh makes; without it the check
 * is skipped and says so. */
static void versions_none_is_06(void *old) {
    if (!old) { printf("  0.6 comparison skipped: no 0.6 build given\n"); return; }
    AEffect *(*old_entry)(audioMasterCallback) = (AEffect * (*)(audioMasterCallback)) dlsym(old, "VSTPluginMain");
    int (*old_notes)(AEffect *, int, uint8_t *) = (int (*)(AEffect *, int, uint8_t *))dlsym(old, "rn_test_notes");
    int (*old_sent)(const sent_t **) = (int (*)(const sent_t **))dlsym(old, "rn_test_sent");
    void (*old_clear)(void) = (void (*)(void))dlsym(old, "rn_test_clear");
    if (!old_entry || !old_notes || !old_sent || !old_clear) { CHECK(0, "0.6's build lacks its test exports"); return; }
    AEffect *a = old_entry(master), *b = entry(master);
    AEffect *both[2] = {a, b};
    for (int k = 0; k < 2; k++) {
        AEffect *x = both[k];
        x->dispatcher(x, effSetSampleRate, 0, 0, NULL, 44100.0f);
        for (int i = 0; i < NPARAMS_06; i++) if (i < P_CLASS0 || i >= P_LEARN) x->setParameter(x, i, x->getParameter(x, i));
        set(x, P_STRUM, 0, 5);
        x->setParameter(x, P_MAPROOT, zone_mid(49, 129));
        x->setParameter(x, P_MAPSCALE, zone_mid(0, 9));
    }
    long grids = 0, differ = 0;
    char first[256] = "";
    for (int sc = 0; sc < 9; sc++)
    for (int ge = 0; ge < 7; ge++)
    for (int sz = 0; sz < 3; sz++)
    for (int bs = 0; bs < 3; bs++)
    for (int dv = 0; dv < 3; dv++) {
        for (int k = 0; k < 2; k++) {
            AEffect *x = both[k];
            set(x, P_GENRE, ge, 7); set(x, P_SIZE, sz, 3); set(x, P_BASS, bs, 3); set(x, P_DEV, dv, 3);
            set(x, P_SCALE, sc, 9); set(x, P_KEY, (sc * 5 + ge * 7 + sz) % 12, 12);
            set(x, P_VL, (sc + ge) % 2, 2); set(x, P_OCT, (ge + sz + dv) % 3, 3);
            for (int r = 0; r < 4; r++) set(x, P_ROW0 + r, (sc + ge + 3 * r + bs + dv) % ROW_TAKES, ROW_TAKES);
            for (int p = 0; p < 16; p += 5) x->setParameter(x, P_VOICE0 + p, voicing((p + sc + ge) % 9 - 4));
        }
        grids++;
        int bad = 0;
        for (int p = 0; p < 16 && !bad; p++) {
            uint8_t ma[8] = {0}, mb[8] = {0};
            int na = old_notes(a, p, ma), nb = notes_of(b, p, mb);
            bad = na != nb || memcmp(ma, mb, sizeof ma) || a->getParameter(a, P_CLASS0 + p) != b->getParameter(b, P_CLASS0 + p);
            if (bad && !first[0])
                snprintf(first, sizeof first, "A%02d: %s, %d notes, band %.3f against 0.6's %s, %d notes, band %.3f", p + 1, display(b, P_VOICE0 + p), nb,
                         b->getParameter(b, P_CLASS0 + p), display(a, P_VOICE0 + p), na, a->getParameter(a, P_CLASS0 + p));
        }
        for (int i = 0; i < NPARAMS_06 && !bad; i++) {
            bad = strcmp(display(a, i), display(b, i)) != 0;
            if (bad && !first[0]) snprintf(first, sizeof first, "param %d reads \"%s\" against 0.6's \"%s\"", i, display(b, i), display(a, i));
        }
        differ += bad;
    }
    /* presses, Strum and Humanize off so neither draws a random number */
    int presses_same = 1;
    for (int k = 0; k < 2; k++) blocks(both[k], 20);
    for (int p = 0; p < 16; p++) {
        const sent_t *sa, *sb;
        old_clear(); clear();
        midi(a, 0x90, PAD_NOTE[p], 60 + p, 0); midi(b, 0x90, PAD_NOTE[p], 60 + p, 0);
        block(a); block(b);
        midi(a, 0x80, PAD_NOTE[p], 64, 0); midi(b, 0x80, PAD_NOTE[p], 64, 0);
        blocks(a, 20); blocks(b, 20);
        int na = old_sent(&sa), nb = sent(&sb);
        presses_same &= na == nb && na > 0;
        for (int i = 0; i < na && i < nb && presses_same; i++)
            presses_same = sa[i].on == sb[i].on && sa[i].note == sb[i].note && sa[i].vel == sb[i].vel && sa[i].at == sb[i].at;
    }
    printf("  no version against 0.6: %ld grids, %ld differ\n", grids, differ);
    CHECK(!differ, "%ld of %ld grids differ from 0.6 with no version set, first %s", differ, grids, first);
    CHECK(presses_same, "a press sends something other than 0.6 sends");
    a->dispatcher(a, effClose, 0, 0, NULL, 0);
    b->dispatcher(b, effClose, 0, 0, NULL, 0);
}

/* ==== The arp (1.1) =============================================================================================
 * arp.h itself is held to the notes Found OS and the Field play (arp_cases.h); the plugin to when they play. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "arp.h"
#pragma GCC diagnostic pop
#include "arp_cases.h"

static void arp_patterns(void) {
    for (int c = 0; c < 3; c++)
        for (int m = 0; m < ARP_PATTERNS; m++) {
            arp_t a;
            arp_init(&a);
            a.pattern = m;
            a.octaves = ARP_CASES[c].octaves;
            for (int k = 0; k < 5; k++) if (ARP_CASES[c].pressed[k]) arp_down(&a, ARP_CASES[c].pressed[k], 100);
            int bad = -1, vel;
            for (int k = 0; k < 32 && bad < 0; k++) if (arp_next(&a, &vel) != ARP_CASES[c].runs[m][k]) bad = k;
            CHECK(bad < 0, "%s, chord %d: note %d is not the Field's", ARP_WORD[m + 1], c, bad);
        }
    for (int m = 0; m < ARP_PATTERNS; m++)
        for (int span = 1; span <= ARP_SPAN; span++) {
            uint8_t r[4 * ARP_SPAN], heard[ARP_SPAN] = {0};
            int n = arp_round(m, span, r), all = 1;
            if (m == 6 || m > 22) { CHECK(!n, "%s has a round", ARP_WORD[m + 1]); continue; }
            for (int k = 0; k < n; k++) if (r[k] < span) heard[r[k]] = 1; else all = 0;
            for (int k = 0; k < span; k++) all &= heard[k];
            CHECK(all && n <= 248, "%s over %d notes misses one, or runs %d long", ARP_WORD[m + 1], span, n);
        }
}

static double g_tempo = 120;
/* The sequence, `n` blocks from `ppq`: its position moves on by itself, and a loop comes round wherever a block ends. */
static double roll(AEffect *f, double ppq, int n, double loop) {
    for (; n > 0; n--) {
        g_time.ppqPos = ppq;
        g_time.tempo = g_tempo;
        g_time.flags = 1 << 1 | 1 << 9 | 1 << 10;
        g_time_on = 1;
        block(f);
        ppq += 256 * g_tempo / 60 / 44100;
        if (loop > 0 && ppq >= loop) ppq -= loop;
    }
    return ppq;
}
static void still(void) { g_time.flags = 1 << 10; g_time.tempo = g_tempo; g_time_on = 1; }

/* What a test hears: every on has its off, never two at once while the arp plays. */
typedef struct { int ons, offs, hung, twice, stray; } heard_t;
static heard_t hear(void) {
    const sent_t *s;
    int n = sent(&s), on[128] = {0}, now = 0;
    heard_t h = {0};
    for (int i = 0; i < n; i++) {
        if (s[i].on) { h.ons++; if (now) h.twice++; if (!on[s[i].note]) now++; on[s[i].note] = 1; }
        else { h.offs++; if (!on[s[i].note]) h.stray++; else { on[s[i].note] = 0; now--; } }
    }
    h.hung = now;
    return h;
}
static uint64_t now_in(AEffect *f) {   /* the plugin's own sample count, read off a press with the arp off */
    const sent_t *s;
    clear();
    midi(f, 0x90, PAD_NOTE[0], 33, 0);
    uint64_t t = sent(&s) ? s[0].at : 0;
    midi(f, 0x80, PAD_NOTE[0], 64, 0);
    blocks(f, 20);
    clear();
    return t + 20 * 256;
}
static int only(const uint8_t *m, int n, unsigned long long from) {   /* every note struck since `from` is one of these */
    const sent_t *s;
    int k = sent(&s), ok = 1;
    for (int i = 0; i < k; i++) if (s[i].on && s[i].at >= from) ok &= memchr(m, s[i].note, n) != NULL;
    return ok;
}
static unsigned long long last_at(void) { const sent_t *s; int n = sent(&s); return n ? s[n - 1].at : 0; }

static void arp_plays(void) {
    static const double A_QUARTER[10] = {1, 1.5, 2, 3, 4, 6, 8, 12, 16, 24};
    const sent_t *s;
    AEffect *f = fresh_learned();
    uint8_t m[8], m2[8];
    int d[8];
    char t[64];
    /* a new instance: off, at the Field's settings, and the host is never asked for the time while it is */
    CHECK(!strcmp(display(f, P_ARP), "Off") && !strcmp(display(f, P_RATE), "1/16") && !strcmp(display(f, P_OCTS), "1") &&
          !strcmp(display(f, P_GATE), "60%") && !strcmp(display(f, P_HOLD), "Off"), "the arp starts at %s, %s, %s, %s, Hold %s",
          display(f, P_ARP), display(f, P_RATE), display(f, P_OCTS), display(f, P_GATE), display(f, P_HOLD));
    g_time_asked = 0;
    CHECK(plays_pad(f, PAD_NOTE[3], 3) && !g_time_asked, "with the arp off a press is not the chord, or the host was asked the time");
    for (int i = P_ARP; i < NPARAMS; i++) CHECK(f->dispatcher(f, 26, i, 0, NULL, 0), "%d can't be automated", i);

    /* stopped: the first note at once, the rest counted from it, each as long as its gate; with no clock at all, 120 */
    set(f, P_ARP, 1, 26);
    block(f);
    for (int r = 0; r < 10; r++) for (int g = 0; g < 20; g += g ? 8 : 3) for (int host = 0; host < 2; host++) {
        g_tempo = 97.3;
        still();
        g_time_on = host;
        set(f, P_RATE, r, 10);
        set(f, P_GATE, g, 20);
        block(f);
        if (!host) { AEffect *x = fresh_learned(); f->dispatcher(f, effClose, 0, 0, NULL, 0); f = x; set(f, P_ARP, 1, 26); set(f, P_RATE, r, 10); set(f, P_GATE, g, 20); block(f); }
        double each = 44100 * 60 / (host ? 97.3 : 120) / A_QUARTER[r], held = (g + 1) / 20.0 * each, least = 44100 * 60 / (host ? 97.3 : 120) / 96;
        int nd = distinct(m, notes_of(f, 5, m), d), ok = 1, n;
        clear();
        midi(f, 0x90, PAD_NOTE[5], 88, 77);
        blocks(f, (int)(each * 9 / 256) + 2);
        n = sent(&s);
        unsigned long long t0 = n ? s[0].at : 0, on_at = 0;
        int k = 0;
        for (int i = 0; i < n; i++) {
            if (s[i].on) { ok &= s[i].note == d[k % nd] && s[i].vel == 88 && fabs((double)s[i].at - (double)t0 - k * each) <= 1.01; on_at = s[i].at; k++; }
            else ok &= fabs((double)(s[i].at - on_at) - (held < least ? least : held)) <= 1.01;
        }
        CHECK(ok && k >= 9 && t0 % 256 == 77, "stopped, %s at gate %d, %s: %d notes, right %d, the first %llu into its block", display(f, P_RATE), g, host ? "97.3" : "no clock", k, ok, t0 % 256);
        midi(f, 0x80, PAD_NOTE[5], 64, 0);
        blocks(f, (int)(each / 256) + 3);
        heard_t h = hear();
        CHECK(!h.hung && !h.twice && !h.stray, "stopped, %s: %d hung, %d at once, %d stray", display(f, P_RATE), h.hung, h.twice, h.stray);
    }
    f->dispatcher(f, effClose, 0, 0, NULL, 0);

    /* playing: on the sequence's grid from wherever it is, a count-in before bar 1 included, whatever the block */
    static const double from[] = {0, -3.977, 12.3333, 1000.01};
    for (int r = 0; r < 10; r++) for (int w = 0; w < 4; w++) {
        f = fresh_learned();
        still();
        uint64_t t = now_in(f);
        set(f, P_ARP, 1, 26);
        set(f, P_RATE, r, 10);
        g_tempo = 131.7;
        double rate = g_tempo / 60 / 44100, ppq = roll(f, from[w], 7, 0);
        midi(f, 0x90, PAD_NOTE[9], 70, 100);
        clear();
        int nb = (int)(6 / A_QUARTER[r] / rate / 256) + 2;
        roll(f, ppq, nb, 0);
        int n = sent(&s), k = 0, ok = 1;
        double first = ceil((from[w] + (7 * 256 + 100) * rate) * A_QUARTER[r] - 1e-6);
        for (int i = 0; i < n; i++) if (s[i].on) {
            double at = (from[w] + (double)(s[i].at - t) * rate) * A_QUARTER[r];
            ok &= at > first + k - 1e-5 && at < first + k + 1.5 * rate * A_QUARTER[r];
            k++;
        }
        CHECK(ok && k >= 5, "playing from %.3f, %s: %d notes, on the grid %d", from[w], display(f, P_RATE), k, ok);
        f->dispatcher(f, effClose, 0, 0, NULL, 0);
    }

    /* a loop that comes round inside a block: every step once a pass, none doubled and none lost */
    for (int r = 0; r < 10; r++) {
        f = fresh_learned();
        set(f, P_ARP, 1, 26);
        set(f, P_RATE, r, 10);
        g_tempo = 120;
        midi(f, 0x90, PAD_NOTE[9], 70, 0);
        clear();
        double ppq = 0;
        const int passes = 12, nb = (int)(passes * 2 / (256 * 120.0 / 60 / 44100));
        roll(f, ppq, nb, 2);
        int n = sent(&s), k = 0, close = 0;
        unsigned long long was = 0;
        double each = 22050 / A_QUARTER[r];
        for (int i = 0; i < n; i++) if (s[i].on) { if (k && s[i].at - was < each * 0.45) close++; was = s[i].at; k++; }
        /* 1/64 and faster run shorter than what MPC's blocks overshoot, so a step in a pass can fall in the seam */
        int want = (int)(passes * 2 * A_QUARTER[r]), slack = r < 8 ? 1 : passes + 1;
        CHECK(abs(k - want) <= slack && !close, "a loop at %s: %d notes, wants %d, %d too close", display(f, P_RATE), k, want, close);
        f->dispatcher(f, effClose, 0, 0, NULL, 0);
    }

    /* started a hair past a step, that step still plays, at once; further in, the next one is waited for */
    for (int w = 0; w < 2; w++) {
        f = fresh_learned();
        still();
        g_time.tempo = g_tempo = 120;
        set(f, P_ARP, 1, 26);
        set(f, P_RATE, 0, 10);
        midi(f, 0x90, PAD_NOTE[9], 70, 0);
        clear();
        blocks(f, 65);   /* 16,640 samples: three quarters of the way to the next */
        int struck = hear().ons;
        clear();
        roll(f, w ? 4.3 : 4.03, 1, 0);
        CHECK(struck == 1 && hear().ons == !w, "started at %s: %d notes at once", w ? "4.3" : "4.03", hear().ons);
        f->dispatcher(f, effClose, 0, 0, NULL, 0);
    }

    /* octaves, As Played under a strum's Direction, and velocities kept, 127 sent as 126 */
    f = fresh_learned();
    still();
    set(f, P_ARP, 24, 26);
    set(f, P_STRUM, 4, 5);
    set(f, P_DIR, 1, 5);
    block(f);
    int nm = distinct(m, notes_of(f, 5, m), d), ok = 1, k = 0;
    midi(f, 0x90, PAD_NOTE[5], 127, 0);
    blocks(f, 120);   /* the strum is in */
    set(f, P_OCTS, 1, 4);
    midi(f, 0x80, PAD_NOTE[5], 64, 0);
    blocks(f, 40);
    set(f, P_STRUM, 0, 5);
    clear();
    midi(f, 0x90, PAD_NOTE[5], 127, 0);
    blocks(f, 8 * 22 * 2);
    int n = sent(&s);
    for (int i = 0; i < n; i++) if (s[i].on) { ok &= s[i].note == d[nm - 1 - k % nm] + 12 * (k / nm % 2) && s[i].vel == 126; k++; }
    CHECK(ok && k > 2 * nm, "As Played, Down, two octaves: %d notes, right %d", k, ok);
    /* a pad at Full Level on a note the arp has just played is a press, and the arp's own note coming back is not */
    {
        int p = -1, heard = 0;
        for (int i = n - 1; i >= 0 && p < 0; i--) if (s[i].on) for (int q = 0; q < 16; q++) if (PAD_NOTE[q] == s[i].note) p = q;
        for (int turn = 0; p >= 0 && turn < 2; turn++) {
            for (int g = 0; g < 400; g++) { clear(); block(f); int j = sent(&s), hit = 0; for (int i = 0; i < j; i++) hit |= s[i].on && s[i].note == PAD_NOTE[p]; if (hit) { heard = 1; break; } }
            int before = frame_of(f, 0);
            midi(f, 0x80, PAD_NOTE[5], 64, 0);
            midi(f, 0x90, PAD_NOTE[p], turn ? 127 : 126, 0);
            block(f);
            CHECK((frame_of(f, 0) != 0) == turn, "%s was taken as %s (%d)", turn ? "a press at 127" : "the arp's note coming back", turn ? "an echo" : "a press", before);
            midi(f, 0x80, PAD_NOTE[p], turn ? 64 : 0, 0);
            if (!turn) { midi(f, 0x90, PAD_NOTE[5], 127, 0); }
        }
        CHECK(p >= 0 && heard, "no pad shares a note with the arp, so the echo went untested");
    }
    blocks(f, 60);
    f->dispatcher(f, effClose, 0, 0, NULL, 0);

    /* Hold */
    f = fresh_learned();
    still();
    set(f, P_ARP, 1, 26);
    f->setParameter(f, P_HOLD, 1.0f);
    int a = notes_of(f, 2, m), b = notes_of(f, 7, m2);
    clear();
    midi(f, 0x90, PAD_NOTE[2], 80, 0);
    blocks(f, 30);
    midi(f, 0x80, PAD_NOTE[2], 64, 0);
    blocks(f, 200);
    n = hear().ons;
    CHECK(n > 8 && only(m, a, 0), "Hold: %d notes after the release", n);
    unsigned long long then = last_at();
    midi(f, 0x90, PAD_NOTE[7], 80, 0);   /* the next chord takes over */
    blocks(f, 100);
    CHECK(only(m2, b, then + 1) && hear().ons > n + 3, "Hold: the next chord did not take over");
    midi(f, 0x90, PAD_NOTE[2], 80, 0);   /* pressed with the last still down, it joins */
    midi(f, 0x80, PAD_NOTE[7], 64, 0);
    blocks(f, 5);
    clear();
    blocks(f, 200);
    CHECK(!only(m2, b, 0) && !only(m, a, 0), "Hold: a chord pressed beside another did not join it");
    f->setParameter(f, P_HOLD, 0.0f);    /* the one still down stays, the kept one goes */
    blocks(f, 25);
    clear();
    blocks(f, 100);
    CHECK(hear().ons > 3 && only(m, a, 0), "Hold off dropped the wrong chord");
    f->setParameter(f, P_HOLD, 1.0f);
    midi(f, 0x80, PAD_NOTE[2], 64, 0);
    blocks(f, 50);
    f->setParameter(f, P_HOLD, 0.0f);
    blocks(f, 50);
    clear();
    blocks(f, 100);
    CHECK(!sent(&s), "Hold off left the arp playing");
    /* a voicing turned under Hold lets go of the old notes */
    f->setParameter(f, P_HOLD, 1.0f);
    midi(f, 0x90, PAD_NOTE[2], 80, 0);
    blocks(f, 30);
    f->setParameter(f, P_VOICE0 + 2, voicing(2));
    a = notes_of(f, 2, m);
    clear();
    blocks(f, 200);
    CHECK(only(m, a, 0) && hear().ons > 5, "a voicing turned under Hold kept the old notes");
    /* closed mid-note, the note ends */
    for (int g = 0; g < 200; g++) { clear(); block(f); if (hear().hung) break; }
    CHECK(hear().hung == 1, "no note sounding to close on");
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
    CHECK(!hear().hung, "closed with a note hanging");

    /* turned on and off under a held chord */
    f = fresh_learned();
    still();
    a = distinct(m, notes_of(f, 6, m), d);
    clear();
    midi(f, 0x90, PAD_NOTE[6], 80, 0);
    blocks(f, 10);
    set(f, P_ARP, 3, 26);
    blocks(f, 100);
    n = sent(&s);
    CHECK(hear().hung <= 1 && hear().ons > notes_of(f, 6, m) + 3, "the arp on under a held chord left %d sounding", hear().hung);
    set(f, P_ARP, 0, 26);
    block(f);
    CHECK(hear().hung == a, "the arp off under a held chord: %d sounding, wants its %d", hear().hung, a);
    midi(f, 0x80, PAD_NOTE[6], 64, 0);
    blocks(f, 10);
    CHECK(!hear().hung && !hear().stray, "then let go: %d hang", hear().hung);
    f->dispatcher(f, effClose, 0, 0, NULL, 0);

    /* saved and reopened, in either order; and a project from 1.0, which holds none of it, has no arp */
    for (int order = 0; order < 2; order++) {
        AEffect *h = entry(master);
        static const float v[5] = {17.5f / 26, 7.5f / 10, 2.5f / 4, 19.5f / 20, 1.0f};
        for (int i = 0; i < 5; i++) { int j = order ? 4 - i : i; h->setParameter(h, P_ARP + j, v[j]); }
        block(h);
        snprintf(t, sizeof t, "%s %s %s %s %s", display(h, P_ARP), display(h, P_RATE), display(h, P_OCTS), display(h, P_GATE), display(h, P_HOLD));
        CHECK(!strcmp(t, "Skip Down 1/32T 3 100% On") && h->getParameter(h, P_HOLD) == 1.0f && h->getParameter(h, P_RATE) == v[1], "reopened on \"%s\"", t);
        g_nauto = 0;
        h->setParameter(h, P_ARP, 0.0f);   /* a Q-Link touch */
        block(h);
        CHECK(!strcmp(display(h, P_ARP), "Skip Down") && reported(P_ARP, v[0]), "a touch on Pattern was taken");
        h->dispatcher(h, effClose, 0, 0, NULL, 0);
        h = entry(master);
        for (int i = 0; i < NPARAMS_10; i++) h->setParameter(h, i, h->getParameter(h, i));
        CHECK(!strcmp(display(h, P_ARP), "Off"), "a 1.0 project opened with the arp on");
        h->dispatcher(h, effClose, 0, 0, NULL, 0);
    }
}

static uint32_t g_dice = 12345;
static int R(int n) { g_dice = g_dice * 1664525u + 1013904223u; return (int)((g_dice >> 8) % (unsigned)n); }

/* Anything at all, for a long while: never two notes at once, no stray off, and silence once it is let go. */
static void arp_anything(void) {
    AEffect *f = fresh_learned();
    for (int round = 0; round < 60; round++) {
        clear();
        double ppq = R(8);
        g_tempo = 60 + R(140);
        int down[16] = {0};
        set(f, P_STRUM, R(5), 5);
        set(f, P_HUM, R(5), 5);
        for (int k = 0; k < 160; k++) {
            int p = R(16);
            if (!R(3)) { if (down[p]) midi(f, 0x80, PAD_NOTE[p], 64, R(256)); else midi(f, 0x90, PAD_NOTE[p], 1 + R(127), R(256)); down[p] = !down[p]; }
            switch (R(40)) {
            case 0: set(f, P_ARP, R(26), 26); break;
            case 1: set(f, P_RATE, R(10), 10); break;
            case 2: set(f, P_OCTS, R(4), 4); break;
            case 3: set(f, P_GATE, R(20), 20); break;
            case 4: f->setParameter(f, P_HOLD, (float)R(2)); break;
            case 5: f->setParameter(f, P_VOICE0 + p, voicing(R(9) - 4)); break;
            case 6: tap(f, R(3)); break;
            case 7: ppq = R(32) / 4.0; break;
            }
            if (round % 3) ppq = roll(f, ppq, 1, round % 3 == 1 ? 4 : 0);
            else { still(); block(f); }
        }
        f->setParameter(f, P_HOLD, 0.0f);
        still();
        block(f);
        for (int p = 0; p < 16; p++) midi(f, 0x80, PAD_NOTE[p], 64, 0);
        blocks(f, 400);
        heard_t h = hear();
        CHECK(!h.hung && !h.stray && h.ons, "round %d: %d notes, %d hang, %d stray", round, h.ons, h.hung, h.stray);
    }
    /* with the arp on throughout, one note at a time */
    set(f, P_ARP, 1, 26);
    block(f);
    clear();
    for (int k = 0; k < 3000; k++) {
        if (!R(6)) midi(f, R(2) ? 0x90 : 0x80, PAD_NOTE[R(16)], 1 + R(127), R(256));
        if (!R(50)) set(f, P_ARP, 1 + R(25), 26);
        if (!R(50)) set(f, P_RATE, R(10), 10);
        if (!R(90)) f->setParameter(f, P_HOLD, (float)R(2));
        block(f);
    }
    heard_t h = hear();
    CHECK(!h.twice && !h.stray && h.hung <= 1 && h.ons > 300, "the arp on: %d notes, %d at once, %d stray", h.ons, h.twice, h.stray);
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
}

static void arp_all(void) {
    arp_patterns();
    arp_plays();
    arp_anything();
    g_time_on = 0;
}

/* ==== 1.1.2's four fixes ==================================================================================== */
static void second_chords(void) {   /* Full Level, Strum Off: two pads close together both play, every pair, and nothing goes out over 126 */
    AEffect *f = fresh_learned();
    set(f, P_STRUM, 0, 5);
    const sent_t *s;
    int lost = 0, loud = 0, off = 0;
    for (int gap = 0; gap < 12; gap += 3) for (int a = 0; a < 16; a++) for (int b = 0; b < 16; b++) {
        if (a == b) continue;
        clear();
        midi(f, 0x90, PAD_NOTE[a], 127, 0);
        blocks(f, gap);
        int n = sent(&s);
        for (int i = 0; i < n; i++) loud += s[i].on && s[i].vel != 126;
        clear();
        midi(f, 0x90, PAD_NOTE[b], 127, 0);
        int on = 0;
        n = sent(&s);
        for (int i = 0; i < n; i++) on += s[i].on;
        lost += !on;
        midi(f, 0x80, PAD_NOTE[a], 64, 0);
        midi(f, 0x80, PAD_NOTE[b], 64, 0);
        blocks(f, 20);
    }
    CHECK(!lost && !loud, "Full Level: %d second chords dropped, %d notes not at 126", lost, loud);
    for (int v = 1; v < 127; v++) {   /* any softer press goes out as played */
        clear();
        midi(f, 0x90, PAD_NOTE[3], v, 0);
        int n = sent(&s);
        for (int i = 0; i < n; i++) off += s[i].on && s[i].vel != v;
        midi(f, 0x80, PAD_NOTE[3], 64, 0);
        blocks(f, 20);
    }
    CHECK(!off, "%d notes of presses under 127 went out at another velocity", off);
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
}
static void arp_turned_mid_strum(void) {   /* Pattern turned on or off while eight strums roll, then every pad up: silence */
    int left = 0, on_still = 0;
    AEffect *f = fresh_learned();
    still();
    for (int round = 0; round < 3000; round++) {
        int to = round & 1;
        set(f, P_ARP, to ? 0 : 1, 26);
        set(f, P_STRUM, 2 + round % 3, 5);
        block(f);
        clear();
        for (int p = 0; p < 8; p++) { midi(f, 0x90, PAD_NOTE[p * 2], 90, p * 7); blocks(f, 1); }
        blocks(f, round % 9);
        set(f, P_ARP, to ? 1 : 0, 26);
        block(f);
        for (int p = 0; p < 8; p++) midi(f, 0x80, PAD_NOTE[p * 2], 64, 0);
        blocks(f, 110);
        left += hear().hung != 0;
        clear();
        blocks(f, 60);
        on_still += hear().ons != 0;
    }
    CHECK(!left && !on_still, "Pattern turned under a strum: %d of 3000 left a note, %d left the arp playing", left, on_still);
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
    g_time_on = 0;
}
/* Every genre with every Size and Bass, set by hand or left to the genre, saved, reopened as MPC does or in reverse, then
 * Genre turned to each of the others: what a person set stays, and what Genre set follows it. So does a value set by hand to
 * the genre's own, which a saved project can't tell apart, and one nudged without its word changing. */
static void by_hand_kept(void) {
    static const float at[3][2] = {{0.02f, 0.3f}, {0.35f, 0.64f}, {0.68f, 0.99f}};
    int moved = 0, stuck = 0, chords = 0;
    for (int ge = 0; ge < 7; ge++) for (int sz = -1; sz < 3; sz++) for (int bs = -1; bs < 3; bs++) for (int back = 0; back < 3; back++) {
        AEffect *f = fresh_learned();
        set(f, P_GENRE, (ge + 1) % 7, 7);
        set(f, P_GENRE, ge, 7);
        if (sz >= 0) f->setParameter(f, P_SIZE, at[sz][ge & 1]);
        if (bs >= 0) f->setParameter(f, P_BASS, at[bs][ge & 1]);
        float saved[NPARAMS];
        snap_t was, is;
        for (int i = 0; i < NPARAMS; i++) saved[i] = f->getParameter(f, i);
        snapshot(f, &was);
        AEffect *g;
        if (back < 2) g = reopen_diff(saved, back);
        else {
            g = entry(master);
            for (int i = NPARAMS - 1; i >= 0; i--)
                if (i < P_CLASS0 || i == P_MAPROOT || i == P_MAPSCALE || (i >= P_VER0 && i < P_FAM0) || i >= P_CELL0 + 3) g->setParameter(g, i, saved[i]);
        }
        snapshot(g, &is);
        for (int p = 0; p < 16; p++) chords += !same_pad(&was, &is, p);
        if (back == 1) { float v = g->getParameter(g, P_GENRE); g->setParameter(g, P_GENRE, v > 0.5f ? 0 : 1); g->setParameter(g, P_GENRE, v); }   /* a touch first */
        g->setParameter(g, P_GENRE, zone_mid(ge, 7) + 0.01f);   /* the turn's first click */
        for (int k = 1; k < 7; k++) {
            int to = (ge + k) % 7;
            set(g, P_GENRE, to, 7);
            float s = g->getParameter(g, P_SIZE), b = g->getParameter(g, P_BASS);
            if (sz >= 0 && sz != GENRE_SIZE[ge] - 3) moved += s != saved[P_SIZE]; else stuck += s != zone_mid(GENRE_SIZE[to] - 3, 3);
            if (bs >= 0 && bs != GENRE_BASS[ge]) moved += b != saved[P_BASS]; else stuck += b != zone_mid(GENRE_BASS[to], 3);
        }
        f->dispatcher(f, effClose, 0, 0, NULL, 0);
        g->dispatcher(g, effClose, 0, 0, NULL, 0);
    }
    CHECK(!moved, "after reopening, Genre moved a Size or Bass set by hand %d times", moved);
    CHECK(!stuck, "after reopening, a Size or Bass nobody set stopped following Genre %d times", stuck);
    CHECK(!chords, "%d pads reopened on another chord", chords);
    for (int click = 0; click < 2; click++) for (int re = 0; re < 2; re++) {     /* a stray click, 0.01 or 1/128, saved or not */
        AEffect *f = fresh_learned();
        f->setParameter(f, P_SIZE, f->getParameter(f, P_SIZE) + (click ? 0.01f : 1 / 128.0f));
        f->setParameter(f, P_BASS, f->getParameter(f, P_BASS) + (click ? 0.01f : 1 / 128.0f));
        if (re) {
            float saved[NPARAMS];
            for (int i = 0; i < NPARAMS; i++) saved[i] = f->getParameter(f, i);
            AEffect *g = reopen_diff(saved, 0);
            f->dispatcher(f, effClose, 0, 0, NULL, 0);
            f = g;
        }
        f->setParameter(f, P_GENRE, f->getParameter(f, P_GENRE) + 0.01f);   /* the turn's first click */
        set(f, P_GENRE, 1, 7);
        CHECK(!strcmp(display(f, P_SIZE), "9th") && !strcmp(display(f, P_BASS), "Chord tone"),
              "a stray click on Size and Bass, then Gospel: %s, %s", display(f, P_SIZE), display(f, P_BASS));
        f->dispatcher(f, effClose, 0, 0, NULL, 0);
    }
    /* a false end on a Genre never moved, then a turn straight to another: still a turn, and both follow */
    AEffect *f = entry(master);
    f->setParameter(f, P_GENRE, 1.0f);
    set(f, P_GENRE, 1, 7);
    CHECK(!strcmp(display(f, P_SIZE), "9th") && !strcmp(display(f, P_BASS), "Chord tone"), "a touch, then Gospel: %s, %s", display(f, P_SIZE), display(f, P_BASS));
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
}
/* A15 and A16 send what A01 and A02 of the next bank do. One note held as both ends both, in either order, the arp on or off. */
static void one_note_two_banks(void) {
    AEffect *f = fresh_learned();
    still();
    for (int arp = 0; arp < 2; arp++) for (int k = 0; k < 2; k++) for (int again = 0; again < 2; again++) {
        set(f, P_ARP, arp, 26);
        blocks(f, 4);
        plays_nothing(f, PAD_NOTE[4]);                  /* the first bank */
        int note = PAD_NOTE[14 + k], mid = PAD_NOTE[4] + 24;
        blocks(f, 40);
        clear();
        midi(f, 0x90, note, 90, 0);
        blocks(f, 30);
        midi(f, 0x90, mid, 91, 0);                      /* the next bank */
        blocks(f, 30);
        midi(f, 0x80, mid, 64, 0);
        blocks(f, 30);
        midi(f, 0x90, note, 92, 0);
        blocks(f, 30);
        midi(f, 0x80, note, 64, 0);
        blocks(f, 30);
        if (again) { midi(f, 0x90, note, 93, 0); blocks(f, 30); midi(f, 0x80, note, 64, 0); blocks(f, 30); }
        heard_t h = hear();
        CHECK(arp || h.hung, "the first of two pads up ended both chords");
        midi(f, 0x80, note, 64, 0);
        blocks(f, 60);
        h = hear();
        CHECK(!h.hung && !h.stray, "note %d held from two banks, arp %d: %d notes left on", note, arp, h.hung);
        clear();
        blocks(f, 60);
        CHECK(!hear().ons, "note %d held from two banks: the arp plays on", note);
    }
    f->dispatcher(f, effClose, 0, 0, NULL, 0);
    g_time_on = 0;
}

int main(int argc, char **argv) {
    void *so = dlopen(argc > 1 ? argv[1] : "./build/render-test.so", RTLD_NOW);
    if (!so) { printf("dlopen: %s\n", dlerror()); return 2; }
    entry = (AEffect * (*)(audioMasterCallback)) dlsym(so, "VSTPluginMain");
    sent = (int (*)(const sent_t **))dlsym(so, "rn_test_sent");
    clear = (void (*)(void))dlsym(so, "rn_test_clear");
    notes_of = (int (*)(AEffect *, int, uint8_t *))dlsym(so, "rn_test_notes");
    pad_info = (int (*)(AEffect *, int, eng_chord_t *, eng_t *, uint8_t *))dlsym(so, "rn_test_pad");
    set_versions = (void (*)(AEffect *, const uint8_t *))dlsym(so, "rn_test_versions");
    if (!entry || !sent || !clear || !notes_of || !pad_info || !set_versions) { printf("missing exports\n"); return 2; }
    /* 0.6's own offline build, for "no version is 0.6" (vst/build.sh makes it from git 17a3451) */
    void *old = NULL;
    if (argc > 2) { old = dlopen(argv[2], RTLD_NOW | RTLD_LOCAL); if (!old) { printf("dlopen 0.6: %s\n", dlerror()); return 2; } }
    outs[0] = calloc(256, sizeof(float));
    outs[1] = calloc(256, sizeof(float));

    /* first, before anything can trip over a moved parameter: 0.6's fifty where 0.6 left them, then 0.7's */
    versions_indices(old);
    if (fails) { printf("%d FAILED: the parameters moved, nothing else is worth running\n", fails); return 1; }

    AEffect *e = entry(master);
    CHECK(e && e->magic == 0x56737450, "no plugin");
    CHECK(e->numParams == NPARAMS, "numParams %d", e->numParams);
    e->dispatcher(e, effSetSampleRate, 0, 0, NULL, 44100.0f);

    /* every parameter has a name; before Learn, Key, Scale, the pads' names, Bank and the learned scale
     * read blank and everything else shows something */
    for (int i = 0; i < NPARAMS; i++) {
        char t[64] = {0};
        e->dispatcher(e, effGetParamName, i, 0, t, 0);
        CHECK(t[0], "param %d has no name", i);
        int blank = i == P_KEY || i == P_SCALE || (i >= P_VOICE0 && i < P_CLASS0) || i == P_MAPROOT || i == P_MAPSCALE;
        CHECK(blank ? !display(e, i)[0] : display(e, i)[0] != 0, "param %d reads \"%s\" before Learn", i, display(e, i));
    }
    CHECK(!strcmp(display(e, P_LEARN), "Tap to learn"), "Learn reads \"%s\" before Learn", display(e, P_LEARN));
    for (int p = 0; p < 16; p++)
        CHECK(e->getParameter(e, P_CLASS0 + p) == (5 + 0.5f) / 6, "A%02d's band is not gray before Learn", p + 1);
    {
        int quiet = 1;
        for (int n = 36; n < 85; n++) quiet &= plays_nothing(e, n);   /* every note, black keys included */
        CHECK(quiet, "a pad played before Learn");
    }

    /* arrival: Lo-fi, A natural minor, 7th, Balanced, root bass; every chord four notes over a bass. Key
     * and Scale read blank, but the chords underneath are on A natural minor. */
    CHECK(!strcmp(display(e, P_GENRE), "Lo-fi / Boom Bap") && e->getParameter(e, P_SCALE) == zone_mid(1, 9) &&
          e->getParameter(e, P_KEY) == zone_mid(9, 12) && !strcmp(display(e, P_SIZE), "7th") && !strcmp(display(e, P_BASS), "Root"),
          "arrives on %s, Key %f, Scale %f, %s, %s", display(e, P_GENRE), e->getParameter(e, P_KEY), e->getParameter(e, P_SCALE),
          display(e, P_SIZE), display(e, P_BASS));
    {
        char first[256] = "";
        CHECK(!off_scale_pads(e, 9, 1, first, sizeof first), "arrival is out of A natural minor: %s", first);
        for (int p = 0; p < 16; p++) { uint8_t m[8]; CHECK(notes_of(e, p, m) == 5, "A%02d has %d notes, wants 4 and a bass", p + 1, notes_of(e, p, m)); }
    }

    /* Learn C major from 48, the layout the One+ measured, so the pad tests below read the pads as 0.1
     * to 0.5 did; then put the chords back on A natural minor. Key and Scale are read-outs on the page,
     * but MPC can still write them (a restore, automation), and they set the chords. */
    set(e, P_STRUM, 0, 5);               /* a restore too: most of this test wants a block chord */
    e->setParameter(e, P_LEARN, 0.0f);   /* the restore */
    learn(e, 48, 0);
    CHECK(!strcmp(display(e, P_KEY), "C") && !strcmp(display(e, P_SCALE), "Major") && !strcmp(display(e, P_LEARN), "Learned") &&
          !strcmp(display(e, P_MAPROOT), "Pad 1: C2"), "learning C major from 48 read Key %s, Scale %s, Learn %s, Bank %s",
          display(e, P_KEY), display(e, P_SCALE), display(e, P_LEARN), display(e, P_MAPROOT));
    set(e, P_KEY, 9, 12);
    set(e, P_SCALE, 1, 9);
    blocks(e, 2);
    for (int i = 0; i < NPARAMS; i++) CHECK(display(e, i)[0], "param %d has no display after Learn", i);

    /* first values are restores and always taken; they never move Size or Bass */
    g_nauto = 0;
    for (int i = 0; i < P_CLASS0; i++) e->setParameter(e, i, e->getParameter(e, i));
    e->setParameter(e, P_GENRE, zone_mid(1, 7));   /* no longer first: Gospel, which moves them */
    CHECK(!strcmp(display(e, P_SIZE), "9th") && !strcmp(display(e, P_BASS), "Chord tone"), "Gospel left Size %s, Bass %s",
          display(e, P_SIZE), display(e, P_BASS));
    block(e);
    {
        int size_sent = 0, bass_sent = 0;
        for (int k = 0; k < g_nauto; k++) {
            if (g_auto[k].index == P_SIZE) size_sent = g_auto[k].value == zone_mid(2, 3);
            if (g_auto[k].index == P_BASS) bass_sent = g_auto[k].value == zone_mid(2, 3);
        }
        CHECK(size_sent && bass_sent, "Genre's moves were not sent to MPC (size %d, bass %d)", size_sent, bass_sent);
    }
    /* a fresh instance restoring Gospel first does not move Size or Bass */
    {
        AEffect *f = entry(master);
        f->setParameter(f, P_GENRE, zone_mid(1, 7));
        CHECK(!strcmp(display(f, P_SIZE), "7th") && !strcmp(display(f, P_BASS), "Root"), "a restore moved Size or Bass");
        f->dispatcher(f, effClose, 0, 0, NULL, 0);
    }
    /* Size moved by hand stops following; Bass still follows until it is moved too */
    set(e, P_SIZE, 0, 3);
    set(e, P_GENRE, 2, 7);   /* House: 7th, root */
    CHECK(!strcmp(display(e, P_SIZE), "Triad") && !strcmp(display(e, P_BASS), "Root"), "after a hand-set Size, House gave %s, %s",
          display(e, P_SIZE), display(e, P_BASS));
    set(e, P_BASS, 0, 3);
    set(e, P_GENRE, 1, 7);
    CHECK(!strcmp(display(e, P_SIZE), "Triad") && !strcmp(display(e, P_BASS), "Off"), "after both were set by hand, Gospel gave %s, %s",
          display(e, P_SIZE), display(e, P_BASS));

    /* every scale, every genre, several keys: every note of every pad in the key and scale */
    {
        int bad = 0, grids = 0;
        char first[400] = "";
        for (int sc = 0; sc < 9; sc++)
            for (int ge = 0; ge < 7; ge++)
                for (int key = sc % 3; key < 12; key += 5) {
                    set(e, P_SCALE, sc, 9);
                    set(e, P_GENRE, ge, 7);
                    set(e, P_KEY, key, 12);
                    for (int sz = 0; sz < 3; sz++)
                        for (int bs = 0; bs < 3; bs++) {
                            set(e, P_SIZE, sz, 3);
                            set(e, P_BASS, bs, 3);
                            set(e, P_ROW0 + (sz + bs) % 4, (sc + ge) % ROW_TAKES, ROW_TAKES);
                            char f[256];
                            int b = off_scale_pads(e, key, sc, f, sizeof f);
                            if (b && !bad) snprintf(first, sizeof first, "scale %d genre %d key %d: %s", sc, ge, key, f);
                            bad += b;
                            grids++;
                        }
                }
        CHECK(!bad, "%d pads out of their scale over %d grids, first %s", bad, grids, first);
    }
    /* E Dorian, the case that was asked about: C sharp appears, C natural never does */
    {
        set(e, P_SCALE, 2, 9);
        set(e, P_KEY, 4, 12);
        int csharp = 0, cnat = 0;
        for (int ge = 0; ge < 7; ge++) {
            set(e, P_GENRE, ge, 7);
            for (int t = 0; t < ROW_TAKES; t++) {
                for (int r = 0; r < 4; r++) set(e, P_ROW0 + r, t, ROW_TAKES);
                for (int p = 0; p < 16; p++) {
                    uint8_t m[8];
                    int n = notes_of(e, p, m);
                    for (int k = 0; k < n; k++) { csharp += m[k] % 12 == 1; cnat += m[k] % 12 == 0; }
                }
            }
        }
        CHECK(!cnat && csharp, "E Dorian: %d C naturals, %d C sharps", cnat, csharp);
    }

    /* Size and Bass: a chord's notes are the size (exactly, where the genre holds it as a floor, or at
     * most, where it does not), plus one bass note unless Bass is off. In natural minor, because a
     * scale with a diminished seventh chord in it (harmonic minor's seventh degree) has the page swap
     * that chord for a three-note sus4 whatever the size, which is the page's rule and not a fault. */
    set(e, P_SCALE, 1, 9);
    set(e, P_KEY, 9, 12);
    for (int ge = 0; ge < 7; ge++)
        for (int sz = 0; sz < 3; sz++)
            for (int bs = 0; bs < 3; bs++) {
                set(e, P_GENRE, ge, 7);
                set(e, P_SIZE, sz, 3);
                set(e, P_BASS, bs, 3);
                for (int p = 0; p < 16; p++) {
                    uint8_t m[8];
                    int n = notes_of(e, p, m) - (bs ? 1 : 0), cap = sz + 3;
                    int ok = GENRE_FLOOR[ge] ? n == cap : n <= cap && n >= 3;
                    CHECK(ok, "genre %d size %d bass %d: A%02d has %d chord notes", ge, cap, bs, p + 1, n);
                }
            }

    /* the same knobs give the same chords, in a fresh instance too (restored with the learned layout,
     * as a project is, or its pads would read blank) */
    set(e, P_SCALE, 1, 9); set(e, P_KEY, 9, 12); set(e, P_GENRE, 4, 7); set(e, P_SIZE, 2, 3); set(e, P_BASS, 2, 3);
    set(e, P_DEV, 2, 3); set(e, P_VL, 0, 2);
    for (int r = 0; r < 4; r++) set(e, P_ROW0 + r, 3 * r + 1, ROW_TAKES);
    snap_t here, there;
    snapshot(e, &here);
    {
        AEffect *f = entry(master);
        for (int i = 0; i < P_CLASS0; i++) f->setParameter(f, i, e->getParameter(e, i));
        f->setParameter(f, P_MAPROOT, e->getParameter(e, P_MAPROOT));
        f->setParameter(f, P_MAPSCALE, e->getParameter(e, P_MAPSCALE));
        snapshot(f, &there);
        for (int p = 0; p < 16; p++) CHECK(same_pad(&here, &there, p), "a fresh instance on the same knobs differs at A%02d", p + 1);
        f->dispatcher(f, effClose, 0, 0, NULL, 0);
    }

    /* a Rows dial: its own four pads and nothing else; different rows until they run out, then round
     * again. Neo-Soul at Loose with chord-tone bass has plenty; Lo-fi Tight 7th with root bass has only
     * its three progressions. */
    for (int r = 0; r < 4; r++) {
        int h = 3 - r;
        snap_t a, b, c0;
        set(e, P_ROW0 + r, 0, ROW_TAKES);
        snapshot(e, &c0);
        for (int t = 1; t < ROW_TAKES; t++) {
            snapshot(e, &a);
            set(e, P_ROW0 + r, t, ROW_TAKES);
            snapshot(e, &b);
            int changed = 0;
            for (int p = 0; p < 16; p++) {
                if (p / 4 == h) changed |= !same_pad(&a, &b, p);
                else CHECK(same_pad(&a, &b, p), "row %d take %d changed A%02d", r, t, p + 1);
            }
            CHECK(changed, "row %d take %d is the same row as take %d", r, t, t - 1);
        }
        set(e, P_ROW0 + r, 0, ROW_TAKES);
        snapshot(e, &a);
        for (int p = 0; p < 16; p++) CHECK(same_pad(&a, &c0, p), "row %d does not come back to its first take at A%02d", r, p + 1);
    }
    {
        set(e, P_GENRE, 3, 7); set(e, P_SIZE, 1, 3); set(e, P_DEV, 0, 3); set(e, P_BASS, 1, 3); set(e, P_SCALE, 1, 9);
        snap_t t0, tk;
        set(e, P_ROW0 + 3, 0, ROW_TAKES);
        snapshot(e, &t0);
        int wrap = 0;
        for (int t = 1; t < ROW_TAKES && !wrap; t++) {
            set(e, P_ROW0 + 3, t, ROW_TAKES);
            snapshot(e, &tk);
            int same = 1;
            for (int p = 0; p < 4; p++) same &= same_pad(&t0, &tk, p);
            if (same) wrap = t;
        }
        CHECK(wrap == 3, "Lo-fi Tight 7th root wraps at take %d, wants 3 (its three progressions)", wrap);
        CHECK(strlen(display(e, P_ROW0 + 3)) >= 7, "row numerals missing: \"%s\"", display(e, P_ROW0 + 3));
        set(e, P_ROW0 + 3, 0, ROW_TAKES);
    }

    /* Octave: three bands, each an octave or near it above the last, in every genre (the page's -2, -1
     * and 0; its +1 and +2 did nearly nothing). Mean pitch of the chords' own notes, bass left out. */
    set(e, P_SCALE, 1, 9); set(e, P_KEY, 9, 12); set(e, P_DEV, 1, 3);
    for (int ge = 0; ge < 7; ge++) {
        set(e, P_GENRE, ge, 7);
        set(e, P_SIZE, GENRE_SIZE[ge] - 3, 3);
        set(e, P_BASS, GENRE_BASS[ge], 3);
        double mean[3] = {0};
        for (int o = 0; o < 3; o++) {
            set(e, P_OCT, o, 3);
            int cnt = 0;
            for (int t = 0; t < 5; t++) {
                for (int r = 0; r < 4; r++) set(e, P_ROW0 + r, t, ROW_TAKES);
                for (int p = 0; p < 16; p++) {
                    uint8_t m[8];
                    int n = notes_of(e, p, m);
                    for (int k = GENRE_BASS[ge] ? 1 : 0; k < n; k++) { mean[o] += m[k]; cnt++; }
                }
            }
            mean[o] /= cnt;
        }
        printf("  octave bands, %s: %.1f %.1f %.1f\n", display(e, P_GENRE), mean[0], mean[1], mean[2]);
        CHECK(mean[1] > mean[0] + 6, "genre %d: octave 0 is not above -1 (%.1f, %.1f)", ge, mean[0], mean[1]);
        CHECK(mean[2] >= mean[1], "genre %d: octave +1 is below 0 (%.1f, %.1f)", ge, mean[1], mean[2]);
    }
    set(e, P_OCT, 1, 3);

    /* back to arrival's settings for what follows */
    set(e, P_GENRE, 3, 7); set(e, P_SIZE, 1, 3); set(e, P_DEV, 1, 3); set(e, P_BASS, 1, 3); set(e, P_SCALE, 1, 9);
    set(e, P_KEY, 9, 12); set(e, P_OCT, 1, 3); set(e, P_VL, 0, 2);
    for (int r = 0; r < 4; r++) set(e, P_ROW0 + r, 0, ROW_TAKES);
    blocks(e, 2);
    uint8_t a01[8];
    int na = notes_of(e, 0, a01);
    char a01name[32];
    snprintf(a01name, sizeof a01name, "%s", display(e, P_VOICE0));
    CHECK(na == 5, "A01 has %d notes", na);

    /* Voicing: one step up is the lowest note up an octave; five steps on a five-note chord is an
     * octave; one click is one inversion; steps past the range are not claimed */
    e->setParameter(e, P_VOICE0, voicing(1));
    {
        uint8_t m[8];
        notes_of(e, 0, m);
        int want[8], k = 0;
        for (int i = 1; i < na; i++) want[k++] = a01[i];
        want[k++] = a01[0] + 12;
        for (int i = 1; i < k; i++) for (int j = i; j > 0 && want[j] < want[j - 1]; j--) { int t = want[j]; want[j] = want[j - 1]; want[j - 1] = t; }
        int ok = 1;
        for (int i = 0; i < na; i++) ok &= m[i] == want[i];
        char w[64];
        snprintf(w, sizeof w, "%s +1", a01name);
        CHECK(ok, "one step up is not the lowest note up an octave");
        CHECK(!strcmp(display(e, P_VOICE0), w), "A01 reads \"%s\", wants \"%s\"", display(e, P_VOICE0), w);
    }
    e->setParameter(e, P_VOICE0, voicing(5));
    {
        uint8_t m[8];
        int k = notes_of(e, 0, m), ok = k == na;
        for (int i = 0; i < k && ok; i++) ok = m[i] == a01[i] + 12;
        CHECK(ok, "five steps on a five-note chord is not an octave");
    }
    for (int k = 1; k <= 3; k++) {
        e->setParameter(e, P_VOICE0, 0.5f + 0.01f * k);
        char w[64];
        snprintf(w, sizeof w, "%s +%d", a01name, k);
        CHECK(!strcmp(display(e, P_VOICE0), w), "click %d reads \"%s\"", k, display(e, P_VOICE0));
    }
    for (float v = 0.53f; v < 0.995f; v += 0.01f) e->setParameter(e, P_VOICE0, v);
    e->setParameter(e, P_VOICE0, 1.0f);
    {
        uint8_t m[8];
        int k = notes_of(e, 0, m);
        char w[64];
        snprintf(w, sizeof w, "%s +50", a01name);
        CHECK(m[k - 1] <= 108, "a full turn left A01 at %d", m[k - 1]);
        CHECK(strcmp(display(e, P_VOICE0), w), "the name claims steps that were not taken");
    }
    for (float v = 0.99f; v > 0.505f; v -= 0.01f) e->setParameter(e, P_VOICE0, v);
    e->setParameter(e, P_VOICE0, voicing(0));
    CHECK(!strcmp(display(e, P_VOICE0), a01name), "A01 back reads \"%s\"", display(e, P_VOICE0));

    /* classes: a change reaches MPC once, at the middle of its frame's share; a host's write is answered */
    {
        block(e);
        float cls_before[16];
        for (int p = 0; p < 16; p++) cls_before[p] = e->getParameter(e, P_CLASS0 + p);
        int changed = 0, t;
        for (t = 1; t < ROW_TAKES && !changed; t++) {
            g_nauto = 0;
            set(e, P_ROW0 + 3, t, ROW_TAKES);
            for (int p = 0; p < 4; p++) changed |= e->getParameter(e, P_CLASS0 + p) != cls_before[p];
        }
        CHECK(changed, "no bottom-row take changed any pad's class");
        block(e);
        for (int p = 0; p < 16; p++) {
            float v = e->getParameter(e, P_CLASS0 + p);
            int frame = (int)(v * 6);
            CHECK(v == (frame + 0.5f) / 6 && frame < 5, "A%02d class value %f is not the middle of a class's frame", p + 1, v);
            int reported = 0;
            for (int k = 0; k < g_nauto; k++) if (g_auto[k].index == P_CLASS0 + p) reported++;
            CHECK(reported == (v != cls_before[p]), "A%02d's class was reported %d times", p + 1, reported);
        }
        set(e, P_ROW0 + 3, 0, ROW_TAKES);
        block(e);
        g_nauto = 0;
        float keep = e->getParameter(e, P_CLASS0 + 3);
        e->setParameter(e, P_CLASS0 + 3, keep < 0.5f ? 0.9f : 0.1f);
        CHECK(e->getParameter(e, P_CLASS0 + 3) == keep, "a host write changed a class");
        block(e);
        CHECK(g_nauto == 1 && g_auto[0].index == P_CLASS0 + 3, "the class was not re-sent (%d reports)", g_nauto);
    }

    /* knobs are never snapped, and a Q-Link touch is ignored and answered */
    e->setParameter(e, P_ROW0, 0.2323f);
    CHECK(e->getParameter(e, P_ROW0) == 0.2323f, "row 1 snapped to %f", e->getParameter(e, P_ROW0));
    g_nauto = 0;
    e->setParameter(e, P_ROW0, 1.0f);
    CHECK(e->getParameter(e, P_ROW0) == 0.2323f, "a touch moved row 1 to %f", e->getParameter(e, P_ROW0));
    block(e);
    CHECK(g_nauto == 1 && g_auto[0].index == P_ROW0 && g_auto[0].value == 0.2323f, "the touch was not answered");
    for (float v = 0.2323f; v < 0.995f; v += 0.01f) e->setParameter(e, P_ROW0, v);   /* a turn reaches the end */
    e->setParameter(e, P_ROW0, 1.0f);
    CHECK(e->getParameter(e, P_ROW0) == 1.0f, "a turn could not reach the end");
    e->setParameter(e, P_ROW0, zone_mid(0, ROW_TAKES));
    blocks(e, 2);

    /* pads: A01 sends its chord at the pad's velocity; release sends the same notes off, even after the
     * grid changed under it */
    clear();
    midi(e, 0x90, PAD_NOTE[0], 97, 0);
    {
        int on[64], k = collect(1, on), d[8], nd = distinct(a01, na, d), ok = k == nd;
        for (int j = 0; j < k && ok; j++) ok = on[j] == d[j];
        const sent_t *s;
        int n = sent(&s), velok = 1;
        for (int i = 0; i < n; i++) velok &= !s[i].on || s[i].vel == 97;
        CHECK(ok, "A01 did not send its chord (%d notes)", k);
        CHECK(velok, "velocity did not carry through");
    }
    set(e, P_KEY, 0, 12);
    block(e);
    clear();
    midi(e, 0x80, PAD_NOTE[0], 64, 0);
    {
        int off[64], k = collect(0, off), d[8], nd = distinct(a01, na, d), ok = k == nd;
        for (int j = 0; j < k && ok; j++) ok = off[j] == d[j];
        CHECK(ok, "A01 released %d notes, not the ones it pressed", k);
    }
    set(e, P_KEY, 9, 12);
    blocks(e, 20);

    /* every pad's note plays that pad; a black key plays nothing; velocity 0 releases */
    for (int p = 0; p < 16; p++) {
        uint8_t want[8];
        int nw = notes_of(e, p, want), d[8], nd = distinct(want, nw, d);
        clear();
        midi(e, 0x90, PAD_NOTE[p], 90, 0);
        int on[64], k = collect(1, on), same = k == nd;
        for (int j = 0; j < k && same; j++) same = on[j] == d[j];
        CHECK(same, "note %d did not play A%02d's chord", PAD_NOTE[p], p + 1);
        clear();
        midi(e, 0x90, PAD_NOTE[p], 0, 0);
        { int off[64]; CHECK(collect(0, off) == nd, "velocity 0 did not release A%02d", p + 1); }
        blocks(e, 20);
    }
    clear();
    midi(e, 0x90, 61, 90, 0);
    midi(e, 0x90, 73, 90, 0);
    CHECK(sent(&(const sent_t *){0}) == 0, "a black key played something");
    midi(e, 0x80, 61, 64, 0);
    midi(e, 0x80, 73, 64, 0);

    /* the layout moved up a block and down two: one press of a middle pad moves Render with it, and
     * then all sixteen read right, the corners included */
    for (int blk = 72; blk >= 24; blk -= 48) {
        clear();
        midi(e, 0x90, blk + 4, 90, 0);
        midi(e, 0x80, blk + 4, 64, 0);
        blocks(e, 20);
        for (int p = 0; p < 16; p++) {
            uint8_t want[8];
            int nw = notes_of(e, p, want), d[8], nd = distinct(want, nw, d), note = PAD_NOTE[p] - 48 + blk;
            clear();
            midi(e, 0x90, note, 90, 0);
            int on[64], k = collect(1, on), same = k == nd;
            for (int j = 0; j < k && same; j++) same = on[j] == d[j];
            CHECK(same, "block %d: note %d did not play A%02d's chord", blk, note, p + 1);
            midi(e, 0x80, note, 64, 0);
            blocks(e, 20);
        }
    }
    /* straight from the 24 block to a corner of the 48 block: 50 is A16 of the 24 block, where Render
     * last saw the pads */
    {
        uint8_t w[8];
        int nw = notes_of(e, 15, w), d[8], nd = distinct(w, nw, d);
        clear();
        midi(e, 0x90, 50, 90, 0);
        int on[64], k = collect(1, on), same = k == nd;
        for (int j = 0; j < k && same; j++) same = on[j] == d[j];
        CHECK(same, "50 after the 24 block did not play A16");
        midi(e, 0x80, 50, 64, 0);
        blocks(e, 20);
    }
    /* a release after the block moved lets go of what its press started */
    midi(e, 0x90, 52, 90, 0);
    midi(e, 0x80, 52, 64, 0);
    blocks(e, 20);
    {
        uint8_t w[8];
        int nw = notes_of(e, 14, w), d[8], nd = distinct(w, nw, d);
        clear();
        midi(e, 0x90, 72, 90, 0);   /* A15 of the 48 block */
        blocks(e, 20);
        midi(e, 0x90, 76, 91, 0);   /* A03 of the 72 block: Render moves */
        blocks(e, 20);
        midi(e, 0x80, 76, 64, 0);
        blocks(e, 20);
        clear();
        midi(e, 0x80, 72, 64, 0);
        int off[64], k = collect(0, off), same = 1;
        for (int j = 0; j < nd; j++) { int f = 0; for (int i = 0; i < k; i++) f |= off[i] == d[j]; same &= f; }
        CHECK(same, "72's release after the block moved did not stop A15 (%d offs)", k);
        midi(e, 0x90, 52, 90, 0);   /* back to the 48 block */
        midi(e, 0x80, 52, 64, 0);
        blocks(e, 20);
    }

    /* two pads sharing a note: it only stops when both let go */
    {
        int pa = -1, pb = -1, shared = -1;
        for (int i = 0; i < 16 && pa < 0; i++)
            for (int j = i + 1; j < 16 && pa < 0; j++) {
                uint8_t mi[8], mj[8];
                int ni = notes_of(e, i, mi), nj = notes_of(e, j, mj);
                for (int x = 0; x < ni && pa < 0; x++) for (int y = 0; y < nj; y++) if (mi[x] == mj[y]) { pa = i; pb = j; shared = mi[x]; break; }
            }
        CHECK(pa >= 0, "no two pads share a note in the arrival grid");
        if (pa >= 0) {
            clear();
            midi(e, 0x90, PAD_NOTE[pa], 100, 0);
            blocks(e, 20);
            midi(e, 0x90, PAD_NOTE[pb], 101, 0);
            blocks(e, 20);
            clear();
            midi(e, 0x80, PAD_NOTE[pa], 64, 0);
            int off[64], k = collect(0, off), cut = 0;
            for (int i = 0; i < k; i++) cut |= off[i] == shared;
            CHECK(!cut, "A%02d's release cut note %d, which A%02d still holds", pa + 1, shared, pb + 1);
            clear();
            midi(e, 0x80, PAD_NOTE[pb], 64, 0);
            k = collect(0, off);
            for (int i = 0; i < k; i++) cut |= off[i] == shared;
            CHECK(cut, "note %d never stopped after both pads let go", shared);
            blocks(e, 20);
        }
    }

    /* the echo: Render's own chord arriving back as input is dropped, with its note-offs */
    clear();
    midi(e, 0x90, PAD_NOTE[0], 100, 0);
    const sent_t *s;
    int n = sent(&s);
    sent_t chord[16];
    memcpy(chord, s, n * sizeof *s);
    clear();
    for (int k = 0; k < n; k++) midi(e, 0x90, chord[k].note, chord[k].vel, 64);
    CHECK(sent(&s) == 0, "the echo fired %d notes", sent(&s));
    midi(e, 0x80, PAD_NOTE[0], 64, 0);
    int offs = sent(&s);
    { int d[8]; CHECK(offs == distinct(a01, na, d), "the pad's release after an echo sent %d offs", offs); }
    for (int k = 0; k < n; k++) midi(e, 0x80, chord[k].note, 0, 0);
    CHECK(sent(&s) == offs, "the echo's note-offs did something");
    /* a real press on a note the chord just used, at its own velocity, is a press and not an echo */
    blocks(e, 20);
    {
        int q = -1;
        for (int p = 1; p < 16 && q < 0; p++) for (int k = 0; k < na; k++) if (a01[k] == PAD_NOTE[p]) { q = p; break; }
        CHECK(q > 0, "no pad's own note is in A01's chord; the echo test needs one");
        if (q > 0) {
            clear();
            midi(e, 0x90, PAD_NOTE[0], 100, 0);
            int first = sent(&s);
            midi(e, 0x90, PAD_NOTE[q], 83, 32);
            CHECK(sent(&s) > first, "a quick second press on A%02d was taken for an echo", q + 1);
            midi(e, 0x80, PAD_NOTE[0], 64, 0);
            midi(e, 0x80, PAD_NOTE[q], 64, 0);
        }
    }
    /* the burst cap stops a loop feeding itself */
    blocks(e, 20);
    clear();
    for (int k = 0; k < 40; k++) midi(e, 0x90, PAD_NOTE[k % 16], 1 + k, k);
    {
        int on[1024], k = collect(1, on);
        CHECK(k <= 12 * 5, "a burst sent %d notes", k);
        CHECK(k > 0, "the burst cap stopped everything");
    }
    for (int k = 0; k < 16; k++) midi(e, 0x80, PAD_NOTE[k], 64, 0);
    blocks(e, 40);

    /* ---- articulation, on A01's five notes ---- */
    const double SR = 44100;
    static const int WANT[4][5] = {{0, 1, 2, 3, 4}, {4, 3, 2, 1, 0}, {0, 4, 1, 3, 2}, {2, 1, 3, 0, 4}};
    static const int SWEEP_MS[5] = {0, 25, 60, 120, 320};
    /* Strum at Medium: each Direction strikes the notes in its order; the first note goes out at the
     * press; every onset is after the one before; the whole sweep is Medium's 60 ms scaled by the
     * press's force (1.3 soft to 0.7 hard) within the 15 percent a strike may vary; velocities stay in
     * the strum's weights around the press's */
    set(e, P_STRUM, 2, 5);
    for (int d = 0; d < 4; d++) {
        set(e, P_DIR, d, 5);
        for (int strike = 0; strike < 6; strike++) {
            blocks(e, 40);
            clear();
            midi(e, 0x90, PAD_NOTE[0], 100, 17);
            blocks(e, 60);
            int ns = sent(&s), k = 0, rising = 1, velok = 1;
            unsigned long long t0 = 0, last = 0;
            for (int i = 0; i < ns; i++) {
                if (!s[i].on) continue;
                if (k == 0) t0 = s[i].at;
                else rising &= s[i].at > last;
                last = s[i].at;
                CHECK(k < 5 && s[i].note == a01[WANT[d][k]], "direction %d note %d: %d, wants %d", d, k, s[i].note, k < 5 ? a01[WANT[d][k]] : -1);
                velok &= s[i].vel >= 100 * 0.85 * 0.88 * 0.95 - 1 && s[i].vel <= 100 * 1.05 + 1;
                k++;
            }
            double sweep = (last - t0) / SR, want = 0.060 * (1.3 - 0.6 * 100 / 127.0);
            CHECK(k == 5 && rising, "direction %d strummed %d notes, rising %d", d, k, rising);
            CHECK(sweep >= want * 0.85 - 0.001 && sweep <= want * 1.15 + 0.001, "direction %d sweep %.1f ms, wants %.1f +/- 15%%", d, sweep * 1000, want * 1000);
            CHECK(velok, "direction %d: a velocity outside the strum's weights", d);
            midi(e, 0x80, PAD_NOTE[0], 64, 0);
        }
    }
    set(e, P_DIR, 0, 5);
    /* over many strikes: harder is faster, the first note struck is louder than the last, the inner
     * voices sit under the bass and the top, and no two strikes are alike */
    {
        double sweep_soft = 0, sweep_hard = 0, first = 0, lastv = 0, outer = 0, inner = 0;
        int n_out = 0, n_in = 0, distinct_sweeps = 0;
        unsigned long long prev_sweep[2] = {0, 0};   /* the last sweep at each force */
        for (int r = 0; r < 60; r++) {
            int vel = r % 2 ? 120 : 30;
            blocks(e, 40);
            clear();
            midi(e, 0x90, PAD_NOTE[0], vel, 0);
            blocks(e, 60);
            int ns = sent(&s), k = 0;
            unsigned long long t0 = 0, tl = 0;
            for (int i = 0; i < ns; i++) {
                if (!s[i].on) continue;
                if (k == 0) { t0 = s[i].at; if (vel == 120) first += s[i].vel / 120.0; }
                tl = s[i].at;
                if (k == 4 && vel == 120) lastv += s[i].vel / 120.0;
                if (vel == 120) {
                    int outer_note = s[i].note == a01[0] || s[i].note == a01[4];
                    if (outer_note) { outer += s[i].vel / 120.0; n_out++; } else { inner += s[i].vel / 120.0; n_in++; }
                }
                k++;
            }
            if (vel == 120) sweep_hard += tl - t0; else sweep_soft += tl - t0;
            distinct_sweeps += (tl - t0) != prev_sweep[r % 2];
            prev_sweep[r % 2] = tl - t0;
            midi(e, 0x80, PAD_NOTE[0], 64, 0);
        }
        CHECK(sweep_hard < sweep_soft * 0.8, "a hard strike is not faster: %.1f against %.1f ms", sweep_hard / 30 / SR * 1000, sweep_soft / 30 / SR * 1000);
        CHECK(first > lastv * 1.08, "the first note struck does not trail off to the last (%.2f against %.2f)", first / 30, lastv / 30);
        CHECK(outer / n_out > inner / n_in * 1.06, "inner voices are not under the outer ones (%.2f against %.2f)", inner / n_in, outer / n_out);
        CHECK(distinct_sweeps > 50, "strikes repeat: only %d of 60 sweeps differed from the last at the same force", distinct_sweeps);
    }
    /* Off is a block chord at the press's velocity */
    set(e, P_STRUM, 0, 5);
    blocks(e, 40);
    clear();
    midi(e, 0x90, PAD_NOTE[0], 77, 0);
    {
        int ns = sent(&s), ok = ns == 5;
        for (int i = 0; i < ns; i++) ok &= s[i].on && s[i].vel == 77 && s[i].at == s[0].at;
        CHECK(ok, "Strum Off is not a block chord at the press's velocity");
    }
    midi(e, 0x80, PAD_NOTE[0], 64, 0);
    /* a release mid-strum: Roll; let go after the first note. The first stops then; the other four
     * each start on their turn and last as long as the pad was held. */
    set(e, P_STRUM, 4, 5);
    blocks(e, 40);
    clear();
    midi(e, 0x90, PAD_NOTE[0], 100, 0);
    CHECK(sent(&s) == 1, "Roll sent %d notes at the press, wants 1", sent(&s));
    unsigned long long t0 = s[0].at;
    blocks(e, 4);   /* about 23 ms, well inside Roll's first gap */
    midi(e, 0x80, PAD_NOTE[0], 64, 0);
    blocks(e, 160);
    {
        int ns = sent(&s), ons = 0, offs2 = 0;
        unsigned long long rel = 0;
        for (int i = 0; i < ns; i++) if (!s[i].on && s[i].note == a01[0]) { rel = s[i].at; break; }
        CHECK(rel > t0, "the first note never stopped");
        unsigned long long held = rel - t0;
        for (int k = 1; k < 5; k++) {
            unsigned long long on_at = 0, off_at = 0;
            for (int i = 0; i < ns; i++) {
                if (s[i].note != a01[k]) continue;
                if (s[i].on) { on_at = s[i].at; ons++; } else { off_at = s[i].at; offs2++; }
            }
            unsigned long long want_hold = held > (unsigned long long)llround(0.040 * SR) ? held : (unsigned long long)llround(0.040 * SR);
            CHECK(on_at > rel && off_at == on_at + want_hold, "note %d: on +%llu off +%llu, wants held %llu", k, on_at - t0, off_at - t0, want_hold);
        }
        CHECK(ons == 4 && offs2 == 4, "waiting notes: %d on, %d off", ons, offs2);
    }
    /* a tap shorter than a block still gives each waiting note 40 ms */
    blocks(e, 80);
    clear();
    midi(e, 0x90, PAD_NOTE[0], 100, 0);
    midi(e, 0x80, PAD_NOTE[0], 64, 5);
    blocks(e, 160);
    {
        int ns = sent(&s);
        unsigned long long on_at = 0, off_at = 0;
        for (int i = 0; i < ns; i++) if (s[i].note == a01[4]) { if (s[i].on) on_at = s[i].at; else off_at = s[i].at; }
        CHECK(on_at && off_at - on_at == (unsigned long long)llround(0.040 * SR), "a tap held its last note %llu samples", off_at - on_at);
    }
    /* striking the pad again mid-strum cancels what the first strike had waiting */
    blocks(e, 80);
    clear();
    midi(e, 0x90, PAD_NOTE[0], 100, 0);
    blocks(e, 4);
    midi(e, 0x90, PAD_NOTE[0], 90, 0);
    blocks(e, 160);
    {
        int ns = sent(&s), ons = 0;
        for (int i = 0; i < ns; i++) ons += s[i].on;
        CHECK(ons == 6, "two strikes sent %d notes, wants 1 then 5", ons);
    }
    midi(e, 0x80, PAD_NOTE[0], 64, 0);
    blocks(e, 160);
    { int sounding = 0, nz = sent(&s); for (int i = 0; i < nz; i++) sounding += s[i].on ? 1 : -1;
      CHECK(sounding == 0, "%d notes left sounding after the strum tests", sounding); }
    set(e, P_STRUM, 0, 5);
    (void)SWEEP_MS;
    /* Humanize at Drunk (125 percent): up to 55 ms x 1.25 late, never early, velocity within
     * 1 +/- 0.30 x 1.25 of the press, held to 0.35 to 1.25 */
    set(e, P_HUM, 4, 5);
    {
        int late = 0, varied = 0, ok = 1;
        for (int r = 0; r < 30; r++) {
            blocks(e, 40);
            clear();
            midi(e, 0x90, PAD_NOTE[0], 80, 0);
            blocks(e, 20);
            int ns = sent(&s);
            unsigned long long tp = 0;
            for (int i = 0; i < ns; i++) if (s[i].on && (!tp || s[i].at < tp)) tp = s[i].at;
            for (int i = 0; i < ns; i++) {
                if (!s[i].on) continue;
                double dt = (double)(s[i].at - tp) / SR;
                ok &= dt >= 0 && dt <= 0.055 * 1.25 + 1e-9 && s[i].vel >= 50 && s[i].vel <= 100;
                late += s[i].at > tp;
                varied += s[i].vel != 80;
            }
            midi(e, 0x80, PAD_NOTE[0], 64, 0);
        }
        CHECK(ok, "a humanized note fell outside render.html's bounds");
        CHECK(late > 30 && varied > 30, "Humanize did too little: %d late, %d varied", late, varied);
    }
    set(e, P_HUM, 0, 5);

    /* ---- Learn (0.5), on fresh instances ---- */
    {
        AEffect *f = entry(master);
        f->dispatcher(f, effSetSampleRate, 0, 0, NULL, 44100.0f);
        for (int i = 0; i < NPARAMS; i++)
            if (i < P_CLASS0 || i >= P_LEARN) f->setParameter(f, i, f->getParameter(f, i));   /* a new project's restore */
        set(f, P_STRUM, 0, 5);
        blocks(f, 2);
        CHECK(!strcmp(display(f, P_LEARN), "Tap to learn"), "Learn starts on %s", display(f, P_LEARN));

        /* every key and scale, in three registers between them */
        int learned_all = 1, read_all = 1, silent_all = 1, quiet = 1, prompt = 1;
        for (int key = 0; key < 12; key++)
            for (int sc = 0; sc < 9; sc++) {
                int root = 36 + (key + sc) % 3 * 12 + key;
                f->setParameter(f, P_LEARN, 1.0f);
                prompt &= !strcmp(display(f, P_LEARN), "Play pads 1-8");
                clear();
                for (int k = 0; k < 8; k++) { midi(f, 0x90, pp_note(root, sc, k), 100, 0); midi(f, 0x80, pp_note(root, sc, k), 64, 0); }
                block(f);
                quiet &= sent(&(const sent_t *){0}) == 0;
                g_nauto = 0;
                display(f, P_LEARN);   /* MPC's poll is the message side's clock: it takes the layout */
                block(f);
                int ok = reported(P_KEY, zone_mid(key, 12)) && reported(P_SCALE, zone_mid(sc, 9)) &&
                         reported(P_LEARN, 0.0f) && f->getParameter(f, P_LEARN) == 0.0f && reported(P_MAPROOT, zone_mid(root + 1, 129)) &&
                         reported(P_MAPSCALE, zone_mid(sc, 9)) && !strcmp(display(f, P_KEY), NOTE[key]) &&
                         !strcmp(display(f, P_SCALE), SCALE_NAME[sc]) && !strcmp(display(f, P_LEARN), "Learned") &&
                         !strcmp(display(f, P_MAPROOT), bank_text(root));
                if (!ok && learned_all) printf("  first not learned: %s %s from %d (dial %s)\n", NOTE[key], SCALE_NAME[sc], root, display(f, P_LEARN));
                learned_all &= ok;
                for (int p = 0; p < 16; p++) {
                    int r = plays_pad(f, pp_note(root, sc, p), p);
                    if (!r && read_all) printf("  first misread: %s %s from %d, A%02d\n", NOTE[key], SCALE_NAME[sc], root, p + 1);
                    read_all &= r;
                }
                /* since 0.6 a note above A16 or below A01 is another bank's pad, so only a note between
                 * two steps of the scale is outside the layout */
                for (int k = 1; k < 7; k++)
                    if (SCALE[sc][k] - SCALE[sc][k - 1] >= 2) { silent_all &= plays_nothing(f, root + SCALE[sc][k - 1] + 1); break; }
            }
        CHECK(prompt, "pressing Learn did not ask for pads 1 to 8");
        CHECK(quiet, "a sweep played chords");
        CHECK(learned_all, "Learn did not take every key and scale");
        CHECK(read_all, "a learned layout misread a pad");
        CHECK(silent_all, "a note outside a learned layout played");

        /* refused sweeps say why and keep listening; a press that is not the next pad up starts again */
        f->setParameter(f, P_LEARN, 1.0f);
        static const int penta[8] = {60, 62, 64, 67, 69, 72, 74, 76}, chrom[8] = {60, 61, 62, 63, 64, 65, 66, 67};
        sweep(f, penta, 8);
        block(f);
        CHECK(!strcmp(display(f, P_LEARN), "Unknown scale"), "a pentatonic sweep read \"%s\"", display(f, P_LEARN));
        sweep(f, chrom, 8);
        block(f);
        CHECK(!strcmp(display(f, P_LEARN), "Again from pad 1"), "a chromatic sweep read \"%s\"", display(f, P_LEARN));
        static const int restart[10] = {60, 62, 50, 52, 53, 55, 57, 58, 60, 62};   /* D minor from 50, after a false start */
        sweep(f, restart, 3);
        block(f);
        CHECK(!strcmp(display(f, P_LEARN), "Learning 1 of 8"), "a lower press did not start again (\"%s\")", display(f, P_LEARN));
        sweep(f, restart + 3, 7);
        block(f);
        display(f, P_LEARN);
        block(f);
        CHECK(!strcmp(display(f, P_KEY), "D") && !strcmp(display(f, P_SCALE), "Natural minor") && !strcmp(display(f, P_LEARN), "Learned"),
              "after a false start: Key %s, Scale %s, Learn %s", display(f, P_KEY), display(f, P_SCALE), display(f, P_LEARN));
        CHECK(plays_pad(f, 50, 0) && plays_pad(f, 74, 14) && plays_pad(f, 76, 15), "D minor from 50 misread a pad");

        /* Learn turned off mid-sweep: the pads play again, in the layout already learned */
        static const int part[3] = {60, 62, 64};
        f->setParameter(f, P_LEARN, 1.0f);
        sweep(f, part, 3);
        block(f);
        f->setParameter(f, P_LEARN, 0.0f);
        block(f);
        CHECK(!strcmp(display(f, P_LEARN), "Learned") && plays_pad(f, 53, 2), "Learn off mid-sweep did not go back to D minor");

        /* the banks: each two octaves above the last; a middle pad of another bank moves Render there,
         * the corners follow the bank last seen, and Bank shows pad 1's note on it (D minor from 50) */
        {
            int ok = 1;
            for (int bk = 1; bk >= -1; bk -= 2) {
                int root = 50 + 24 * bk;
                ok &= plays_pad(f, pp_note(root, 1, 4), 4) && !strcmp(display(f, P_MAPROOT), bank_text(root));
                for (int p = 0; p < 16; p++) ok &= plays_pad(f, pp_note(root, 1, p), p);
            }
            CHECK(ok, "a learned layout did not follow the banks (Bank reads %s)", display(f, P_MAPROOT));
            /* 50 is A15 of the bank below, where Render last saw the pads; a middle pad moves it up */
            CHECK(plays_pad(f, 50, 14) && plays_pad(f, 57, 4) && plays_pad(f, 50, 0) && !strcmp(display(f, P_MAPROOT), bank_text(50)),
                  "the corners did not follow the bank last seen");
        }
        f->dispatcher(f, effClose, 0, 0, NULL, 0);
    }
    /* a project restores its learned layout, and never comes back listening */
    {
        AEffect *h = entry(master);
        h->dispatcher(h, effSetSampleRate, 0, 0, NULL, 44100.0f);
        g_nauto = 0;
        for (int i = 0; i < NPARAMS; i++) {
            if (i >= P_CLASS0 && i < P_LEARN) continue;
            float v = i == P_LEARN ? 1.0f : i == P_MAPROOT ? zone_mid(57, 129) : i == P_MAPSCALE ? zone_mid(1, 9) :
                      i == P_KEY ? zone_mid(8, 12) : i == P_STRUM ? zone_mid(0, 5) : h->getParameter(h, i);
            h->setParameter(h, i, v);
        }
        block(h);
        CHECK(reported(P_LEARN, 0.0f) && strcmp(display(h, P_LEARN), "Play pads 1-8"),
              "a project came back listening (\"%s\")", display(h, P_LEARN));
        CHECK(!strcmp(display(h, P_LEARN), "Learned") && !strcmp(display(h, P_MAPROOT), "Pad 1: G#2") && display(h, P_VOICE0)[0],
              "the restored layout shows \"%s\", Bank \"%s\"", display(h, P_LEARN), display(h, P_MAPROOT));
        CHECK(plays_pad(h, 56, 0) && plays_pad(h, 58, 1) && plays_pad(h, 68, 7) && plays_pad(h, 82, 15),
              "the restored layout misread a pad");
        {
            int colored = 1;
            for (int p = 0; p < 16; p++) colored &= h->getParameter(h, P_CLASS0 + p) != (5 + 0.5f) / 6;
            CHECK(colored, "a restored layout left the bands gray");
        }
        h->dispatcher(h, effClose, 0, 0, NULL, 0);
    }

    /* ---- Render versions (0.7) ---- */
    versions_none_is_06(old);
    versions_taps();
    voicing_heard_while_held();
    versions_first_tap();
    versions_resets();
    reopened_as_mpc_does();
    versions_saved();
    versions_every_chord();
    arp_all();
    second_chords();
    arp_turned_mid_strum();
    by_hand_kept();
    one_note_two_banks();

    e->dispatcher(e, effClose, 0, 0, NULL, 0);
    printf(fails ? "%d FAILED\n" : "all checks passed\n", fails);
    return fails ? 1 : 0;
}
