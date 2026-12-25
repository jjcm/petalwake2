#include "Valley.h"
#include "Cataract.h"
#include "Airflow.h"
#include "Applause.h"
#include "Misc/FileHelper.h"

using namespace Spring;

namespace
{
// A celesta-like response, with an independently decaying attack partial.
// All phases derive from the sample clock. Packet boundaries never reset them.
double bell(double t, double pitch)
{
    if (t <= 0 || t > 3.41)
        return 0;
    double p = t * pitch * UE_TWO_PI;
    return smooth(0, .006, t) * (.78 * sin(p) * exp(-3.2 * t) + .23 * sin(p * 2.003) * exp(-7. * t) +
                                 .11 * sin(p * 4.27) * exp(-25. * t));
}

double parcelTone(double t, int count, double channel)
{
    if (!count || t > 3.51)
        return 0;
    const double tune[] = {587.33, 739.99, 880., 1174.66, 1318.51, 1760.};
    double chord = 0;
    for (int j = 0; j < (count == 6 ? 6 : 3); j++)
    {
        double pan = (j % 3 - 1) * .27;
        double at = t - j * .125;
        double hz = tune[j] * (count % 2 ? 1. : .749154);
        chord += bell(at, hz) * (1. + pan * channel) +
                 .17 * bell(at - .176 - .014 * channel, hz * (1. + .0018 * channel));
    }
    return chord * .168;
}

double song(double t, double channel)
{
    // A pair of birds call and answer on opposite banks. Use two independent
    // repeating periods so that the whole soundscape does not loop in unison.
    double value = 0;
    for (int k = 0; k < 2; ++k)
    {
        double local = fmod(t + (k ? 8.4 : .9), k ? 17.71 : 11.47);
        if (local > 1.61)
            continue;
        for (int i = 0; i < 4; ++i)
        {
            double u = local - (.251 * i + .091 * i * i / 4);
            if (u < 0. || u > .303)
                continue;
            double f = (k ? 1931. : 2277.) + (i % 3) * 91.;
            double theta = UE_TWO_PI * (f * u + 524. * u * u - 1730. * u * u * u + 2.91 * sin(u * 32.1));
            value += (1. + channel * (k ? .64 : -.68)) * smooth(0, .046, u) * smooth(.273, .067, u) *
                     (.82 * sin(theta) + .127 * sin(2.013 * theta)) * (.64 + .21 * sin(t * .77));
        }
    }
    return value;
}

// The strike has a fast, bright clapper transient. Two slightly
// detuned suspension modes beat together long after that has faded.
double chapel(double t)
{
    if (t <= 0. || t > 7.)
        return 0;
    double p = t * UE_TWO_PI * 293.66;
    return .049 * smooth(0, .009, t) * smooth(7., 6., t) *
           ((sin(p) + .32 * sin(1.0047 * p) + .69 * sin(p * .501)) * exp(-1.14 * t) +
            (.377 * sin(p * 1.202) + .22 * sin(p * 1.997)) * exp(-1.967 * t) +
            .147 * sin(p * 3.01) * exp(-7. * t));
}

double gullCall(double t)
{
    double phase = fmod(t + .72, 14.73), call = 0.;
    if (phase > 1.857)
        return 0;
    for (int j = 0; j < 3; j++)
    {
        double u = phase - (j == 1 ? .83 : j == 2 ? 1.39 : 0.);
        if (u < 0 || u > .634 - j * .129)
            continue;
        // A long rising call followed by two shorter barks.
        double pitch = UE_TWO_PI * ((742. + 62. * j) * u + 521. * u * u - 703. * u * u * u + .34 * sin(49. * u));
        double amplitude = smooth(0, .073, u) * smooth(.634 - j * .129, .116, u);
        call += amplitude * (sin(pitch) + .68 * sin(pitch * 2.001) + .24 * sin(pitch * 3.011));
    }
    return .018 * call;
}

// A bubble is a short, rising resonance. Offset and detune the arrivals
// independently in each ear. Index events by sample time so a packet of
// any length can start inside the returning spray without a phase jump.
double beads(double t, double side)
{
    if (t < .054 || t > 1.72)
        return 0.;
    double value = 0.;
    for (int k = 0; k < 3; ++k)
    {
        double period = .0413 + .0161 * k + .00151 * side;
        double at = t - .054 - k * .038;
        if (at <= 0.)
            continue;
        double j = floor(at / period);
        double u = at - j * period;
        double size = .54 + .41 * sin(98.23 * j + 3.67 * k + side * 3.13);
        double age = u - period * .27 * size;
        if (age <= 0.)
            continue;
        double pitch = (333. + 237. * k) / (.32 + size);
        double phase = UE_TWO_PI * pitch * age * (1. + 4.74 * age);
        double tap = smooth(0., .00071, age) * exp(-age * (297. - 143. * size));
        value += tap * (sin(phase) + .187 * sin(phase * 2.08)) * (1. + .29 * size);
    }
    return value * .067 * smooth(1.72, .167, t);
}

// A duckling's rising whistle and a slightly lower reply. Integrate
// the varying frequencies so no phase discontinuity can enter the mix.
double broodSound(double t, double response)
{
    auto peep = [](double age, double key) {
        if (age <= .0 || age >= .149)
            return .0;
        double voice = age * key + 2917. * age * age - 17208. * age * age * age;
        double x = UE_TWO_PI * voice + .192 * sin(127. * age);
        double breath = smooth(.0, .026, age) * smooth(.149, .057, age);
        return .0101 * breath * (sin(x) + .145 * sin(2. * x + .46));
    };
    double ask = FMath::Fmod(t, 12.876);
    double reply = FMath::Fmod(t, 8.351);
    double young = peep(ask - .854, 2147.) + .783 * peep(ask - 1.118, 2269.) + .723 * peep(ask - 4.319, 2321.) +
                   .736 * peep(reply - 2.678, 1961.) + .692 * peep(reply - 2.89, 1886.) +
                   .714 * peep(reply - 7.186, 2042.);
    if (response >= 1.87)
        return young;
    auto cluck = [](double age, double key) {
        if (age <= .0 || age >= .281)
            return .0;
        const double x = UE_TWO_PI * (age * key - 328. * age * age) + .27 * sin(181. * age);
        double envelope = smooth(.0, .034, age) * smooth(.281, .097, age);
        double reed = .576 * sin(x) + sin(2. * x) + .319 * sin(3. * x) + .569 * sin(4. * x) + .287 * sin(5. * x) +
                      .29 * sin(7. * x);
        return .012 * envelope * reed;
    };
    return .26 * young + cluck(response - .085, 411.) + .744 * cluck(response - .391, 383.) +
           peep(response - .868, 2546.) + .896 * peep(response - 1.103, 2390.) +
           .868 * peep(response - 1.39, 2174.) + young * .74 * smooth(1.46, 1.85, response);
}

struct Ambience
{
    double level[2] = {};
    void place(V delta, V right, double radius, double gain = 1.)
    {
        double strength = smooth(radius, radius * .043, delta.Size()) * gain;
        double direction = (delta.GetSafeNormal() | right) * .68;
        for (int j = 0; j < 2; j++)
            level[j] = FMath::Max(level[j], strength * sqrt(1. + (j ? direction : -direction)));
    }
    void ease(double (&gain)[2]) const
    {
        for (int j = 0; j < 2; j++)
            gain[j] += .000743 * (level[j] - gain[j]);
    }
};
} // namespace

