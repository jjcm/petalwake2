#pragma once

#include "SpringGeometry.h"
#include "SunRaster.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RHI.h"

namespace Spring
{
// Distant peaks can shadow the whole of a valley long after they have
// left the dynamic shadow cascades. Capture the actual terrain triangles
// once during world construction, including the underside of the sea arch.
struct RidgeShade
{
    TArray64<uint8> bytes;
    TArray<SunRaster::Point> points;
    double spent = 0.;
    bool enabled = true;

    RidgeShade()
    {
        enabled = !FParse::Param(FCommandLine::Get(), TEXT("NoRidgeShade"));
        bytes.SetNumZeroed(2 * SunRaster::Width * SunRaster::Height);
    }

    void add(const Geo &mesh)
    {
        if (!enabled || mesh.p.IsEmpty())
            return;
        double before = FPlatformTime::Seconds();
        points.SetNumUninitialized(mesh.p.Num(), EAllowShrinking::No);
        for (int i = 0; i < mesh.p.Num(); ++i)
        {
            V p = mesh.p[i] * .01;
            points[i] = SunRaster::project(p.X, p.Y, p.Z);
        }
        uint16 *out = reinterpret_cast<uint16 *>(bytes.GetData());
        for (int i = 0; i < mesh.i.Num(); i += 3)
        {
            const int32 *ids = mesh.i.GetData() + i;
            SunRaster::cast(out, points[ids[0]], points[ids[1]], points[ids[2]]);
        }
        spent += FPlatformTime::Seconds() - before;
    }

    void bind(UMaterialInstanceDynamic *sun, UMaterialInstanceDynamic *sea, UMaterialInstanceDynamic *air)
    {
        auto *grid = UTexture2D::CreateTransient(SunRaster::Width, SunRaster::Height, PF_G16, NAME_None, bytes);
        grid->SRGB = false;
        grid->AddressX = grid->AddressY = TA_Clamp;
        // The comparison must happen before the taps are filtered.
        grid->Filter = TF_Nearest;
        grid->NeverStream = true;
        grid->UpdateResource();
        if (sun)
            sun->SetTextureParameterValue(TEXT("RidgeDepth"), grid);
        if (sea)
            sea->SetTextureParameterValue(TEXT("RidgeDepth"), grid);
        if (air)
            air->SetTextureParameterValue(TEXT("RidgeDepth"), grid);
        if (FParse::Param(FCommandLine::Get(), TEXT("SunSurvey")))
        {
            FString path;
            if (FParse::Value(FCommandLine::Get(), TEXT("ProofDir="), path) && !path.IsEmpty())
                FFileHelper::SaveArrayToFile(bytes, *(path / TEXT("RidgeDepth.raw")));
        }
        UE_LOG(LogTemp, Display, TEXT("Ridge shadow projection %d by %d in %.3f s"), SunRaster::Width,
               SunRaster::Height, spent);
        points.Empty();
        bytes.Empty();
    }
};
} // namespace Spring
