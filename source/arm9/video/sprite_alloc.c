// SPDX-License-Identifier: Zlib
// SPDX-FileNotice: Modified from the original version by the BlocksDS project.
//
// Copyright (C) 2008-2010 Jason Rogers (dovoto)
// Copyright (C) 2008-2009 Dave Murphy (WinterMute)

#include <stdlib.h>

#include <nds/arm9/cache.h>
#include <nds/arm9/console.h>
#include <nds/arm9/input.h>
#include <nds/arm9/sprite.h>
#include <nds/bios.h>
#include <nds/dma.h>

// A terse macro to convert an allocation buffer index into an AllocHeader.
// Assumes 'oam' is in the current scope.

#define AH(id) getAllocHeader(oam, id)

// buffer grows depending on usage
static void resizeBuffer(OamState *oam)
{
    oam->allocBufferSize *= 2;

    oam->allocBuffer = realloc(oam->allocBuffer,
                               sizeof(AllocHeader) * oam->allocBufferSize);
}

static AllocHeader *getAllocHeader(OamState *oam, int index)
{
    // Note that this function may resize the allocBuffer any time you refer to
    // a new 'index' for the first time. This will invalidate any pointers that
    // getAllocHeader() has previously returned, since the buffer may have moved
    // to a different location in memory. The pointers returned by this function
    // must be discarded any time a new allocHeader may have been allocated.

    // resize buffer if needed
    if (index >= oam->allocBufferSize)
        resizeBuffer(oam);

    return &oam->allocBuffer[index];
}

static void oamAllocPrepare(OamState *oam)
{
    // Allocate the buffer if NULL
    if (oam->allocBuffer == NULL)
    {
        oam->allocBuffer = malloc(sizeof(AllocHeader) * oam->allocBufferSize);
        AH(0)->nextFree = 1024;
        AH(0)->size = 1024;
    }
}

void oamAllocReset(OamState *oam)
{
    comutex_acquire(&(oam->mutex));

    // free the buffer if not null & reset size
    if (oam->allocBuffer != NULL)
    {
        free(oam->allocBuffer);
        oam->allocBuffer = NULL;
        oam->allocBufferSize = 32;
        oam->firstFree = 0;
    }

    comutex_release(&(oam->mutex));
}

static int simpleAlloc(OamState *oam, int size)
{
    oamAllocPrepare(oam);

    u16 curOffset = oam->firstFree;

    // check for out of memory
    if (oam->firstFree >= 1024 || oam->firstFree == -1)
    {
        oam->firstFree = -1;
        return -1;
    }

    int misalignment = curOffset & (size - 1);

    if (misalignment)
        misalignment = size - misalignment;

    int next = oam->firstFree;
    int last = next;

    // find a big enough block
    while (AH(next)->size - misalignment < size)
    {
        curOffset = AH(next)->nextFree;

        misalignment = curOffset & (size - 1);

        if (misalignment)
            misalignment = size - misalignment;

        if (curOffset >= 1024)
            return -1;

        last = next;
        next = curOffset;
    }

    // Next should now point to a large enough block and last should point to
    // the block prior

    // Align to block size
    if (misalignment)
    {
        int tempSize = AH(next)->size;
        int tempNextFree = AH(next)->nextFree;

        curOffset += misalignment;

        AH(next)->size = misalignment;
        AH(next)->nextFree = curOffset;

        last = next;
        next = curOffset;

        AH(next)->size = tempSize - misalignment;
        AH(next)->nextFree = tempNextFree;
    }

    // Is the block the first free block?
    if (curOffset == oam->firstFree)
    {
        if (AH(next)->size == size)
        {
            oam->firstFree = AH(next)->nextFree;
        }
        else
        {
            oam->firstFree = curOffset + size;
            AH(oam->firstFree)->nextFree = AH(next)->nextFree;
            AH(oam->firstFree)->size = AH(next)->size - size;
        }
    }
    else
    {
        if (AH(next)->size == size)
        {
            AH(last)->nextFree = AH(next)->nextFree;
        }
        else
        {
            AH(last)->nextFree = curOffset + size;

            AH(curOffset + size)->nextFree = AH(next)->nextFree;
            AH(curOffset + size)->size = AH(next)->size - size;
        }
    }

    AH(next)->size = size;

    return curOffset;
}

static void simpleFree(OamState *oam, int index)
{
    u16 curOffset = oam->firstFree;

    int next = oam->firstFree;
    int current = index;

    // If we were out of memory it's trivial.
    if (oam->firstFree == -1 || oam->firstFree >= 1024)
    {
        oam->firstFree = index;
        AH(current)->nextFree = 1024;
        return;
    }

    // If this index is before the first free block its also trivial.
    if (index < oam->firstFree)
    {
        // Check for abutment and combine if necessary.
        if (index + AH(current)->size == oam->firstFree)
        {
            AH(current)->size += AH(next)->size;
            AH(current)->nextFree = AH(next)->nextFree;
        }
        else
        {
            AH(current)->nextFree = oam->firstFree;
        }

        oam->firstFree = index;

        return;
    }

    // Otherwise locate the free block prior to index.
    while (index > AH(next)->nextFree)
    {
        curOffset = AH(next)->nextFree;

        next = AH(next)->nextFree;
    }

    // Check if the next free block and current can be appended
    //
    //  [curOffset]         [index]          [next->nextFree]
    //     next      | ~ |  current    | ~ |     nextFree

    // check if current abuts nextFree
    if (AH(next)->nextFree == index + AH(current)->size && AH(next)->nextFree < 1024)
    {
        AH(current)->size += AH(AH(next)->nextFree)->size;
        AH(current)->nextFree = AH(AH(next)->nextFree)->nextFree;
    }
    else
    {
        AH(current)->nextFree = AH(next)->nextFree;
    }

    // Check if current abuts previous free block
    if (curOffset + AH(next)->size == index)
    {
        AH(next)->size += AH(current)->size;
        AH(next)->nextFree = AH(current)->nextFree;
    }
    else
    {
        AH(next)->nextFree = index;
    }
}

u16 *oamAllocateGfx(OamState *oam, SpriteSize size, SpriteColorFormat colorFormat)
{
    int bytes = SPRITE_SIZE_PIXELS(size);

    if (colorFormat == SpriteColorFormat_16Color)
        bytes = bytes >> 1;
    else if (colorFormat == SpriteColorFormat_Bmp)
        bytes = bytes << 1;

    comutex_acquire(&(oam->mutex));

    bytes = bytes >> oam->gfxOffsetStep;

    int offset = simpleAlloc(oam, bytes ? bytes : 1);

    u16 *ptr = oamGetGfxPtr(oam, offset);

    comutex_release(&(oam->mutex));

    return ptr;
}

void oamFreeGfx(OamState *oam, const void *gfxOffset)
{
    comutex_acquire(&(oam->mutex));

    simpleFree(oam, oamGfxPtrToOffset(oam, gfxOffset));

    comutex_release(&(oam->mutex));
}

int oamCountFragments(OamState *oam)
{
    int frags = 0;

    comutex_acquire(&(oam->mutex));

    if (oam->allocBuffer != NULL)
    {
        frags = 1;

        AllocHeader *next = getAllocHeader(oam, oam->firstFree);

        int curOffset = next->nextFree;

        while (curOffset < 1024 && curOffset < oam->allocBufferSize)
        {
            curOffset = next->nextFree;
            next = getAllocHeader(oam, next->nextFree);
            frags++;
        }
    }

    comutex_release(&(oam->mutex));

    return frags;
}