void ValleyAudio::Foley::step(bool board, double pace, double foot, double rug, double powder)
{
    // Keep the previous heel's decay when a run has already planted the
    // other boot. Small pitch variations avoid a metronomic gait.
    SoleStrike &shoe = shoes[steps % UE_ARRAY_COUNT(shoes)];
    shoe.age = 0.;
    shoe.board = board;
    shoe.rug = rug;
    shoe.powder = powder;
    shoe.side = foot > 0. ? .179 : -.179;
    shoe.pitch = .98 + .054 * sin(steps * 2.897) + .11 * shoe.side;
    shoe.force = .461 + .519 * smooth(.32, 4.97, pace);
    ++steps;
}

void ValleyAudio::Foley::impact(double force, bool tumble)
{
    landing = 0.;
    power = .37 + .46 * force + (tumble ? .23 : .0);
    roll = tumble ? 1. : .0;
    contacts = 0;
    lastContact = -1.;
    grit = 0.;
    if (tumble)
        tag = -1.143;
}

// Called by a contact substep. Keep the strongest part of a cluster
// of simultaneous contacts, but never restart an audible decay.
void ValleyAudio::Foley::strike(double time, double force, double pitch, double balance)
{
    if (time - lastContact < .081)
    {
        Turf &pending = hits[(contacts - 1) % UE_ARRAY_COUNT(hits)];
        if (pending.age == .0 && force > pending.force)
            pending = {.0, pitch, force, balance};
        return;
    }
    hits[contacts % UE_ARRAY_COUNT(hits)] = {.0, pitch, force, balance};
    ++contacts;
    lastContact = time;
}

void ValleyAudio::Foley::spring(bool mount)
{
    mounting = mount;
    cloth = 0.;
    if (mount)
        tag = 8.;
}

void ValleyAudio::Foley::call(double delay, double pitch)
{
    mew = -delay;
    phase = 0.;
    voice = pitch;
}

