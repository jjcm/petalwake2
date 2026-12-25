#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"

#include "Valley.h"

using namespace Spring;

// The main survey has individual cracks and cut rock strata, much
// finer than a pixel in a ripple. Draw a second version of each
// inland block only in the mirror, retaining the original bank at
// both lakes. Edges interpolate to the step of the coarser neighbour.
void FValley::reflectionTile(int x0, int y0)
{
    constexpr int side = Chunk * 2;
    auto density = [](int x, int y) {
        x += side / 2;
        y += side / 2;
        if (abs(x + 119) <= 226 && abs(y + 1141) <= 194)
            return 2;
        if (abs(x - 164) <= 247 && abs(y - 110) <= 199)
            return 2;
        if ((abs(x - 1130) < 440 && abs(y) < 805) ||
            (abs(x - 32) < 583 && (abs(y - 115) < 455 || abs(y + 1100) < 332)))
            return 4;
        if (x >= -1024 && x <= 1792 && y >= -1792 && y <= 1280)
            return 8;
        return 16;
    };
    int stride = density(x0, y0), n = side / stride;
    int left = density(x0 - side, y0), right = density(x0 + side, y0);
    int bottom = density(x0, y0 - side), top = density(x0, y0 + side);
    Geo g;
    g.reserve((n + 1) * (n + 1), n * n * 6);
    auto bed = [&](int x, int y) { return bedAt(x, y) * .025 - 96.; };
    for (int i = 0; i <= n; ++i)
        for (int j = 0; j <= n; ++j)
        {
            int x = x0 + i * stride, y = y0 + j * stride;
            int edge = i == 0 ? left : i == n ? right : j == 0 ? bottom : j == n ? top : stride;
            double h = bed(x, y);
            if (edge > stride)
            {
                int a = (x - x0) % edge, b = (y - y0) % edge;
                if (a)
                    h = FMath::Lerp(bed(x - a, y), bed(x - a + edge, y), double(a) / edge);
                if (b)
                    h = FMath::Lerp(bed(x, y - b), bed(x, y - b + edge), double(b) / edge);
            }
            V normal = landNormal(x, y, 4.);
            C encoded((normal.X + 1.) * .5, (normal.Y + 1.) * .5, (normal.Z + 1.) * .5, 0);
            UV cover(treeShade[((y + Limit) / Grid) * Width + (x + Limit) / Grid] / 255., normal.Z);
            int k = g.tex({double(x), double(y), h}, encoded, normal, cover);
            if (i && j)
            {
                if (opposite(x - stride, y - stride, stride))
                    g.quad(k - 1, k, k - n - 1, k - n - 2);
                else
                    g.quad(k - n - 2, k - 1, k, k - n - 1);
            }
        }
    M *proxy = make(TEXT("Ground"), false);
    proxy->SetVisibleInSceneCaptureOnly(true);
    g.upload(proxy);
}

void FValley::prepareReflection()
{
    tide->SetVectorParameterValue(TEXT("MirrorPlane"), C::Black);
    if (FParse::Param(FCommandLine::Get(), TEXT("NoReflection")) ||
        FParse::Param(FCommandLine::Get(), TEXT("SimOnly")))
        return;

    // This view is drawn only when approaching open water. Its sky and
    // wind have the same time as the player camera. Suppress effects
    // meant for a real lens, including a second tone mapping pass.
    mirror = NewObject<USceneCaptureComponent2D>(root);
    root->AddInstanceComponent(mirror);
    mirror->bCaptureEveryFrame = false;
    mirror->bCaptureOnMovement = false;
    mirror->bUseCustomProjectionMatrix = true;
    mirror->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDRNoAlpha;
    // Registration restores flags from the archetype before applying
    // these overrides. The terrain carries its long mountain shadows
    // already. Avoid building a second set of sun cascades underwater.
    TArray<FEngineShowFlagsSetting> flags;
    for (const TCHAR *name : {TEXT("PostProcessing"), TEXT("MotionBlur"), TEXT("AmbientOcclusion"),
                              TEXT("ScreenSpaceReflections"), TEXT("DynamicShadows")})
        flags.AddDefaulted_GetRef().ShowFlagName = name;
    mirror->SetShowFlagSettings(flags);
    mirror->LODDistanceFactor = 2.83f;

    auto *image = NewObject<UTextureRenderTarget2D>(mirror);
    image->ClearColor = C(.196, .318, .412);
    image->AddressX = TA_Clamp;
    image->AddressY = TA_Clamp;
    image->InitCustomFormat(704, 396, PF_FloatRGBA, true);
    image->UpdateResourceImmediate(true);
    mirror->TextureTarget = image;
    mirror->RegisterComponent();
    tide->SetTextureParameterValue(TEXT("Reflection"), image);
}

