// tape mixdowns: each of the unit's eight tapes has a mixdown side A and B of its own.
//
// The unit keeps one pair of sides, 64 MiB each, in two raw partitions of the eMMC (album/side_a.raw, album/side_b.raw).
// They stand in a gigabyte of which nothing else is named, read, written or erased by OS 1.7.3 or its bootloader: room for
// sixteen sides. The pack moves the start of the two partitions in the firmware's table to the pair of the tape loaded,
// and hands the firmware that pair's lengths. Recording, playing and the computer's mixdown folder stay the firmware's own.
//
// The tape loaded at the pack's first start gets the unit's own pair, with what it holds. That pair's lengths stay in
// user/album.json, so without the pack the unit finds its own two sides as they were. The other lengths are in sides.bin.
// A tape carries a number (the member tape_mixdowns of its file); a pair belongs to a tape only while the numbers agree,
// so a new tape or a copy in the same place starts with two empty sides.
//
// A side may be longer than TE's six minutes: up to 9:59, and both together up to twelve. Its first 64 MiB stand in its own
// half as TE wrote them; what is longer goes into the other side's half, from that half's end down, 64 KiB at a time. The
// two never meet while both together stay below 128 MiB (12:40), and a side of six minutes stands as it always did.
//
// A tape of vtape's library stands in one of the eight places and has no sides of its own: there is no room for them. While
// one is there, the place's two sides are kept for the place's own tape: the output page shows two empty sides, a recording
// stops as it starts, and nothing comes in from the computer.
//
// In the disk mode a tape's folder also shows its recorded sides, takes others, and lets go of one that is deleted.
#include "build_r6e_card.h"
typedef unsigned int u32;
typedef unsigned char u8;

#define W(a)          (*(volatile u32*)(a))
#define SIDE_PART     (0x84020c4cu + 20u * 8u)                   // the table's entry of side A, side B's behind it: +4 the start (512 KiB), +8 the size, +16 open
#define SIDE_NOW      0x84021c54u                                // the recorder: 0 rests, 1 plays, 2 records
#define SIDE_ASKED    0x84021c58u
#define SIDE_AT       0x849c14e4u                                // the place played or recorded, in frames
#define LENGTHS       0x8401f058u                                // the lengths of A and B, in frames
#define TAPE_NOW      ((int (*)(void))0x8fc219a8u)               // the tape open, from 0, or -1
#define ADD_FILE      ((void* (*)(void*, const char*))0x8fcaed68u)
#define SIDE_FILE     ((u32* (*)(void*, const char*))0x8fcaf134u) // the mixdown folder's maker of a file object
#define TAPE_PLACE    ((int (*)(void*))0x8fcbaebcu)               // a tape folder's place, from 0
#define FILE_TABLE    0x8490fb2cu                                 // that object's functions
#define FILE_END      ((void (*)(void*))0x8fcad22cu)
#define FILE_DELETE   ((void (*)(void*))0x8fcad33cu)
#define FILE_OPEN     ((int (*)(void*, int))0x8fcad7f8u)
#define FILE_CLOSE    ((int (*)(void*))0x8fcadc0cu)

#define PART_READ     ((SideIo)0x8d500688u)
#define PART_WRITE    ((SideIo)0x8d500b88u)
#define SIDE_WRITE    ((SideIo)0x8d5009d8u)                       // the same, for whole sectors in memory of their own
#define SIDE_READ     ((SideIo)0x8d5004bcu)
typedef int (*SideIo)(int part, u32 at, u32 bytes, void* data);
#define JSON_MAKE     ((void (*)(void*, int))0x8c085ba8u)
#define JSON_FILE     ((int (*)(const char*, void*))0x8c0534d0u)
#define JSON_HAS      ((int (*)(const void*, const char*))0x8c085068u)
#define JSON_GET      ((const void* (*)(const void*, const char*))0x8c084f74u)
#define JSON_INT      ((int (*)(const void*))0x8c084840u)
#define JSON_END      ((void (*)(void*))0x8c0844e0u)

#define FILE_SIZE     ((int (*)(const char*))0x8c051f9cu)          // -1: no file
#define FILE_FOPEN    ((int (*)(const char*, const char*))0x8fcba988u)
#define FILE_READ     ((int (*)(void*, u32, u32, int))0x8fcba954u)
#define FILE_FCLOSE   ((int (*)(int))0x8fcba8acu)
#define TAPE_READ     0x8d500688u                                 // the read of a partition, where vtape answers for its tapes
enum { TAPE_READ_STOCK = 0x0003e800, VTAPE_MARK = 0x43545656, VTAPES = 16 };

