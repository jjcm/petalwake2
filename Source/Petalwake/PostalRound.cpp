#include "Doorstep.h"
#include "Valley.h"

using namespace Spring;

void PostalRound::begin(bool story, int destination)
{
    *this = PostalRound{};
    active = story;
    // A study at a later address starts with exactly what that leg needs.
    // The first, second, fourth and sixth stops each require a conversation.
    available = destination == 2 || destination == 4 ? destination + 1 : destination;
    if (destination >= 1)
        signatures |= 1u;
    if (destination >= 2)
        signatures |= 2u;
    if (destination >= 4)
        signatures |= 4u;
    if (destination >= 6)
        signatures |= 8u;
}

int PostalRound::sender(int destination) const
{
    static constexpr int dispatch[] = {PostOffice, 0, 0, 2, 2, 4};
    return destination >= 0 && destination < UE_ARRAY_COUNT(dispatch) ? dispatch[destination] : -1;
}

V PostalRound::person(const FValley &v, int index) const
{
    return index == PostOffice ? v.keeper.feet : v.homes.posts[index].feet;
}

int PostalRound::closest(const FValley &v, double reach) const
{
    int found = -1;
    V feet = v.pos - Z * Doorstep::HipHeight;
    for (int i = 0; i <= PostOffice; ++i)
    {
        V delta = person(v, i) - feet;
        if (delta.SizeSquared() <= reach * reach && fabs(delta.Z) < 1.18)
        {
            found = i;
            reach = delta.Size();
        }
    }
    return found;
}

bool PostalRound::needs(const FValley &v) const
{
    return active && v.route.IsValidIndex(v.target) && !hasMail(v.target);
}

V PostalRound::objective(const FValley &v) const
{
    if (needs(v))
        return person(v, sender(v.target));
    return v.route.IsValidIndex(v.target) ? v.route[v.target].pos : v.door.porch.base;
}

const TCHAR *PostalRound::name(int index) const
{
    static const TCHAR *names[] = {TEXT("Briony"), TEXT("Anja"), TEXT("Oren"), TEXT("Nils"),
                                   TEXT("Rosa"),   TEXT("Kit"),  TEXT("Tilda")};
    return names[index];
}

const TCHAR *PostalRound::place(int index) const
{
    static const TCHAR *roles[] = {TEXT("Bellflower Farm"), TEXT("Kingfisher Lodge"), TEXT("Fir Hollow"),
                                   TEXT("Gull Point"),      TEXT("Saltwind Isle"),    TEXT("Snowcap Chalet"),
                                   TEXT("The balcony post")};
    return roles[index];
}

const TCHAR *PostalRound::item(int destination) const
{
    switch (destination)
    {
    case 0:
        return TEXT("Wildflower seeds");
    case 1:
        return TEXT("Honey and mittens");
    case 3:
        return TEXT("Lighthouse mail and bread");
    case 5:
        return TEXT("A letter from home");
    default:
        return TEXT("");
    }
}

const TCHAR *PostalRound::line(const FValley &v) const
{
    if (needs(v) && speaker == sender(v.target))
    {
        switch (speaker)
        {
        case PostOffice:
            return TEXT(
                "Briony saved a whole field for these seeds.\nWill you take them down to Bellflower Farm?");
        case 0:
            return TEXT("The first honey is for Anja at the lodge.\nThese mittens go on to Oren in Fir Hollow.");
        case 2:
            return TEXT(
                "The lighthouse keeper has a stack of letters.\nAnd the warm loaf is for Rosa on Saltwind Isle.");
        case 4:
            return TEXT(
                "My little brother is up on Snowcap again.\nTake him my letter before the snow comes in.");
        }
    }
    switch (speaker)
    {
    case PostOffice:
        return v.target == v.route.Num()
                   ? TEXT("Every last parcel, and home before tea!\nThere is cream on the step for Pip.")
                   : TEXT("Come in low and slow to land.\nPip hates having to chase a loose broom.");
    case 0:
        return TEXT("See the bare tracks through my wildflowers?\nStay a moment and watch them grow back.");
    case 1:
        return TEXT("There are rainbow falls beyond the lake.\nFollow the river until you feel the spray.");
    case 2:
        return TEXT("The last time I rode a broom, I walked home.\nPine needles in my socks for days.");
    case 3:
        return TEXT("Look for a gap in the stone beyond the cliffs.\nYou can fly right under it at low tide.");
    case 4:
        return TEXT("Kit says the stars come out earlier up there.\nI think he just misses the sea.");
    default:
        return TEXT("That is my sister's handwriting!\nI could spot those little loops from the valley.");
    }
}

void PostalRound::dismiss()
{
    speaker = -1;
    sinceLine = 0.;
}

