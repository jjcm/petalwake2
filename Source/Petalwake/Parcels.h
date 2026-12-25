#pragma once
#include "Workshop.h"

namespace ParcelArt
{
// One component for each route item. The same physical packet is passed
// between the two palms, goes into the satchel, and flies to its address.
inline void wrap(FValley &valley)
{
    constexpr const TCHAR *mail[] = {TEXT("SeedPacket"),   TEXT("HoneyPot"),   TEXT("WoolMittens"),
                                     TEXT("LetterBundle"), TEXT("BakeryLoaf"), TEXT("HomeLetter")};
    static_assert(UE_ARRAY_COUNT(mail) == UE_ARRAY_COUNT(valley.homes.packages));
    Workshop::Site sortingRoom(valley, Spring::V::ZeroVector, 0);
    for (int i = 0; i < int(UE_ARRAY_COUNT(mail)); ++i)
    {
        auto *parcel = sortingRoom.prop(mail[i], Spring::V::ZeroVector);
        // Only these six small, capped texture sets are resident from load.
        parcel->SetVisibility(false);
        valley.homes.packages[i] = parcel;
    }
}
} // namespace ParcelArt
