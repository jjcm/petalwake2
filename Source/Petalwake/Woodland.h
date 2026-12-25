#pragma once
#include "SpringGeometry.h"

struct FValley;
namespace Spring
{
void oldGrowth(FValley &valley);
}
namespace Workshop
{
struct Site;
struct TimberCourse
{
    Spring::V at;
    double radius, nearEdge, farEdge;
};
void snowOnTimber(Site &place, const TimberCourse (&row)[5], Spring::V direction);
void woodlot(Site &site, Spring::V start, double span, double width);
bool stackTimber(Site &site, Spring::V start, double length);
void weather(Site &site, Spring::V foot, Spring::V axis, double along, double across, bool bark);
} // namespace Workshop
