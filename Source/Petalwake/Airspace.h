#pragma once
#include "Valley.h"

namespace Spring
{
struct CloudBank
{
    V center;
    double span, yaw;
    int atlas;
    float density, aspect;
};
inline const CloudBank skyBanks[] = {
#include "CloudBanks.inl"
};

// The box is a ray boundary only. Opaque scene depth clips the march to
// terrain, trees and the courier, even when the camera is inside the cloud.
inline void seedClouds(FValley &valley)
{
    if (FParse::Param(FCommandLine::Get(), TEXT("NoClouds")))
        return;
    const FString path = FPaths::ProjectContentDir() / TEXT("Valley/Skywater.pwv");
    if (!FFileHelper::LoadFileToArray(valley.skywater, *path) || valley.skywater.Num() != 8 * 32 * 32 * 64)
        UE_LOG(LogTemp, Fatal, TEXT("Missing cloud density samples"));
    valley.cloudLight = valley.dynamic(TEXT("Cumulus"));
    for (const CloudBank &cloud : skyBanks)
    {
        auto *mesh = valley.make(TEXT("Cumulus"), false);
        mesh->SetTranslucentSortPriority(-16);
        Geo shell;
        shell.box(V::ZeroVector, V(1., .39, .5 * cloud.aspect) * cloud.span,
                  C((cloud.atlas % 4) / 3.f, cloud.atlas / 4, cloud.density, cloud.aspect));
        // A one-sided exit face covers every ray once across a boundary.
        for (int i = 0; i < shell.i.Num(); i += 3)
            Swap(shell.i[i], shell.i[i + 1]);
        shell.uv.Init(UV(cloud.span, FMath::DegreesToRadians(cloud.yaw)), shell.p.Num());
        shell.upload(mesh);
        valley.cloudShells.Add(mesh);
        mesh->SetWorldLocationAndRotation(cloud.center * 100, FRotator(0, cloud.yaw, 0));
    }
}

// The same mass field drives light on the GPU and the moving courier's
// experience here. Centre the samples like a linear hardware texture fetch.
inline double liquid(const FValley &valley, V at)
{
    if (valley.skywater.IsEmpty() || at.Z < 493.)
        return 0.;
    double total = 0.;
    for (const CloudBank &cloud : skyBanks)
    {
        V d = (at - cloud.center - valley.weatherShift) / cloud.span;
        d.Z /= cloud.aspect;
        if (fabs(d.Z) > .5 || d.SizeSquared2D() > 1.16)
            continue;
        V along = forwardOf(cloud.yaw), across = Z ^ along;
        V p(.5 + .5 * (d | along), .5 + (d | across) / .78, .5 + d.Z);
        if (p.X < 0. || p.X > 1. || p.Y < 0. || p.Y > 1.)
            continue;
        p = p * V(64, 32, 32) - V(.5);
        int x = FMath::Clamp(FMath::FloorToInt(p.X), 0, 62);
        int y = FMath::Clamp(FMath::FloorToInt(p.Y), 0, 30);
        int z = FMath::Clamp(FMath::FloorToInt(p.Z), 0, 30);
        const uint8 *sample = valley.skywater.GetData() + ((cloud.atlas * 32 + z) * 32 + y) * 64 + x;
        auto row = [&](int i) { return FMath::Lerp(double(sample[i]), double(sample[i + 1]), sat(p.X - x)); };
        auto layer = [&](int j) { return FMath::Lerp(row(j), row(j + 64), sat(p.Y - y)); };
        total += FMath::Lerp(layer(0), layer(2048), sat(p.Z - z)) * cloud.density / 255.;
    }
    return sat(total);
}
inline void crossClouds(FValley &valley, double dt)
{
    // The valley, intervening air, water and sky see the distant clouds
    // at exactly the same offset. Their shadows also stop with the map.
    const double seconds = valley.clock;
    C high(760. + 504. * sin(seconds * .00281), -1000. + 253. * sin(seconds * .00335), 1.);
    for (auto *receiver : {valley.firmament, valley.shadeClouds, valley.tide, valley.shafts})
        if (receiver)
            receiver->SetVectorParameterValue(TEXT("Cirrus"), high);
    if (!valley.cloudLight)
        return;
    // The silhouette, its shadow and the acoustic field share one
    // displacement so that climbing through the bank remains coherent.
    V slide(38. * sin(.023 * seconds), 17. * sin(.036 * seconds), 0.);
    valley.weatherShift = slide;
    for (int i = 0; i < valley.cloudShells.Num(); ++i)
        valley.cloudShells[i]->SetWorldLocation((slide + skyBanks[i].center) * 100.);
    for (auto *receiver : {valley.shadeClouds, valley.tide, valley.shafts})
        if (receiver)
            receiver->SetVectorParameterValue(TEXT("AirShift"), C(slide.X, slide.Y, 1.));
    const V p = valley.pos;
    double wet = .612 * liquid(valley, p) + .245 * liquid(valley, p + valley.velocity * .121) +
                 .143 * liquid(valley, p - valley.velocity * .146);
    double next = smooth(.016, .425, wet);
    valley.moisture += follow(next > valley.moisture ? 13.52 : 6.37, dt) * (next - valley.moisture);
    auto send = [&](const TCHAR *name, V v) {
        valley.cloudLight->SetVectorParameterValue(name, C(v.X, v.Y, v.Z));
    };
    send(TEXT("Passing"), p);
    send(TEXT("Velocity"), valley.velocity);
    send(TEXT("Trail"), valley.windTrail);
}
} // namespace Spring