enum { PLACES = 8, FUNCTIONS = 12, FIRST = 24576, STEP = 128, MARK = 0x3158494d, NO = -1 };
enum { HALF = 0x4000000, HALF_FRAMES = HALF / 4, BLOCK = 0x10000 };
enum { STOCK_FRAMES = 15876000, FACE_FRAMES = 599 * 44100, BOTH_FRAMES = 720 * 44100 + 22050 };   // 6:00, 9:59, 12:00 and the few frames a take runs on
// The list of `mtp mode fix` 2: who answers how many frames a WAV may bring over MTP. Away, or an older one: 0, and the
// firmware takes six minutes at most.
extern "C" volatile u32 mtp_mode_fix_most[4] OP1F_NAMED("mtp_mode_fix_most") __attribute__((weak));
#define BROUGHT 0xffffffffu                                        // an owner: sides copied in for a tape that has no number yet
static const char LOG_FILE[] = "op1f/tape-mixdowns.cpp";
static const char KEY[] = "tape_mixdowns";
static const char SIDES_FILE[] = "sides.bin";
extern "C" const Op1fCard op1f_card_tape_mixdowns OP1F_NAMED("op1f_card_tape_mixdowns");

static struct { u32 mark, home, next, owner[PLACES], frames[PLACES][2], album[2], check; } kept;    // sides.bin
static volatile u32 dirty;                                        // kept is newer than the file
static volatile u32 told;                                         // 1 a tape loaded, 2 one made (new or a copy)
static int here = NO;                                             // the place whose pair the firmware has
static u32 number[PLACES];                                        // the number each place's tape carries, 0 none
static volatile u32 held = PLACES;                                // the place where a tape of vtape's library stands, PLACES none
static u32 look = PLACES;                                         // the next place whose number is read
static u32 ready, off, waited;
static u32 tables[2 * PLACES][2 + FUNCTIONS];                     // the file objects' functions, a table a side of a place
static u32 listing;
static volatile u32 disk;                                         // the disk mode is on: what is written comes from the computer
extern "C" { extern u32 mixdowns_limits[3]; }
u32 mixdowns_limits[3] OP1F_NAMED("mixdowns_limits") = { 15875968u, 15875968u, 0x7fffffffu };   // where the recorder stops on A and on B; a side played ends by its length

// The start of a side's 64 MiB, in 512 KiB. Pair 0 is the unit's own: places 0 and 2 of the sixteen.
static u32 start_of(u32 pair, u32 side) {
    const u32 at = pair == 0 ? 2u * side : pair == 1 ? 1u + 2u * side : 2u * pair + side;
    return (u32)FIRST + (u32)STEP * at;
}
static u32 pair_of(u32 place) { return place == kept.home ? 0u : place < kept.home ? place + 1u : place; }
static bool owns(u32 place) { return kept.owner[place] == BROUGHT || (number[place] != 0 && number[place] == kept.owner[place]); }
static u32 frames_of(u32 place, u32 side) { return place != held && owns(place) ? kept.frames[place][side] : 0u; }
static u32 limit_of(u32 place, u32 side) {
    if (place == held) return 0;
    const u32 other = frames_of(place, side ^ 1u), room = other < (u32)BOTH_FRAMES ? (u32)BOTH_FRAMES - other : 0u;
    return room < (u32)FACE_FRAMES ? room : (u32)FACE_FRAMES;
}
static void turn_to(u32 place) {
    W(SIDE_PART + 4u) = start_of(pair_of(place), 0);
    W(SIDE_PART + 24u) = start_of(pair_of(place), 1);
}
static bool at_rest(void) { return W(SIDE_NOW) == 0 && W(SIDE_ASKED) == 0 && *(volatile u8*)(SIDE_PART + 16u) == 0 && *(volatile u8*)(SIDE_PART + 36u) == 0; }
static u32 check_of(void) {
    const u32* p = &kept.mark;
    u32 sum = 0x7a9e31c5u;
    while (p != &kept.check) sum = ((sum << 5) | (sum >> 27)) ^ *p++;
    return sum;
}