void ValleyAudio::Foley::prepare(const FValley &world, V right, double dt)
{
    const auto &door = world.door;
    const V from = world.pos;
    const double recallAt = door.summonTime();
    if (lastRecall < .0 && recallAt >= .0 && recallAt < .3)
        recall = recallAt;
    lastRecall = recallAt;
    if (recall < 1.3)
    {
        const V bearing = world.hatShape.prior - from;
        const double hatPan = .617 * (bearing | right) / FMath::Max(.9, bearing.Size());
        recallPan += (hatPan - recallPan) * follow(13., dt);
    }
    // An envelope can arrive during another gesture. Trigger once on
    // crossing each marked contact and only if the hands reached one
    // another. A seek or a new delivery resets the time comparison.
    auto applause = [&](int person, PalmStrike &voiceAt, const auto &marks, double start, double fps) {
        if (!world.homes.posts.IsValidIndex(person))
            return;
        const auto &post = world.homes.posts[person];
        const double now = post.receipt;
        const double was = voiceAt.lastReceipt;
        voiceAt.lastReceipt = now;
        if (was >= now || now - was > .21 || now > 3. || post.speaking > .12)
            return;
        const V line = post.feet + Z * 1.25 - from;
        const double range = line.Size();
        if (range > 23. || V::DistSquared(post.person.wristAt[0], post.person.wristAt[1]) > .205 * .205)
            return;
        int k = 0;
        for (double mark : marks)
        {
            const double beat = (mark - start) / fps;
            if (was < beat && now >= beat)
            {
                // The first sample shares the current pose's clock.
                // Subtract the time since contact from the propagation
                // delay, keeping the whole attack on a very late frame.
                voiceAt.time = FMath::Min(.0, now - beat - range / 343.);
                voiceAt.pan = .68 * (line | right) / FMath::Max(1., range);
                voiceAt.pitch = (person == 5 ? .894 : 1.081) * (1. + .049 * sin(k * 4.24 + .36));
                voiceAt.gain = (1. - k * .048 + .081 * cos(2.7 * k)) * smooth(23., 3.4, range) /
                               (1. + .016 * range * range);
            }
            ++k;
        }
    };
    applause(1, bravo, Applause::Bravo, .0, Applause::BravoRate);
    applause(5, snowsun, Applause::Snowsun, Applause::SnowStart, Applause::SnowRate);
    if (door.mode != Travel::Tumble)
        grit = .0;
    // Measure the brushing hand in the local frame, not in world
    // space. Her stride and the slope must not set the sleeve ringing.
    rubbing = .0;
    if (door.mode == Travel::Walking && door.brushing > .0)
    {
        const auto &rig = world.rider;
        const V palm = FMath::Lerp(rig.wristAt[1], rig.fingertip(1, 2), .661);
        const V seam = FMath::ClosestPointOnSegment(palm, rig.shoulder[0], rig.elbowAt[0]);
        const double skirt = smooth(.69, .389, palm.Size()) * smooth(.15, -.064, palm.Z);
        const double sleeve = smooth(.26, .085, V::Dist(palm, seam));
        if (brushing && dt > .0)
        {
            const double speed = V::Dist(palm, lastPalm) / dt;
            rubbing = FMath::Max(skirt, sleeve) * smooth(.26, 1.75, speed) * smooth(.31, .986, door.brushing) *
                      smooth(.173, .532, door.age) * smooth(3.24, 2.797, door.age);
        }
        lastPalm = palm;
        brushing = true;
    }
    else
        brushing = false;
    V delta = door.broom - from;
    tagPan = .748 * (delta.GetSafeNormal2D() | right);
    tagGain = .69 + .31 * smooth(19., 4., delta.Size());
    if (door.stranded() && delta.Size() > 3.7 && tag > 3.61)
        tag = 0.;
    catPan = .42 * ((door.pip.pos - from).GetSafeNormal2D() | right);
    shelter = stove = .0;
    if (door.deck)
    {
        V hearth = door.porch.at({1.661, 7.794, .673}) - from;
        V p = door.porch.local(from);
        shelter = smooth(2.02, 4.301, p.Y);
        stove = smooth(1.14, 3.519, p.Y) * (.184 + .816 * smooth(7.135, .721, hearth.Size()));
        hearthSide = .577 * (hearth.GetSafeNormal2D() | right);
    }
    if (door.pip.petTime > 2.12 && purr < 1.284)
        purr = 1.284;
}

