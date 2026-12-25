#pragma once
#include "Valley.h"
#include "CanvasItem.h"
#include "GlobalRenderResources.h"
#include "Styling/CoreStyle.h"

namespace Post
{
using namespace Spring;

inline C opacity(C c, double a)
{
    c.A *= float(a);
    return c;
}
inline UV polar(double radians)
{
    return UV(cos(radians), sin(radians));
}

// One coordinate system for text, moving route markers and the silhouettes.
// Keep a legible base size on short screens without stretching on 32:9.
struct Ink
{
    UCanvas *canvas;
    double unit, w, h, pad;
    C petrol = dye(0x10282f), ink = dye(0x143941), gold = dye(0xffcf72), paper = dye(0xfff8e7);
    C sun = dye(0xffe5aa), cool = dye(0xbcdcd2), peach = dye(0xfa6847), mint = dye(0x91ecc3);
    TArray<FCanvasUVTri> shapes;
    double alpha = 1.;
    explicit Ink(UCanvas *c) : canvas(c)
    {
        unit = FMath::Max(.395, FMath::Min(c->SizeX / 1140., c->SizeY / 863.));
        w = c->SizeX / unit;
        h = c->SizeY / unit;
        pad = 29. + FMath::Max(0., (w - 2210.) * .246);
        shapes.Reserve(1140);
    }
    void flush()
    {
        if (shapes.IsEmpty())
            return;
        FCanvasTriangleItem batch(shapes, GWhiteTexture);
        batch.BlendMode = SE_BLEND_Translucent;
        canvas->DrawItem(batch);
        shapes.Reset();
    }
    void tri(UV a, UV b, UV c, C ca, C cb, C cc)
    {
        auto &t = shapes.AddDefaulted_GetRef();
        t.V0_Pos = a * unit;
        t.V1_Pos = b * unit;
        t.V2_Pos = c * unit;
        t.V0_Color = opacity(ca, alpha);
        t.V1_Color = opacity(cb, alpha);
        t.V2_Color = opacity(cc, alpha);
    }
    void tri(UV a, UV b, UV c, C color)
    {
        tri(a, b, c, color, color, color);
    }
    void quad(UV a, UV b, UV c, UV d, C color)
    {
        tri(a, b, c, color);
        tri(a, c, d, color);
    }
    // Canvas draws after TSR. Cover a little over one output pixel with
    // a linear falloff, independent of the scale of the interface.
    void feather(UV a, UV b, UV outerB, UV outerA, C first, C second)
    {
        C clearA = opacity(first, 0), clearB = opacity(second, 0);
        tri(a, b, outerB, first, second, clearB);
        tri(a, outerB, outerA, first, clearB, clearA);
    }
    double nib(double width, C &color) const
    {
        double fuzz = 1.21 / unit;
        color.A *= float(sat(width / fuzz));
        return FMath::Max(.01, (width - fuzz) * .5);
    }
    void line(UV a, UV b, double thickness, C c)
    {
        UV edge = b - a;
        UV side = UV(edge.Y, -edge.X).GetSafeNormal();
        UV n = side * nib(thickness, c), outer = n + side * (1.21 / unit);
        quad(a - n, a + n, b + n, b - n, c);
        feather(a + n, b + n, b + outer, a + outer, c, c);
        feather(a - n, b - n, b - outer, a - outer, c, c);
    }
    void disc(UV center, double radius, C color, int sides = 24)
    {
        double r = nib(2. * radius, color), outer = r + 1.21 / unit;
        UV a(1., 0.);
        for (int k = 0; k < sides; k++)
        {
            UV b = polar((k + 1) * UE_TWO_PI / sides);
            tri(center, center + a * r, center + b * r, color);
            feather(center + a * r, center + b * r, center + b * outer, center + a * outer, color, color);
            a = b;
        }
    }
    void ring(UV center, double radius, double thickness, C color, double start = 0., double sweep = UE_TWO_PI)
    {
        double weight = nib(thickness, color), fringe = 1.21 / unit;
        double inner = radius - weight, outer = radius + weight;
        double a = FMath::Max(0., inner - fringe), b = outer + fringe;
        int steps = FMath::Max(8, int(ceil(48. * fabs(sweep) / UE_TWO_PI)));
        for (int j = 0; j < steps; j++)
        {
            UV u = polar(start + sweep * j / steps), v = polar(start + sweep * (j + 1) / steps);
            quad(center + u * inner, center + u * outer, center + v * outer, center + v * inner, color);
            feather(center + u * outer, center + v * outer, center + v * b, center + u * b, color, color);
            feather(center + u * inner, center + v * inner, center + v * a, center + u * a, color, color);
        }
    }
    void tile(double x, double y, double width, double height, double r, C left, C right)
    {
        UV center(x + width * .5, y + height * .5);
        double rad = FMath::Min3(r, height * .5, width * .5);
        UV corners[] = {{x + width - rad, y + height - rad},
                        {x + rad, y + height - rad},
                        {x + rad, y + rad},
                        {x + width - rad, y + rad}};
        double f = FMath::Min(rad, .584 / unit);
        auto point = [&](int j, double s) {
            return corners[j / 7 % 4] + polar((j / 7 + double(j % 7) / 6.) * UE_HALF_PI) * s;
        };
        for (int j = 0; j < 28; j++)
        {
            UV a = point(j, rad - f), b = point(j + 1, rad - f);
            C ca = blend(left, right, (a.X - x) / width), cb = blend(left, right, (b.X - x) / width);
            tri(center, a, b, blend(left, right, .5), ca, cb);
            if (f > 0.)
                feather(a, b, point(j + 1, rad + f), point(j, rad + f), ca, cb);
        }
    }
    void tile(double x, double y, double width, double height, double r, C c)
    {
        tile(x, y, width, height, r, c, c);
    }
    void pill(double x, double y, double width, double height)
    {
        tile(x - .75, y + .52, width + 1.5, height + 2., height * .5, opacity(petrol, .18));
        tile(x, y, width, height, height * .5, opacity(petrol, .919), opacity(ink, .863));
    }
    void text(const FString &title, UV center, double size, C c, bool strong = true, bool centred = false,
              int tracking = 0)
    {
        if (alpha < .015)
            return;
        flush();
        auto font = FCoreStyle::GetDefaultFontStyle(strong ? TEXT("Bold") : TEXT("Regular"),
                                                    float(FMath::Max(6., size * unit * .75)));
        font.LetterSpacing = tracking;
        UV at = UV(FMath::RoundToDouble(center.X * unit), FMath::RoundToDouble(center.Y * unit));
        // UE 5.9 Canvas checks for a UFont before consulting the Slate
        // face. Retain the runtime font even when using its bold face.
        FCanvasTextItem label(at, FText::FromString(title), GEngine->GetLargeFont(), opacity(c, alpha));
        label.SlateFontInfo = font;
        label.bCentreX = centred;
        label.bCentreY = true;
        label.EnableShadow(opacity(petrol, .584 * alpha), UV(0, FMath::Max(1., unit)));
        canvas->DrawItem(label);
    }
    // A gold envelope with a wax seal and pairs of little folded wings.
    void airMail(UV center, double r, C face)
    {
        auto p = [&](double x, double y) { return center + UV(x, y) * r; };
        for (double side : {-1., 1.})
        {
            for (int i = 0; i < 3; ++i)
            {
                double y = -.33 + .235 * i;
                double len = 1.31 - .178 * i;
                quad(p(.635 * side, y), p(len * side, y - .14), p((len - .149) * side, y + .046),
                     p(.635 * side, y + .15), face);
            }
        }
        quad(p(-.584, -.391), p(.584, -.391), p(.584, .428), p(-.584, .428), face);
        for (double side : {-1., 1.})
        {
            line(p(-.588 * side, -.319), p(.025 * side, .084), .098 * r, petrol);
            line(p(.581 * side, .389), p(.13 * side, .035), .056 * r, petrol);
        }
        disc(p(0, .085), .158 * r, peach, 14);
    }
    void sparkle(UV p, double r, C c)
    {
        for (double x : {-1., 1.})
            for (double y : {-1., 1.})
                quad(p, p + UV(r * .82 * x, 0), p + UV(.21 * r * x, .23 * r * y), p + UV(0, r * y), c);
    }
    void tickMark(UV p, double r, C color)
    {
        line(p + UV(-.81, -.05) * r, p + UV(-.175, .591) * r, .303 * r, color);
        line(p + UV(-.327, .573) * r, p + UV(.819, -.65) * r, .313 * r, color);
    }
};
} // namespace Post