// The lengths and the limits of the place the firmware has, for it to use.
static void tell_lengths(void) {
    if (here == NO) return;
    for (u32 s = 0; s < 2; ++s) {
        W(LENGTHS + 4u * s) = frames_of((u32)here, s);
        mixdowns_limits[s] = limit_of((u32)here, s);
    }
}

// The firmware's own two functions, by the stubs: they write user/album.json.
extern "C" void mixdowns_stock_a(u32 frames) OP1F_NAMED("mixdowns_stock_a");
extern "C" void mixdowns_stock_b(u32 frames) OP1F_NAMED("mixdowns_stock_b");
static void stock_length(u32 frames, u32 side) { if (side) mixdowns_stock_b(frames); else mixdowns_stock_a(frames); }

static void keep_length(u32 place, u32 side, u32 frames) {
    kept.frames[place][side] = frames;
    if (place == kept.home) {                                     // what the unit without the pack can play of it
        const u32 stock = frames < (u32)STOCK_FRAMES ? frames : (u32)STOCK_FRAMES;
        kept.album[side] = stock;
        stock_length(stock, side);
    }
    dirty = 1;
    tell_lengths();
}

// In place of the two functions that keep a side's length, on the main loop or the disk mode's thread.
static void length(u32 frames, u32 side) {
    if (here == NO) { stock_length(frames, side); return; }
    const u32 place = (u32)here;
    if (place == held) { tell_lengths(); return; }                // not this tape's to change
    if (disk) { const u32 most = limit_of(place, side); if (frames > most) frames = most; }
    if (kept.owner[place] != number[place]) {                     // another tape's sides stood here: both are this one's now
        kept.owner[place] = number[place];
        kept.frames[place][side ^ 1u] = 0;
    }
    keep_length(place, side, frames);
}
extern "C" void mixdowns_length_a(u32 frames) OP1F_NAMED("mixdowns_length_a");
extern "C" void mixdowns_length_a(u32 frames) { length(frames, 0); }
extern "C" void mixdowns_length_b(u32 frames) OP1F_NAMED("mixdowns_length_b");
extern "C" void mixdowns_length_b(u32 frames) { length(frames, 1); }

// ---- a side's bytes: every read and write the firmware makes of the two partitions. Only one of the two is ever open.
static int side_io(SideIo io, int part, u32 at, u32 bytes, u8* data) {
    if (part != 8 && part != 9) return io(part, at, bytes, data);
    const u32 entry = SIDE_PART + 20u * (u32)(part - 8), other = SIDE_PART + 20u * (u32)(9 - part);
    u32 done = 0;
    while (done < bytes) {
        const u32 from = at + done;
        u32 n = bytes - done;
        int got;
        if (from < (u32)HALF) {
            if (n > (u32)HALF - from) n = (u32)HALF - from;
            got = io(part, from, n, data + done);
        } else {
            const u32 over = from - (u32)HALF, inside = over & ((u32)BLOCK - 1u);
            if (over >= (u32)HALF) return done ? (int)done : -1;
            if (n > (u32)BLOCK - inside) n = (u32)BLOCK - inside;
            const u32 own = W(entry + 4u);
            W(entry + 4u) = W(other + 4u);
            got = io(part, (u32)HALF - (u32)BLOCK - (over - inside) + inside, n, data + done);
            W(entry + 4u) = own;
        }
        if (got <= 0) return done ? (int)done : got;
        done += (u32)got;
        if ((u32)got < n) break;
    }
    return (int)done;
}
// The recorder's few blocks before it stops, while the place is held: let go of.
static bool kept_from(int part) { return (part == 8 || part == 9) && here != NO && (u32)here == held; }
extern "C" int mixdowns_write(int part, u32 at, u32 bytes, u8* data) OP1F_NAMED("mixdowns_write");
extern "C" int mixdowns_write(int part, u32 at, u32 bytes, u8* data) { return kept_from(part) ? (int)bytes : side_io(PART_WRITE, part, at, bytes, data); }
static u32 written_place(void);
// The same from the computer. What is past the side's limit is let go of: it would stand on the other side's longer end.
// With mtp mode fix the firmware has cut it before.
extern "C" int mixdowns_receive(int part, u32 at, u32 bytes, u8* data) OP1F_NAMED("mixdowns_receive");
extern "C" int mixdowns_receive(int part, u32 at, u32 bytes, u8* data) {
    const u32 place = written_place();
    if ((part == 8 || part == 9) && place < (u32)PLACES) {
        const u32 most = limit_of(place, (u32)(part - 8)) * 4u;
        if (at >= most) return (int)bytes;
        if (bytes > most - at) {
            const u32 n = most - at;
            const int got = side_io(PART_WRITE, part, at, n, data);
            return got == (int)n ? (int)bytes : got;
        }
    }
    return side_io(PART_WRITE, part, at, bytes, data);
}
extern "C" int mixdowns_write_whole(int part, u32 at, u32 bytes, u8* data) OP1F_NAMED("mixdowns_write_whole");
extern "C" int mixdowns_write_whole(int part, u32 at, u32 bytes, u8* data) { return kept_from(part) ? (int)bytes : side_io(SIDE_WRITE, part, at, bytes, data); }
extern "C" int mixdowns_read_whole(int part, u32 at, u32 bytes, u8* data) OP1F_NAMED("mixdowns_read_whole");
extern "C" int mixdowns_read_whole(int part, u32 at, u32 bytes, u8* data) { return side_io(SIDE_READ, part, at, bytes, data); }
extern "C" int mixdowns_read(int part, u32 at, u32 bytes, u8* data) OP1F_NAMED("mixdowns_read");
extern "C" int mixdowns_read(int part, u32 at, u32 bytes, u8* data) { return side_io(PART_READ, part, at, bytes, data); }