void ValleyAudio::Foley::sample(double (&stereo)[2], const ValleyAudio &air, double dt)
{
    // The same filtered noise as the wind keeps both the ambience and
    // the music sample accurate with or without these foreground voices.
    double centre = .0, brush = .0, bass = .0;
    double stepsTone[2] = {};
    // Leather closes at the heel of the hand first. A softer finger
    // slap follows a few milliseconds later. Share the direct sound
    // between ears, with a short diffuse return from the house.
    auto palms = [&](PalmStrike &strikeAt, double leather) {
        if (strikeAt.time >= .155)
            return;
        const double t = strikeAt.time;
        strikeAt.time += dt;
        if (t < .0)
            return;
        const double cushion = smooth(.0, .0011, t) * exp(-82. * t);
        const double snap = smooth(.004, .0061, t) * exp(-156. * (t - .005));
        const double room = .28 * smooth(.017, .021, t) * exp(-38. * (t - .021)) * smooth(.151, .116, t);
        const double x = t * UE_TWO_PI * strikeAt.pitch;
        const double hollow = sin(x * (343. + 104. * exp(-144. * t))) + .41 * sin(x * 653.);
        const double noise = air.hiss[0] - air.wind[0];
        const double core = .039 * hollow * cushion + (.226 * cushion + leather * snap) * noise +
                            .31 * cushion * (air.wind[0] - air.low[0]);
        for (int ch = 0; ch < 2; ++ch)
        {
            double pan = ch ? strikeAt.pan : -strikeAt.pan;
            const double wall = .192 * room * (air.hiss[ch] - air.body[ch]);
            stepsTone[ch] += strikeAt.gain * ((1. + pan) * core + wall);
        }
    };
    palms(bravo, .211);
    palms(snowsun, .119);
    for (auto &shoe : shoes)
    {
        if (shoe.age >= .346)
            continue;
        double t = shoe.age;
        double pulse = shoe.force * smooth(.0, .0037, t);
        double x = t * shoe.pitch * UE_TWO_PI;
        double heel = pulse * sin(x * (78. + 41. * exp(-43. * t))) * .069 * exp(-31. * t);
        double scrape = .33 * exp(-42. * t) + .69 * smooth(.01, .052, t) * smooth(.192, .067, t);
        if (shoe.board)
            heel += pulse * (1. - .935 * shoe.rug) *
                    (.024 * sin(181. * x) * exp(-17.6 * t) + .016 * sin(341. * x) * exp(-38. * t) +
                     .008 * sin(676. * x) * exp(-78. * t));
        double crystals = 0., yield = 0.;
        if (shoe.powder > 0.)
        {
            // First the heel breaks the granular top layer, then the
            // rest of the sole bears down with a softer squeak.
            const double press = smooth(.013, .081, t) * smooth(.262, .099, t);
            crystals = (.7 * exp(-28. * t) + press) *
                       (.796 + .159 * sin(x * 48.1) + .241 * cos(119.3 * x + .783 * cos(31.24 * x)));
            yield = press * (.0047 * sin(x * (341. - 354. * t) + .39 * sin(x * 17.6)) +
                             .0036 * sin(x * (513. - 682. * t)));
            heel *= 1. - .782 * shoe.powder;
        }
        for (int ch = 0; ch < 2; ++ch)
        {
            double crackle = air.hiss[ch] - air.wind[ch];
            double bed = air.body[ch] - air.low[ch];
            double texture = shoe.board ? .089 * crackle * exp(-86. * t) + .123 * bed * scrape
                                        : (.046 * crackle + .279 * bed) * scrape;
            texture = FMath::Lerp(texture, .047 * bed * scrape, shoe.rug);
            if (shoe.powder > 0.)
                texture = FMath::Lerp(texture, (.046 * crackle + .412 * bed) * crystals + yield, shoe.powder);
            stepsTone[ch] +=
                (heel * (1. - .46 * shoe.rug) + pulse * texture) * (1. + (ch ? 1. : -1.) * shoe.side);
        }
        shoe.age += dt;
    }
    if (landing < 1.33)
    {
        auto thud = [&](double t, double pitch, double energy) {
            if (t <= .0 || t > .489 || energy < .001)
                return;
            double a = energy * power * smooth(.0, .006, t) * exp(-15.8 * t);
            centre += .104 * a * sin(t * UE_TWO_PI * (pitch + 39. * exp(-27. * t)));
            bass += .76 * a;
            brush += .089 * a;
        };
        thud(landing, 68.4, 1. - .195 * roll);
        thud(landing - .118, 81., .39 * (1. - roll));
        landing += dt;
    }
    for (auto &hit : hits)
    {
        if (hit.age >= .317)
            continue;
        const double t = hit.age;
        const double envelope = hit.force * power * smooth(.0, .004, t) * exp(-18.1 * t) * smooth(.317, .249, t);
        const double knock = sin(t * UE_TWO_PI * (hit.pitch + 38. * exp(-27. * t)));
        for (int ear = 0; ear < 2; ++ear)
        {
            const double grass = .062 * (air.hiss[ear] - air.wind[ear]);
            const double earth = .567 * (air.body[ear] - air.low[ear]);
            stepsTone[ear] += envelope * (1. + (ear ? hit.pan : -hit.pan)) * (.082 * knock + grass + earth);
        }
        hit.age += dt;
    }
    glide += (grit - glide) * (grit > glide ? .00147 : .000397);
    swish += (rubbing - swish) * (rubbing > swish ? .00142 : .000513);
    brush += glide * .063 + swish * .080;
    bass += glide * .123;
    if (cloth < 1.74)
    {
        double f = mounting ? cloth - .177 : cloth;
        double billow = smooth(.0, .167, f) * smooth(.61, .174, f);
        brush += .043 * billow;
        bass += .192 * billow;
        centre += .015 * billow * sin(UE_TWO_PI * f * (mounting ? 177. + 183. * f : 300. - 109. * f));
        if (mounting)
            centre += .036 * bell(f - .291, 880.) + .027 * bell(f - .413, 1318.51);
        cloth += dt;
    }
    if (recall < 2.61)
    {
        // The rising notes pass from the loose hat into the catching
        // hand. Leave room after the last one for the felt to settle.
        const double sweep = smooth(.0, .281, recall) * smooth(.634, .411, recall);
        const double note = .018 * bell(recall - .061, 659.255) + .022 * bell(recall - .278, 987.767) +
                            .026 * bell(recall - .596, 1318.51);
        const double airNote = .005 * sweep * sin(UE_TWO_PI * recall * (251. + 371. * recall));
        for (int ear = 0; ear < 2; ++ear)
            stepsTone[ear] += (note + airNote) * (1. + (ear ? recallPan : -recallPan));
        brush += .026 * sweep + .017 * smooth(1.01, 1.21, recall) * smooth(1.414, 1.237, recall);
        recall += dt;
    }
    if (gift < 2.68)
    {
        centre += .057 * bell(gift - .188, 659.255) + .062 * bell(gift - .454, 987.767) +
                  .037 * bell(gift - .677, 1174.66);
        double t = gift - .656;
        brush += .064 * smooth(.0, .052, t) * smooth(.253, .091, t);
        gift += dt;
    }
    double kitten = .0;
    if (mew < .638)
    {
        // A voiced, rising question with a changing vowel. Integrate
        // the pitch contour so neither turn introduces a phase jump.
        if (mew > .0)
        {
            double t = mew;
            double vowel = smooth(.093, .379, t);
            double hz = 597. + 187. * smooth(.0, .148, t) - 289. * smooth(.148, .554, t) + 9.6 * sin(53. * t) +
                        4.3 * sin(101. * t);
            phase += dt * UE_TWO_PI * hz * voice;
            double envelope = smooth(.0, .069, t) * smooth(.6, .251, t) * (.887 + .113 * sin(27. * t));
            double harmonic = .58 * sin(phase) + (.37 + .29 * vowel) * sin(2. * phase) +
                              (.394 - .269 * vowel) * sin(3. * phase + .67) + .134 * sin(4. * phase) +
                              .062 * sin(6. * phase + .21);
            kitten += .043 * envelope * harmonic;
            brush += .006 * envelope;
        }
        mew += dt;
    }
    if (purr < 1.94)
    {
        double cycle = UE_TWO_PI * 25.2 * purr + 1.08 * sin(6.64 * purr);
        double breath = .53 + .47 * FMath::Square(sin(.41 + 4.13 * purr));
        double envelope = smooth(.0, .176, purr) * smooth(1.898, 1.284, purr) * breath;
        double rasp = FMath::Square(.5 + .5 * sin(cycle));
        kitten += .024 * envelope * rasp * (sin(3. * cycle) + .496 * sin(4. * cycle));
        bass += .137 * envelope * rasp;
        purr += dt;
    }
    double brass = .0;
    if (tag < 4.)
    {
        brass = tagGain * (.062 * bell(tag, 1318.51) + .038 * bell(tag - .144, 1760.));
        tag += dt;
    }
    inside += .000614 * (shelter - inside);
    heat += .000431 * (stove - heat);
    hearthPan += .000976 * (hearthSide - hearthPan);
    double flame = .0, spit = .0;
    if (heat > .00001)
    {
        // Dry wood releases little paired clusters as gas pockets
        // open. The stove body rings for a few milliseconds afterwards.
        pop -= dt;
        if (pop <= .0)
        {
            pop = coals.FRand() < .37 ? coals.FRandRange(.012, .061) : coals.FRandRange(.084, .479);
            popAge = .0;
            popPitch = coals.FRandRange(486., 1982.);
            popGain = .013 + .067 * FMath::Square(coals.FRand());
        }
        if (popAge < .073)
        {
            double phaseAt = UE_TWO_PI * popPitch * popAge;
            double snap = sin(phaseAt * 1.833) * exp(-869. * popAge);
            spit = popGain *
                   ((air.hiss[0] * .69 + snap) * exp(-168. * popAge) + .363 * sin(phaseAt) * exp(-224. * popAge));
            popAge += dt;
        }
        ember += .00021 * (air.body[0] - ember);
        flame = .743 + .127 * sin(air.seconds * 5.66) + .112 * sin(air.seconds * 12.8) +
                FMath::Clamp(ember * 36., -.25, .53);
    }
    for (int ch = 0; ch < 2; ++ch)
    {
        double ear = ch ? 1. : -1.;
        if (heat > .00001)
        {
            double glow = .347 * air.low[ch] + .078 * (air.whistle[ch] - air.low[ch]);
            double ash = .0184 * (air.hiss[ch] - air.body[ch]) + .031 * air.wind[ch];
            stereo[ch] =
                (1. - .681 * inside) * stereo[ch] + heat * (1. + ear * hearthPan) * (spit + (glow + ash) * flame);
        }
        stereo[ch] += stepsTone[ch] + centre + brush * (air.hiss[ch] - air.wind[ch]) +
                      bass * (air.body[ch] - air.low[ch]) + kitten * (1. + ear * catPan) +
                      brass * (1. + ear * tagPan);
    }
}

