#pragma once

#include <vector>

// A path shown as its parts, such as Files' "SD > 3ds > saves", each one
// tapped to go there.
namespace crumbs {

// Which parts show when they do not all fit in room: the first and the
// last always, then as many as fit next to the last, and the rest folded
// into one mark. widths are the parts' widths, separator the gap between
// two, mark the fold's width. -1 is where the fold goes.
std::vector<int> fold(const std::vector<float> &widths, float separator,
                      float mark, float room);

// The parts a fold holds, in order, out of count.
std::vector<int> folded(const std::vector<int> &shown, int count);

} // namespace crumbs
