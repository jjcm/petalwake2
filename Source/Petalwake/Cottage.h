#pragma once
#include "Workshop.h"

namespace Home
{
using namespace Workshop;
C cloth(int pigment);
void daisy(Geo &g, V centre, V facing, V right, double radius, C petals);
void books(Site &s, V left, double length, double height);
void honeyPot(Site &s, V root, double size, int rgb);
void interior(Site &s);
void hearth(Site &s, Porch &porch);
void gifts(Site &s, Porch &porch);
} // namespace Home
