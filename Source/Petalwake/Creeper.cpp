#include "Workshop.h"

// Wild clematis winds out of the rocks beside the shutters. The old
// runners cling to the gable, with free growth over the edge of the lintel.
void Workshop::Site::climb(V tie, double span, bool upper)
{
    FRandomStream stream(29437 + address * 427 + FMath::RoundToInt(tie.Y * 37.));
    auto rnd = [&](double a, double b) { return double(stream.FRandRange(a, b)); };
    auto trail = [&](V origin, int kind, double size, double along, double height, double roll) {
        FRotator pose(rnd(-16., 13.), 180. + rnd(-21., 19.), roll);
        world.homes.vines[kind].Emplace(orientation.Quaternion() * pose.Quaternion(), at(origin) * 100.,
                                        V(size, along, height));
    };
    V wall = tie - X * .232;
    for (double s : {-1., 1.})
    {
        if (s > 0 && address == 1)
            continue;
        double edge = s * (span - .186);
        V elbow = wall + Y * edge;
        V bottom = ground(elbow) + X * .026;
        double reach = s < 0 ? span * .674 : span * .391;
        for (int c = 0; c < 3; ++c)
        {
            double phase = rnd(-3.14, 3.14);
            auto climb = [&](double t) {
                double u = FMath::Min(t / .684, 1.);
                V q = FMath::Lerp(bottom, elbow, u) - Y * s * (reach * smooth(.486, 1., t));
                q +=
                    Y * (sin(8.2 * t + phase) * .121 + cos(26. * t + phase) * .052) * (1. - smooth(.618, .79, t));
                q += Z * (.123 * sin(16.1 * t + phase) + .062 * cos(31.2 * t + phase)) * smooth(.48, .69, t);
                q += X * (.049 * sin(21.5 * t + phase) - .026 * c + .101 * smooth(.391, .059, t));
                return q;
            };
            g.sweep(
                climb, [&](double t) { return (.031 - .024 * t) * (c ? .63 : 1.); }, wood(0x533927), 35, 7, Y);
            for (int j = 0; j < 16; ++j)
            {
                if ((c > 0 && j < 9 && j % 3 != 0) || (s > 0 && j % 2 && c > 0))
                    continue;
                double t = .064 + .921 * (j + rnd(-.24, .33)) / 16.;
                double size = rnd(.592, 1.039) * (s > 0 ? .88 : 1.);
                int kind = t > .619 && j % 4 == 1 ? 1 : j % 5 ? 0 : 2;
                if (upper && kind == 1)
                    kind = 0;
                trail(climb(t), kind, size, size * rnd(.792, 1.17), size * rnd(.751, 1.25), rnd(-32., 29.));
            }
        }
        if (!upper)
        {
            V top = elbow + Z * .234;
            for (int i = 0; i < 13; i++)
            {
                double f = i / 12.;
                V p = top - Y * s * (reach * f) + V(-.047, rnd(-.118, .156), rnd(-.123, .146));
                trail(p, i % 4 == 0 ? 2 : 0, .752, rnd(.933, 1.327), rnd(.716, 1.21), rnd(-41., 36.));
            }
        }
    }
    // Let just a few flowers trail from the upper decks.
    if (upper)
    {
        for (double s : {1., -1.})
            for (int j = 0; j < 6; j++)
            {
                V p = tie + V(-1.222, s * (span * .62 + j * .118), .122);
                trail(p, j % 4 ? 0 : 1, .759, .792, rnd(.698, .944), rnd(-19., 18.));
            }
    }
}