extern "C" void mixdowns_changed(unsigned where, unsigned which, unsigned how) OP1F_NAMED("mixdowns_changed");
extern "C" void mixdowns_changed(unsigned where, unsigned which, unsigned how) {
    if (where != (unsigned)OP1F_KEEP_TAPE || which != 0) return;
    if (how == (unsigned)OP1F_KEPT_LOADED || how == (unsigned)OP1F_KEPT_START) told = 1;
    if (how == (unsigned)OP1F_KEPT_MADE) told = 2;
}

static u32 number_in(const char* text, int bytes) {
    u32 v = 0;
    for (int i = 0; i < bytes; ++i) { if (text[i] < '0' || text[i] > '9' || i > 8) return 0; v = v * 10u + (u32)(text[i] - '0'); }
    return v;
}
static void number_text(char* out, u32 v) {
    static const u32 tens[] = { 100000000u, 10000000u, 1000000u, 100000u, 10000u, 1000u, 100u, 10u, 1u };
    u32 at = 0;
    for (u32 i = 0; i < 9; ++i) { u32 d = 0; while (v >= tens[i]) { v -= tens[i]; ++d; } if (d || at || i == 8) out[at++] = (char)('0' + d); }
    out[at] = 0;
}

static bool begin(void) {
    if (W(SIDE_PART + 4u) != start_of(0, 0) || W(SIDE_PART + 24u) != start_of(0, 1) || W(SIDE_PART + 8u) != (u32)STEP || W(SIDE_PART + 28u) != (u32)STEP
        || W(SIDE_PART + 20u * 3u + 4u) != 26624u) {
        off = 1;
        op1f_log(1, LOG_FILE, 1, "tape mixdowns: the partitions are not as expected, nothing done");
        return false;
    }
    const int got = op1f_read(&op1f_card_tape_mixdowns, 0, SIDES_FILE, &kept, sizeof kept);
    if (got == OP1F_NOT_NOW) return false;
    const bool good = got == (int)sizeof kept && kept.mark == (u32)MARK && kept.home < (u32)PLACES && kept.check == check_of();
    if (!good) {
        if (got != OP1F_NO_FILE && ++waited < 60u) return false;  // a file that does not read: asked again for a second
        u32* p = &kept.mark;
        while (p != &kept.check) *p++ = 0;
        kept.mark = MARK;
        kept.next = 1;
        kept.home = PLACES;                                       // the tape loaded first gets the unit's own pair
    }
    for (u32 t = 0; t < 2u * (u32)PLACES; ++t) {
        for (u32 i = 0; i < 2u + (u32)FUNCTIONS; ++i) tables[t][i] = W(FILE_TABLE - 8u + 4u * i);
    }
    return true;
}

static void files_table(void);
static void answer(void);

