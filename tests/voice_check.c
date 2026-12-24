/* Makes the pilot's bank from the live game's own voice archive, as the mod does as it starts, and checks it line by line.
 *   zig cc -O2 -Isrc tests/voice_check.c src/voicebank.c -o voice_check
 *   voice_check "<HELLDIVERS 2 in Steam>/data/7c221cf5b12213ac"
 * It reads that file and the .stream beside it, writes nothing and plays nothing. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "voicebank.h"

typedef enum { SAY_ARRIVE, SAY_ANSWER, SAY_DROP, SAY_HIT, SAY_LEAVE, SAY_BACK } Moment;
enum { AT_TERMINIDS = 1, AT_AUTOMATONS = 2, AT_ILLUMINATE = 4, ONLY_BOMBS = 8, NOT_GUNS = 16 };
typedef struct Line { uint32_t event; float seconds; Moment moment; int needs; const char* words; } Line;
#include "lines.h"
#define LINES (sizeof kLines / sizeof kLines[0])

static uint32_t U32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }

static uint64_t Hash(const char* s) /* MurmurHash64A, the engine's name hash */
{
    const uint64_t m = 0xC6A4A7935BD1E995ull;
    size_t n = strlen(s);
    uint64_t h = n * m, k = 0;
    for (; n >= 8; s += 8, n -= 8)
    {
        memcpy(&k, s, 8);
        k *= m; k ^= k >> 47; k *= m;
        h ^= k; h *= m;
    }
    k = 0;
    memcpy(&k, s, n);
    if (n != 0) { h ^= k; h *= m; }
    h ^= h >> 47; h *= m;
    return h ^ h >> 47;
}
static uint64_t ClipName(uint32_t id, void* user)
{
    char name[64];
    (void)user;
    snprintf(name, sizeof name, "content/audio/us/%u", id);
    return Hash(name);
}
static uint8_t* Allocate(uint32_t size) { return calloc(1, size); }

/* An object of the bank by its type and id; 0: not there. */
static const uint8_t* Object(const uint8_t* hirc, uint8_t type, uint32_t id)
{
    const uint8_t* p = hirc + 12, * end = hirc + 8 + U32(hirc + 4);
    for (; p < end; p += 5 + U32(p + 1)) if (p[0] == type && U32(p + 5) == id) return p + 5;
    return NULL;
}

int main(int argc, char** argv)
{
    char path[1024];
    if (argc != 2) return 2;
    snprintf(path, sizeof path, "%s.stream", argv[1]);
    FILE *main_file = fopen(argv[1], "rb"), *stream = fopen(path, "rb");
    if (main_file == NULL || stream == NULL) { puts("the files do not open"); return 2; }
    VoiceNames names = {Hash("content/audio/us/Radio_Buzzard_Pilot_VO"), Hash("wwise_bank"), Hash("wwise_stream"), ClipName, NULL, 0x0167059Bu, 0x069E69C4u, 0x6EBB0A06u};
    uint8_t* bank = NULL;
    uint32_t size = 0, clips = 0;
    const char* why = VoiceBankMake(main_file, stream, &names, Allocate, &bank, &size, &clips);
    printf("%s: %u clips, %u bytes\n", why == NULL ? "made" : why, clips, size);
    if (why != NULL) return 1;
    const uint8_t *didx = NULL, *data = NULL, *hirc = NULL, *p = bank;
    for (; p < bank + size; p += 8 + U32(p + 4))
    {
        printf("  %.4s at %u, %u bytes\n", (const char*)p, (uint32_t)(p - bank), U32(p + 4));
        if (!memcmp(p, "DIDX", 4)) didx = p;
        if (!memcmp(p, "DATA", 4)) data = p;
        if (!memcmp(p, "HIRC", 4)) hirc = p;
    }
    if (p != bank + size || didx == NULL || data == NULL || hirc == NULL || (data + 8 - bank) % 16 != 0) { puts("FAILED: its parts"); return 1; }
    int bad = 0;
    const uint8_t* mixer = Object(hirc, 7, names.mixer);
    if (mixer == NULL || U32(mixer + 8) != names.bus_here) { bad++; puts("FAILED: the mixer"); }
    for (size_t i = 0; i < LINES; i++)
    {
        const uint8_t* event = Object(hirc, 4, kLines[i].event);
        const uint8_t* action = event != NULL && event[4] == 1 ? Object(hirc, 3, U32(event + 5)) : NULL;
        const uint8_t* sound = action != NULL ? Object(hirc, 2, U32(action + 6)) : NULL;
        const uint8_t* clip = NULL;
        uint32_t n = 0;
        for (uint32_t k = 0; sound != NULL && k < U32(didx + 4) / 12; k++)
            if (U32(didx + 8 + 12 * k) == U32(sound + 9)) { clip = data + 8 + U32(didx + 12 + 12 * k); n = U32(didx + 16 + 12 * k); }
        /* the clip is whole, the sound plays it from memory, and it lasts as long as the list says */
        int good = clip != NULL && n > 200 && !memcmp(clip, "RIFF", 4) && U32(clip + 4) + 8 == n && !memcmp(clip + 8, "WAVEfmt ", 8) && sound[8] == 0 && U32(sound + 17) == n;
        float seconds = good ? (float)(n - 170) / (float)U32(clip + 28) : 0.0f;
        if (!good || fabsf(seconds - kLines[i].seconds) > 0.1f + 0.05f * kLines[i].seconds) { bad++; printf("FAILED: %08x (%.2f s, %.2f listed)\n", kLines[i].event, (double)seconds, (double)kLines[i].seconds); }
    }
    printf("%d of %d lines checked, %d wrong\n%s\n", (int)LINES, (int)LINES, bad, bad ? "FAILED" : "ok");
    return bad != 0;
}