void PostalRound::speak(FValley &v)
{
    if (!active || v.door.mode != Travel::Walking || exchange < 1.)
        return;
    if (!chatting())
    {
        speaker = closest(v, Doorstep::Reach);
        if (!chatting())
            return;
        sinceLine = 0.;
        // A friendly salute at the counter and a hand on the heart
        // for a new commission. Don't restart a wave on repeated taps.
        if (replying != speaker || replyTime > 5.4)
        {
            replying =
                speaker == PostOffice || speaker == 1 || (needs(v) && speaker == sender(v.target)) || speaker == 4
                    ? speaker
                    : -1;
            replyTime = .0;
        }
        v.legend = v.hide = false;
        v.hintTime = v.notice = 0.;
        v.audio.foldAge = 0.;
        return;
    }
    if (sinceLine < .16)
        return;
    if (needs(v) && speaker == sender(v.target))
        receive(v);
    dismiss();
}

void PostalRound::receive(FValley &v)
{
    transfer = v.target;
    exchange = 0.;
    signatures |= 1u << (transfer == 0 ? 0 : transfer == 1 ? 1 : transfer == 3 ? 2 : 3);
    available = FMath::Min(v.route.Num(), transfer + ((transfer == 1 || transfer == 3) ? 2 : 1));
    v.audio.foldAge = 0.;
    v.audio.foley.gift = 0.;
    v.hint = item(transfer);
    v.hintTime = 2.43;
}

void PostalRound::update(FValley &v, double dt)
{
    if (!active)
        return;
    sinceLine += dt;
    replyTime = FMath::Min(8., replyTime + dt);
    talk += follow(chatting() ? 6.87 : 5.14, dt) * (double(chatting()) - talk);
    exchange += dt / .94;
    if (transfer >= 0 && exchange >= 1.)
    {
        if (!v.simulationOnly && v.homes.recipient != transfer)
            v.homes.packages[transfer]->SetVisibility(false);
        transfer = -1;
    }
    for (int i = 0; i <= PostOffice; ++i)
    {
        PostBox &p = i == PostOffice ? v.keeper : v.homes.posts[i];
        p.offering = i == sender(transfer) ? smooth(0., .181, exchange) * smooth(.59, .286, exchange) : 0.;
        p.passProgress = i == sender(transfer) ? exchange : 2.;
        // Let a gesture finish smoothly if the player accepts a parcel
        // or turns away during a line. Retain the original take on exit.
        if (speaker == i)
        {
            p.phrase = sinceLine;
            p.collected = !(needs(v) && speaker == sender(v.target));
        }
        else
            p.phrase = FMath::Min(10., p.phrase + dt);
        double gesture = speaker == i ? 1. : (i == sender(transfer) ? smooth(.78, .29, exchange) : 0.);
        p.speaking += follow(7.3, dt) * (gesture - p.speaking);
    }
    if (v.route.IsValidIndex(v.target))
        v.dist = V::Dist(v.pos, objective(v));
}

void PostalRound::showParcel(FValley &v) const
{
    if (transfer < 0 || exchange >= 1.)
        return;
    int from = sender(transfer);
    const PostBox &post = from == PostOffice ? v.keeper : v.homes.posts[from];
    // The packets, jar and letter have different bottoms. Let them rest
    // on each palm at the ends of a short, low toss between the two.
    constexpr double bottoms[] = {.252, .226, .19, .183, .283, .183};
    double amount = .446 * smooth(.0, .132, exchange) * smooth(.999, .829, exchange);
    double palm = .018 + amount * bottoms[transfer];
    V letter = post.feet + post.stance().RotateVector(post.person.wristAt[1] + V(.078, -.011, palm));
    V glove = v.door.frame(v).TransformPosition((v.rider.wristAt[1] + V(.078, -.011, palm)) * 100.) * .01;
    V bag = v.pack->GetComponentTransform().TransformPosition(V(-23., 21., 41.)) * .01;
    double send = smooth(.166, .513, exchange);
    double tuck = smooth(.614, .995, exchange);
    V inHand = FMath::Lerp(letter, glove, send);
    V passing = FMath::Lerp(inHand, bag, tuck);
    passing.Z += .113 * sin(UE_PI * send) + .171 * sin(UE_PI * tuck);
    passing += (Z ^ forwardOf(v.yaw)) * (.35 * sin(UE_PI * tuck));
    auto *mesh = v.homes.packages[transfer];
    mesh->SetVisibility(true);
    mesh->SetWorldTransform(FTransform(
        FRotator(4. + 7. * sin(UE_PI * send) + 27. * tuck, v.yaw + send * 48. + tuck * 103., 4. + 11. * tuck),
        passing * 100., V(FMath::Max(.01, amount))));
}