void ArchEcho::reflect(double (&stereo)[2], double position, double width, double cover)
{
    // Approximate each wall with a moving image of the source. Getting
    // closer reduces the sound's round trip distance and raises its pitch.
    // Band-limit the returns and exchange a little energy between flanks.
    if (cover <= 0. && inside < .0001)
    {
        if (!history.IsEmpty())
            *this = ArchEcho{};
        return;
    }
    constexpr int mask = Size - 1;
    constexpr double travel = 2. * ValleyAudio::SampleRate / 343.;
    if (history.IsEmpty())
    {
        history.SetNumZeroed(2 * Size);
        azimuth = width;
        delay[0] = travel * (22.6 + position);
        delay[1] = travel * (24.1 - position);
    }
    inside += (cover - inside) * (cover > inside ? .000663 : .000201);
    azimuth += .000681 * (width - azimuth);
    double bounce[2];
    for (int j = 0; j < 2; j++)
    {
        const double distance = j ? 24.1 - position : 22.6 + position;
        delay[j] += FMath::Clamp((travel * distance - delay[j]) * .000923, -.35, .35);
        int whole = int(delay[j]);
        double f = delay[j] - whole;
        const float *line = history.GetData() + j * Size;
        double reflection =
            FMath::Lerp(double(line[(cursor - whole) & mask]), double(line[(cursor - whole - 1) & mask]), f);
        double scatter = line[(cursor - whole - (j ? 1649 : 1063)) & mask];
        colour[j] += .156 * (reflection + .48 * scatter - colour[j]);
        rumble[j] += .018 * (colour[j] - rumble[j]);
        bounce[j] = (.393 * colour[j] + .422 * rumble[j]) * (1.29 - .0124 * distance);
    }
    const double dry[] = {stereo[0], stereo[1]};
    for (int j = 0; j < 2; j++)
    {
        double a = .5 + (j ? 1. : -1.) * .427 * azimuth;
        double early = FMath::Lerp(bounce[0], bounce[1], a);
        // The returns stay on their respective walls while the listener
        // orbits the rider. Rotate the outgoing send in the same basis.
        double send = FMath::Lerp(dry[0], dry[1], a);
        history[j * Size + cursor] = float(send + inside * (.263 * colour[1 - j] - .132 * colour[j]));
        stereo[j] += inside * (1.127 * early - .238 * stereo[j] + .184 * rumble[j]);
    }
    cursor = (cursor + 1) & mask;
}

