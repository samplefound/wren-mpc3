/* Wren for MPC OS standalone (Render until 0.8): a MIDI chord tool as a VST2 instrument.
 *
 * Since 0.5 the pads can be read in any key: Learn takes a sweep of pads 1 to 8 in MPC's Pad Perform
 * layout and reads the pads, and Render's own Key and Scale, from it (see LEARN). Since 0.6 Learn is
 * a button, nothing plays until something is learned, and a learned layout follows the pad banks.
 *
 * Since 0.7, Render versions (see VERSIONS): hold a pad and tap SUS, COLOR or FLIP in the page's header
 * to step that pad through other versions of its chord while it keeps sounding. versions.h is Found OS's,
 * copied unchanged.
 *
 * Since 1.1, an arp (arp.h, and THE ARP below), off until a pattern is picked on the page's second tab.
 *
 * Pads pressed on Render's own track come in as notes; each pad's chord goes out through the
 * plugin's own ALSA sequencer port (client "Wren" since the 2026-12-26 rename, port "MIDI Out"), which MPC lists as
 * "Wren MIDI Out", to whatever track takes that port as its input: a keygroup, or a plugin.
 * MPC ignores the MIDI a VST2 plugin sends back through the host, which is why the port exists;
 * Generate proved the route on this One+ on 2026-09-27.
 *
 * The chords are render.html's own: engine.h is its generator ported to C and held to it chord for
 * chord by tools/parity.py. Every dial on the page is live:
 *   - Rows: each dial steps its row of pads through the rows the web generator makes, from seeds
 *     shared by all four rows, so with every Rows dial at its first position the grid is exactly
 *     one press of the web's Generate;
 *   - Genre, Size, Deviation, Bass, Voice-lead, Scale, Key and Octave are the web's controls;
 *   - Humanize and Direction are render.html's; Strum is a human sweep rather than the page's equal
 *     gaps (see SWEEP_MS);
 *   - each pad's chord name is the value text of that pad's voicing parameter, a tap then the main
 *     wheel steps its voicing, and its color band is a filmstrip bound to a class parameter the
 *     plugin sets itself.
 *
 * Threads, as in Generate: the host calls setParameter from its message side, and
 * processReplacing and processEvents from its audio thread. Every chord change happens on the
 * message side, which publishes a flat table of the sixteen chords; the audio side takes it with a
 * trylock and never waits.
 */
#include <math.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifndef HOST_TEST
#include <alsa/asoundlib.h>   /* types and macros only: the library itself is opened at run time */
#include <dlfcn.h>
#endif

/* ---- VST2 ABI (hand-written; no Steinberg SDK) -------------------------------------------- */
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
typedef struct {
    double samplePos, sampleRate, nanoSeconds, ppqPos, tempo, barStartPos, cycleStartPos, cycleEndPos;
    int32_t timeSigNumerator, timeSigDenominator, smpteOffset, smpteFrameRate, samplesToNextClock, flags;
} VstTimeInfo;
typedef struct { int32_t type, byteSize, deltaFrames, flags; char data[16]; } VstEvent;
typedef struct {
    int32_t type, byteSize, deltaFrames, flags, noteLength, noteOffset;
    unsigned char midiData[4];
    char detune, noteOffVelocity, reserved1, reserved2;
} VstMidiEvent;
typedef struct { int32_t numEvents; intptr_t reserved; VstEvent *events[2]; } VstEvents;

enum {
    effOpen = 0, effClose = 1, effGetParamLabel = 6, effGetParamDisplay = 7, effGetParamName = 8,
    effSetSampleRate = 10, effSetBlockSize = 11, effMainsChanged = 12, effProcessEvents = 25,
    effCanBeAutomated = 26, effGetPlugCategory = 35, effGetEffectName = 45, effGetVendorString = 47,
    effGetProductString = 48, effGetVendorVersion = 49, effCanDo = 51, effGetVstVersion = 58,
};
enum { audioMasterAutomate = 0, audioMasterGetTime = 7, audioMasterUpdateDisplay = 42 };
enum { kVstTransportPlaying = 1 << 1, kVstPpqPosValid = 1 << 9, kVstTempoValid = 1 << 10 };
enum { kVstMidiType = 1 };
enum { effFlagsCanReplacing = 1 << 4, effFlagsIsSynth = 1 << 8 };

/* ---- identity ----------------------------------------------------------------------------- */
#define PLUG_NAME "Wren"
#define PLUG_VENDOR "Sample Found"
#define PLUG_UID 0x5346526e /* 'SFRn' */
#define PLUG_VERSION 10102  /* 1.1.2: major x 10000 + minor x 100 + patch */

#include "engine.h"
#include "versions.h"
#include "arp.h"

