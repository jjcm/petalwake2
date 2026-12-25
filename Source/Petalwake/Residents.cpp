#include "Workshop.h"
#include "Livery.h"

namespace Workshop
{
void Site::letterbox(V origin, bool snow)
{
    prop(TEXT("Postbox"), origin - Z * .292, FRotator::ZeroRotator, V(1., 1.09, 1.));
    if (!snow)
        return;
    Geo enamel;
    {
        // The snow adheres to the crown in one continuous, sagging sheet.
        auto drift = [&](double u, double v) {
            double x = .018 + .454 * u + .016 * cos(v * 6.);
            double y = .303 * v + .019 * sin(u * 3.) + .034 * u;
            double edge = FMath::Max(fabs(u), fabs(v)) + .046 * sin(u * 5. + v * 7.);
            double z = .264 + sqrt(FMath::Max(.006, .376 * .376 - y * y)) + .098 +
                       .013 * cos(u * 6.33 + v * 5.13) - .154 * smooth(.687, 1., edge);
            return V(x, .91 * y, z);
        };
        for (int j = 0; j <= 22; j++)
            for (int k = 0; k <= 32; k++)
            {
                double u = k / 16. - 1., v = j / 11. - 1.;
                V p = drift(u, v);
                V n = ((drift(u + .002, v) - p) ^ (drift(u, v + .002) - p)).GetSafeNormal(1.e-20, Z);
                int m = enamel.add(p, Livery::felt(0xe8f4ff), n);
                if (j && k)
                    enamel.quad(m - 34, m - 33, m, m - 1);
            }
        for (double u : {-1., 1.})
            for (int j = 1; j <= 22; j++)
            {
                // The lip projects a little beyond the enamel.
                V p = drift(u, j / 11. - 1.), b = drift(u, (j - 1) / 11. - 1.);
                V step = V(-u * .124, 0, -.124);
                enamel.face(p, b, b + step, p + step, Livery::felt(0xe3eff8));
            }
    }
    M *mesh = world.make(TEXT("Tailor"));
    enamel.upload(mesh);
    mesh->SetWorldLocationAndRotation(at(origin) * 100, orientation);
}
} // namespace Workshop

void Workshop::Site::resident(V feet, int index, PostBox &post)
{
    static const TCHAR *villagers[] = {TEXT("Briony"), TEXT("Anja"), TEXT("Oren"), TEXT("Nils"),
                                       TEXT("Rosa"),   TEXT("Kit"),  TEXT("Tilda")};
    post.feet = at(feet);
    post.person.cast(world, villagers[index]);
    post.neck = post.feet + post.person.rest(post.person.neck).Z * Z;
    post.greet(post.neck, 0., 0., index);
}

void PostBox::greet(V rider, double clock, double dt, int index)
{
    // Let this clock elapse even outside the pose update radius.
    // On a return visit a previous delivery is already in the past.
    receipt = FMath::Min(10., receipt + dt);
    V line = rider - feet - Z * (person.rest(person.skull).Z + .093);
    double distance = line.Size();
    if (distance > 64.)
        arrived = false;
    if (distance > 110.)
        return;
    if (dt > 0. && !arrived && distance < 44.)
    {
        arrived = true;
        approach = .0;
    }
    approach = FMath::Min(10., approach + dt);
    const double thanks = smooth(.0, .46, receipt) * smooth(1.73, .67, receipt);
    // When the path brings the player around the back of a post, take
    // the conversation on that side. Reserve the last few degrees for
    // eye contact, instead of cranking the neck through a half turn.
    double goal = FMath::FindDeltaAngleDegrees(facing.Yaw + 180., line.Rotation().Yaw);
    if (fabs(goal) > 172. && fabs(turn) > 90.)
        goal = FMath::Sign(turn) * 178.;
    double engaged = smooth(.038, .791, speaking) * smooth(4.87, 2.53, distance);
    double desired = goal * .931 * engaged;
    turn += FMath::Clamp((desired - turn) * follow(8.73, dt), -337. * dt, 337. * dt);
    const FQuat basis = stance();
    const V local = basis.UnrotateVector(line);
    double receiving = smooth(69., 24., distance);
    double look = receiving * smooth(-.713, .049, local.X / FMath::Max(distance, .01));
    double t = clock * (1. + index * .026) + index * 3.294;
    double yaw = FMath::RadiansToDegrees(atan2(local.Y, local.X));
    double pitch = FMath::RadiansToDegrees(atan2(local.Z, local.Size2D()));
    glance += follow(6.3, dt) * (look * FMath::Clamp(yaw, -48., 48.) - glance);
    lookUp += follow(5.9, dt) * (look * FMath::Clamp(pitch, -16., 33.) - lookUp);
    FQuat gaze = FRotator(lookUp + 1.4 * sin(t * 2.22) - 13. * thanks - 11.4 * offering,
                          glance + 2.67 * sin(t * .94), 4.21 * sin(.767 * t) + 3. * thanks)
                     .Quaternion();
    double wave = receiving * smooth(1.85, 5.7, distance);
    Conversation beat{index,    wave,     approach, thanks,       receipt,
                      speaking, offering, phrase,   passProgress, collected};
    person.neighbour(FTransform(basis, 100. * feet), gaze, t, beat);
}
