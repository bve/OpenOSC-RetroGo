#pragma once
#include "doomdef.h"
#include "hu_lib.h"

typedef struct {
    int index, count, priority, lastattack, health;
    unsigned char owned[NUMWEAPONS];
} DoomFace;

void doom_face_save(DoomFace *face);
void doom_face_load(const DoomFace *face);

typedef struct {
    int remaining;
    char text[HU_MAXLINELENGTH + 1];
} DoomMessage;

void doom_message_save(DoomMessage *message);
void doom_message_load(DoomMessage *message);