static const char *const NOTE_NAMES[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
/* The band's frames: engine.h's first five classes in order (a bare dim never reaches a pad), then,
 * since 0.6, none: the gray a band shows before Learn, when the pads have no chords. */
#define NBAND 6
#define BAND_NONE 5
static const char *const CLASS_WORD[NBAND] = {"Major", "Minor", "Dominant", "Sus", "Augmented", "None"};

/* ---- parameters: the VST index is the position, so never reorder, only append ---------------
 * Saved projects store values by index, and Q-Links follow the same order. tools/layout.py
 * places each one on the page. Rows run top to bottom as the page and the Q-Links do, so Row 1 is
 * the top row of pads, A13 to A16. */
enum {
    P_ROW0 = 0, P_GENRE = 4, P_SIZE, P_DEV, P_BASS, P_HUM, P_STRUM, P_DIR, P_VL, P_SCALE, P_KEY, P_OCT,
    P_VOICE0 = 15, P_CLASS0 = 31,
    /* since 0.5: the Pads dial (Learn), and the learned layout, saved with the project */
    P_LEARN = 47, P_MAPROOT, P_MAPSCALE,
    /* since 0.7, Render versions (see VERSIONS), all after 0.6's 50 so a saved project opens unchanged:
     * each pad's version, saved with the project; the SUS, COLOR and FLIP cells' taps, buttons like Learn;
     * and the three cells' looks, which the plugin sets as it does the bands */
    P_VER0 = 50, P_FAM0 = 66, P_CELL0 = 69,
    /* since 1.1, the arp, on the second tab: four dials, and Hold, a button that is saved */
    P_ARP = 72, P_RATE, P_OCTS, P_GATE, P_HOLD, NPARAMS = 77
};
_Static_assert(P_MAPSCALE == 49 && P_VER0 == P_MAPSCALE + 1 && P_FAM0 == P_VER0 + 16 && P_CELL0 == P_FAM0 + VER_FAMILIES &&
               P_ARP == P_CELL0 + VER_FAMILIES && NPARAMS == P_HOLD + 1, "parameters are only ever appended");
#define MAP_ROOT_ZONES 129      /* 0 = nothing learned, else A01's note + 1 */
#define NDIALS 15
/* A pad's voicing: one click of the main wheel is one inversion. MPC steps a control by 0.01 a
 * click, measured on this One+, so the position is read to the nearest hundredth and 0.5 is the
 * chord as generated. The test build used 13 even zones, which took 6 to 8 clicks a step (Worn PK,
 * 2026-09-29). Steps past the playable range do nothing and the name shows only the steps taken. */
#define VOICE_RANGE 50

static const char *const GENRE_WORD[] = {"Ambient", "Gospel", "House", "Lo-fi / Boom Bap", "Neo-Soul / R&B", "Pop / Rock", "Trap"};
static const char *const SIZE_WORD[] = {"Triad", "7th", "9th"};
static const char *const DEV_WORD[] = {"Tight", "Balanced", "Loose"};
static const char *const BASS_WORD[] = {"Off", "Root", "Chord tone"};
static const char *const HUM_WORD[] = {"Mechanical", "Rigid", "Loose", "Sloppy", "Drunk"};
static const char *const STRUM_WORD[] = {"Off", "Tight", "Medium", "Wide", "Roll"};
static const char *const DIR_WORD[] = {"Up", "Down", "Outside-in", "Inside-out", "Random"};
static const char *const VL_WORD[] = {"Off", "On"};
static const char *const SCALE_WORD[] = {"Major", "Natural minor", "Dorian", "Phrygian", "Lydian", "Mixolydian",
                                         "Locrian", "Harmonic minor", "Melodic minor"};
static const char *const OCT_WORD[] = {"-1", "0", "+1"};

/* A Rows dial has ROW_TAKES positions, Generate's count of takes for the same reason: at MPC's 0.01 a
 * click that is five clicks a position, where a hundred positions were too fine to step through on a
 * Q-Link. Position k is the k-th DIFFERENT row the web generator makes for that row of pads, over
 * seeds 0, 1, 2 and on, so turning always changes something while there is something left to change.
 * A narrow setting runs out (Lo-fi, Tight, 7th, Root bass has only its three progressions), and past
 * the last different row the positions wrap round to the first. ROW_SEARCH seeds are tried. */
#define ROW_TAKES 20
#define ROW_SEARCH 160

/* Each dial's zone count and its words (NULL: the display is worked out elsewhere). A new instance
 * arrives on Lo-fi in A natural minor, with Size and Bass at Lo-fi's own defaults, and since 1.1 on Strum Tight, as every
 * Wren does (features.md, 2026-12-28; Off until then). A saved project brings its own value back. */
static const struct { const char *name; int zones; const char *const *word; int start; } DIAL[NDIALS] = {
    {"Row A13-16", ROW_TAKES, NULL, 0}, {"Row A09-12", ROW_TAKES, NULL, 0},
    {"Row A05-08", ROW_TAKES, NULL, 0}, {"Row A01-04", ROW_TAKES, NULL, 0},
    {"Genre", 7, GENRE_WORD, 3}, {"Size", 3, SIZE_WORD, 1}, {"Deviation", 3, DEV_WORD, 1}, {"Bass", 3, BASS_WORD, 1},
    {"Humanize", 5, HUM_WORD, 0}, {"Strum", 5, STRUM_WORD, 1}, {"Direction", 5, DIR_WORD, 0}, {"Voice-lead", 2, VL_WORD, 0},
    {"Scale", 9, SCALE_WORD, 1}, {"Key", 12, NOTE_NAMES, 9}, {"Octave", 3, OCT_WORD, 1},
};

/* The arp's four dials and Hold, in the parameters' order. A new instance has it off: MPC has an arp of its own that works
 * on Wren's chords (Worn PK, 2026-12-28), so this one waits to be asked. */
static const struct { const char *name; int zones, start; } ARP_DIAL[5] = {
    {"Arp Pattern", ARP_PATTERNS + 1, 0}, {"Arp Rate", ARP_RATES, 4}, {"Arp Octaves", ARP_OCTAVES, 0},
    {"Arp Gate", ARP_GATES, 11}, {"Arp Hold", 2, 0},
};

/* ---- VERSIONS, since 0.7 (Worn PK's calls, 2026-12-15, from mockups/plugin-tiles/) -----------------
 * Found OS's Render versions (0.10.31, settled 2026-12-08), on the plugin's page: hold
 * a Render pad and tap SUS, COLOR or FLIP, three touch cells in the header ("let's utilize the touch screen since
 * everything else is mapped to a Q-link or pad"; no Q-Link). Each tap steps the held pad to its next version in that
 * family while the chord keeps sounding, played again at the pad's own press velocity; let go and the pad keeps it.
 * versions.h makes the versions, copied from Found OS unchanged: true chord shapes on the dealt chord's root, a family
 * never offering the chord dealt, so 3 or 4 a family. What the taps do is Found OS's, exactly:
 *   - past a family's last version the pad goes back as dealt, and the next tap starts the family again; a tap on
 *     another family goes to that family's first (Found OS's render::version_step);
 *   - with several pads held, the tap steps the last pad played while it is still held, else the first held, the
 *     lowest pad number (render_version_pad); with none held a tap does nothing;
 *   - a new take on a row (its Rows dial) puts that row's four pads back as dealt; Genre, Size, Bass or Deviation deal
 *     every row anew and put every pad back. Never on a restore (a control's first value), since MPC restores the
 *     knobs in no guaranteed order and the versions are restored with them.
 * Key, Scale (Learn), Octave, Voice-lead, Humanize, Strum and Direction keep
 * the versions, as Found OS keeps them across the project's key and scale; a note out of the key is named on the pad's
 * own label after a middot (Worn PK's "A7 · C#"), after the voicing's steps when it has some ("A7 +1 · C#"). With no
 * version set a pad is exactly what 0.6 dealt, so the parity with render.html still holds. */
#define VER_NAME_MAX 23   /* a pad's name fits effGetParamDisplay's 24 bytes, as every display here does */
#define NCELL 16          /* a cell's looks: idle, held with 0 to 4 versions, playing step s of 1 to 4 */
#define CELL_IDLE 0
static const char *const FAM_WORD[VER_FAMILIES] = {"SUS", "COLOR", "FLIP"};

/* A cell's look for a pad (NULL: no pad held): its frame in the cell's filmstrip, tools/make_art.py's order. */
static int cell_frame(const uint8_t *counts, int version, int f) {
    if (!counts) return CELL_IDLE;
    int n = counts[f] > VER_STEPS ? VER_STEPS : counts[f];
    if (version >= 1 && (version - 1) / VER_STEPS == f && n) {
        int step = (version - 1) % VER_STEPS;
        return 1 + (VER_STEPS + 1) + n * (n - 1) / 2 + (step < n ? step : n - 1);
    }
    return 1 + n;
}

/* Found OS's render::version_step: a pad's next version when family `f` is tapped. `count`: how many it offers. */
static int version_step(int current, int f, int count) {
    if (count <= 0) return current;
    if (current >= 1 && (current - 1) / VER_STEPS == f) {
        int step = (current - 1) % VER_STEPS + 1;
        return step < count ? 1 + f * VER_STEPS + step : 0;
    }
    return 1 + f * VER_STEPS;
}

/* Found OS's render_version_pad: of the pads held (a bit each), the last played while it is held, else the first. */
static int version_pad(unsigned held, int last) {
    if (last >= 0 && last < 16 && (held >> last & 1)) return last;
    for (int p = 0; p < 16; p++) if (held >> p & 1) return p;
    return -1;
}

static int zones_of(int i) {
    return i < NDIALS ? DIAL[i].zones : i < P_CLASS0 ? 2 * VOICE_RANGE + 1 : i < P_LEARN ? NBAND :
           i == P_LEARN ? 2 : i == P_MAPROOT ? MAP_ROOT_ZONES : i == P_MAPSCALE ? ENG_SCALES_N :
           i < P_FAM0 ? VER_CODES : i < P_CELL0 ? 2 : i < P_ARP ? NCELL : ARP_DIAL[i - P_ARP].zones;
}

/* ---- pads in, chords out ---------------------------------------------------------------------
 * A pad on a plugin track sends a note, and which note is MPC's Pad Perform: one setting for the whole
 * project, a key and scale with pad 1 on the root and each pad the next degree up, so A01 to A16 are
 * sixteen degrees spanning two octaves and a step. Pad Perform's banks each start on the root two
 * octaves above the last (measured on the Live III, 2026-11-22: 53 and 77 from pad 1 on two banks),
 * which is the move 0.1 to 0.5 saw on the One+ and took for an unknown "two-octave step". Its octave
 * buttons move every note by one octave (Worn PK, the same day).
 *
 * LEARN, since 0.5 (Worn PK's call, 2026-11-22). Worn PK set Pad Perform to his song's key to play a
 * melody by hand, and every Render pad read as another pad, since 0.1 to 0.4 read only C major. He
 * wanted Render to read the project's key and scale instead. A plugin cannot: Akai's host passes
 * tempo, transport and parameters and nothing about key or Pad Perform, Pad Perform is written only
 * into the project file when it is saved, and the MPC app holds the pads' own MIDI input to itself
 * (all three checked on the Live III, 3.10.1). So the pads tell Render: tap Learn and play pads 1 to 8
 * along the bottom row, left to right. In Pad Perform's layout those eight are one octave of the scale
 * from its root, the only eight notes that span exactly an octave in seven rising steps of one to
 * three semitones. Render matches them against its nine scales and then knows A01's note and the
 * scale, sets its own Key and Scale to match (on the page they are read-outs since 0.6), turns the
 * button off, and saves the layout with the project (P_MAPROOT, P_MAPSCALE). While it listens the pads
 * play nothing. A press that is not the next note up starts the sweep again from that press, and eight
 * notes that do not fit say why. SINCE 0.6, NOTHING PLAYS UNTIL SOMETHING IS LEARNED: Key and Scale
 * read blank, and so do the pads and their bands (Worn PK's design, 2026-11-22; blank and silent rather
 * than an assumed C major follows from "blank until Learn").
 *
 * A learned layout follows the banks, since 0.6, as the C major reading always did: a note's place in
 * its two-octave block above the root names the pad outright for A03 to A14, and every press of one of
 * those records which bank the pads are on. A01, A02, A15 and A16 are the ambiguous four, since A15
 * and A16 send what the next bank's A01 and A02 do, so they are read in the bank last seen, starting
 * from the one learned. The Bank read-out shows pad 1's note on that bank. 0.5 read only the bank it
 * learned on, and a project that reopened on another bank misread (Worn PK, 2026-11-22). An octave
 * button's one-octave move cannot be told from a different pad, so it needs Learn again. A note
 * outside the layout is ignored and logged: a guess would play some other pad's chord. */
#define LAYOUT_SPAN 24          /* a bank is two octaves above the last */
#define LEARN_PADS 8
enum { LF_NONE, LF_RESTART, LF_SCALE };   /* why the last eight did not take */

#define MIDI_CHANNEL 1
#define MAX_NOTES 8

/* Humanize and Direction are render.html's own. Humanize (HUM_AMT, the Feel stops) delays each note by
 * up to 55 ms times its amount, one-sided so nothing lands before the press, and scales its level by
 * up to 30 percent times its amount either way, held to 0.35 to 1.25 as the page holds its gain; on the
 * MPC the level is the note's velocity. Direction is the page's order of the notes.
 *
 * STRUM IS NOT THE PAGE'S, since 0.3 (2026-09-29). The page puts an equal gap between every pair of
 * notes at one velocity, and Worn PK found it too mechanical to use. What a hand does instead, and
 * what each piece below answers:
 *   - A strum is one SWEEP across the chord, so its length is the stop's (SWEEP_MS) whatever the note
 *     count, where the page's per-note gap made five notes take a quarter longer than four. And it is
 *     quick: a normal guitar strum crosses six strings in 20 to 50 ms, where the page's Tight took 72
 *     ms across five notes.
 *   - The hand speeds up through it: onsets follow the sweep's fraction to the power SWEEP_CURVE,
 *     under 1, so each gap is a little shorter than the last.
 *   - Harder is faster: the sweep scales from 1.3 times at the softest press to 0.7 at the hardest.
 *   - The first note struck is the strongest and the rest trail off to 85 percent, and the inner voices
 *     sit under the bass and the top note (INNER_WEIGHT), as a hand and a pianist both voice a chord.
 *   - No two strikes are the same: the sweep varies by 15 percent, each gap by 25, each velocity by 5,
 *     before Humanize adds the page's own scatter on top.
 * Off stays a block chord at the press's velocity. */
static const int SWEEP_MS[5] = {0, 25, 60, 120, 320};
#define SWEEP_CURVE 0.85
#define INNER_WEIGHT 0.88
static const int HUM_AMT[5] = {0, 22, 50, 80, 125};
enum { DIR_UP, DIR_DOWN, DIR_OUTIN, DIR_INOUT, DIR_RANDOM };
/* The web plays one-shots, so it never had to decide what a release does to a strum still rolling
 * out. Here: notes already sounding stop at the release, and notes still waiting play anyway, each
 * held as long as the pad was, so a quick tap rolls out in full as a quick roll. MIN_HOLD_MS keeps a
 * tap shorter than a block from sending notes that end the instant they start. */
#define MIN_HOLD_MS 40

/* The echo guard. MPC can route a port into the selected track's input, so Render's own chords can
 * arrive back at Render as pad presses, and every chord note would then fire a chord of its own:
 * Generate's proof of concept climbed the whole keyboard from one press this way. A note that comes
 * in within ECHO_MS of Render sending that same note AT THE SAME VELOCITY is taken as its own echo
 * and dropped, with the velocity 0 note-off that follows it. The velocity is what tells an echo from a real
 * press: the chords sit in the same range as the pads' own notes, so a quick second press often
 * shares a note number with the chord just sent, and it almost never shares its velocity too.
 * BURST_MAX chords in BURST_MS is the backstop if an echo ever arrives late. */
#define ECHO_MS 60
#define BURST_MS 100
#define BURST_MAX 12

/* ---- THE ARP, since 1.1 ----------------------------------------------------------------------------------------------
 * arp.h holds the patterns and the keys; this is when they play. With a pattern picked, what a pad's chord would have sent
 * goes to the arp as keys instead, strum and all, and the arp sends one note at a time out of the same port.
 *   - While MPC plays, steps fall on the sequence's own grid, so a chord pressed between two waits for the next, and a
 *     recording lands on the beat. A start or a loop seen up to ARP_LATE into a step still plays it, unless one has just
 *     played: MPC's blocks don't have to begin where the loop does.
 *   - While it's stopped, the first note of a chord plays at once and the rest count from it, at the project's tempo.
 *   - Hold keeps a chord playing after its pad is let go, until the next chord takes over or Hold goes off.
 *   - Turned on or off under a held chord, what sounds ends and the chord is struck again the new way.
 * With the pattern Off none of this runs, and the host is never asked for the time: Wren plays exactly as 1.0 did. */
#define ARP_LATE (8 / 96.0)     /* quarters */
#define ARP_SHORTEST (1 / 96.0) /* quarters: the least a note is held, whatever the gate */
#define VEL_MAX 126             /* the loudest note Wren sends. A pad on Full Level sends 127 every time, so a note of ours at 127
                                 * made the next real press of it look like our own coming back, and it was dropped. The arp has
                                 * stopped here since 1.1 and the chords since 1.1.2 */
#define ARP_IN 64               /* pad events a block can hold back for the arp's clock */

/* A pad's chord as it plays: since 0.7 with the version it plays (0 as dealt) and how many each family offers it. A
 * table carries a request to play a held pad again (replay_seq moves on), so the new version sounds in the same
 * table that holds it. */
typedef struct { uint8_t n, notes[MAX_NOTES], version, counts[VER_FAMILIES]; } pchord_t;
typedef struct { pchord_t pad[16]; int hum, strum, dir, arp[5]; uint32_t replay_seq; int replay_pad; } table_t;   /* arp: its zones, Pattern to Hold */

/* One note of a held or releasing pad. `on` and `off` are sample times; off is NEVER until the pad
 * lets go. */
#define NEVER UINT64_MAX
enum { V_IDLE, V_WAITING, V_SOUNDING };
typedef struct { uint8_t note, vel, state, turn; uint64_t on, off; } voice_t;   /* turn: its place in the strum */
typedef struct { int n, down, vel; uint64_t pressed_at; voice_t v[MAX_NOTES]; } padplay_t;   /* vel: the press's, for a replay */

typedef struct {
    AEffect fx;
    audioMasterCallback master;
    /* message side */
    float raw[NPARAMS];         /* the knob positions exactly as MPC last set them */
    char seen[NPARAMS];         /* a control has had its first value (the restore) */
    int zone[NPARAMS];
    int end_was[P_VOICE0];      /* the zone a dial's first value of exactly 0 or 1 replaced, + 1; 0 = none (see setParameter) */
    int64_t end_at[P_VOICE0];   /* and when, in ms */
    int cls[16];
    char name[16][32];
    char rownum[4][32];         /* each page row's progression as numerals, the Rows dials' text */
    int size_touched, bass_touched;
    int genre_was;              /* the genre Genre's first value replaced, + 1, until its next turn; 0 = none */
    eng_t eng;                  /* the settings the takes below were made for */
    int have_takes, ntakes[4];
    struct { eng_chord_t c[4]; } takes[4][ROW_TAKES];   /* per hardware row, its different rows in order */
    table_t built;
    int nlog;
    unsigned char disp_logged[NPARAMS];
    int map_msg;                /* the learned layout as the message side knows it (map_pack), 0 = none */
    /* handoff to the audio side */
    pthread_mutex_t lock;
    pthread_mutex_t edit;       /* one change at a time, whichever thread MPC sends it on (since 1.1.2) */
    table_t pending;
    int have_pending;
    /* Learn's handoffs, each one int read and written with __atomic: learn_on and map_req go from the
     * message side to the audio side, learn_n, learn_fail and learn_done back */
    int learn_on, map_req, map_req_set, learn_n, learn_fail, learn_done;
    int base_shown;             /* pad 1's note on the bank the pads are read from, for the Bank read-out */
    /* versions (0.7), each one int with __atomic: the pads held and the last pressed, from the audio side
     * (held_word: a bit a pad, and the last pad + 1 from bit 16), and the three cells' looks it works out */
    int held_word, cell_shown[VER_FAMILIES];
    /* audio side */
    table_t live;
    padplay_t play[16];
    uint32_t rng;
    uint8_t sounding[128];      /* how many held pads hold each note */
    uint8_t echo_on[128], echo_off[128], echo_vel[128];
    int base;                   /* the note A01 sends in the block the pads were last seen in */
    int map;                    /* the learned layout (map_pack), 0 = read the C major layout above */
    int learning;               /* 0 off, 1 listening, 2 learned and waiting for the message side */
    int last_pad;               /* the pad pressed last, -1 before any (0.7) */
    uint32_t replay_done;       /* the last replay request played (0.7) */
    int learn_k;
    uint8_t learn_notes[LEARN_PADS];
    uint16_t pressed[128];      /* the pads each held incoming note pressed, a bit a pad: two banks can send one note */
    uint8_t newest[128];        /* and the last of them */
    uint8_t unknown_logged[128];
    uint64_t echo_until[128];
    uint64_t now, burst_t0;
    /* the arp (1.1). Its position is in quarters, a line through (arp_t0, arp_q0) */
    arp_t arp;
    int arp_on, arp_truly, arp_rolling, arp_note;   /* arp_note: the one sounding, -1 = none */
    uint64_t arp_t0, arp_off, arp_struck;           /* arp_off: when it ends. arp_struck: when the last one began */
    double arp_q0, arp_speed, arp_from, arp_expect; /* arp_speed: quarters a sample. arp_from: steps before it are done */
    struct { uint64_t at; unsigned char d[3]; } in[ARP_IN];
    int nin;
    int burst_n, burst_logged, nmidi;
    float sr;
    volatile char need_display;
    volatile char report[NPARAMS];
    int port;
    /* notes from the audio side, written to the log from the message side */
    struct { int kind, a, b, c; } tlog[64];
    unsigned tlog_w, tlog_r;
} rn_t;

enum { T_MIDI, T_CHORD, T_NOTES, T_ECHO, T_BURST, T_UNKNOWN, T_BASE, T_LEARN_NOTE, T_LEARNED, T_LEARN_FAIL, T_NOT_LEARNED };

/* A learned layout in one int: A01's note + 1 in the low byte, the scale above it. */
static int map_pack(int root, int scale) { return (root + 1) | (scale << 8); }
static int map_root(int m) { return (m & 0xff) - 1; }
static int map_scale(int m) { return m >> 8; }

/* ---- diagnostics ------------------------------------------------------------------------------ */
#define LOG_PATH "/tmp/render-vst.log"
#define LOG_MAX (1024 * 1024)   /* since 1.1.1; every pad press writes a few lines */
static void logf_(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void logf_(const char *fmt, ...) {
#ifdef HOST_TEST
    (void)fmt;
#else
    static FILE *g_log;
    if (!g_log) g_log = fopen(LOG_PATH, "a");
    if (g_log && ftell(g_log) > LOG_MAX) { if (ftruncate(fileno(g_log), 0)) { } fseek(g_log, 0, SEEK_END); }   /* full: start over */
    if (!g_log) return;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    fprintf(g_log, "%ld.%03ld ", (long)ts.tv_sec, ts.tv_nsec / 1000000);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
#endif
}

/* Single producer (audio), single consumer (message side); a full ring drops the note. */
static void tnote(rn_t *g, int kind, int a, int b, int c) {
    unsigned w = g->tlog_w;
    if (w - __atomic_load_n(&g->tlog_r, __ATOMIC_ACQUIRE) >= 64) return;
    g->tlog[w % 64].kind = kind;
    g->tlog[w % 64].a = a;
    g->tlog[w % 64].b = b;
    g->tlog[w % 64].c = c;
    __atomic_store_n(&g->tlog_w, w + 1, __ATOMIC_RELEASE);
}
static void tflush(rn_t *g) {
    unsigned r = g->tlog_r, w = __atomic_load_n(&g->tlog_w, __ATOMIC_ACQUIRE);
    for (; r != w; r++) {
        int k = g->tlog[r % 64].kind, a = g->tlog[r % 64].a, b = g->tlog[r % 64].b, c = g->tlog[r % 64].c;
        if (k == T_MIDI) logf_("midi in %02x %d %d", a, b, c);
        else if (k == T_CHORD && b < 0) logf_("pad A%02d again, as changed: %d notes out", a + 1, c);
        else if (k == T_CHORD) logf_("pad A%02d from note %d: %d notes out", a + 1, b, c);
        else if (k == T_NOTES) {
            char t[64] = "";
            for (int j = 0; j < c; j++) {
                int m = ((j < 4 ? a : b) >> (7 * (j % 4))) & 0x7f;
                size_t l = strlen(t);
                snprintf(t + l, sizeof t - l, " %d", m);
            }
            logf_("  notes%s", t);
        }
        else if (k == T_ECHO) logf_("echo dropped: note %d (its own output came back in)", a);
        else if (k == T_UNKNOWN) logf_("note %d is not in the learned pad layout: ignored (Pad Perform's key, scale or octave changed? Learn again)", a);
        else if (k == T_NOT_LEARNED) logf_("note %d before Learn: nothing plays until pads 1 to %d are learned", a, LEARN_PADS);
        else if (k == T_BASE) logf_("pads now read from the bank where A01 is %d, after note %d", a, b);
        else if (k == T_LEARN_NOTE) logf_("learn: note %d, %d of %d", a, b, LEARN_PADS);
        else if (k == T_LEARNED) logf_("learned: A01 is note %d, %s %s", a, NOTE_NAMES[a % 12], ENG_SCALE_NAME[b]);
        else if (k == T_LEARN_FAIL)
            logf_(b == LF_SCALE ? "learn: notes %d to %d are not one of Wren's scales; listening again"
                                : "learn: notes %d to %d do not span one octave; listening again", a, c);
        else logf_("burst limit: %d chords inside %d ms, dropping; is Wren's track taking its own port?", a, BURST_MS);
    }
    __atomic_store_n(&g->tlog_r, r, __ATOMIC_RELEASE);
}

/* ---- MIDI out: Generate's, renamed ----------------------------------------------------------
 * One ALSA client for every instance, one port per instance: the first is "MIDI Out", later ones
 * "MIDI Out 2" and up, so two instances never share a name on MPC's input list. */
#ifdef HOST_TEST
typedef struct { int on, note, vel; unsigned long long at; } sent_t;
static sent_t g_sent[1 << 14];
static int g_nsent;
static uint64_t g_sent_at;   /* the sample time the plugin is sending for */
__attribute__((visibility("default"))) int rn_test_sent(const sent_t **out) { *out = g_sent; return g_nsent; }
__attribute__((visibility("default"))) void rn_test_clear(void) { g_nsent = 0; }
static int port_open(void) { return 0; }
static void port_close(int port) { (void)port; }
static void port_send(int port, int on, int note, int vel) {
    (void)port;
    if (g_nsent < (int)(sizeof g_sent / sizeof g_sent[0])) g_sent[g_nsent++] = (sent_t){on, note, vel, g_sent_at};
}
#else
/* ALSA is opened with dlopen rather than linked, since 0.3.1, as Generate does since 1.1.1. MPC OS
 * 3.10.1's official route expects a plugin to need nothing beyond libc, libm, libpthread and libdl,
 * and a unit without the library or the sequencer should still load Render and log why it sends
 * nothing, rather than refuse to load it. Every snd_seq_ev_* helper used below is a header macro, so
 * these seven are the only symbols needed. __typeof__ takes each type from the header without
 * referencing it. */
static struct {
    __typeof__(&snd_seq_open) open;
    __typeof__(&snd_seq_close) close;
    __typeof__(&snd_seq_set_client_name) set_client_name;
    __typeof__(&snd_seq_create_simple_port) create_simple_port;
    __typeof__(&snd_seq_delete_simple_port) delete_simple_port;
    __typeof__(&snd_seq_client_id) client_id;
    __typeof__(&snd_seq_event_output_direct) event_output_direct;
} g_alsa;
static int g_alsa_state;   /* 0 = not tried, 1 = loaded, -1 = unavailable (tried once) */

static int alsa_load(void) {   /* called with g_seq_lock held */
    if (g_alsa_state) return g_alsa_state > 0;
    void *h = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL);
    if (!h) { logf_("no MIDI out: %s", dlerror()); g_alsa_state = -1; return 0; }
#define SYM(field, name) \
    if (!(*(void **)&g_alsa.field = dlsym(h, name))) { logf_("no MIDI out: %s missing", name); g_alsa_state = -1; return 0; }
    SYM(open, "snd_seq_open")
    SYM(close, "snd_seq_close")
    SYM(set_client_name, "snd_seq_set_client_name")
    SYM(create_simple_port, "snd_seq_create_simple_port")
    SYM(delete_simple_port, "snd_seq_delete_simple_port")
    SYM(client_id, "snd_seq_client_id")
    SYM(event_output_direct, "snd_seq_event_output_direct")
#undef SYM
    g_alsa_state = 1;   /* the handle stays open: the port outlives any one instance */
    return 1;
}

static pthread_mutex_t g_seq_lock = PTHREAD_MUTEX_INITIALIZER;
static snd_seq_t *g_seq;
static int g_seq_users;
static int g_slot_port[16];

static int port_open(void) {
    int port = -1;
    pthread_mutex_lock(&g_seq_lock);
    if (!g_seq && alsa_load()) {
        for (int i = 0; i < 16; i++) g_slot_port[i] = -1;
        if (g_alsa.open(&g_seq, "default", SND_SEQ_OPEN_OUTPUT, 0) < 0) {
            g_seq = NULL;
            logf_("snd_seq_open failed: no MIDI out");
        } else {
            g_alsa.set_client_name(g_seq, "Wren");
        }
    }
    if (g_seq) {
        for (int s = 0; s < 16 && port < 0; s++) {
            if (g_slot_port[s] >= 0) continue;
            char name[24];
            if (s) snprintf(name, sizeof name, "MIDI Out %d", s + 1);
            else snprintf(name, sizeof name, "MIDI Out");
            port = g_alsa.create_simple_port(g_seq, name, SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ,
                                             SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
            if (port >= 0) {
                g_slot_port[s] = port;
                g_seq_users++;
                logf_("client %d port %d \"%s\"", g_alsa.client_id(g_seq), port, name);
            }
        }
    }
    pthread_mutex_unlock(&g_seq_lock);
    return port;
}

static void port_close(int port) {
    if (port < 0) return;
    pthread_mutex_lock(&g_seq_lock);
    if (g_seq) {
        g_alsa.delete_simple_port(g_seq, port);
        for (int s = 0; s < 16; s++)
            if (g_slot_port[s] == port) g_slot_port[s] = -1;
        if (--g_seq_users <= 0) {
            g_alsa.close(g_seq);
            g_seq = NULL;
            g_seq_users = 0;
        }
    }
    pthread_mutex_unlock(&g_seq_lock);
}

static void port_send(int port, int on, int note, int vel) {
    if (port < 0 || !g_seq) return;
    snd_seq_event_t ev;
    snd_seq_ev_clear(&ev);
    snd_seq_ev_set_source(&ev, port);
    snd_seq_ev_set_subs(&ev);
    snd_seq_ev_set_direct(&ev);
    if (on) snd_seq_ev_set_noteon(&ev, MIDI_CHANNEL - 1, note, vel);
    else snd_seq_ev_set_noteoff(&ev, MIDI_CHANNEL - 1, note, 0);
    g_alsa.event_output_direct(g_seq, &ev);
}
#endif

/* ---- the grid -------------------------------------------------------------------------------- */
static int cmp_u8(const void *a, const void *b) { return *(const uint8_t *)a - *(const uint8_t *)b; }

/* A pad's voicing, `steps` clicks from the chord as generated. Every n clicks, n being the chord's
 * note count, is exactly an octave, and the clicks in between are render.html's padInvert: the lowest
 * note up an octave per click, the notes sorted after each. Repeating padInvert alone reaches the
 * octave only when no note doubles another, and a bass note doubles the chord's root, so five clicks
 * on a four-note chord over a bass stacked the bass onto the root instead (found by the offline test,
 * 2026-09-29). Negative clicks are the octave below plus inversions back up. A voicing that would
 * leave 12 to 108 is not taken: the nearest one to the middle that fits is, and the name shows only
 * the clicks actually taken. */
static void apply_voicing(pchord_t *c, int steps, int *lo, int *hi) {
    int n = c->n;
    if (n < 1) { *lo = 60; *hi = 60; return; }   /* a chord is never empty; this keeps it that way */
    int oct = steps >= 0 ? steps / n : -((-steps + n - 1) / n), inv = steps - oct * n, m[MAX_NOTES] = {0};
    for (int k = 0; k < n; k++) m[k] = c->notes[k] + 12 * oct;
    for (int i = 0; i < inv; i++) {
        m[0] += 12;
        for (int a = 1; a < n; a++) for (int b = a; b > 0 && m[b] < m[b - 1]; b--) { int t = m[b]; m[b] = m[b - 1]; m[b - 1] = t; }
    }
    *lo = m[0];
    *hi = m[n - 1];
    for (int k = 0; k < n; k++) c->notes[k] = (uint8_t)(m[k] < 0 ? 0 : m[k] > 127 ? 127 : m[k]);
}

static int voice(pchord_t *c, int steps) {
    for (int k = steps;; k += k > 0 ? -1 : 1) {
        pchord_t t = *c;
        int lo, hi;
        if (k) apply_voicing(&t, k, &lo, &hi);
        if (!k || (lo >= 12 && hi <= 108)) { *c = t; return k; }
    }
}

/* The seed for candidate grid c. One sequence serves all four rows, so candidate 0 is one whole grid
 * as the web's Generate would make it from that seed. Changing this renumbers every row take and
 * brings every saved project back on different chords: never change it after a release. */
static uint32_t cand_seed(int c) {
    uint32_t x = (uint32_t)(c + 1) * 0x9e3779b1u ^ 0x5346526eu;
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x ? x : 1;
}

static int same_chord(const eng_chord_t *a, const eng_chord_t *b) {
    return a->n == b->n && !memcmp(a->midis, b->midis, a->n * sizeof a->midis[0]) && !strcmp(a->letter, b->letter);
}

/* Every hardware row's different rows, in the order the seeds make them, for the settings in `e`.
 * Only a change of settings redoes this; a Rows dial only picks from it. */
static void fill_takes(rn_t *g, const eng_t *e) {
    if (g->have_takes && !memcmp(&g->eng, e, sizeof *e)) return;
    memset(g->ntakes, 0, sizeof g->ntakes);
    for (int c = 0; c < ROW_SEARCH; c++) {
        int need = 0;
        for (int h = 0; h < 4; h++) need |= g->ntakes[h] < ROW_TAKES;
        if (!need) break;
        uint32_t rng = cand_seed(c);
        eng_chord_t grid[16];
        row_chords(e, &rng, grid);
        for (int h = 0; h < 4; h++) {
            if (g->ntakes[h] >= ROW_TAKES) continue;
            int dup = 0;
            for (int t = 0; t < g->ntakes[h] && !dup; t++) {
                dup = 1;
                for (int k = 0; k < 4 && dup; k++) dup = same_chord(&g->takes[h][t].c[k], &grid[h * 4 + k]);
            }
            if (!dup) memcpy(g->takes[h][g->ntakes[h]++].c, &grid[h * 4], sizeof g->takes[h][0].c);
        }
    }
    g->eng = *e;
    g->have_takes = 1;
}

/* A row's numerals: the degree, in capitals when its triad in the scale has a major third, as the
 * page's romanFor has it, without the dim and aug marks. The pads carry the chords' full names. */
static void row_numerals(const int8_t *scale, const eng_chord_t *c, char *out, size_t len) {
    out[0] = 0;
    for (int k = 0; k < 4; k++) {
        int t[3];
        build_chord(scale, c[k].degree, 3, t);
        char r[8];
        snprintf(r, sizeof r, "%s", ENG_ROMAN[c[k].degree % 7]);
        if (t[1] - t[0] == 3) for (char *x = r; *x; x++) *x = (char)(*x - 'A' + 'a');
        size_t l = strlen(out);
        snprintf(out + l, len - l, k ? " %s" : "%s", r);
    }
}

static void build(rn_t *g) {
    eng_t e;
    memset(&e, 0, sizeof e);
    e.scale = g->zone[P_SCALE];
    e.genre = g->zone[P_GENRE];
    e.dev = g->zone[P_DEV];
    e.bass = g->zone[P_BASS];
    e.voicelead = g->zone[P_VL];
    e.size = g->zone[P_SIZE] + 3;
    /* gather(): the page's root of 60, plus the key, plus the octave. Octave is three bands, the page's
     * -2, -1 and 0 shown as -1, 0 and +1: the page's fitRange keeps chords inside 36 to 88, so its
     * +1 and +2 were pulled straight back and did nearly nothing (measured in A: Lo-fi's mean chord
     * pitch 55.6, 67.6, 76.6, 76.6, 76.6 across -2 to +2). Worn PK's call, 2026-09-29: the octave gets
     * you in the ballpark and a pad's voicing does the rest. So 0 here is an octave under the page's. */
    e.tonic = 60 + g->zone[P_KEY] + 12 * (g->zone[P_OCT] - 2);
    fill_takes(g, &e);
    for (int r = 0; r < 4; r++) {
        int h = 3 - r;
        row_numerals(ENG_SCALE[e.scale], g->takes[h][g->zone[P_ROW0 + r] % g->ntakes[h]].c, g->rownum[r], sizeof g->rownum[r]);
    }
    for (int p = 0; p < 16; p++) {
        int h = p / 4;
        const eng_chord_t *c = &g->takes[h][g->zone[P_ROW0 + 3 - h] % g->ntakes[h]].c[p % 4];
        pchord_t *o = &g->built.pad[p];
        /* since 0.7, as Found OS's render::build: the versions each family offers this chord, and the one the pad
         * plays. With none, the chord as dealt, untouched, which is what keeps parity with render.html. */
        const int8_t *scale = ENG_SCALE[e.scale];
        const int root = eng_mod(e.tonic + scale[c->degree % 7], 12), first = e.bass != BASS_OFF ? 1 : 0;
        unsigned dealt = 0;
        for (int k = first; k < c->n; k++) dealt |= 1u << eng_mod(c->midis[k] - root, 12);
        ver_shape_t family[VER_FAMILIES][VER_STEPS];
        for (int f = 0; f < VER_FAMILIES; f++) o->counts[f] = (uint8_t)ver_family(scale, c->degree, dealt, f, family[f]);
        const int v = g->zone[P_VER0 + p], vf = (v - 1) / VER_STEPS, vs = (v - 1) % VER_STEPS;
        int midis[MAX_NOTES], n = c->n;
        char letter[32], outside[16] = "";
        memcpy(midis, c->midis, sizeof c->midis);
        snprintf(letter, sizeof letter, "%s", c->letter);
        int cls = c->cls < CL_DIM ? c->cls : CL_SUS;   /* the engine turns a bare dim into sus4 */
        o->version = 0;
        if (v >= 1 && v < VER_CODES && vs < o->counts[vf]) {
            n = ver_voice(c, first, scale, e.tonic, c->degree, &family[vf][vs], midis, letter, sizeof letter);
            cls = ver_class(&family[vf][vs]);
            ver_outside(midis, n, scale, e.tonic, root, outside, sizeof outside);
            o->version = (uint8_t)v;
        }
        o->n = (uint8_t)n;
        for (int k = 0; k < n; k++) o->notes[k] = (uint8_t)(midis[k] < 0 ? 0 : midis[k] > 127 ? 127 : midis[k]);
        qsort(o->notes, o->n, 1, cmp_u8);
        int steps = voice(o, g->zone[P_VOICE0 + p] - VOICE_RANGE);
        char t[32];
        snprintf(t, sizeof t, "%s", letter);
        if (steps) {
            size_t l = strlen(t);
            snprintf(t + l, sizeof t - l, " %+d", steps);
        }
        /* a version's notes out of the key, after a middot (U+00B7); a name past effGetParamDisplay's room drops
         * them from the last, whole names only, so it never ends inside a character */
        if (outside[0]) {
            size_t l = strlen(t), keep = strlen(outside);
            while (keep && l + 4 + keep > VER_NAME_MAX) {
                while (keep && outside[keep - 1] != ' ') keep--;
                if (keep) keep--;   /* the space before the dropped name */
            }
            if (keep) snprintf(t + l, sizeof t - l, " \xc2\xb7 %.*s", (int)keep, outside);
        }
        memcpy(g->name[p], t, sizeof t);
        cls = !g->map_msg ? BAND_NONE : cls;
        if (cls != g->cls[p]) {
            g->cls[p] = cls;
            g->raw[P_CLASS0 + p] = (cls + 0.5f) / NBAND;   /* the middle of its frame's share */
            g->report[P_CLASS0 + p] = 1;
        }
    }
}

static void publish(rn_t *g) {
    g->built.hum = g->zone[P_HUM];
    g->built.strum = g->zone[P_STRUM];
    g->built.dir = g->zone[P_DIR];
    for (int k = 0; k < 5; k++) g->built.arp[k] = g->zone[P_ARP + k];
    pthread_mutex_lock(&g->lock);
    g->pending = g->built;
    __atomic_store_n(&g->have_pending, 1, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&g->lock);
    g->need_display = 1;
}

/* A control set by the plugin itself: the middle of its zone, sent back to MPC so the knob follows. */
static void set_own(rn_t *g, int i, int z) {
    g->zone[i] = z;
    g->raw[i] = (z + 0.5f) / zones_of(i);
    g->report[i] = 1;
}

/* Learn is a button since 0.6: off is exactly 0, as Generate's mutes are. */
static void learn_off(rn_t *g) {
    g->zone[P_LEARN] = 0;
    g->raw[P_LEARN] = 0.0f;
    g->report[P_LEARN] = 1;
}

/* The audio side has learned a layout: Key and Scale follow it, the Pads dial goes back, and the
 * layout goes into the two parameters MPC saves with the project. */
static void take_learned(rn_t *g) {
    int m = __atomic_exchange_n(&g->learn_done, 0, __ATOMIC_ACQ_REL);
    if (!m) return;
    int root = map_root(m), sc = map_scale(m);
    g->map_msg = m;
    set_own(g, P_MAPROOT, root + 1);
    set_own(g, P_MAPSCALE, sc);
    set_own(g, P_KEY, root % 12);
    set_own(g, P_SCALE, sc);
    learn_off(g);
    __atomic_store_n(&g->learn_on, 0, __ATOMIC_RELEASE);
    logf_("learned: Key %s, Scale %s", NOTE_NAMES[root % 12], SCALE_WORD[sc]);
    build(g);
    publish(g);
}

/* Versions (0.7): pads `from` to `from + n - 1` back as dealt, reported so MPC saves it. The caller rebuilds. */
static void versions_off(rn_t *g, int from, int n) {
    for (int p = from; p < from + n; p++)
        if (g->zone[P_VER0 + p]) set_own(g, P_VER0 + p, 0);
}

/* A tap on family `f`'s cell: the held pad (version_pad) to its next version in that family, played again now at its
 * press velocity while it is still held, which the audio side does when it takes the table (replay_seq). */
static void version_tap(rn_t *g, int f) {
    int w = __atomic_load_n(&g->held_word, __ATOMIC_ACQUIRE), pad = version_pad((unsigned)w & 0xffff, (w >> 16) - 1);
    if (pad < 0) { logf_("%s tapped with no pad held: nothing changes", FAM_WORD[f]); return; }
    int cur = g->zone[P_VER0 + pad], next = version_step(cur, f, g->built.pad[pad].counts[f]);
    if (next == cur) return;   /* a family with nothing to offer */
    set_own(g, P_VER0 + pad, next);
    build(g);
    g->built.replay_seq++;
    g->built.replay_pad = pad;
    publish(g);
    logf_("%s: A%02d to %s", FAM_WORD[f], pad + 1, g->name[pad]);
}

/* A pad's voicing has moved. While that pad is held it is heard at once, at the press's own velocity, as a version is:
 * Worn PK, 2026-12-28, wants Wren alike on every device, and asked for this on the OP-1 Field the day before ("when I hold
 * a chord and change the voicing, I don't hear the change"). Until 1.0 it waited for the next press. Clicks past the
 * playable range change no note and strike nothing. */
static void voicing_turned(rn_t *g, int pad) {
    const pchord_t was = g->built.pad[pad];
    build(g);
    const pchord_t *is = &g->built.pad[pad];
    if ((__atomic_load_n(&g->held_word, __ATOMIC_ACQUIRE) >> pad & 1) && (is->n != was.n || memcmp(is->notes, was.notes, is->n))) {
        g->built.replay_seq++;
        g->built.replay_pad = pad;
    }
    publish(g);
}

/* A cell's look is the audio side's to set: its value is the middle of its frame's share. */
static float raw_of(rn_t *g, int i) {
    if (i >= P_CELL0 && i < P_ARP) return (__atomic_load_n(&g->cell_shown[i - P_CELL0], __ATOMIC_RELAXED) + 0.5f) / NCELL;
    return g->raw[i];
}

/* The message side's clock: MPC calls setParameter and polls the displays from it. */
static void message_tick(rn_t *g) {
    tflush(g);
    take_learned(g);
}

#ifdef HOST_TEST
__attribute__((visibility("default"))) int rn_test_notes(AEffect *e, int pad, uint8_t out[MAX_NOTES]) {
    rn_t *g = e->object;
    memcpy(out, g->built.pad[pad].notes, MAX_NOTES);
    return g->built.pad[pad].n;
}
/* Since 0.7: the chord Render dealt a pad (the engine's, before any version or voicing), the settings it was dealt
 * for, how many versions each family offers it, and the version it plays (the return). */
__attribute__((visibility("default"))) int rn_test_pad(AEffect *e, int pad, eng_chord_t *dealt, eng_t *eng, uint8_t counts[VER_FAMILIES]) {
    rn_t *g = e->object;
    int h = pad / 4;
    *dealt = g->takes[h][g->zone[P_ROW0 + 3 - h] % g->ntakes[h]].c[pad % 4];
    *eng = g->eng;
    memcpy(counts, g->built.pad[pad].counts, VER_FAMILIES);
    return g->built.pad[pad].version;
}
/* Every pad's version at once and one rebuild, for the offline test's sweep over every chord; MPC's way in is
 * setParameter, which the test drives separately. */
__attribute__((visibility("default"))) void rn_test_versions(AEffect *e, const uint8_t codes[16]) {
    rn_t *g = e->object;
    for (int p = 0; p < 16; p++) {
        g->zone[P_VER0 + p] = codes[p] < VER_CODES ? codes[p] : 0;
        g->raw[P_VER0 + p] = (g->zone[P_VER0 + p] + 0.5f) / VER_CODES;
    }
    build(g);
    publish(g);
}
#endif

/* ---- parameters: Generate's rules, measured on this One+ -------------------------------------
 * A knob reports back exactly what MPC last set, never a snapped value: MPC steps its own running
 * value a click at a time, and a snapped report makes the knob jump. A touch on a Q-Link sends
 * exactly 0 or 1 for an instant; a jump straight to either end from further than a click or two away
 * is that touch and is ignored, with the real value sent back so MPC does not save the false one.
 * A control's first value after creation is MPC restoring the project and is always taken.
 *
 * MPC writes only the values that differ from a new instance's, then sets parameter 0 to its far end and back (read from
 * a log, MPC OS 3.11.0). So a dial saved at its starting place gets no value from the project, and its first is that
 * false end, or a Q-Link touch's. Until 1.1.0 the return from it counted as a turn and cleared the pads' versions and
 * voicings. Since 1.1.1 a dial remembers the zone a first value of exactly 0 or 1 replaced, and going back to that zone
 * within END_MS is no turn.
 *
 * The class parameters are the plugin's to set. MPC will send them back on a restore, and could
 * send them from its own parameter list; either way the plugin's value stands and is re-sent. */
#define END_MS 1000
static int64_t ms_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static int touch_spike(float n, float current) {
    return (n == 0.0f || n == 1.0f) && fabsf(n - current) > 0.015f;
}

static int zone_of(float raw, int zones) {
    int z = (int)(raw * zones);
    return z < 0 ? 0 : z > zones - 1 ? zones - 1 : z;
}

/* Size or Bass reads something other than the genre's own, so a person set it. This is read from the values themselves
 * because the two flags below start clear in a reopened project, and until 1.1.2 the next Genre turn there moved both. A
 * click that doesn't change the word counts for nothing, as it always has. When Genre's first value has just moved it off
 * the genre a new instance starts on, Size and Bass may still stand where that genre put them, at the exact middle of its
 * zones, and nobody set those. */
static int own_zone(int i, int genre) { return i == P_SIZE ? ENG_GENRE[genre].size - 3 : ENG_GENRE[genre].bass; }
static int by_hand(const rn_t *g, int i, int genre) {
    if (g->zone[i] == own_zone(i, genre)) return 0;
    return !g->genre_was || fabsf(g->raw[i] - (own_zone(i, g->genre_was - 1) + 0.5f) / 3) > 0.0005f;
}

static void set_param(rn_t *g, int32_t i, float n);
static void setParameter(AEffect *e, int32_t i, float n) {
    rn_t *g = e->object;
    pthread_mutex_lock(&g->edit);
    set_param(g, i, n);
    pthread_mutex_unlock(&g->edit);
}
static void set_param(rn_t *g, int32_t i, float n) {
    message_tick(g);
    if (i < 0 || i >= NPARAMS) return;
    n = clamp01(n);
    int first = !g->seen[i];
    g->seen[i] = 1;
    if ((i >= P_CLASS0 && i < P_LEARN) || (i >= P_CELL0 && i < P_ARP)) {   /* the bands and, since 0.7, the cells' looks */
        if (n != raw_of(g, i)) g->report[i] = 1;
        return;
    }
    int button = i == P_LEARN || (i >= P_FAM0 && i < P_CELL0) || i == P_HOLD;
    if (!first && !button && touch_spike(n, g->raw[i])) {   /* Learn, the cells and Hold are buttons: 0 and 1 are presses */
        if (g->nlog < 3000) { g->nlog++; logf_("param %d %.6f ignored as a touch", i, n); }
        g->report[i] = 1;
        return;
    }
    if (g->nlog < 3000) { g->nlog++; logf_("param %d %.6f%s", i, n, first ? " (restore)" : ""); }
    int end = first && touch_spike(n, g->raw[i]);   /* a false end, or a project's own 0 or 1 */
    g->raw[i] = n;
    /* Learn: on listens for pads 1 to 8. A project never comes back listening, so a restore of on is
     * put back to off. */
    if (i == P_LEARN) {
        int on = n >= 0.5f;
        if (first && on) { learn_off(g); on = 0; }
        g->zone[i] = on;
        if (on) {
            __atomic_store_n(&g->learn_n, 0, __ATOMIC_RELAXED);
            __atomic_store_n(&g->learn_fail, LF_NONE, __ATOMIC_RELAXED);
            logf_("learn: listening for pads 1 to %d", LEARN_PADS);
        }
        __atomic_store_n(&g->learn_on, on, __ATOMIC_RELEASE);
        g->need_display = 1;
        return;
    }
    /* The learned layout, from a restore (or a host's write): the audio side reads pads by it. */
    if (i == P_MAPROOT || i == P_MAPSCALE) {
        g->zone[i] = zone_of(n, zones_of(i));
        g->map_msg = g->zone[P_MAPROOT] ? map_pack(g->zone[P_MAPROOT] - 1, g->zone[P_MAPSCALE]) : 0;
        if (g->map_msg) __atomic_store_n(&g->base_shown, map_root(g->map_msg), __ATOMIC_RELAXED);
        __atomic_store_n(&g->map_req, g->map_msg, __ATOMIC_RELAXED);
        __atomic_store_n(&g->map_req_set, 1, __ATOMIC_RELEASE);
        build(g);   /* the bands go from none to their classes, or back */
        publish(g);
        return;
    }
    /* Since 0.7, SUS, COLOR and FLIP: a tap is a press (1), and the plugin puts the button back to 0 at once, so the
     * next tap is a press again. A press is a tap even on the parameter's first write: MPC writes nothing to a fresh
     * instance or to these on a 0.6 project, so their first write is the user's first tap (the critic's probe,
     * 2026-12-15, where a first-write guard ate it). A restored press steps nothing anyway: no pad is held then. */
    if (i >= P_FAM0 && i < P_CELL0) {
        int on = n >= 0.5f;
        g->raw[i] = 0.0f;
        if (on) g->report[i] = 1;
        if (on) version_tap(g, i - P_FAM0);
        return;
    }
    /* A pad's version, from a restore (or a host's write): the pad plays it from now on. */
    if (i >= P_VER0 && i < P_FAM0) {
        int z = zone_of(n, VER_CODES);
        if (z != g->zone[i]) { g->zone[i] = z; build(g); publish(g); }
        else g->need_display = 1;
        return;
    }
    if (i >= P_ARP) {   /* since 1.1: the arp's own, which deal no chord */
        g->zone[i] = zone_of(n, zones_of(i));
        publish(g);
        return;
    }
    int z = i >= P_VOICE0 ? (int)lroundf(n * 2 * VOICE_RANGE) : zone_of(n, zones_of(i));
    const int from = g->zone[i];
    if (i < P_VOICE0) {
        if (g->end_was[i] == z + 1 && ms_now() - g->end_at[i] < END_MS) first = 1;   /* back from a false end: no turn */
        if (end) { g->end_was[i] = g->zone[i] + 1; g->end_at[i] = ms_now(); }
        else if (z != g->zone[i]) g->end_was[i] = 0;   /* the same end sent twice is still one false end */
    }
    if (z == g->zone[i]) { g->need_display = 1; return; }
    g->zone[i] = z;
    /* a first value moves neither Size nor Bass (below), so they may still stand where the genre before it put them */
    if (first && i == P_GENRE && !g->genre_was) g->genre_was = from + 1;
    /* The web's genre picker sets the chord size and the bass to the genre's own, which is how it
     * teaches what a genre is, and stops doing it to either once that one has been moved by hand.
     * Not on a restore: MPC restores the knobs one at a time in no guaranteed order, and following
     * there could overwrite a Size it had just restored. The moves are reported so the knobs follow. */
    if (!first) {
        if (i == P_SIZE) g->size_touched = 1;
        if (i == P_BASS) g->bass_touched = 1;
        if (i == P_GENRE) {
            const genre_t *gd = &ENG_GENRE[z];
            if (by_hand(g, P_SIZE, from)) g->size_touched = 1;
            if (by_hand(g, P_BASS, from)) g->bass_touched = 1;
            g->genre_was = 0;
            if (!g->size_touched) { g->zone[P_SIZE] = gd->size - 3; g->raw[P_SIZE] = (gd->size - 3 + 0.5f) / 3; g->report[P_SIZE] = 1; }
            if (!g->bass_touched) { g->zone[P_BASS] = gd->bass; g->raw[P_BASS] = (gd->bass + 0.5f) / 3; g->report[P_BASS] = 1; }
        }
        /* since 0.7 (see VERSIONS): a row's new take puts its four pads back as dealt; Genre, Size, Bass and
         * Deviation deal every row anew and put every pad back. Since 1.1 a row's new take puts its voicings back too, as
         * on every Wren: a voicing was dialed for the chord that has just gone. */
        if (i < P_GENRE) {
            const int pads = (3 - (i - P_ROW0)) * 4;
            versions_off(g, pads, 4);
            for (int p = pads; p < pads + 4; p++)
                if (g->zone[P_VOICE0 + p] != VOICE_RANGE) set_own(g, P_VOICE0 + p, VOICE_RANGE);
        }
        else if (i == P_GENRE || i == P_SIZE || i == P_BASS || i == P_DEV) versions_off(g, 0, 16);
    }
    if (i == P_HUM || i == P_STRUM || i == P_DIR) publish(g);
    else if (i >= P_VOICE0 && i < P_CLASS0) voicing_turned(g, i - P_VOICE0);
    else { build(g); publish(g); }
}

static float getParameter(AEffect *e, int32_t i) {
    rn_t *g = e->object;
    return i >= 0 && i < NPARAMS ? raw_of(g, i) : 0;
}

/* ---- the audio side ------------------------------------------------------------------------ */
static void press(rn_t *g, int pad, int from, int vel, uint64_t at);
static void arp_settings(rn_t *g);

/* Versions (0.7): which pads are held, for a tap on the message side, and the three cells' looks for the pad a tap
 * would step (version_pad), reported to MPC when one changes. */
static void held_update(rn_t *g) {
    unsigned held = 0;
    for (int p = 0; p < 16; p++) if (g->play[p].down) held |= 1u << p;
    __atomic_store_n(&g->held_word, (int)(held | (unsigned)(g->last_pad + 1) << 16), __ATOMIC_RELEASE);
    int pad = version_pad(held, g->last_pad);
    for (int f = 0; f < VER_FAMILIES; f++) {
        int frame = pad < 0 ? CELL_IDLE : cell_frame(g->live.pad[pad].counts, g->live.pad[pad].version, f);
        if (frame != __atomic_load_n(&g->cell_shown[f], __ATOMIC_RELAXED)) {
            __atomic_store_n(&g->cell_shown[f], frame, __ATOMIC_RELAXED);
            g->report[P_CELL0 + f] = 1;
            g->need_display = 1;
        }
    }
}

static void take_pending(rn_t *g) {
    if (__atomic_load_n(&g->have_pending, __ATOMIC_ACQUIRE) && pthread_mutex_trylock(&g->lock) == 0) {
        g->live = g->pending;
        arp_settings(g);
        __atomic_store_n(&g->have_pending, 0, __ATOMIC_RELAXED);
        pthread_mutex_unlock(&g->lock);
    }
    /* Learn: the dial turned on starts a sweep, off ends one; a learned layout waits (2) here until
     * the message side has taken it and turned the dial off */
    if (!__atomic_load_n(&g->learn_on, __ATOMIC_ACQUIRE)) g->learning = 0;
    else if (!g->learning) { g->learning = 1; g->learn_k = 0; }
    if (__atomic_load_n(&g->map_req_set, __ATOMIC_ACQUIRE)) {
        __atomic_store_n(&g->map_req_set, 0, __ATOMIC_RELAXED);
        g->map = __atomic_load_n(&g->map_req, __ATOMIC_RELAXED);
        if (g->map) g->base = map_root(g->map);   /* read from the bank learned on until a press says otherwise */
        memset(g->unknown_logged, 0, sizeof g->unknown_logged);
    }
    /* a tap stepped a held pad's version, or the wheel its voicing: it sounds now, at the press's own velocity, if the pad is still down */
    if (g->live.replay_seq != g->replay_done) {
        g->replay_done = g->live.replay_seq;
        int p = g->live.replay_pad;
        g->arp_truly = 1;   /* a chord struck again gives up its old notes, held or not */
        if (p >= 0 && p < 16 && g->play[p].down) press(g, p, -1, g->play[p].vel ? g->play[p].vel : 100, g->now);
        g->arp_truly = 0;
    }
    held_update(g);
}

static uint32_t rng_next(rn_t *g) {
    uint32_t x = g->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return g->rng = x;
}
static double rand01(rn_t *g) { return (rng_next(g) >> 8) * (1.0 / 16777216.0); }

static void send(rn_t *g, int on, int m, int vel, uint64_t at) {
#ifdef HOST_TEST
    g_sent_at = at;
#else
    (void)at;
#endif
    port_send(g->port, on, m, vel);
}

/* A note-on, and what the echo guard needs to know it by. */
static void send_on(rn_t *g, int m, int vel, uint64_t at) {
    send(g, 1, m, vel, at);
    if (g->echo_on[m] < 255) g->echo_on[m]++;
    g->echo_until[m] = at + (uint64_t)(g->sr * ECHO_MS / 1000);
    g->echo_vel[m] = (uint8_t)vel;
}

/* A note two pads share only stops when the last of them lets go, and one struck again is
 * retriggered rather than stacked. With the arp on, the same count says when its key goes up. */
static void voice_on(rn_t *g, voice_t *v, uint64_t at) {
    uint8_t m = v->note;
    if (g->arp_on) {
        int was = g->arp.n && !g->arp.renew;
        arp_down(&g->arp, m, v->vel);
        if (!was && g->arp.n == 1 && !g->arp_rolling) {   /* the first key, with no sequence to wait for: the grid begins here */
            g->arp_t0 = at;
            g->arp_q0 = g->arp_from = 0;
        }
    } else {
        if (g->sounding[m]) send(g, 0, m, 0, at);
        send_on(g, m, v->vel, at);
    }
    if (g->sounding[m] < 255) g->sounding[m]++;
    v->state = V_SOUNDING;
}
static void voice_off(rn_t *g, voice_t *v, uint64_t at) {
    uint8_t m = v->note;
    if (v->state == V_SOUNDING && g->sounding[m] && --g->sounding[m] == 0) {
        if (g->arp_on) arp_up(&g->arp, m, g->arp_truly);
        else send(g, 0, m, 0, at);
    }
    v->state = V_IDLE;
}

/* The arp's own moments before `until`: a note's end, and the steps. */
static double arp_at(rn_t *g, uint64_t t) { return g->arp_q0 + ((double)t - (double)g->arp_t0) * g->arp_speed; }
static void arp_end(rn_t *g, uint64_t at) {
    if (g->arp_note >= 0) send(g, 0, g->arp_note, 0, at);
    g->arp_note = -1;
}
static void arp_strike(rn_t *g, uint64_t at) {
    int vel, note = arp_next(&g->arp, &vel);
    if (note < 0) return;
    arp_end(g, at);
    send_on(g, note, vel > VEL_MAX ? VEL_MAX : vel, at);
    double held = (g->live.arp[P_GATE - P_ARP] + 1) / (double)ARP_GATES / ARP_A_QUARTER[g->live.arp[P_RATE - P_ARP]];
    g->arp_note = note;
    g->arp_struck = at;
    g->arp_off = at + (uint64_t)llround((held < ARP_SHORTEST ? ARP_SHORTEST : held) / g->arp_speed);
}
static void arp_until(rn_t *g, uint64_t from, uint64_t until) {
    if (!g->arp_on || !(g->arp_speed > 0)) return;
    const double each = ARP_A_QUARTER[g->live.arp[P_RATE - P_ARP]];
    for (;;) {
        double q = ceil(g->arp_from * each - 1e-6) / each, t = (q - g->arp_q0) / g->arp_speed + (double)g->arp_t0;
        uint64_t step = t <= (double)from ? from : (uint64_t)ceil(t - 1e-3);
        if (g->arp_note >= 0 && g->arp_off <= step && g->arp_off < until) { arp_end(g, g->arp_off); continue; }
        if (step >= until) break;
        arp_strike(g, step);
        g->arp_from = q + 1e-5;
    }
}

/* Everything due before `until` goes out: notes whose strum time has come, and notes whose held
 * time has run out. The arp needs its keys in the order they were struck, with its steps between them. */
static void due(rn_t *g, uint64_t until) {
    if (g->arp_on) {
        for (uint64_t from = g->now;;) {
            voice_t *next = NULL;
            uint64_t when = until;
            for (int p = 0; p < 16; p++)
                for (int k = 0; k < g->play[p].n; k++) {
                    voice_t *v = &g->play[p].v[k];
                    if (v->state == V_IDLE) continue;
                    uint64_t t = v->state == V_WAITING ? v->on : v->off;
                    if (t < when || (next && t == when && v->turn < next->turn)) { when = t; next = v; }
                }
            arp_until(g, from, when);
            if (!next) return;
            if (when > from) from = when;
            if (next->state == V_WAITING) voice_on(g, next, when);
            else voice_off(g, next, when);
        }
    }
    for (int p = 0; p < 16; p++) {
        padplay_t *pp = &g->play[p];
        for (int k = 0; k < pp->n; k++) {
            voice_t *v = &pp->v[k];
            if (v->state == V_WAITING && v->on < until) voice_on(g, v, v->on);
            if (v->state == V_SOUNDING && v->off < until) voice_off(g, v, v->off);
        }
    }
}

/* A pad lets go of exactly the notes it started, whatever the grid has become since: sounding notes
 * stop now, and notes still waiting in a strum keep their turn and are held as long as the pad was. */
static void release(rn_t *g, int pad, uint64_t at) {
    padplay_t *pp = &g->play[pad];
    if (!pp->down) return;
    pp->down = 0;
    uint64_t hold = at - pp->pressed_at, min = (uint64_t)(g->sr * MIN_HOLD_MS / 1000);
    if (hold < min) hold = min;
    for (int k = 0; k < pp->n; k++) {
        voice_t *v = &pp->v[k];
        if (v->state == V_SOUNDING) voice_off(g, v, at);
        else if (v->state == V_WAITING) v->off = v->on + hold;
    }
}

/* Striking a pad again ends everything its last strike started, waiting notes included. */
static void silence(rn_t *g, int pad, uint64_t at) {
    padplay_t *pp = &g->play[pad];
    for (int k = 0; k < pp->n; k++) voice_off(g, &pp->v[k], at);
    pp->n = 0;
    pp->down = 0;
}

/* render.html's strumOffsets: the notes in the order Direction gives, lowest to highest first, each
 * a gap after the last. The chord's notes are already sorted low to high. */
static void strum_order(rn_t *g, int n, int dir, int order[MAX_NOTES]) {
    int k = 0;
    if (dir == DIR_DOWN) for (int i = n - 1; i >= 0; i--) order[k++] = i;
    else if (dir == DIR_OUTIN) { int lo = 0, hi = n - 1, flip = 1; while (lo <= hi) { order[k++] = flip ? lo++ : hi--; flip = !flip; } }
    else if (dir == DIR_INOUT) {
        int mid = (n - 1) / 2;
        order[k++] = mid;
        for (int off = 1; k < n; off++) {
            if (mid - off >= 0) order[k++] = mid - off;
            if (k < n && mid + off <= n - 1) order[k++] = mid + off;
        }
    } else {
        for (int i = 0; i < n; i++) order[k++] = i;
        if (dir == DIR_RANDOM)
            for (int i = n - 1; i > 0; i--) { int j = (int)(rand01(g) * (i + 1)); if (j > i) j = i; int t = order[i]; order[i] = order[j]; order[j] = t; }
    }
}

static void press(rn_t *g, int pad, int from, int vel, uint64_t at) {
    silence(g, pad, at);
    if (at - g->burst_t0 > (uint64_t)(g->sr * BURST_MS / 1000)) { g->burst_t0 = at; g->burst_n = 0; g->burst_logged = 0; }
    /* a replay (from < 0) is no note coming in, so a fast turn of the wheel is never cut as an echo */
    if (from >= 0 && ++g->burst_n > BURST_MAX) {
        if (!g->burst_logged) { g->burst_logged = 1; tnote(g, T_BURST, g->burst_n, 0, 0); }
        return;
    }
    const pchord_t *c = &g->live.pad[pad];
    padplay_t *pp = &g->play[pad];
    double amt = HUM_AMT[g->live.hum] / 100.0;
    int order[MAX_NOTES], n = c->n;
    strum_order(g, n, g->live.dir, order);
    pp->n = n;
    pp->down = 1;
    pp->vel = vel;
    pp->pressed_at = at;
    if (from >= 0) g->last_pad = pad;   /* a voicing heard again does not change which pad was pressed last */
    /* the strum: onsets along one sweep, and each note's weight (see SWEEP_MS) */
    double onset[MAX_NOTES] = {0}, weight[MAX_NOTES];
    for (int k = 0; k < n; k++) weight[k] = 1;
    if (g->live.strum && n > 1) {
        double sweep = SWEEP_MS[g->live.strum] / 1000.0 * (1.3 - 0.6 * vel / 127.0) * (1 + (rand01(g) * 2 - 1) * 0.15);
        double gap[MAX_NOTES], total = 0;
        for (int k = 1; k < n; k++) {
            gap[k] = (pow((double)k / (n - 1), SWEEP_CURVE) - pow((double)(k - 1) / (n - 1), SWEEP_CURVE)) * (1 + (rand01(g) * 2 - 1) * 0.25);
            total += gap[k];
        }
        for (int k = 1; k < n; k++) onset[k] = onset[k - 1] + gap[k] / total * sweep;
        for (int k = 0; k < n; k++) {
            int idx = order[k];   /* the chord's notes are sorted, so 0 is the bass and n - 1 the top */
            weight[k] = (1 - 0.15 * k / (n - 1)) * (idx == 0 || idx == n - 1 ? 1 : INNER_WEIGHT) * (1 + (rand01(g) * 2 - 1) * 0.05);
        }
    }
    for (int k = 0; k < n; k++) {
        voice_t *v = &pp->v[order[k]];
        double dt = onset[k], gm = weight[k];
        if (amt > 0) {
            dt += rand01(g) * 0.055 * amt;
            double h = 1 + (rand01(g) * 2 - 1) * 0.30 * amt;
            gm *= h < 0.35 ? 0.35 : h > 1.25 ? 1.25 : h;
        }
        long lv = lround(vel * gm);
        v->note = c->notes[order[k]];
        v->vel = (uint8_t)(lv < 1 ? 1 : lv > VEL_MAX ? VEL_MAX : lv);
        v->on = at + (uint64_t)llround(dt * g->sr);
        v->off = NEVER;
        v->state = V_WAITING;
        v->turn = (uint8_t)k;
    }
    due(g, at + 1);   /* whatever is due now goes out now, not a block late */
    tnote(g, T_CHORD, pad, from, c->n);
    int lo = 0, hi = 0;
    for (int k = 0; k < c->n && k < 8; k++) *(k < 4 ? &lo : &hi) |= c->notes[k] << (7 * (k % 4));
    tnote(g, T_NOTES, lo, hi, c->n < 8 ? c->n : 8);
}

/* The arp takes the table's settings. Turned on or off under the hands, what sounds ends, a strum still rolling out goes,
 * and the pads still held are struck again the new way. */
static void arp_settings(rn_t *g) {
    const int *z = g->live.arp, on = z[0] > 0;
    if (on) g->arp.pattern = z[0] - 1;
    g->arp.octaves = z[P_OCTS - P_ARP] + 1;
    if (z[P_HOLD - P_ARP] != g->arp.hold) arp_hold(&g->arp, z[P_HOLD - P_ARP]);
    if (on == g->arp_on) return;
    if (g->arp_on) arp_end(g, g->now);
    for (int m = 0; m < 128; m++) {
        if (!g->arp_on && g->sounding[m]) send(g, 0, m, 0, g->now);
        g->sounding[m] = 0;
    }
    arp_forget(&g->arp);
    g->arp_on = on;
    g->arp_rolling = 0;
    g->arp_t0 = g->now;
    g->arp_q0 = g->arp_from = 0;
    if (!(g->arp_speed > 0)) g->arp_speed = 120 / 60.0 / g->sr;
    for (int p = 0; p < 16; p++) g->play[p].n = 0;   /* all of them first: a strike plays whatever is due on every pad, and until
                                                      * 1.1.2 that could be a later pad's old note, which nothing then ended */
    for (int p = 0; p < 16; p++)
        if (g->play[p].down) press(g, p, -1, g->play[p].vel ? g->play[p].vel : 100, g->now);
}

/* The arp's clock, at the top of each block: the sequence's position while MPC plays, its own while it doesn't. */
static void arp_clock(rn_t *g, AEffect *e, int32_t n) {
    const VstTimeInfo *ti = (const VstTimeInfo *)g->master(e, audioMasterGetTime, 0, kVstPpqPosValid | kVstTempoValid, 0, 0);
    double here = arp_at(g, g->now);
    if (ti && (ti->flags & kVstTempoValid) && ti->tempo > 0) g->arp_speed = ti->tempo / 60.0 / g->sr;
    const int rolling = ti && (ti->flags & kVstTransportPlaying) && (ti->flags & kVstPpqPosValid);
    if (rolling) {
        if (!g->arp_rolling || fabs(ti->ppqPos - g->arp_expect) > 0.01) {   /* a start, a loop or a jump */
            const double each = ARP_A_QUARTER[g->live.arp[P_RATE - P_ARP]];
            double step = floor(ti->ppqPos * each + 1e-6) / each, late = ti->ppqPos - step;
            int just = ((double)g->now - (double)g->arp_struck) * g->arp_speed < 0.5 / each && g->arp_struck;
            g->arp_from = late <= 1e-6 || (late <= ARP_LATE && late <= 0.5 / each && !just) ? step : ti->ppqPos;
        }
        here = ti->ppqPos;
        g->arp_expect = here + n * g->arp_speed;
    }
    g->arp_rolling = rolling;
    g->arp_q0 = here;
    g->arp_t0 = g->now;
}

/* The pad a pressed note belongs to in the learned layout, 0 = A01, or -1 for a note it never sends
 * (see "pads in"). A note's place in its two-octave block above the root names A03 to A14 outright and
 * moves the bank the corners are read in. A release is never read this way: it lets go of whatever
 * its press started, which stays right even if the bank moved in between. */
static int pad_of(rn_t *g, int note) {
    const int8_t *sc = ENG_SCALE[map_scale(g->map)];
    int d = note - map_root(g->map), o = (d % LAYOUT_SPAN + LAYOUT_SPAN) % LAYOUT_SPAN, block = note - o, deg = -1;
    for (int k = 0; k < 7; k++) if (sc[k] == o % 12) deg = k;
    if (deg < 0) return -1;
    int pad = (o / 12) * 7 + deg;            /* 0 to 13 within the bank */
    if (pad > 1 || g->base != block - LAYOUT_SPAN) {
        if (block != g->base) {
            tnote(g, T_BASE, block, note, 0);
            g->base = block;
            __atomic_store_n(&g->base_shown, block, __ATOMIC_RELAXED);
            g->need_display = 1;
        }
        return pad;
    }
    return pad + 14;                         /* A15 or A16 of the bank below */
}

/* One press while Learn listens (see LEARN). */
static void learn_note(rn_t *g, int note) {
    if (g->learn_k) {
        int last = g->learn_notes[g->learn_k - 1];
        if (note <= last || note - last > 3) g->learn_k = 0;   /* not the next pad up: start again here */
    }
    g->learn_notes[g->learn_k++] = (uint8_t)note;
    tnote(g, T_LEARN_NOTE, note, g->learn_k, 0);
    __atomic_store_n(&g->learn_fail, LF_NONE, __ATOMIC_RELAXED);
    if (g->learn_k == LEARN_PADS) {
        const uint8_t *m = g->learn_notes;
        int sc = -1;
        for (int s = 0; s < ENG_SCALES_N && sc < 0 && m[7] - m[0] == 12; s++) {
            int ok = 1;
            for (int k = 0; k < 7; k++) ok &= m[k] - m[0] == ENG_SCALE[s][k];
            if (ok) sc = s;
        }
        if (sc >= 0) {
            g->map = map_pack(m[0], sc);
            g->base = m[0];
            __atomic_store_n(&g->base_shown, m[0], __ATOMIC_RELAXED);
            g->learning = 2;
            memset(g->unknown_logged, 0, sizeof g->unknown_logged);
            tnote(g, T_LEARNED, m[0], sc, 0);
            __atomic_store_n(&g->learn_done, g->map, __ATOMIC_RELEASE);
        } else {
            /* reaching the octave at all says the pads climb a scale, just not one of Render's nine */
            int why = LF_RESTART;
            for (int k = 1; k < LEARN_PADS; k++) if (m[k] - m[0] == 12) why = LF_SCALE;
            tnote(g, T_LEARN_FAIL, m[0], why, m[7]);
            __atomic_store_n(&g->learn_fail, why, __ATOMIC_RELAXED);
            g->learn_k = 0;
        }
    }
    __atomic_store_n(&g->learn_n, g->learn_k, __ATOMIC_RELAXED);
    g->need_display = 1;
}

static void midi_in(rn_t *g, const unsigned char *d, uint64_t at) {
    int st = d[0] & 0xf0, note = d[1] & 0x7f, vel = d[2] & 0x7f;
    if (st != 0x80 && st != 0x90) return;
    if (g->nmidi < 400) { g->nmidi++; tnote(g, T_MIDI, d[0], note, vel); }
    if (st == 0x90 && vel) {
        if (g->echo_on[note] && at <= g->echo_until[note] && vel == g->echo_vel[note]) {
            g->echo_on[note]--;
            if (g->echo_off[note] < 255) g->echo_off[note]++;
            tnote(g, T_ECHO, note, 0, 0);
            return;
        }
        if (at > g->echo_until[note]) g->echo_on[note] = 0;   /* anything older has expired */
        if (g->learning == 1) { learn_note(g, note); return; }   /* a sweep plays nothing */
        if (!g->map) {   /* since 0.6 nothing plays before Learn */
            if (!g->unknown_logged[note]) { g->unknown_logged[note] = 1; tnote(g, T_NOT_LEARNED, note, 0, 0); }
            return;
        }
        int pad = pad_of(g, note);
        if (pad < 0) {
            if (!g->unknown_logged[note]) { g->unknown_logged[note] = 1; tnote(g, T_UNKNOWN, note, 0, 0); }
            return;
        }
        if (g->arp_on && g->arp.hold) {   /* pressed with no other pad down, a chord takes over from the one Hold keeps */
            int others = 0;
            for (int p = 0; p < 16; p++) others |= p != pad && g->play[p].down;
            for (int p = 0; p < 16 && !others; p++)
                if (p != pad) silence(g, p, at);   /* and from the rest of its strum */
            if (!others) g->arp.renew = 1;
        }
        press(g, pad, note, vel, at);
        g->pressed[note] |= (uint16_t)(1u << pad);
        g->newest[note] = (uint8_t)pad;
    } else {
        /* Render's note-offs go out at velocity 0 and the pads' come in at 64 (measured), so a count
         * alone would let an echoed note-off swallow a pad's own release of the same note */
        if (g->echo_off[note] && vel == 0) { g->echo_off[note]--; return; }
        /* a note held from two banks ends once for each pad, the newer first. Until 1.1.2 only the newer was kept, and the
         * older one's chord stayed on */
        unsigned held = g->pressed[note];
        if (!held) return;
        int pad = held >> g->newest[note] & 1 ? g->newest[note] : __builtin_ctz(held);
        g->pressed[note] = (uint16_t)(held & ~(1u << pad));
        release(g, pad, at);
    }
}

/* The events held back for the arp, in their order. */
static void in_play(rn_t *g) {
    for (int k = 0; k < g->nin; k++) {
        if (g->arp_on) due(g, g->in[k].at);
        midi_in(g, g->in[k].d, g->in[k].at);
    }
    if (g->nin) held_update(g);
    g->nin = 0;
}

static void process_events(rn_t *g, const VstEvents *ev) {
    take_pending(g);
    if (!ev) return;
    VstEvent *const *list = ev->events;   /* declared [2], really numEvents long */
    for (int k = 0; k < ev->numEvents; k++) {
        const VstEvent *e = list[k];
        if (!e || e->type != kVstMidiType) continue;
        const VstMidiEvent *m = (const VstMidiEvent *)e;
        const uint64_t at = g->now + (m->deltaFrames > 0 ? (uint64_t)m->deltaFrames : 0);
        if (g->arp_on) {   /* the arp plays them in run, each at its own moment among the steps */
            if (g->nin == ARP_IN) in_play(g);
            g->in[g->nin].at = at;
            memcpy(g->in[g->nin++].d, m->midiData, 3);
        } else {
            midi_in(g, m->midiData, at);
        }
    }
    held_update(g);   /* the pads held now, before the next tap can ask */
}

static void run(AEffect *e, float **out, int32_t n, int accumulate) {
    rn_t *g = e->object;
    if (!accumulate) {
        memset(out[0], 0, n * sizeof(float));
        memset(out[1], 0, n * sizeof(float));
    }
    take_pending(g);
    for (int i = 0; i < NPARAMS; i++)
        if (g->report[i]) {
            g->report[i] = 0;
            g->master(e, audioMasterAutomate, i, 0, 0, raw_of(g, i));
        }
    if (g->need_display) {
        g->need_display = 0;
        g->master(e, audioMasterUpdateDisplay, 0, 0, 0, 0.0f);
    }
    if (g->arp_on) arp_clock(g, e, n);
    in_play(g);
    due(g, g->now + (uint64_t)n);
    if (g->arp_on) g->arp_from = fmax(g->arp_from, arp_at(g, g->now + (uint64_t)n - 1));   /* a step after the last sample is the next block's */
    g->now += (uint64_t)n;
}

static void processReplacing(AEffect *e, float **in, float **out, int32_t n) { (void)in; run(e, out, n, 0); }
static void process(AEffect *e, float **in, float **out, int32_t n) { (void)in; run(e, out, n, 1); }

/* ---- host calls ---------------------------------------------------------------------------- */
static void copy_str(void *dst, const char *src, size_t max) {
    strncpy(dst, src, max - 1);
    ((char *)dst)[max - 1] = 0;
}

static void param_name(int i, char *t, size_t len) {
    if (i < NDIALS) snprintf(t, len, "%s", DIAL[i].name);
    else if (i < P_CLASS0) snprintf(t, len, "A%02d Voicing", i - P_VOICE0 + 1);
    else if (i < P_LEARN) snprintf(t, len, "A%02d Class", i - P_CLASS0 + 1);
    else if (i < P_VER0) snprintf(t, len, "%s", i == P_LEARN ? "Learn" : i == P_MAPROOT ? "Bank" : "Learned Scale");
    else if (i < P_FAM0) snprintf(t, len, "A%02d Version", i - P_VER0 + 1);
    else if (i < P_CELL0) snprintf(t, len, "%s", FAM_WORD[i - P_FAM0]);
    else if (i < P_ARP) snprintf(t, len, "%s Cell", FAM_WORD[i - P_CELL0]);
    else snprintf(t, len, "%s", ARP_DIAL[i - P_ARP].name);
}

/* Learn's text, in the box under the button: the sweep's progress while it listens, else whether
 * anything is learned. Every string fits the 122 px box at 15 px (measured in Titillium Web, 2026-11-22). */
static void learn_display(rn_t *g, char *t, size_t len) {
    if (g->zone[P_LEARN]) {
        int k = __atomic_load_n(&g->learn_n, __ATOMIC_RELAXED), f = __atomic_load_n(&g->learn_fail, __ATOMIC_RELAXED);
        if (k) snprintf(t, len, "Learning %d of %d", k, LEARN_PADS);
        else if (f == LF_SCALE) snprintf(t, len, "Unknown scale");
        else if (f == LF_RESTART) snprintf(t, len, "Again from pad 1");
        else snprintf(t, len, "Play pads 1-%d", LEARN_PADS);
    } else {
        snprintf(t, len, "%s", g->map_msg ? "Learned" : "Tap to learn");
    }
}

static void param_display(rn_t *g, int i, char *t, size_t len) {
    /* Key, Scale, the pads' names and Bank read blank until something is learned (since 0.6) */
    if (i < P_GENRE) snprintf(t, len, "%s", g->rownum[i - P_ROW0]);
    else if ((i == P_KEY || i == P_SCALE) && !g->map_msg) t[0] = 0;
    else if (i < NDIALS) snprintf(t, len, "%s", DIAL[i].word[g->zone[i]]);
    else if (i < P_CLASS0) snprintf(t, len, "%s", g->map_msg ? g->name[i - P_VOICE0] : "");
    else if (i < P_LEARN) snprintf(t, len, "%s", CLASS_WORD[g->cls[i - P_CLASS0]]);
    else if (i == P_LEARN) learn_display(g, t, len);
    else if (i == P_MAPROOT) {
        /* pad 1's note on the bank the pads are read from, in MPC's own names (middle C is C3), which
         * MPC also prints on pad 1 in Pad Perform */
        int b = __atomic_load_n(&g->base_shown, __ATOMIC_RELAXED);
        if (g->map_msg) snprintf(t, len, "Pad 1: %s%d", NOTE_NAMES[(b % 12 + 12) % 12], b / 12 - 2);
        else t[0] = 0;
    }
    else if (i == P_MAPSCALE) snprintf(t, len, "%s", g->map_msg ? SCALE_WORD[map_scale(g->map_msg)] : "");
    else if (i < P_FAM0) {   /* a pad's version, as the family's word and its step ("SUS 2") */
        int v = g->zone[i];
        if (v) snprintf(t, len, "%s %d", FAM_WORD[(v - 1) / VER_STEPS], (v - 1) % VER_STEPS + 1);
        else snprintf(t, len, "As dealt");
    }
    else if (i == P_ARP) snprintf(t, len, "%s", ARP_WORD[g->zone[i]]);
    else if (i == P_RATE) snprintf(t, len, "%s", ARP_RATE_WORD[g->zone[i]]);
    else if (i == P_OCTS) snprintf(t, len, "%d", g->zone[i] + 1);
    else if (i == P_GATE) snprintf(t, len, "%d%%", (g->zone[i] + 1) * 5);
    else if (i == P_HOLD) snprintf(t, len, "%s", g->zone[i] ? "On" : "Off");
    else snprintf(t, len, "%s", FAM_WORD[(i < P_CELL0 ? i - P_FAM0 : i - P_CELL0)]);   /* a cell is drawn, not written */
}

static intptr_t dispatcher(AEffect *e, int32_t op, int32_t idx, intptr_t v, void *p, float o) {
    rn_t *g = e->object;
    (void)v;
    switch (op) {
    case effOpen: return 1;
    case effClose:
        tflush(g);
        if (g->arp_note >= 0) port_send(g->port, 0, g->arp_note, 0);
        for (int m = 0; m < 128; m++)
            if (g->sounding[m] && !g->arp_on) port_send(g->port, 0, m, 0);   /* waiting notes simply never start */
        port_close(g->port);
        pthread_mutex_destroy(&g->lock);
        pthread_mutex_destroy(&g->edit);
        logf_("closed");
        free(g);
        return 1;
    case effGetPlugCategory: return 2;   /* kPlugCategSynth: MPC lists it with the instruments */
    case effGetEffectName:
    case effGetProductString: copy_str(p, PLUG_NAME, 32); return 1;
    case effGetVendorString: copy_str(p, PLUG_VENDOR, 32); return 1;
    case effGetVendorVersion: return PLUG_VERSION;
    case effGetVstVersion: return 2400;
    /* the knobs, Learn and since 0.7 the SUS, COLOR and FLIP taps, as Learn; never the bands, the learned layout,
     * the versions (set by the taps, saved as values) or the cells' looks. Since 1.1 the arp's five too */
    case effCanBeAutomated: return idx >= 0 && idx < NPARAMS && (idx >= P_ARP || idx < P_CLASS0 || idx == P_LEARN || (idx >= P_FAM0 && idx < P_CELL0));
    case effGetParamName:
        if (idx >= 0 && idx < NPARAMS) { char t[32]; param_name(idx, t, sizeof t); copy_str(p, t, 32); }
        return 1;
    case effGetParamLabel: copy_str(p, "", 8); return 1;
    case effGetParamDisplay: {
        char t[32] = "";
        pthread_mutex_lock(&g->edit);
        message_tick(g);   /* MPC polls this on its own, which makes it the message side's clock */
        if (idx >= 0 && idx < NPARAMS) param_display(g, idx, t, sizeof t);
        pthread_mutex_unlock(&g->edit);
        if (idx < 0 || idx >= NPARAMS) return 0;
        copy_str(p, t, 24);
        /* Whether MPC ever asks for a pad's text is the first thing this build has to show. */
        if (!g->disp_logged[idx]) { g->disp_logged[idx] = 1; logf_("display %d asked: \"%s\"", idx, t); }
        return 1;
    }
    case effSetSampleRate: if (o > 0) g->sr = o; return 1;
    case effSetBlockSize: case effMainsChanged: return 1;
    case effProcessEvents: process_events(g, p); return 1;
    case effCanDo:
        return (!strcmp(p, "receiveVstEvents") || !strcmp(p, "receiveVstMidiEvent") || !strcmp(p, "receiveVstTimeInfo")) ? 1 : -1;
    default: return 0;
    }
}

__attribute__((visibility("default"))) AEffect *VSTPluginMain(audioMasterCallback master) {
    rn_t *g = calloc(1, sizeof *g);
    if (!g) return NULL;
    g->master = master;
    g->sr = 44100;
    pthread_mutex_init(&g->lock, NULL);
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT);   /* MPC can send a change on its audio thread */
    pthread_mutex_init(&g->edit, &a);
    pthread_mutexattr_destroy(&a);
    for (int i = 0; i < NDIALS; i++) g->zone[i] = DIAL[i].start;
    for (int p = 0; p < 16; p++) { g->zone[P_VOICE0 + p] = VOICE_RANGE; g->cls[p] = -1; }
    for (int i = 0; i < NDIALS; i++) g->raw[i] = (g->zone[i] + 0.5f) / zones_of(i);
    for (int p = 0; p < 16; p++) g->raw[P_VOICE0 + p] = 0.5f;
    for (int i = P_LEARN; i < P_ARP; i++) g->raw[i] = 0.5f / zones_of(i);   /* nothing learned, every pad as dealt */
    g->raw[P_LEARN] = 0.0f;                                                     /* the button off */
    for (int f = 0; f < VER_FAMILIES; f++) g->raw[P_FAM0 + f] = 0.0f;           /* and the cells' taps */
    for (int k = 0; k < 5; k++) {
        g->zone[P_ARP + k] = ARP_DIAL[k].start;
        g->raw[P_ARP + k] = k == P_HOLD - P_ARP ? 0.0f : (ARP_DIAL[k].start + 0.5f) / ARP_DIAL[k].zones;
    }
    arp_init(&g->arp);
    g->arp_note = -1;
    g->last_pad = -1;
    g->built.replay_pad = -1;
    g->rng = ((uint32_t)time(NULL) ^ (uint32_t)(uintptr_t)g) | 1;
    build(g);
    for (int i = 0; i < NPARAMS; i++) g->report[i] = 0;   /* nothing to correct before MPC has asked */
    for (int k = 0; k < 5; k++) g->built.arp[k] = g->zone[P_ARP + k];
    g->live = g->pending = g->built;
    g->port = port_open();
    logf_("created, version %d", PLUG_VERSION);

    AEffect *e = &g->fx;
    e->magic = 0x56737450; /* 'VstP' */
    e->dispatcher = dispatcher;
    e->process = process;
    e->setParameter = setParameter;
    e->getParameter = getParameter;
    e->processReplacing = processReplacing;
    e->numParams = NPARAMS;
    e->numInputs = 0;
    e->numOutputs = 2;
    e->flags = effFlagsCanReplacing | effFlagsIsSynth;
    e->uniqueID = PLUG_UID;
    e->version = PLUG_VERSION;
    e->object = g;
    return e;
}
