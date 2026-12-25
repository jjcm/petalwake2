// A gnarled fruit tree at the edge of the lane, its weight leaning over
// the old fence. All levels use the same forks and leaf-cluster centres.
void espalier(Geo &g, int level)
{
    using Branch = Sapling::Bough;
    C bark = dye(0x7b5437);
    auto limb = [&](Branch b, double root, double tip) {
        if (level == 2 && root < .034)
            return;
        int start = g.p.Num();
        Sapling::limb(g, b, bark, root, tip,
                      FMath::Max(2, int((root > .15    ? 24.
                                         : root > .075 ? 13.
                                                       : 8.) /
                                        (1 + level))),
                      root > .15    ? 21 - 6 * level
                      : root > .072 ? 12 - 3 * level
                                    : 6 - level);
        for (int i = start; i < g.p.Num(); i++)
        {
            g.uv[i].Y *= .219;
            g.uv[i].Y -= 2.13;
            g.c[i].A *= .021 + .374 * smooth(.161, .019, root);
        }
    };
    Branch bole{{.0, .0, -.27}, {.653, -.17, 1.53}, {-.45, .179, 2.574}, {.47, .653, 4.012}};
    limb(bole, .317, .155);
    for (int i = 0; i < 6; i++)
    {
        V ray = flat(i * 2.397);
        limb({bole.at(.229), ray * .298 + Z * .204, ray * .429 + Z * .151, ray * .884 - Z * .178}, .115, .046);
    }
    for (int arm = 0; arm < 10; arm++)
    {
        FRandomStream random(46781 + arm * 6181);
        auto pick = [&](double a, double b) { return double(random.FRandRange(a, b)); };
        double t = arm == 0 ? .68 : arm == 1 ? .78 : pick(.514, .98);
        V fork = bole.at(t);
        V end = flat(arm * 2.396) * pick(2.38, 3.43) + Z * pick(3.74, 6.03);
        if (arm == 0)
            end = V(4.65, 3.57, 2.913);
        if (arm == 1)
            end = V(2.21, 4.623, 2.743);
        if (arm == 3)
            end = V(3.36, 3.49, 5.72);
        if (arm == 4)
            end = V(.926, .914, 6.152);
        V dir = (end - fork).GetSafeNormal();
        V cross = (Z ^ dir).GetSafeNormal();
        Branch shoot{fork, FMath::Lerp(fork, end, .282) + Z * .798 + cross * pick(-.64, .58),
                     FMath::Lerp(fork, end, .715) + Z * pick(-.09, .834) - cross * .182, end};
        limb(shoot, .151 - .005 * arm, .028);
        for (int j = 0; j < 12; j++)
        {
            double f = .13 + .84 * (j + pick(0., .94)) / 12.;
            V stem = shoot.at(f);
            V off = cross * (j % 2 ? -1. : 1.) * pick(.42, 1.407) + Z * pick(-.454, .863) + dir * .41;
            if (arm <= 1)
                off.Z -= .123;
            Branch twig{stem, stem + off * .387 + Z * .337, stem + off * .767 + cross * .213, stem + off};
            if (level != 2)
                limb(twig, .032, .006);
            C green = blend(C(.26, .477, .097), C(.967, 1., .437), pick(.144, .91));
            for (int k = 0; k < 9; k++)
            {
                double where = .241 + .789 * (k + pick(0., .596)) / 9.;
                double angle = j + k * 2.409;
                V root = twig.at(where);
                V ray = (flat(angle) + off * .592 + Z * pick(-.921, .803)).GetSafeNormal();
                V n = (ray * .417 + Z * .712).GetSafeNormal();
                V right = ((Z ^ ray) + Z * pick(-.76, .71)).GetSafeNormal();
                double span = pick(.363, .617);
                V tip = root + ray * span;
                double torsion = pick(-1.38, 1.38);
                double sun = pick(.857, 1.364);
                V bud = tip + right * pick(-.139, .167);
                if (level == 2 && k % 3)
                    continue;
                C low = tint(green, sun * .587, .33);
                C bright = tint(green, sun, .73);
                if (level == 2)
                    leafFan(g, 2, root - ray * .24, tip + ray * .256, right * .576, low, bright, n);
                else
                {
                    Sapling::leaflet(g, 10, root, tip, right * span * .526, n, low, bright, torsion);
                    if (level == 0 && k % 3)
                    {
                        V axis = (right ^ ray).GetSafeNormal();
                        Sapling::leaflet(g, 10, FMath::Lerp(root, tip, .406), bud + ray * .187, axis * .142, n,
                                         tint(green, .783, .51), bright, 1.17);
                    }
                }
            }
        }
    }
}

void orchard(FValley &world)
{
    TArray<Geo> levels;
    levels.SetNum(3);
    for (int i = 0; i < 3; i++)
        espalier(levels[i], i);
    UStaticMesh *model = world.prototype(levels, {1., .231f, .053f}, TEXT("Canopy"));
    auto *trees = world.instances(model, true, 296);
    trees->SetWorldPositionOffsetDisableDistance(10700);
    for (int site : {0, 4})
    {
        auto &door = world.homes.posts[site];
        V p = world.route[site].pos +
              door.facing.RotateVector(site == 4 ? V(-12.661, -13.912, 0.) : V(-12.37, 13.61, 0.));
        p.Z = world.height(p.X, p.Y);
        double size = site == 4 ? 1. : .923;
        auto rot = door.facing + FRotator(0., site == 4 ? 0. : -74., 0.);
        trees->AddInstance(FTransform(rot, p * 100., V(size)), true);
        world.obstacle(p, 2.64 * size, p.Z + 6.54 * size, true);
        world.rootShadow(p, 1.034 * size);
    }
}
