#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Workshop.h"
#include "Parcels.h"

namespace Workshop
{
// The low sun leaves several north-facing fronts entirely in shade.
// A soft return off the cliffs and snow filters through the canopy.
// Keep it local so the road and airspace retain the valley's daylight.
static void afternoon(Site &place)
{
    if (FParse::Param(FCommandLine::Get(), TEXT("CloudyYard")))
        return;
    V from = place.at({-25.38, 3.45, 15.462});
    V focus = place.at({-6.41, place.address == 4 ? -6.971 : -.831, 1.34});
    // The bakehouse faces away from the sun. A low, raking return off
    // the sea passes under the crown of the orchard tree. The weaker
    // amber bounce from the plaster keeps expressions legible in shade.
    if (place.address == 4)
    {
        from = place.at({-12.37, -26.78, 9.34});
        V glow = place.at({-16.047, -5.821, 4.762});
        auto *fill = place.world.comp<UPointLightComponent>();
        fill->SetMobility(EComponentMobility::Movable);
        fill->SetWorldLocation(glow * 100.);
        fill->SetIntensityUnits(ELightUnits::Candelas);
        fill->SetIntensity(63.f);
        fill->SetLightColor(C(1., .711, .469));
        fill->SetSourceRadius(158.f);
        fill->SetAttenuationRadius(1738.f);
        fill->SetCastShadows(false);
        fill->SetMaxDrawDistance(8700.f);
        fill->SetMaxDistanceFadeRange(4900.f);
        fill->SetVolumetricScatteringIntensity(.0f);
    }
    auto *light = place.world.comp<USpotLightComponent>();
    light->SetMobility(EComponentMobility::Movable);
    light->SetWorldLocationAndRotation(from * 100., (focus - from).Rotation());
    // The return represents a broad patch of sunlit rock.
    // The broom can pass within a metre of its centre above a delivery.
    // Match the old illuminance and its slope at the courtyard, then
    // let the falloff flatten out as the rider approaches the source.
    constexpr float bounce[] = {1565.f, 1450.f, 1820.f, 2030.f, 3954.f, 1480.f};
    constexpr double reach = 42.9;
    const double distanceSq = (focus - from).SizeSquared();
    const double u = distanceSq / (reach * reach);
    const double exponent = (1. - u) / u + 4. * u / (1. + u);
    const double atFocus = bounce[place.address] * FMath::Square(1. - u * u) / distanceSq;
    light->SetUseInverseSquaredFalloff(false);
    light->SetIntensityUnits(ELightUnits::Unitless);
    light->SetLightFalloffExponent(exponent);
    light->SetIntensity(atFocus / FMath::Pow(1. - u, exponent));
    light->SetInnerConeAngle(15.2);
    light->SetOuterConeAngle(32.6);
    light->SetAttenuationRadius(reach * 100.);
    light->SetSourceRadius(58.f);
    light->SetLightColor(place.address == 5 ? C(1., .901, .831) : C(1., .692, .428));
    light->SetShadowBias(.349f);
    light->SetCastShadows(true);
    light->SetMaxDrawDistance(16800.);
    light->SetMaxDistanceFadeRange(8400.);
    light->SetVolumetricScatteringIntensity(.1f);
}

void Site::warmth(V p, double strength, double reach)
{
    auto *light = world.comp<UPointLightComponent>();
    light->SetMobility(EComponentMobility::Movable);
    light->SetWorldLocation(at(p) * 100);
    light->SetIntensityUnits(ELightUnits::Candelas);
    light->SetIntensity(strength);
    light->SetLightColor(C(1., .467, .117));
    light->SetAttenuationRadius(reach * 100);
    light->SetSourceRadius(17.);
    light->SetCastShadows(false);
}

// A little red letter box and the pennant above it are the common visual
// language for the six addresses, even with the navigation display hidden.
void Site::lampPost(V a, int index)
{
    a = ground(a);
    V support = a + Y * .476, mail = a - X * .267 + Z * 1.451;
    if (index != 5)
        world.homes.paving.soil.base(*this,support,.289,true);
    g.box(support + Z * .223, {.247, .243, .282}, stone());
    hew(support + Z * .264, support + Z * 4.614, .129, .127, upright(0x7c4528));
    hew(support + Z * 3.068 - X * 1.116, support + Z * 3.068 + X * .131, .106, .087, wood(), -.02);
    beam(support + Z * 2.171, support + Z * 3.055 - X * .774, .077, wood());
    g.tube(support + Z * 4.588, support + Z * 4.978, .217, .034, brass(), 8);
    g.oval(support + Z * 4.94, V(.091), brass(), 8);
    lantern(support + Z * 2.797 - X * .937);
    warmth(support + Z * 2.561 - X * .948, 1.34, 3.712);
    // A steel bracket clamps the box shelf to the post. The bolted
    // arch and its smooth enamel door use their own surface finish.
    for (int i = -1; i <= 1; i++)
    {
        V plank = mail - Z * .358 + Y * (i * .296);
        hew(plank - X * (.479 + .012 * i), plank + X * .453, .146, .068, wood(0x804927), -.008);
        for (double side : {-1., 1.})
        {
            V stud = plank - X * .477 + Y * (.089 * side);
            g.tube(stud + X * .019, stud - X * .027, .016, .012, metal(), 8);
        }
    }
    for (double sign : {1., -1.})
    {
        V bracket = support + X * (.178 * sign - .213) + Z * .795 - Y * .093;
        g.box(bracket + Z * .194, {.041, .071, .246}, metal());
        beam(bracket, bracket + V(0., -.641, .261), .043, metal());
        g.box(bracket + V(.0, -.31, .249), {.045, .351, .033}, metal());
    }
    clear(support, 1.36, support.Z + 4.966);
    auto &post = world.homes.posts.AddDefaulted_GetRef();
    post.facing = orientation;
    post.mast = at(support + Z * 4.581);
    post.box = at(mail - X * .389 + Z * .231);
    letterbox(mail, index == 5);
    resident(ground(a - Y * 1.391), index, post);
}
} // namespace Workshop