// The place where vtape has a tape of its library, as its file cur.bin says (written before the tape is loaded). With the
// partition read as the firmware has it vtape does not run, whatever the file says.
static u32 vtape_place(void) {
    static const char CUR[] = "user/pf/vtape/cur.bin";
    struct { u32 mark, place, tape, sum; } now;
    if (W(TAPE_READ) == (u32)TAPE_READ_STOCK || FILE_SIZE(CUR) != (int)sizeof now) return PLACES;
    const int file = FILE_FOPEN(CUR, "rb");
    if (file < 0) return PLACES;
    const int got = FILE_READ(&now, 1, sizeof now, file);
    FILE_FCLOSE(file);
    if (got != (int)sizeof now || now.mark != (u32)VTAPE_MARK || now.place >= (u32)PLACES || now.tape == 0 || now.tape > (u32)VTAPES) return PLACES;
    const u8* const b = (const u8*)&now;
    u32 sum = 0x9e3779b9u;
    for (u32 i = 0; i < sizeof now - 4u; ++i) sum = ((sum << 5) | (sum >> 27)) ^ (b[i] + 0x7f4a7c15u + i);
    return sum == now.sum ? now.place : (u32)PLACES;
}

// The tape at `place` is loaded: its number read, or a new one given; then its pair and its lengths are the firmware's.
// A tape of vtape's library gets no number, and the pair stays the place's own tape's.
static void take(u32 place) {
    char text[16];
    const u32 aside = vtape_place();
    u32 has = 0;
    if (aside != place) {
        const int got = op1f_value_get(&op1f_card_tape_mixdowns, (unsigned)OP1F_KEEP_TAPE, 0, KEY, text, sizeof text);
        if (got == OP1F_NOT_NOW) return;
        has = got > 0 && told != 2 ? number_in(text, got) : 0u;
        if (!has) {
            has = kept.next;
            number_text(text, has);
            const int set = op1f_value_set(&op1f_card_tape_mixdowns, (unsigned)OP1F_KEEP_TAPE, 0, KEY, text);
            if (set == OP1F_NOT_NOW) return;
            if (set != 0) op1f_log(2, LOG_FILE, 2, "tape mixdowns: number %u not kept with the tape (%d)", has, set);
            kept.next = has + 1u;
            dirty = 1;
        }
        if (kept.next <= has) { kept.next = has + 1u; dirty = 1; }
        if (kept.owner[place] == BROUGHT) { kept.owner[place] = told == 2 ? 0u : has; dirty = 1; }
    }
    held = aside;
    number[place] = has;
    if (kept.home == (u32)PLACES) { kept.home = place; kept.owner[place] = has ? has : BROUGHT; dirty = 1; }   // held: the place's own tape gets them when it comes back
    if (!ready) {                                                 // user/album.json not as last seen: the unit's own pair was recorded without the pack
        for (u32 s = 0; s < 2; ++s) if (kept.album[s] != W(LENGTHS + 4u * s)) {
            u32* const f = kept.frames[kept.home];
            kept.album[s] = f[s] = W(LENGTHS + 4u * s);
            if (f[s ^ 1u] > (u32)HALF_FRAMES && f[s] + f[s ^ 1u] > 2u * (u32)HALF_FRAMES - (u32)BLOCK / 2u) f[s ^ 1u] = HALF_FRAMES;   // recorded over the other's longer end
            dirty = 1;
        }
        ready = 1;
    }
    turn_to(place);
    here = (int)place;
    tell_lengths();
    W(SIDE_AT) = 0;
    told = 0;
    look = 0;
    if (place == held) op1f_log(3, LOG_FILE, 5, "tape mixdowns: tape %u is one of vtape's: the sides there are kept for the place's own tape", place + 1u);
    else op1f_log(3, LOG_FILE, 3, "tape mixdowns: tape %u, number %u, pair %u, A %u B %u", place + 1u, has, pair_of(place), W(LENGTHS), W(LENGTHS + 4u));
}

