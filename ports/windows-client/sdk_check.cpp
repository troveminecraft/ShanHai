#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"
#include "ll/api/event/world/ServerLevelTickEvent.h"
#include "mc/world/level/levelgen/flat/FlatWorldGenerator.h"
#include "mc/world/level/storage/DBChunkStorage.h"

#ifndef LL_PLAT_C
#error This check must use the CLIENT SDK, never the BDS SDK.
#endif

// This checks headers and the LL client import library only. No hooks,
// generation or registration are installed; it is not a playable mod.
extern "C" __declspec(dllexport) unsigned karmaClientSdkCheck() {
    return unsigned(sizeof(FlatWorldGenerator) + sizeof(DBChunkStorage));
}

extern "C" __declspec(dllexport) ll::mod::NativeMod *karmaClientLoaderCheck() {
    return ll::mod::NativeMod::current().get();
}