void FValley::mix(double dt)
{
    auto &v = audio;
    if (!air && !v.render)
        return;
    constexpr int rate = ValleyAudio::SampleRate;
    int count =
        v.render ? FMath::RoundToInt(dt * rate) : FMath::Max(0, 4608 - air->GetAvailableAudioByteCount() / 4);
    if (target != v.delivered)
    {
        v.delivered = target;
        v.chime = target ? 0 : 100.;
    }
    if (count <= 0)
        return;
    TArray<int16> packet;
    packet.SetNumUninitialized(count * 2);

    // Use the closest wet point, including the side of the broom it passes.
    const V lateral = cam->GetActorRightVector();
    const bool foley = v.hearFoley && door.orders.active && !reading;
    if (foley)
        v.foley.prepare(*this, lateral, dt);
    const V stone = arch.local(pos);
    const double shelter =
        smooth(56., 8., fabs(stone.Y)) * smooth(28., 17., fabs(stone.X - 1.)) * smooth(43., 29., stone.Z);
    const double offset = FMath::Clamp(stone.X - 1., -19., 19.);
    const double across = lateral | arch.across;
    double proximity = 0, pan = 0, stream = 0;
    auto soundAt = [&](V p) {
        double h = water(p.X, p.Y);
        if (h < height(p.X, p.Y))
            return;
        V delta = V(p.X, p.Y, h) - pos;
        double strength = smooth(h > 1 ? 58. : 85., 0, delta.Length());
        if (strength > proximity)
        {
            proximity = strength;
            pan = .82 * (delta.GetSafeNormal() | lateral);
            stream = smooth(.06, .91, h);
        }
    };
    soundAt(pos);
    if (!onWater)
        for (int k = 0; k < 11; k++)
        {
            V d = flat(UE_TWO_PI * k / 11);
            for (double r : {8., 19., 35., 54., 73.})
                soundAt(pos + d * r);
        }
    Ambience falls, shoal, mill, steeple, brood, dock;
    const auto &family = homes.ducks;
    if (family.near)
    {
        const V hen = family.family[0].at;
        const V duckling = family.family[2].at;
        brood.place(FMath::Lerp(hen, duckling, .643) - pos, lateral, 24.);
        dock.place(homes.mooring - pos, lateral, 17.);
        if (!v.dock.alert && family.alarm > .326 && v.dock.startleTime > 3.144)
        {
            v.dock.alert = true;
            v.dock.startleTime = .0;
        }
        else if (family.alarm < .059)
            v.dock.alert = false;
    }
    else
        v.dock.alert = false;
    const bool lake = family.near || v.dock.peep[0] + v.dock.peep[1] + v.dock.hull[0] + v.dock.hull[1] > .0001;
    for (const DropSite &site : torrents)
    {
        V base = site.foot(*this);
        falls.place(base - pos, lateral, 123. * site.scale, FMath::Min(1., site.scale));
    }
    if (homes.sails)
        mill.place(homes.sails->GetComponentLocation() * .01 - pos, lateral, 78.);
    steeple.place(route[2].pos + Z * 10.42 - pos, lateral, 159.);
    for (V cliff : {V(859, 262, 158), V(1168, -151, 109), V(1169, -362, 42), V(1413, 65, 19), V(1095, 139, 75)})
        shoal.place(cliff - pos, lateral, 214.);
    for (V p : homes.seabirds)
        shoal.place(p - pos, lateral, 123., 1.13);
    if (boost > .49 && !v.inRush)
    {
        v.rushAge = 0;
        v.inRush = true;
    }
    if (boost < .073)
        v.inRush = false;
    if (v.bellAge > 37. && (steeple.level[0] + steeple.level[1]) > 1.145)
        v.bellAge = 0;
    const double flight = sat(measuredSpeed / 81.);
    const double meadows = smooth(486., 137., pos.Z) * smooth(99., 1., altitude) * (1. - .87 * proximity);
    const double swoop = FMath::Clamp(-liftSpeed / 86., -1., 1.);
    const double bank = FMath::Clamp(yawRate / 92., -1., 1.);
    const Airflow current(pos, clock);
    const double rustle = FMath::Max(
        meadows * smooth(7., .89, altitude) * (flight + (1. - flight) * .224 * current.gust), branchAir * .879);
    const double wind =
        flight * (1. + .19 * fabs(swoop) + .12 * boost) + .067 * meadows * current.gust * (1. - flight);
    const double spray = FMath::Max(sprayLoad, onWater ? smooth(3., .84, altitude) * flight : 0.);
    const double rush = boost * sat(.31 + flight) * .78;
    const bool scoring = !v.render || v.record;
    if (scoring)
        v.score.prepare(flight, FMath::Max(smooth(16., 206., altitude), smooth(367., 1032., pos.Z)), proximity);
    const double phaseStep = UE_TWO_PI / rate;
    constexpr double step = 1. / rate;
    double fade = v.takeFade;
    for (int i = 0; i < count; i++)
    {
        v.airflow += .00072 * (wind - v.airflow);
        v.veil += .000416 * (moisture - v.veil);
        v.shore[0] += .00041 * (proximity - v.shore[0]);
        v.river += .00041 * (stream - v.river);
        v.wet += .0011 * (spray - v.wet);
        v.pan += .00072 * (pan - v.pan);
        v.magic += .00051 * (rush - v.magic);
        v.turn += .00081 * (bank - v.turn);
        v.land += .00034 * (meadows - v.land);
        v.glide += .00082 * (swoop - v.glide);
        v.flutter += .0011 * (rustle - v.flutter);
        v.chorus += .002 * (fade - v.chorus);
        v.quiet += .00046 * ((reading ? 1. : 0.) - v.quiet);
        falls.ease(v.fall);
        mill.ease(v.rigging);
        shoal.ease(v.gulls);
        steeple.ease(v.belfry);
        const double t = v.seconds;
        const double call = (v.gulls[0] + v.gulls[1] > .001) ? gullCall(t) : 0.;
        const double toll = chapel(v.bellAge) + .416 * chapel(v.bellAge - 1.964);
        // Use the same angular law as the painted mill sails.
        double canvas = 0., wood = 0.;
        if (v.rigging[0] + v.rigging[1] > .001)
        {
            double a = FMath::DegreesToRadians(4. * (26.23 * t + 25.6 + 2.8 * sin(.47 * t)));
            canvas = FMath::Square(.5 + .5 * cos(a));
            v.hinge += phaseStep * (221. + 61. * sin(a) + 14. * cos(37. * t) + 7. * sin(t * 46.17));
            if (v.hinge > UE_TWO_PI)
                v.hinge -= UE_TWO_PI;
            wood =
                .025 * canvas * canvas * (.72 + .28 * sin(t * 21.7)) * (sin(v.hinge) + .31 * sin(v.hinge * 2.));
        }
        double chicks = .0, mooring = .0;
        if (lake)
        {
            brood.ease(v.dock.peep);
            dock.ease(v.dock.hull);
            if (v.dock.peep[0] + v.dock.peep[1] > .0001)
                chicks = broodSound(t, v.dock.startleTime);
            if (v.dock.startleTime < 4.)
                v.dock.startleTime += step;
            if (v.dock.hull[0] + v.dock.hull[1] > .0001)
            {
                // A short creak as the mooring takes the load, then
                // silence until the next long swing of the boat.
                const double tension = smooth(.81, 1., cos(.567 * t + .714 * sin(.422 * t)));
                v.dock.stir += phaseStep * (357. + 91. * sin(.823 * t) + 11. * sin(146. * t));
                if (v.dock.stir > UE_TWO_PI)
                    v.dock.stir -= UE_TWO_PI;
                mooring = .0087 * tension * (.6 + .4 * sin(16.9 * t)) *
                          (sin(v.dock.stir) + .265 * sin(3. * v.dock.stir));
            }
        }
        double release = 0;
        if (v.rushAge < 1.31)
        {
            double u = v.rushAge;
            release = .012 * bell(u, 739.99) + .009 * bell(u - .066, 1108.7);
        }
        const double gust = .84 + .13 * sin(t * 2.34 + .71 * cos(t * 3.5)) + .067 * cos(t * 7.46);
        double slap = 0., spritz = 0.;
        if (v.plungeAge < 1.58)
        {
            // The first displacement is low and short. The aerated sheet
            // and returning droplets sound a little later, in stereo.
            double u = v.plungeAge;
            slap = v.plunge * smooth(0, .013, u) * exp(-9.57 * u);
            spritz = v.plunge * smooth(.023, .097, u) * exp(-3.92 * (u - .093)) *
                     (1. + .22 * sin(67. * u + sin(93. * u)));
        }
        const double surge = .62 + .26 * sin(t * 1.36 + .75 * sin(.52 * t)) + .094 * cos(t * 3.27);
        const double noise = 2. * v.random.FRand() - 1.;
        v.phase += phaseStep * (118. + 75. * v.airflow + 22. * v.glide + .94 * sin(t * 5.4));
        if (v.phase > UE_TWO_PI)
            v.phase -= UE_TWO_PI;
        const double hum = (sin(v.phase) + .27 * sin(v.phase * 2.) + .17 * sin(v.phase * 4.)) * v.magic * .013;
        double stereo[2];
        for (int ch = 0; ch < 2; ++ch)
        {
            const double side = ch ? 1. : -1.;
            const double white = 2. * v.random.FRand() - 1.;
            const double mixNoise = .62 * noise + .58 * white;
            v.low[ch] += .0047 * (mixNoise - v.low[ch]);
            v.body[ch] += (.018 + .024 * v.airflow) * (mixNoise - v.body[ch]);
            v.wind[ch] += (.049 + .044 * v.airflow) * (mixNoise - v.wind[ch]);
            v.hiss[ch] += .263 * (white - v.hiss[ch]);
            v.wash[ch] += .032 * (white - v.wash[ch]);
            v.whistle[ch] += .002 * (v.body[ch] - v.whistle[ch]);
            const double envelope = gust * (1. - .23 * side * v.turn);
            const double airTone = (.13 + .691 * v.airflow) * (v.body[ch] - v.whistle[ch]) +
                                   .967 * v.airflow * v.low[ch] +
                                   (.027 + .193 * v.airflow) * (v.wind[ch] - v.body[ch]);
            const double waterTone =
                (v.hiss[ch] - v.wash[ch]) * (.072 + .061 * v.river) + v.wash[ch] * (.142 + .172 * surge);
            const double sprayTone = (v.hiss[ch] + .19 * (white - v.hiss[ch])) * .101 * v.wet;
            const double leaves = (white - v.hiss[ch]) * .042 * v.flutter * (.8 + .23 * cos(31 * t + side));
            double sprayNoise = .69 * white + .31 * noise;
            v.thunder[ch] += .012 * (sprayNoise - v.thunder[ch]);
            v.surfBass[ch] += .0021 * (v.thunder[ch] - v.surfBass[ch]);
            v.cascadeMid[ch] += .101 * (sprayNoise - v.cascadeMid[ch]);
            const double strike =
                slap * (1.57 * (v.thunder[ch] - v.surfBass[ch]) + .74 * v.cascadeMid[ch] +
                        .107 * sin(UE_TWO_PI * v.plungeAge * (127. - 67. * smooth(0., .212, v.plungeAge))));
            const double drops =
                spritz * (.324 * v.hiss[ch] + .057 * (white - v.hiss[ch])) + beads(v.plungeAge, side) * v.plunge;
            const double torrent = v.fall[ch] * (.789 + .226 * surge) *
                                   (.81 * (v.thunder[ch] - v.surfBass[ch]) + .227 * v.cascadeMid[ch] +
                                    .104 * (v.hiss[ch] - v.cascadeMid[ch]));
            const double sails = v.rigging[ch] * (wood + .218 * canvas * (v.wind[ch] - v.low[ch]));
            const double nearby = toll * v.belfry[ch] + call * v.gulls[ch] + torrent + sails +
                                  chicks * v.dock.peep[ch] + mooring * v.dock.hull[ch];
            const double clothNoise = (v.wind[ch] - v.body[ch]) * .117 * v.airflow *
                                      (.52 + .48 * sin(t * 51. + 1.73 * sin(t * 15.78) + side * .56));
            // Dampen the top of the rush and roll in a low wind surge as
            // the broom enters a cloud. Keep bells and music clear.
            double whoosh = envelope * airTone + clothNoise;
            v.condenser[ch] += .0194 * (whoosh - v.condenser[ch]);
            whoosh += v.veil * (.92 * v.condenser[ch] - .68 * whoosh +
                                .122 * v.airflow * (v.wash[ch] - v.low[ch]) * (.82 + .18 * sin(t * 4.21 + side)));
            stereo[ch] = (1. - .303 * v.score.volume) * whoosh + hum + nearby + release +
                         waterTone * v.shore[0] * (1. + side * v.pan) * (v.river + .84 * surge) + leaves +
                         sprayTone + strike + drops + parcelTone(v.chime, v.delivered, side) +
                         .027 * song(t, side) * v.land;
        }
        if (foley)
            v.foley.sample(stereo, v, step);
        if (shelter > 0. || !v.arch.history.IsEmpty())
            v.arch.reflect(stereo, offset, across, shelter);
        // Paper makes a short, dry double sound on the folds. Duck the
        // bed instead of interrupting the procedural audio queue.
        double fold = 0;
        if (v.foldAge < .29)
        {
            double a = v.foldAge;
            fold = smooth(0., .026, a) * smooth(.29, .096, a) *
                   (.016 + .024 * FMath::Square(cos(31. * a)) + .006 * sin(252. * a + .78 * sin(93. * a)));
        }
        double level = smooth(0, .17, t) * v.chorus;
        // Dip ambience very briefly at a cut. Only recorded samples
        // advance the music so the phrase survives camera warm-ups.
        if (v.render && (v.atInPoint || v.atOutPoint))
            level *=
                (v.atInPoint ? smooth(0., 239., i) : 1.) * (v.atOutPoint ? smooth(0., 239., count - 1 - i) : 1.);
        double quiet = 1. - .915 * v.quiet;
        for (int ch = 0; ch < 2; ++ch)
            stereo[ch] = (stereo[ch] * quiet + fold * (v.hiss[ch] - v.body[ch])) * level;
        if (scoring)
        {
            const double handoff = smooth(0., .051, v.chime) * smooth(2.18, .874, v.chime);
            v.score.next(stereo, quiet * (1. - .473 * handoff));
        }
        for (int ch = 0; ch < 2; ++ch)
            packet[2 * i + ch] = int16(29600. * tanh(stereo[ch] * 1.17));
        v.seconds += step;
        v.foldAge += step;
        v.chime += step;
        v.rushAge += step;
        v.plungeAge += step;
        v.bellAge += step;
    }
    if (air)
        air->QueueAudio(reinterpret_cast<const uint8 *>(packet.GetData()), packet.Num() * sizeof(int16));
    if (v.render && v.record)
        v.samples.Append(packet);
}

void ValleyAudio::save(const FString &filename)
{
    // Opt-in QA records only the samples generated above. Neither the system
    // mixer nor any input device is opened. Apple Silicon PCM is little-endian.
    TArray<uint8> bytes;
    auto id = [&](const char *s) { bytes.Append(reinterpret_cast<const uint8 *>(s), 4); };
    auto dword = [&](uint32 i) { bytes.Append(reinterpret_cast<const uint8 *>(&i), 4); };
    auto word = [&](uint16 i) { bytes.Append(reinterpret_cast<const uint8 *>(&i), 2); };
    int size = samples.Num() * sizeof(int16);
    id("RIFF");
    dword(36 + size);
    id("WAVE");
    id("fmt ");
    dword(16);
    word(1);
    word(2);
    dword(SampleRate);
    dword(SampleRate * 4);
    word(4);
    word(16);
    id("data");
    dword(size);
    bytes.Append(reinterpret_cast<const uint8 *>(samples.GetData()), size);
    if (!FFileHelper::SaveArrayToFile(bytes, *filename))
        UE_LOG(LogTemp, Error, TEXT("Could not save the Petalwake mix"));
}
