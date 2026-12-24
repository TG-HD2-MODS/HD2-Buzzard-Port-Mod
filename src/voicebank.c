/* Reads the Buzzard pilot's lines out of the live game's voice archive and makes one sound bank of them, in memory. No game calls:
 * tests/ runs it alone on an archive of its own making.
 *
 * On disk the archive and the .stream beside it are each a DSAR container: chunks, stored or LZ4. Inside is a Stingray archive: a
 * table of resources and their bytes. The bank holds the pilot's events and which clip each plays; the clips are resources of
 * their own, streamed by name from that archive, which the older build does not have. So the clips go into the bank itself, and
 * its sounds are told to play them from there. */
#include <stdlib.h>
#include "voicebank.h"
#include <string.h>

#define ARCHIVE_MAGIC 0xF0000011u
#define MOST_ARCHIVE (16u << 20) /* bytes. The archive is a quarter of a megabyte, the bank 24 kB and a clip 60 kB at most */
#define MOST_CLIP (1u << 20)
#define MOST_CHUNKS 100000u
#define VORBIS 0x00040001u
#define HIRC_SOUND 2
#define HIRC_MIXER 7

static uint32_t U32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t U64(const uint8_t* p) { uint64_t v; memcpy(&v, p, 8); return v; }
static void Put(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }

/* One LZ4 block, which must fill `size` bytes exactly. */
static int Lz4(const uint8_t* s, size_t n, uint8_t* out, size_t size)
{
    size_t i = 0, d = 0;
    while (i < n)
    {
        uint8_t token = s[i++], more;
        size_t length = token >> 4;
        if (length == 15) do { if (i >= n) return 0; more = s[i++]; length += more; } while (more == 255);
        if (length > n - i || length > size - d) return 0;
        memcpy(out + d, s + i, length);
        i += length;
        d += length;
        if (i >= n) break;
        if (n - i < 2) return 0;
        size_t back = s[i] | (size_t)s[i + 1] << 8;
        i += 2;
        length = token & 15;
        if (length == 15) do { if (i >= n) return 0; more = s[i++]; length += more; } while (more == 255);
        length += 4;
        if (back == 0 || back > d || length > size - d) return 0;
        for (; length > 0; length--, d++) out[d] = out[d - back];
    }
    return d == size;
}

/* A container's file with its list of chunks (32 bytes each, in the order of what they hold). */
typedef struct Container { FILE* file; uint8_t* chunks; uint32_t count; uint64_t size; } Container;

static int Fetch(FILE* f, uint64_t at, void* out, size_t n)
{
    return at <= 0x7FFFFFFFu && fseek(f, (long)at, SEEK_SET) == 0 && fread(out, 1, n, f) == n;
}

static int OpenContainer(Container* c, FILE* file)
{
    uint8_t head[32];
    memset(c, 0, sizeof *c);
    c->file = file;
    if (file == NULL || !Fetch(file, 0, head, sizeof head) || memcmp(head, "DSAR", 4) != 0) return 0;
    c->count = U32(head + 8);
    c->size = U64(head + 16);
    if (c->count == 0 || c->count > MOST_CHUNKS) return 0;
    c->chunks = malloc((size_t)c->count * 32);
    return c->chunks != NULL && Fetch(file, 32, c->chunks, (size_t)c->count * 32);
}

/* `size` bytes of what the container holds, from `at` on. */
static int Take(const Container* c, uint64_t at, uint8_t* out, size_t size)
{
    size_t got = 0;
    if (at > c->size || size > c->size - at) return 0;
    for (uint32_t i = 0; i < c->count && got < size; i++)
    {
        const uint8_t* h = c->chunks + (size_t)i * 32;
        uint64_t start = U64(h);
        uint32_t whole = U32(h + 16), packed = U32(h + 20);
        if (start + whole <= at + got || whole == 0) continue;
        if (start > at + got || whole > MOST_ARCHIVE || packed > MOST_ARCHIVE) return 0;
        uint8_t* raw = malloc((size_t)packed + whole);
        if (raw == NULL) return 0;
        uint8_t* plain = raw;
        int good = Fetch(c->file, U64(h + 8), raw, packed);
        if (h[24] == 3) { plain = raw + packed; good = good && Lz4(raw, packed, plain, whole); }
        else good = good && h[24] == 0 && packed == whole;
        if (good)
        {
            size_t from = (size_t)(at + got - start), n = whole - from;
            if (n > size - got) n = size - got;
            memcpy(out + got, plain + from, n);
            got += n;
        }
        free(raw);
        if (!good) return 0;
    }
    return got == size;
}

