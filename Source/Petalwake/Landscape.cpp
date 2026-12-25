#include "Valley.h"
#include "RidgeShade.h"

#include "Strata.h"
#include "Skyline.h"
#include "Cataract.h"

using namespace Spring;

void FValley::land(RidgeShade &sun)
{
    const double startTime = FPlatformTime::Seconds();
    int32 terrainTriangles = 0, waterTriangles = 0;
    const bool detailed = !FParse::Param(FCommandLine::Get(), TEXT("NoStrata"));
    RockSections limestone;
    constexpr int count = Limit / Chunk;
    for (int blockX = -count; blockX < count; blockX += 2)
        for (int blockY = -count; blockY < count; blockY += 2)
        {
            Geo g, blue;
            for (int tx = blockX; tx < blockX + 2; ++tx)
                for (int ty = blockY; ty < blockY + 2; ++ty)
                {
                    int step = tileStep(tx, ty);
                    const int size = Chunk / step;
                    const int mx = tx * Chunk, my = ty * Chunk;
                    bool dry = true, deep = true;
                    for (int i = 0; i <= Chunk; i += Grid)
                        for (int j = 0; j <= Chunk; j += Grid)
                        {
                            const Sample &s = grid(mx + i, my + j);
                            double depth = (s.Surface - s.Bed) * .025 + 96;
                            dry &= depth < -1;
                            deep &= depth > 3;
                        }
                    if (!deep)
                    {
                        g.reserve(g.p.Num() + (size + 1) * (size + 1), g.i.Num() + size * size * 6);
                        for (int i = 0; i <= size; ++i)
                            for (int j = 0; j <= size; ++j)
                            {
                                int x = mx + i * step, y = my + j * step;
                                double h = bedAt(x, y) * .025 - 96;
                                V normal = Escarpment::surveyNormal(*this, x, y, h, step);
                                C encoded((normal.X + 1.) * .5, (normal.Y + 1.) * .5, (normal.Z + 1.) * .5, 0);
                                int idx = ((y + Limit) / Grid) * Width + (x + Limit) / Grid;
                                // The snow mantle settles on the prevailing slope,
                                // before the individual limestone cuts are made.
                                UV cover(treeShade[idx] / 255., normal.Z);
                                int k = g.tex({double(x), double(y), h}, encoded, normal, cover);
                                if (i && j)
                                {
                                    if (step == Grid && homes.paving.soil.replaces(x - step, y - step))
                                        continue;
                                    if (opposite(x - step, y - step, step))
                                        g.quad(k - 1, k, k - size - 1, k - size - 2);
                                    else
                                        g.quad(k - size - 2, k - 1, k, k - size - 1);
                                }
                            }
                    }
                    if (dry)
                        continue;
                    // Only build water where triangles can break the surface. The same
                    // triangulation drives the flight floor, foam and river spray.
                    // Resolve the 13 m incoming swell and its shoaling
                    // front. Join the 8 m mesh outside the damped rim.
                    const bool littoral =
                        mx + Chunk > CoastalWaves::West && mx < CoastalWaves::West + CoastalWaves::Width &&
                        my + Chunk > CoastalWaves::South && my < CoastalWaves::South + CoastalWaves::Height;
                    const int ds = deep && mx > 950 && !littoral ? 8 : Grid;
                    const int n = Chunk / ds;
                    int vertices[(Chunk / Grid + 1) * (Chunk / Grid + 1)];
                    for (int &id : vertices)
                        id = -1;
                    auto wetVertex = [&](int a, int b) {
                        int &id = vertices[a * (n + 1) + b];
                        if (id < 0)
                        {
                            int x = mx + a * ds, y = my + b * ds;
                            auto &pt = grid(x, y);
                            double z = pt.Surface * .025;
                            double depth = z - pt.Bed * .025 + 96;
                            V norm = V(water(x - 2, y) - water(x + 2, y), water(x, y - 2) - water(x, y + 2), 4)
                                         .GetSafeNormal();
                            const double offset = x - tributary(y);
                            const double stream =
                                smooth(54., 23., fabs(offset)) * smooth(-108., -62., y) * smooth(703., 628., y);
                            // Carry both channels independently. Interpolating
                            // their absolute distances stretches a lake into
                            // parallel lines between the two reaches.
                            UV transverse(y - river(x), offset);
                            double drop = sat((1. - norm.Z) * 5.4);
                            id = blue.tex({double(x), double(y), z},
                                          C(sat((depth + 3) / 24), sat(z * .19), drop, stream), norm, transverse);
                        }
                        return id;
                    };
                    auto depthAt = [&](int a, int b) {
                        const auto &pt = grid(mx + a * ds, my + b * ds);
                        return (pt.Surface - pt.Bed) * .025 + 96;
                    };
                    const bool gorge = mx >= -512 && mx < 0 && my >= -128 && my < 768;
                    for (int i = 0; i < n; ++i)
                        for (int j = 0; j < n; ++j)
                        {
                            int x = mx + i * ds, y = my + j * ds;
                            if (airborneCell(x, y))
                                continue;
                            // Under the gorge wall the hidden river datum
                            // drops towards sea level. Never carry these
                            // steep, wholly buried faces into chipped rock.
                            if (gorge)
                            {
                                const double a = depthAt(i, j), c = depthAt(i + 1, j + 1);
                                auto face = [&](int jx, int jy) {
                                    double extent = FMath::Max3(a, depthAt(jx, jy), c);
                                    if (extent <= -.38)
                                        return;
                                    if (extent <= 0.)
                                    {
                                        double h = grid(x, y).Surface;
                                        double l = grid(mx + jx * ds, my + jy * ds).Surface;
                                        double r = grid(x + ds, y + ds).Surface;
                                        if (FMath::Max3(h, l, r) - FMath::Min3(h, l, r) > 128.)
                                            return;
                                    }
                                    int u = wetVertex(i, j), v = wetVertex(jx, jy), w = wetVertex(i + 1, j + 1);
                                    if (jx == i)
                                        Swap(v, w);
                                    blue.tri(u, v, w);
                                };
                                face(i + 1, j);
                                face(i, j + 1);
                                continue;
                            }
                            if (deep || depthAt(i, j) > -.55 || depthAt(i + 1, j) > -.55 ||
                                depthAt(i + 1, j + 1) > -.55 || depthAt(i, j + 1) > -.55)
                                blue.quad(wetVertex(i, j), wetVertex(i + 1, j), wetVertex(i + 1, j + 1),
                                          wetVertex(i, j + 1));
                        }
                }
            if (detailed && Escarpment::detailedSector(blockX * Chunk, blockY * Chunk))
                Escarpment(g, limestone, this).carve();
            sun.add(g);
            terrainTriangles += g.i.Num() / 3;
            waterTriangles += blue.i.Num() / 3;
            if (g.i.Num())
            {
                auto *surface = make(TEXT("Ground"));
                g.upload(surface);
                if (mirror)
                {
                    surface->SetHiddenInSceneCapture(true);
                    reflectionTile(blockX * Chunk, blockY * Chunk);
                }
            }
            if (blue.i.Num())
                blue.upload(make(TEXT("Tide"), false));
        }
    homes.paving.soil.draw(*this);
    // Separate sectors allow frustum and occlusion culling over the
    // shoulders of the inner valley, particularly in low chase views.
    Skyline skyline(*this);
    constexpr int outer = Skyline::Half, inner = Skyline::Edge;
    constexpr int edges[] = {-outer, -416, -320, -240, -inner, -80, 0, 80, inner, 240, 320, 416, outer};
    int triangles = 0;
    for (int iy = 0; iy < int(UE_ARRAY_COUNT(edges)) - 1; iy++)
        for (int ix = 0; ix < int(UE_ARRAY_COUNT(edges)) - 1; ix++)
        {
            int x = edges[ix], y = edges[iy];
            if (x >= -inner && x < inner && y >= -inner && y < inner)
                continue;
            Geo patch;
            skyline.block(patch, x, y, edges[ix + 1], edges[iy + 1]);
            triangles += patch.i.Num() / 3;
            if (patch.i.Num())
            {
                auto *ridge = make(TEXT("Hinterland"), false);
                patch.upload(ridge);
                if (mirror)
                {
                    ridge->SetHiddenInSceneCapture(true);
                    Geo horizon;
                    skyline.block(horizon, x, y, edges[ix + 1], edges[iy + 1], 4);
                    if (horizon.i.Num())
                    {
                        auto *proxy = make(TEXT("Hinterland"), false);
                        proxy->SetVisibleInSceneCaptureOnly(true);
                        horizon.upload(proxy);
                    }
                }
            }
        }
    UE_LOG(LogTemp, Display, TEXT("Outer ridges %d triangles"), triangles);
    Geo ocean;
    for (int j = 0; j < 4; j++)
    {
        V along = flat(j * UE_HALF_PI), side = Z ^ along;
        for (int k = 0; k <= 256; k++)
            for (int l = 0; l <= 45; l++)
            {
                // Join the square survey to a circular horizon. Keep the
                // whole ocean inside the range of the atmosphere.
                V out = along + side * ((k - 128.) / 128.);
                double start = Limit * out.Size();
                double d = FMath::Lerp(start, 19200., FMath::Square(l / 45.));
                int m = ocean.add(out.GetSafeNormal() * d, C(1, 0, 0, 0));
                if (k && l)
                    ocean.quad(m - 47, m - 46, m, m - 1);
            }
    }
    ocean.upload(make(TEXT("Tide"), false));
    UE_LOG(LogTemp, Display, TEXT("Survey %d terrain, %d water triangles, %.2f s"), terrainTriangles,
           waterTriangles, FPlatformTime::Seconds() - startTime);
}