void FValley::places()
{
    using namespace Workshop;
    route = {{TEXT("Bellflower Farm"), TEXT("Wildflower seeds"), {-360, -191, 0}},
             {TEXT("Kingfisher Lodge"), TEXT("A jar of honey"), {126, 245, 0}},
             {TEXT("Fir Hollow"), TEXT("Handwoven mittens"), {477, 426, 0}},
             {TEXT("Gull Point"), TEXT("The lighthouse mail"), {826, 308, 0}},
             {TEXT("Saltwind Isle"), TEXT("Fresh bread"), {1226, -213, 0}},
             {TEXT("Snowcap Chalet"), TEXT("A letter from home"), {-684, -876, 0}}};
    static const double facing[] = {15.54, 41.9, 27, -18, -53, -160};
    for (int j = 0; j < route.Num(); j++)
    {
        V &a = route[j].pos;
        a.Z = floorZ(a.X, a.Y);
        Site place(*this, a, facing[j], j);
        afternoon(place);
        place.lampPost({-10.38, -2.03, 0}, j);
        if (j == 0)
        {
            place.chalet({0, 1.21, 0}, 5.63, 4.768, 6.198, .584, upright(0x13706a), roof(0xb53c21), lime(), true,
                         false);
            place.shed({4.653, -9.76, 0}, 4.563, 3.34, upright(0x87332a), roof(0x765344));
            place.cart({-6.9, 8.57, 0});
            place.rails({-14, 3.9, 0}, {-14, 14.2, 0});
            place.rails({-14, 14.2, 0}, {12, 14.2, 0});
            place.rails({-14, -5, 0}, {-14, -18.15, 0});
            place.rails({-14, -18.15, 0}, {13, -18.15, 0});
            for (int k = 0; k < 5; k++)
            {
                V b = place.ground({-8., -14. + k * 1.732, 0});
                for (int i = 0; i < 4; ++i)
                {
                    V h = b + Z * (.102 + i * .206);
                    place.g.box(h, {.432, .398, .101}, wood(i == 1 ? 0xe49629 : 0xffdda1));
                    place.g.box(h - X * .436, {.016, .151, .032}, dark());
                }
                place.g.box(b + Z * .88, {.51, .46, .084}, metal(0x315957));
            }
        }
        if (j == 1)
        {
            place.chalet({-.471, -2, 0}, 5.61, 5.03, 6.38, .646, upright(0x388ca2), roof(0x465970),
                         wood(0x9a5d31), true, false);
            place.chalet({3.9, 7.48, 0}, 3.64, 3.43, 3.672, .74, upright(0x356b70), roof(0x435870),
                         lime(0xf9eac8), false, false);
            place.rails({-14, 12.24, 0}, {-3.5, 12.24, 0});
            place.rails({9.16, 13.74, 0}, {9.16, -11.57, 0});
            for (int k = 0; k < 3; k++)
            {
                V anchor = {-8.3 + 5. * k, -9.5, 0};
                place.g.tube(anchor, anchor + Z * 1.05, .132, .106, dark(), 10);
                place.g.tube(anchor + Z * 1.05, anchor + Z * 1.189, 1.23, 1.201, wood(), 14);
                place.g.tube(anchor + Z * .91, anchor + Z * 3., .052, .043, wood(), 9);
                for (int i = 0; i < 12; i++)
                {
                    V d = flat(i * UE_TWO_PI / 12.), e = flat((i + 1) * UE_TWO_PI / 12.);
                    V cap = anchor + Z * 3.47;
                    place.g.face(cap, cap + d * 1.89 - Z * .71, cap + e * 1.89 - Z * .71, cap,
                                 detail(i % 2 ? 0xf9e4c9 : 0x317c8d));
                }
                place.clear(anchor, 1.927, 3.54);
            }
            harbor();
        }
        if (j == 2)
        {
            place.chalet({1, 1.4, 0}, 4.6, 4.112, 6.19, .859, upright(0xb46920), roof(0x4b4d52), wood(0x783a21),
                         true, false);
            place.shed({0., -9.83, 0}, 5.246, 3.463, upright(0x925a38), roof(0x66412e));
            place.logs({-9.03, 8.823, 0}, 4.3);
            place.logs({-9.437, 12.476, 0}, 5.17);
            place.logs({-12.537, -8.476, 0}, 4.81);
            place.rails({-14.074, 16.7, 0}, {12.5, 16.7, 0});
            place.rails({12.5, 16.7, 0}, {12.5, -15.3, 0});
            V apex(3.125, 1.4, 9.296);
            place.g.box(apex, {.976, .947, .532}, wood());
            for (double k : {-1., 1.})
                for (double h : {-1., 1.})
                {
                    V t = apex + V(.781 * k, .781 * h, .489);
                    place.g.tube(t, t + Z * 1.876, .119, .107, wood(), 6);
                }
            place.g.tube(apex + Z * .712, apex + Z * 1.546, .546, .281, brass(), 12);
            place.g.tube(apex + Z * 1.521, apex + Z * 2.317, .127, .142, metal(), 10);
            place.g.box(apex + Z * 2.378, {1.031, 1.032, .132}, wood());
            place.g.tube(apex + Z * 2.409, apex + Z * 4.481, 1.683, .072, metal(0x446253), 8);
            place.g.oval(apex + Z * 4.51, V(.174), brass(), 10);
            place.clear(apex, 1.65, 14.041);
        }
        if (j == 3)
        {
            place.tower({2.51, -5.66, 0});
            place.chalet({-.009, 5.698, 0}, 4.031, 3.58, 3.769, .735, upright(0x266a77), roof(0xb4462a),
                         lime(0xffefd5), false, false);
            place.rails({-11.38, -6.33, 0}, {-11.38, -16.18, 0});
            place.rails({-11.38, -16.18, 0}, {14.187, -16.18, 0});
            place.rails({14.187, -16.18, 0}, {14.187, 2.03, 0});
            place.rails({-11.38, 14.157, 0}, {13.766, 14.157, 0});
        }
        if (j == 4)
        {
            place.windmill({3., 5.436, 0});
            place.chalet({2.5, -6.878, 0}, 4.601, 3.772, 3.689, .75, upright(0x9c3c2d), roof(0xb14c27),
                         lime(0xffdfae), false, false);
            place.cart({-6.1, -10.94, 0});
            place.rails({-13, 14.754, 0}, {-13, 5.521, 0});
            place.rails({-13, 14.754, 0}, {12.95, 14.754, 0});
            place.rails({-13, -14.7, 0}, {10.975, -14.7, 0});
        }
        if (j == 5)
        {
            place.chalet({1., 0., 0}, 6.474, 5.454, 6.29, .751, upright(0xb93929), roof(0x735142), wood(0x8a462d),
                         true, true);
            place.logs({-6.73, -8.217, 0}, 3.68);
            place.logs({2.941, 8.268, 0}, 4.28);
            place.rails({-12, 13.522, 0}, {10.547, 13.522, 0}, true);
            place.rails({-12, 13.522, 0}, {-12, 4.813, 0}, true);
            place.rails({-12, -6.3, 0}, {-12, -14.937, 0}, true);
            place.rails({-12, -14.937, 0}, {10.547, -14.937, 0}, true);
            place.winterGarden();
        }
        place.build();
        groundContacts(place.g, place.base, place.orientation, j);
        a.Z += 9;
    }
    homes.smoke = make(TEXT("Wisp"), false);
    homes.pennants = make(TEXT("Paint"));
    ParcelArt::wrap(*this);
    homes.ribbon = make(TEXT("Motes"), false);
    homes.ribbon->SetTranslucentSortPriority(2);
    homes.magic = make(TEXT("Motes"), false);
    homes.birds = make(TEXT("Paint"));
}
