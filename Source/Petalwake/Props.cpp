#include "Workshop.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace Workshop
{
UStaticMeshComponent *Site::prop(const TCHAR *name, V foot, FRotator angle, V scale, Collection family)
{
    const bool grove = family == Collection::Woodland;
    const FString path =
        FString::Printf(TEXT("/Game/%s/SM_%s.SM_%s"), grove ? TEXT("Woodland") : TEXT("Joinery"), name, name);
    auto *model = LoadObject<UStaticMesh>(nullptr, *path);
    const FString graph = FString::Printf(TEXT("%s_%s"), grove ? TEXT("Grove") : TEXT("Detail"), name);
    if (!model || model->GetMaterial(0) != world.material(*graph) || model->GetNumLODs() < 4)
        UE_LOG(LogTemp, Fatal, TEXT("Missing model, surface or distance levels for %s"), name);
    auto *component = NewObject<UStaticMeshComponent>(world.root);
    world.root->AddInstanceComponent(component);
    component->SetMobility(EComponentMobility::Movable);
    component->SetCanEverAffectNavigation(false);
    component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    component->SetGenerateOverlapEvents(false);
    component->SetStaticMesh(model);
    component->SetWorldTransform(
        FTransform(orientation.Quaternion() * angle.Quaternion(), at(foot) * 100., scale));
    component->RegisterComponent();
    return component;
}

// Preserve the angle used for the material comparisons. A diagnostic
// run can turn off only the extra surface detail without changing the
// model, light, framing or texture mip selection.
static UMaterialInstanceDynamic *treated(UStaticMeshComponent *model)
{
    auto *surface = model->CreateDynamicMaterialInstance(0);
    if (surface && FParse::Param(FCommandLine::Get(), TEXT("OriginalGrain")))
        surface->SetVectorParameterValue(TEXT("GrainStrength"), C::Black);
    return surface;
}

void Site::sash(V center, C paint, double width)
{
    // The centre of the oak frame beds into the plaster. The shutters
    // stand slightly proud, leaving room for the trail of clematis.
    auto *sashMesh = prop(TEXT("Mullion"), center - X * .102 - Z * .788, FRotator(.0, .0, .61 * sin(center.Y)),
                          V(.864, width, 1.063));
    if (auto *stain = treated(sashMesh))
    {
        double peak = FMath::Max(.158f, FMath::Max3(paint.R, paint.G, paint.B));
        stain->SetVectorParameterValue(TEXT("HousePaint"),
                                       blend(paint * (.846 / peak), C(.926, .522, .191), .089));
    }
}

void Site::frontDoor(V groundLevel, C paint, bool primary)
{
    const bool bakery = primary && address == 4;
    auto *door = prop(bakery ? TEXT("Bakehouse") : TEXT("Homestead"), groundLevel - X * .152 - Z * .035,
                      FRotator::ZeroRotator, V(1., 1.097, bakery ? 1.059 : .981));
    if (auto *stain = bakery ? door->CreateDynamicMaterialInstance(0) : treated(door))
    {
        // Repaint just the boards. Preserve the sill, ironwork and hinges.
        double peak = FMath::Max(.135f, FMath::Max3(paint.R, paint.G, paint.B));
        stain->SetVectorParameterValue(TEXT("HousePaint"), blend(paint * (1. / peak), C(.93, .44, .168), .059));
    }
    entrance(groundLevel, primary);
    if (primary && address != 5)
    {
        V anchor = ground(groundLevel + V(-1.257, address == 1 || address == 3 ? -1.618 : 1.636, 0.));
        world.homes.paving.soil.base(*this, anchor, .359, false);
        treated(prop(TEXT("Cooper"), anchor - Z * .033, FRotator(0., 92. + (address - 4) * 31., 0.),
                     V(.923, .923, 1.065)));
        clear(anchor, .423, anchor.Z + .837);
        if (address == 0 || address == 1)
        {
            V other = ground(anchor + V(-.416, .741, .0));
            world.homes.paving.soil.base(*this, other, .296, false);
            treated(prop(TEXT("Cooper"), other - Z * .019, FRotator(.0, 128. + 34. * address, .0),
                         V(.759, .759, .816)));
            clear(other, .391, other.Z + .68);
        }
    }
}

void Site::cart(V center)
{
    // Fit three actual points on the scan to the hillside: both tyres
    // and the lower handle. The plants stay rooted as the bed tilts.
    constexpr double size = 1.229;
    V foot = ground(center - X * (.402 * size));
    const V contact[] = {V(.328, .636, .039), V(.368, -.604, .006), V(-1.383, .183, .209)};
    FRotator angle(5.8, 0, 1.4);
    for (int i = 0; i < 4; i++)
    {
        double error[3];
        for (int j = 0; j < 3; j++)
        {
            V spot = foot + angle.RotateVector(contact[j]) * size;
            error[j] = ground(spot).Z - spot.Z - (j == 2 ? .041 : .069);
        }
        double dy = (error[0] - error[1]) / (1.240 * size);
        double dx = (.5 * (error[0] + error[1]) - error[2] + .167 * size * dy) / (1.731 * size);
        angle.Pitch += FMath::RadiansToDegrees(dx);
        angle.Roll -= FMath::RadiansToDegrees(dy);
        foot.Z += .5 * (error[0] + error[1]) - .348 * size * dx - .016 * size * dy;
    }
    auto bed = [&](V q) { return foot + angle.RotateVector(q) * size; };
    prop(TEXT("Trundle"), foot, angle, V(size));
    world.homes.paving.soil.cart(*this, bed(contact[0]), bed(contact[1]), bed(contact[2]),
                                 bed(V(-1.321, -.215, .279)));
    // The bed is racked slightly clockwise and slopes across its width.
    // Follow the inside of the scanned staves. A rectangular fill would
    // break through the thinner board next to the wheel.
    auto soil = [](double x, double s) {
        const double side = .024 - .043 * x;
        const double width = .301 + .041 * smooth(-.51, .427, x);
        const double y = side + s * width;
        const double rise = .034 * x - .089 * y + .011 * cos(x * 13.71 + y * 46.31);
        return V(x, y, 1.094 + rise - .049 * s * s);
    };
    constexpr int rows = 39, count = 15;
    for (int i = 0; i <= rows; ++i)
        for (int j = 0; j < count; ++j)
        {
            V p = soil(-.572 + i * (1.883 / rows), (j - 7) / 7.);
            V n = angle.RotateVector(V(-.03, .089 + (j - 7) * .041, 1.).GetSafeNormal());
            int v = g.add(bed(p), detail(i % 5 == 1 ? 0x463627 : 0x392b1e), n);
            if (i && j)
                g.quad(v - count - 1, v - 1, v, v - count);
        }

    FRandomStream flowers(936 + address * 728);
    auto rnd = [&](double low, double high) { return double(flowers.FRandRange(low, high)); };
    for (int i = 0; i < 94; i++)
    {
        double y = (i % 6 - 2.5) * .288 + rnd(-.068, .068);
        double x = (i / 6) * .112 - .465 + rnd(-.047, .047);
        // Tall, clustered spires down the middle. Daisies, cornflowers
        // and trailing geraniums fall towards the wheels on either side.
        bool edge = i % 6 == 0 || i % 6 == 5;
        double crest = .5 + .41 * cos(x * 5.83 + y * 1.3) + .23 * sin(x * 9.8 - y * 3.61);
        int kind = (edge && i % 13 == 0)                 ? 0
                   : edge && i % 11 == 1                 ? 2
                   : !edge && crest > .581 && i % 3 == 1 ? 7
                   : (i % 7 == 2 || i % 7 == 4)          ? 6
                   : crest > .64 && i % 3                ? 5
                                                         : 3 + i % 3;
        double scale = rnd(.653, 1.01) + (kind == 5 ? .083 : .031) * crest;
        double tall = scale * (edge ? 1.12 : 1.34) + rnd(-.097, .142);
        if (!edge && i % 4 == 2)
            tall += .48;
        if (kind == 7)
            tall = .91 + scale * .347;
        if (kind <= 2)
            tall += .542;
        double yaw = kind <= 2 ? (y > 0 ? 90. : -90.) + rnd(-29., 29.) : rnd(-180., 180.);
        FRotator pose(rnd(-13., 14.), orientation.Yaw + yaw, rnd(-16., 13.));
        V root = bed(soil(x, y) - Z * .014);
        world.homes.gardens[kind].Emplace(pose, at(root) * 100., V(scale, scale, tall));
    }
    clear(center, 1.91, foot.Z + 2.14);
}
} // namespace Workshop