/* The table entry (80 bytes) of a resource in an unpacked archive, or NULL. */
static const uint8_t* Entry(const uint8_t* a, size_t size, uint64_t type, uint64_t name)
{
    if (size < 72 || U32(a) != ARCHIVE_MAGIC) return NULL;
    uint64_t at = 72 + 32 * (uint64_t)U32(a + 4), count = U32(a + 8);
    if (at + 80 * count > size) return NULL;
    for (uint64_t i = 0; i < count; i++, at += 80) if (U64(a + at) == name && U64(a + at + 8) == type) return a + at;
    return NULL;
}

/* Where the next item of the bank's list of objects is; 0 at the end. `at` starts at 4, after their number. */
static int Item(const uint8_t* hirc, uint32_t size, uint32_t* at, uint8_t* type, uint32_t* body, uint32_t* length)
{
    if (*at + 5 > size) return 0;
    *type = hirc[*at];
    *length = U32(hirc + *at + 1);
    *body = *at + 5;
    if (*length < 4 || *length > size - *body) return 0;
    *at = *body + *length;
    return 1;
}

/* The bank with the clips in it: BKHD (padded, so that the clips start at a multiple of 16), DIDX (the clips' ids and places),
 * DATA (the clips) and HIRC (the objects, changed as said above). */