void FValley::reflectShore()
{
    if (!mirror)
        return;
    const V eye = cam->GetActorLocation() * .01;
    const FRotator gaze = cam->GetActorRotation();
    // Three sheltered reaches and the sea. Kingfisher is actually the
    // wide part of a river. The survey falls 24 mm per metre to the
    // east there, enough to shift a reflected peak by many pixels.
    double waterline = 0., fall = 0., above = eye.Z;
    double frameWeight = smooth(793., 961., eye.X) * smooth(2190., 1780., eye.X) *
                         smooth(1326., 980., fabs(eye.Y)) * smooth(.06, .82, above) * smooth(124., 47., above);
    auto reach = [&](V center, double inner, double outer, double intercept, double grade) {
        double radius = V::Dist(center, eye);
        if (radius >= outer)
            return;
        double depth = (center - eye) | gaze.Vector();
        double heightHere = (eye.Z + eye.X * grade - intercept) / sqrt(1. + grade * grade);
        double influence = smooth(outer, inner, radius) * smooth(.032, .612, heightHere) *
                           smooth(-inner * .76, -inner * .22, depth) * smooth(145., 68., heightHere);
        if (influence <= frameWeight)
            return;
        frameWeight = influence;
        above = heightHere;
        waterline = intercept;
        fall = grade;
    };
    reach(V(-119., -1141., 524.25), 205., 329., 524.25, 0.);
    reach(V(-327., 700., 312.5), 125., 221., 312.5, 0.);
    reach(V(163., 102., 38.25), 178., 266., 42.16, .024);
    if (frameWeight < .0001)
    {
        if (reflected)
            tide->SetVectorParameterValue(TEXT("MirrorPlane"), C::Black);
        reflected = false;
        return;
    }
    reflected = true;
    // Put the camera as far below the water as the observer is above
    // it. Aim a little higher than the mirrored centre so the render
    // target covers the high shoulders as well as the waterline.
    V normal = V(fall, 0., 1.).GetSafeNormal();
    V point = eye - normal * (2. * above);
    FRotator angle(FMath::Clamp(10. - .761 * gaze.Pitch, 8., 76.), gaze.Yaw, -.54 * gaze.Roll);
    FRotationMatrix basis(angle);
    V right = basis.GetUnitAxis(EAxis::Y), up = basis.GetUnitAxis(EAxis::Z), aim = basis.GetUnitAxis(EAxis::X);
    mirror->SetWorldLocationAndRotation(point * 100., angle);
    // Reversed-Z perspective, with an oblique near plane. For every
    // point on the water clip.w - clip.z = 0. Above it the difference
    // is proportional to height. The furthest surviving frustum
    // corner maps to infinity. The bed and all geometry between the
    // reflected eye and the lake are clipped without a global shader flag.
    constexpr double sx = .714, sy = sx * 704. / 396.;
    double r = right | normal, u = up | normal, f = aim | normal;
    double k = 1. / (f + fabs(r) / sx + fabs(u) / sy);
    mirror->CustomProjectionMatrix = FMatrix(FPlane(sx, 0., -r * k, 0.), FPlane(0., sy, -u * k, 0.),
                                             FPlane(0., 0., 1. - f * k, 1.), FPlane(0., 0., 100. * above * k, 0.));
    auto axis = [](V a) { return C(a.X, a.Y, a.Z); };
    tide->SetVectorParameterValue(TEXT("MirrorRight"), axis(right * (.5 * sx)));
    tide->SetVectorParameterValue(TEXT("MirrorUp"), axis(up * (-.5 * sy)));
    tide->SetVectorParameterValue(TEXT("MirrorForward"), axis(aim));
    tide->SetVectorParameterValue(TEXT("MirrorPlane"), C(frameWeight, waterline, fall));
    mirror->CaptureSceneDeferred();
}
