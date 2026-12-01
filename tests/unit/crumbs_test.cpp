#include "../check.hpp"

#include "crumbs.hpp"

#include <vector>

TEST("crumbs: a path that fits shows every part")
{
    const std::vector<int> shown = crumbs::fold({20, 30, 40}, 10, 15, 200);
    CHECK(shown == std::vector<int>({0, 1, 2}));
    CHECK(crumbs::fold({20}, 10, 15, 5) == std::vector<int>({0}));
    CHECK(crumbs::fold({}, 10, 15, 100).empty());
}

TEST("crumbs: the middle folds away, nearest the last kept longest")
{
    // 20 + 30 + 40 + 50 + 60 with four separators of 10: 240 in all.
    const std::vector<float> widths = {20, 30, 40, 50, 60};
    // SD, the fold, then the last two: 20 + 15 + 50 + 60 + 3 * 10 = 175.
    CHECK(crumbs::fold(widths, 10, 15, 180) == std::vector<int>({0, -1, 3, 4}));
    // Only room for the first, the fold and the last: 20 + 15 + 60 + 20 = 115.
    CHECK(crumbs::fold(widths, 10, 15, 120) == std::vector<int>({0, -1, 4}));
    // Too narrow even for that: the last still shows, squeezed by the caller.
    CHECK(crumbs::fold(widths, 10, 15, 50) == std::vector<int>({0, -1, 4}));
    // The fold never hides just one part that would fit in its place.
    CHECK(crumbs::fold({20, 10, 60}, 10, 15, 105) == std::vector<int>({0, 1, 2}));
}

TEST("crumbs: what the fold holds")
{
    CHECK(crumbs::folded({0, -1, 3, 4}, 5) == std::vector<int>({1, 2}));
    CHECK(crumbs::folded({0, 1, 2}, 3).empty());
}