// ---- the groove being cut. TE drew it for the output page (rec_dot and trace0 to trace15 of output.svg), but left it above
// the screen's upper edge and never moves it. It goes here as on the album page the OS still carries from the OP-1: the
// red point stands at the record's left and walks in, and a trace springs from it for each of the four meters above 0.3,
// turns with the record and fades by a fifth a frame. The line from the time to the record grows with the point; that is
// ours, TE's stops at the edge. It has no name: it is the last of the three parts of `box`.
enum { OUTPUT = 44, TRACES = 16, METERS = 4, ONE = 1024, FADED = 102, MID_X = 151347, MID_Y = 93184, DOWN = 102298 };   // 147.8, 91 and 99.9, in 1024ths
struct Turned { int m[9]; };
#define TURN          ((Turned (*)(int, int, int))0x8fc2faccu)    // a turn about a point, by 1024ths of a radian
#define PAINT_OF      ((u8* (*)(void*, const char*))0x8fc25ebcu)  // a part's colour, its fourth byte how much of it shows
#define OUTPUT_PAGE   ((void* (*)(void))0x8fc30cf8u)
#define METERS_NOW    ((u32* (*)(void))0x8d5170e0u)
#define SIDE_FRAMES   ((int (*)(void))0x8d501ef8u)
static struct { void* dot; void* line; void* part[TRACES]; u8* paint[TRACES]; int left[TRACES]; u32 from[TRACES]; u32 looked, shown; } groove;
// The line's left end stays at 107.2, its right end goes `in` further than its 121.1.
static void groove_line(int in) {
    if (!groove.line) return;
    const int more = (in * 9430) >> 17;                           // in 1024ths of its 13.9 pixels
    const int wide[9] = { ONE + more, 0, 0, 0, ONE, 0, -((109773 * more) >> 10), 0, ONE };
    op1f_move(groove.line, wide);
}
static void groove_off(void) {
    if (!groove.shown) return;
    groove_line(0);
    op1f_show(groove.dot, 0);
    for (u32 i = 0; i < (u32)TRACES; ++i) { op1f_show(groove.part[i], 0); groove.left[i] = 0; }
    groove.shown = 0;
}
static bool groove_there(void) {
    static const char T[] = "trace00";
    if (groove.looked) return groove.dot != 0;
    void* const page = op1f_screen(OUTPUT);                       // its document
    if (!page) return false;
    groove.looked = 1;
    char name[sizeof T];
    for (u32 i = 0; i < (u32)TRACES; ++i) {
        for (u32 k = 0; k < sizeof T; ++k) name[k] = T[k];
        if (i < 10) { name[5] = (char)('0' + i); name[6] = 0; } else { name[5] = '1'; name[6] = (char)('0' + i - 10); }
        groove.part[i] = op1f_node(page, name);
        if (!groove.part[i]) return false;
        groove.paint[i] = PAINT_OF(OUTPUT_PAGE(), name);
        if (!groove.paint[i]) return false;
    }
    u8* const ink = PAINT_OF(OUTPUT_PAGE(), "rec_dot");           // still in the OP-1's pink: it takes the traces' red
    if (!ink) return false;
    for (u32 k = 0; k < 3; ++k) ink[k] = groove.paint[0][k];
    const u32* const box = (const u32*)op1f_node(page, "box");    // a part's own parts: from the word at +0x48 to the one at +0x4c
    if (box && box[0x4c / 4] - box[0x48 / 4] == 12u) {
        const u32* const last = ((const u32* const*)box[0x48 / 4])[2];
        if (last && last[0x48 / 4] == last[0x4c / 4]) groove.line = (void*)last;
    }
    groove.dot = op1f_node(page, "rec_dot");
    return groove.dot != 0;
}
static void groove_frame(const Op1fFrame* now) {
    if (now->screen != (unsigned)OUTPUT) return;
    if (W(SIDE_NOW) != 2) { groove_off(); return; }
    if (!groove_there()) return;
    const u32 at = (u32)SIDE_FRAMES() >> 6, turned = (at * 5259u) >> 10;   // 33 turns a minute
    const int in = (int)((at * 40u) >> 10);                       // 9 pixels in six minutes, 16 at 9:59
    const int dot[9] = { ONE, 0, 0, 0, ONE, 0, in, DOWN, ONE };
    op1f_move(groove.dot, dot);
    op1f_show(groove.dot, 1);
    groove_line(in);
    groove.shown = 1;
    const u32* const level = (const u32*)METERS_NOW()[1];
    for (u32 m = 0; m < (u32)METERS; ++m) {
        if ((int)level[m] <= 0x3e99999a) continue;                // 0.3; two numbers above zero stand in the order of their words
        for (u32 i = m; i < (u32)TRACES; i += METERS) if (groove.left[i] == 0) { groove.left[i] = ONE; groove.from[i] = turned; break; }
    }
    for (u32 i = 0; i < (u32)TRACES; ++i) {
        if (groove.left[i] <= (int)FADED) { groove.left[i] = 0; op1f_show(groove.part[i], 0); continue; }
        Turned t = TURN(MID_X, MID_Y, (int)(turned - groove.from[i]));
        t.m[6] += (t.m[0] * (in >> 4) + t.m[3] * (DOWN >> 4)) >> 6;
        t.m[7] += (t.m[1] * (in >> 4) + t.m[4] * (DOWN >> 4)) >> 6;
        op1f_move(groove.part[i], t.m);
        groove.paint[i][3] = (u8)((groove.left[i] * 255) >> 10);
        op1f_show(groove.part[i], 1);
        groove.left[i] = (groove.left[i] * 819) >> 10;
    }
}

