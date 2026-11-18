#include "exports.h"
#include <kernel/function.h>
#include <kernel/heap.h>
#include <app.h>

// TODO: GTA IV sound playback (RAGE audio).
void Game_PlaySound(const char* pName)
{
    (void)pName;
}

void Game_PlaySound(const char* pBankName, const char* pName)
{
    // TODO: Implement GTA IV sound playback
    // GTA IV uses RAGE audio system, different from Sonic '06
    (void)pBankName;
    (void)pName;
}
