/* voicebank.c: a sound bank of the pilot's lines, made from the live game's voice archive. */
#pragma once
#include <stdint.h>
#include <stdio.h>

typedef struct VoiceNames
{
    uint64_t bank, type_bank, type_clip;       /* the resources' names and types, as the archive has them */
    uint64_t (*clip)(uint32_t id, void* user); /* a clip's resource name from its id in the bank */
    void* user;
    uint32_t mixer, bus_live, bus_here;        /* the mixer over all lines, the bus it goes out on, and the one to take instead */
} VoiceNames;
typedef uint8_t* (*VoiceAllocate)(uint32_t size); /* zeroed, at a multiple of 16; not given back */

/* NULL: made. Else why not, for the log. */
const char* VoiceBankMake(FILE* main, FILE* streamed, const VoiceNames* names, VoiceAllocate allocate, uint8_t** out, uint32_t* out_size, uint32_t* clips);