extern "C" void mixdowns_frame(const Op1fFrame* now) OP1F_NAMED("mixdowns_frame");
extern "C" void mixdowns_frame(const Op1fFrame* now) {
    static u32 begun;
    disk = now->disk;
    if (now->disk) return;
    groove_frame(now);
    if (off) return;
    if (!begun) { if (!begin()) return; begun = 1; files_table(); answer(); }
    if (dirty && ready) {
        dirty = 0;
        kept.check = check_of();
        const int put = op1f_write(&op1f_card_tape_mixdowns, 0, SIDES_FILE, &kept, sizeof kept);
        if (put != (int)sizeof kept) { dirty = 1; if (put != OP1F_NOT_NOW && !waited++) op1f_log(2, LOG_FILE, 4, "tape mixdowns: %s not written (%d)", SIDES_FILE, put); }
        return;
    }
    const int tape = TAPE_NOW();
    if (tape < 0 || tape >= (int)PLACES) return;
    if (told || tape != here) { if (at_rest()) take((u32)tape); return; }
    if (look < (u32)PLACES) {                                     // the other places' numbers, for their folders in the disk mode
        if (look == (u32)here || look == held) { ++look; return; }
        Op1fTapePlace p;
        char text[16];
        const int got = op1f_tape_place(&op1f_card_tape_mixdowns, look, KEY, &p, text, sizeof text);
        if (got == OP1F_NOT_NOW) return;
        number[look] = got > 0 && p.there ? number_in(text, got) : 0u;
        if (kept.owner[look] == BROUGHT && got >= 0 && (number[look] || !p.there)) { kept.owner[look] = number[look]; dirty = 1; }
        ++look;
    }
}

// ---- the disk mode: a tape's folder shows its sides. The object is the firmware's own of the mixdown folder; while it is
// open the two partitions stand at that tape's pair.
static void back(void) { if (here != NO) turn_to((u32)here); }
static bool same(const char* a, const char* b) { while (*a && *a == *b) { ++a; ++b; } return *a == *b; }
static const char* const NAMES[2] = { "side_a.wav", "side_b.wav" };
static u32* opened;                                               // the object being written
static u32 place_of(const u32* o) {
    u32 t = 0;
    while (t < 2u * (u32)PLACES && o[0] != (u32)&tables[t][2]) ++t;
    return t >> 1;                                                // PLACES: not ours
}
static u32 written_place(void) { return opened ? place_of(opened) : here == NO ? (u32)PLACES : (u32)here; }
static u32 side_named(const u32* o) {
    u32 t = 0;
    while (t < 2u * (u32)PLACES && o[0] != (u32)&tables[t][2]) ++t;
    return t & 1u;
}

