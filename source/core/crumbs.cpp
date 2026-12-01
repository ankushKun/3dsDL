#include "crumbs.hpp"

namespace crumbs {

std::vector<int> fold(const std::vector<float> &widths, float separator,
                      float mark, float room)
{
    const int count = static_cast<int>(widths.size());
    std::vector<int> all;
    float total = 0;
    for (int index = 0; index < count; ++index) {
        all.push_back(index);
        total += widths[index] + (index > 0 ? separator : 0);
    }
    if (count <= 2 || total <= room) {
        return all;
    }
    // The first, the fold and the last, then parts back from the last.
    float used = widths.front() + mark + widths.back() + 2 * separator;
    int firstKept = count - 1;
    while (firstKept - 1 > 0 &&
           used + widths[firstKept - 1] + separator <= room) {
        --firstKept;
        used += widths[firstKept] + separator;
    }
    // One part no wider than the fold shows in its place.
    if (firstKept == 2 && widths[1] <= mark) {
        return all;
    }
    std::vector<int> shown = {0, -1};
    for (int index = firstKept; index < count; ++index) {
        shown.push_back(index);
    }
    return shown;
}

std::vector<int> folded(const std::vector<int> &shown, int count)
{
    std::vector<int> inside;
    for (size_t at = 0; at < shown.size(); ++at) {
        if (shown[at] != -1) {
            continue;
        }
        const int from = at > 0 ? shown[at - 1] + 1 : 0;
        const int to = at + 1 < shown.size() ? shown[at + 1] : count;
        for (int index = from; index < to; ++index) {
            inside.push_back(index);
        }
    }
    return inside;
}

} // namespace crumbs