static const char* Build(const uint8_t* old, uint32_t old_size, const Container* stream, const uint8_t* archive, size_t archive_size, const VoiceNames* names,
                         VoiceAllocate allocate, uint8_t** out, uint32_t* out_size, uint32_t* clips)
{
    if (old_size < 16 || old_size - 16 < 16) return "the bank is too short";
    const uint8_t* bank = old + 16;
    uint32_t size = old_size - 16;
    uint32_t head = memcmp(bank, "BKHD", 4) == 0 ? U32(bank + 4) : 0;
    if (head < 24 || head > 200 || 8 + head + 12 > size || memcmp(bank + 8 + head, "HIRC", 4) != 0) return "the bank is not laid out as known";
    const uint8_t* hirc = bank + 8 + head + 8;
    uint32_t objects = U32(bank + 8 + head + 4);
    if (objects < 4 || objects > size - (8 + head + 8)) return "the bank ends early";

    uint32_t at = 4, body, length, count = 0, buses = 0;
    uint8_t type;
    while (Item(hirc, objects, &at, &type, &body, &length))
    {
        if (type == HIRC_SOUND && length >= 22 && U32(hirc + body + 4) == VORBIS) count++;
        if (type == HIRC_MIXER && length >= 12 && U32(hirc + body) == names->mixer && U32(hirc + body + 8) == names->bus_live) buses++;
    }
    if (at != objects) return "the bank's objects end early";
    if (count == 0 || count > 2000) return "the bank has no lines";
    if (buses != 1) return "the pilot's radio channel is not where it was";

    /* where each clip is, and how much room they take */
    typedef struct Clip { uint32_t id, size, place; uint64_t from; } Clip;
    Clip* clip = calloc(count, sizeof *clip);
    if (clip == NULL) return "no memory";
    uint32_t n = 0, data = 0;
    const char* why = NULL;
    at = 4;
    while (why == NULL && Item(hirc, objects, &at, &type, &body, &length))
    {
        if (type != HIRC_SOUND || length < 22 || U32(hirc + body + 4) != VORBIS) continue;
        uint32_t id = U32(hirc + body + 9), k = n;
        const uint8_t* e = Entry(archive, archive_size, names->type_clip, names->clip(id, names->user));
        if (e == NULL || U32(e + 60) == 0 || U32(e + 60) > MOST_CLIP) { why = "a line's clip is missing"; break; }
        for (uint32_t i = 0; i < n; i++) if (clip[i].id == id) { why = "two lines share a clip"; break; }
        for (; k > 0 && clip[k - 1].id > id; k--) clip[k] = clip[k - 1]; /* the list is in the order of the ids */
        clip[k] = (Clip){.id = id, .size = U32(e + 60), .from = U64(e + 24)};
        n++;
    }
    for (uint32_t i = 0; i < n; i++) { data = (data + 15) & ~15u; clip[i].place = data; data += clip[i].size; }

    uint32_t before = 8 + head + 8 + 12 * n + 8, pad = (16 - before % 16) % 16;
    uint32_t total = before + pad + data + 8 + objects;
    uint8_t* b = why == NULL ? allocate(total) : NULL; /* at a multiple of 16, all zeroes */
    if (why == NULL && b == NULL) why = "no memory";
    if (why == NULL)
    {
        uint8_t* p = b;
        memcpy(p, bank, 8 + head);
        Put(p + 4, head + pad);
        p += 8 + head + pad;
        memcpy(p, "DIDX", 4);
        Put(p + 4, 12 * n);
        p += 8;
        for (uint32_t i = 0; i < n; i++, p += 12) { Put(p, clip[i].id); Put(p + 4, clip[i].place); Put(p + 8, clip[i].size); }
        memcpy(p, "DATA", 4);
        Put(p + 4, data);
        p += 8;
        for (uint32_t i = 0; i < n && why == NULL; i++)
            if (!Take(stream, clip[i].from, p + clip[i].place, clip[i].size) || memcmp(p + clip[i].place, "RIFF", 4) != 0) why = "a line's clip cannot be read";
        p += data;
        memcpy(p, "HIRC", 4);
        Put(p + 4, objects);
        p += 8;
        memcpy(p, hirc, objects);
        at = 4;
        while (Item(p, objects, &at, &type, &body, &length))
        {
            uint8_t* o = p + body;
            if (type == HIRC_MIXER && length >= 12 && U32(o) == names->mixer) Put(o + 8, names->bus_here);
            if (type != HIRC_SOUND || length < 22 || U32(o + 4) != VORBIS) continue;
            for (uint32_t i = 0; i < n; i++) if (clip[i].id == U32(o + 9)) { o[8] = 0; Put(o + 17, clip[i].size); } /* from the bank, all of it */
        }
        *out = b;
        *out_size = total;
        *clips = n;
    }
    free(clip);
    return why;
}

const char* VoiceBankMake(FILE* main, FILE* streamed, const VoiceNames* names, VoiceAllocate allocate, uint8_t** out, uint32_t* out_size, uint32_t* clips)
{
    Container a, s;
    const char* why = NULL;
    uint8_t *archive = NULL, *bank = NULL;
    int opened = OpenContainer(&a, main), opened_stream = OpenContainer(&s, streamed);
    if (!opened || !opened_stream) why = "the voice archive is not packed as known";
    else if (a.size > MOST_ARCHIVE || (archive = malloc((size_t)a.size)) == NULL || !Take(&a, 0, archive, (size_t)a.size)) why = "the voice archive cannot be unpacked";
    else
    {
        const uint8_t* e = Entry(archive, (size_t)a.size, names->type_bank, names->bank);
        if (e == NULL) why = "the pilot's bank is not in the voice archive";
        else if (U64(e + 16) > a.size || U32(e + 56) > a.size - U64(e + 16)) why = "the pilot's bank ends early";
        else if ((bank = malloc(U32(e + 56) + 1u)) == NULL) why = "no memory";
        else
        {
            memcpy(bank, archive + U64(e + 16), U32(e + 56));
            why = Build(bank, U32(e + 56), &s, archive, (size_t)a.size, names, allocate, out, out_size, clips);
        }
    }
    free(bank);
    free(archive);
    free(a.chunks);
    free(s.chunks);
    return why;
}