// The sides at `place` made ready to take one: they are the tape's own from now on. Its number is read from its file, for
// the tape may have come a moment ago.
static void claim(u32 place) {
    static const char P[] = "user/tape00.json";
    char path[sizeof P];
    u32 doc[8], has = 0;
    for (u32 i = 0; i < sizeof P; ++i) path[i] = P[i];
    path[10] = (char)('1' + place);
    JSON_MAKE(doc, 0);
    if (JSON_FILE(path, doc) && JSON_HAS(doc, KEY)) has = (u32)JSON_INT(JSON_GET(doc, KEY));
    JSON_END(doc);
    if (has > 999999999u) has = 0;
    if (here == (int)place) has = number[place];
    number[place] = has;
    if (kept.owner[place] == BROUGHT ? has == 0 : has != 0 && kept.owner[place] == has) return;
    if (kept.owner[place] != BROUGHT) kept.frames[place][0] = kept.frames[place][1] = 0;
    kept.owner[place] = has ? has : BROUGHT;
    dirty = 1;
}
static int side_open(u32* o, int mode) {
    const u32 place = place_of(o);
    if (place >= (u32)PLACES || place == held || *(volatile u8*)(SIDE_PART + 16u) || *(volatile u8*)(SIDE_PART + 36u)) return 0;
    turn_to(place);
    const int is = FILE_OPEN(o, mode);
    if (!is) { back(); return is; }
    if (mode != 0) {
        claim(place);
        keep_length(place, side_named(o), 0);                     // nothing of it counts until it is whole
        opened = o;
    }
    return is;
}
static int side_close(u32* o) {
    const bool wrote = opened == o;
    const int is = FILE_CLOSE(o);
    back();
    if (wrote) {
        opened = 0;
        const u32 place = place_of(o);
        if (is && o[0x28 / 4] == 0 && place < (u32)PLACES) {
            const u32 most = limit_of(place, side_named(o));
            if (o[0x78 / 4] > most) o[0x78 / 4] = most;
            keep_length(place, side_named(o), o[0x78 / 4]);
        }
    }
    return is;
}
static void side_end(u32* o) { if (opened == o) opened = 0; FILE_END(o); back(); }
static void side_delete(u32* o) { if (opened == o) opened = 0; FILE_DELETE(o); back(); }
static void side_gone(u32* o) {                                   // deleted on the computer: its time is free again
    const u32 place = place_of(o);
    if (place < (u32)PLACES && place != held && owns(place)) keep_length(place, side_named(o), 0);
}

// From mtp mode fix, while a WAV arrives: the most frames it may bring, or 0 for a file that is not a side. The firmware
// cuts what is longer.
static u32 most(const u32* o) {
    const u32 part = o[0x5c / 4], place = place_of(o);
    if ((int)o[0x7c / 4] >= 0 || (part != 8u && part != 9u)) return 0;
    if (place < (u32)PLACES) return limit_of(place, part - 8u);
    return here == NO ? 0u : limit_of((u32)here, part - 8u);
}
static void answer(void) {
    if (&mtp_mode_fix_most[0] == 0) return;
    for (u32 i = 0; i < 4; ++i) if (mtp_mode_fix_most[i] == 0) { mtp_mode_fix_most[i] = (u32)&most; return; }
}
static void files_table(void) {
    for (u32 t = 0; t < 2u * (u32)PLACES; ++t) {
        tables[t][2 + 0] = (u32)&side_end;
        tables[t][2 + 1] = (u32)&side_delete;
        tables[t][2 + 2] = (u32)&side_open;
        tables[t][2 + 5] = (u32)&side_close;
        tables[t][2 + 7] = (u32)&side_gone;
    }
}

// From the stub in the builder of a tape's folder; `tape` from 1.
extern "C" void mixdowns_add(void* folder, int tape) OP1F_NAMED("mixdowns_add");
extern "C" void mixdowns_add(void* folder, int tape) {
    if (!folder || !ready || tape < 1 || tape > (int)PLACES) return;
    listing = 1;
    for (u32 s = 0; s < 2; ++s) if (frames_of((u32)tape - 1u, s)) ADD_FILE(folder, NAMES[s]);   // which asks mixdowns_find
    listing = 0;
}
// From the stub at the search of a tape folder's file by its name: the object, or 0 for every other name.
extern "C" void* mixdowns_find(void* behaviour, const char* name) OP1F_NAMED("mixdowns_find");
extern "C" void* mixdowns_find(void* behaviour, const char* name) {
    if (!ready || !behaviour || !name) return 0;
    const u32 s = same(name, NAMES[0]) ? 0u : same(name, NAMES[1]) ? 1u : 2u;
    const int place = TAPE_PLACE(behaviour);
    if (s == 2u || place < 0 || place >= (int)PLACES || (u32)place == held) return 0;
    u32* o = SIDE_FILE(behaviour, NAMES[s]);
    if (!o) return 0;
    o[0] = (u32)&tables[2 * place + (int)s][2];
    o[0x78 / 4] = listing ? frames_of((u32)place, s) : 0u;
    o[0x8c / 4] = 0;                                              // no length is kept at its close
    return o;
}
