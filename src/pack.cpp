#include "pack.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

constexpr int WIDTH_CANDIDATES_MAX = 512;
constexpr double ORDERED_AREA_TOLERANCE = 1.05;

enum class PackMode
{
    ORDERED,
    TIGHT
};

struct Rect
{
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

static bool is_rect_intersecting(const Rect& a, const Rect& b)
{
    return !(b.x >= a.x + a.w || b.x + b.w <= a.x || b.y >= a.y + a.h || b.y + b.h <= a.y);
}

static bool is_rect_contained(const Rect& a, const Rect& b)
{
    return b.x >= a.x && b.y >= a.y && b.x + b.w <= a.x + a.w && b.y + b.h <= a.y + a.h;
}

static void free_rects_split(std::vector<Rect>& freeRects, const Rect& used)
{
    std::vector<Rect> next;
    next.reserve(freeRects.size() * 2);
    for (auto& free : freeRects)
    {
        if (!is_rect_intersecting(free, used))
        {
            next.push_back(free);
            continue;
        }
        if (used.x > free.x)
            next.push_back({free.x, free.y, used.x - free.x, free.h});
        if (used.x + used.w < free.x + free.w)
            next.push_back({used.x + used.w, free.y, free.x + free.w - (used.x + used.w), free.h});
        if (used.y > free.y)
            next.push_back({free.x, free.y, free.w, used.y - free.y});
        if (used.y + used.h < free.y + free.h)
            next.push_back({free.x, used.y + used.h, free.w, free.y + free.h - (used.y + used.h)});
    }
    freeRects = std::move(next);
}

static void free_rects_prune(std::vector<Rect>& freeRects)
{
    for (int i = 0; i < (int)freeRects.size(); ++i)
    {
        if (freeRects[i].w <= 0 || freeRects[i].h <= 0)
        {
            freeRects.erase(freeRects.begin() + i--);
            continue;
        }
        for (int j = i + 1; j < (int)freeRects.size();)
            if (is_rect_contained(freeRects[i], freeRects[j]))
                freeRects.erase(freeRects.begin() + j);
            else if (is_rect_contained(freeRects[j], freeRects[i]))
            {
                freeRects.erase(freeRects.begin() + i--);
                break;
            }
            else
                ++j;
    }
}

// ORDERED places at the topmost, then leftmost, spot that fits.
// Same-sized rects inserted in sequence therefore land in reading order.
// TIGHT places in the spot that leaves the least leftover space.
static bool rect_insert(std::vector<Rect>& freeRects, IVec2 size, PackMode mode, Rect& result)
{
    constexpr auto SCORE_NONE = std::pair(std::numeric_limits<int>::max(), std::numeric_limits<int>::max());
    auto bestScore = SCORE_NONE;
    for (auto& free : freeRects)
    {
        if (size.x > free.w || size.y > free.h)
            continue;
        auto gap = IVec2(free.w, free.h) - size;
        auto score = mode == PackMode::ORDERED ? std::pair(free.y, free.x)
                                               : std::pair(std::min(gap.x, gap.y), std::max(gap.x, gap.y));
        if (score >= bestScore)
            continue;
        bestScore = score;
        result = {free.x, free.y, size.x, size.y};
    }
    if (bestScore == SCORE_NONE)
        return false;
    free_rects_split(freeRects, result);
    free_rects_prune(freeRects);
    return true;
}

static bool rects_pack(const std::vector<IVec2>& sizes, PackMode mode, IVec2& packedSize, std::vector<IVec2>& positions)
{
    if (sizes.empty())
        return false;

    IVec2 maxSize{};
    IVec2 sumSize{};
    std::int64_t totalArea = 0;
    for (auto& size : sizes)
    {
        maxSize = vec_max(maxSize, size);
        sumSize += size;
        totalArea += (std::int64_t)size.x * size.y;
    }
    if (maxSize.x <= 0 || maxSize.y <= 0)
        return false;

    int bestSquareDelta = std::numeric_limits<int>::max();
    int bestArea = std::numeric_limits<int>::max();
    int endWidth = std::max(maxSize.x, sumSize.x);
    int step = std::max(1, (endWidth - maxSize.x) / WIDTH_CANDIDATES_MAX);

    for (int width = maxSize.x; width <= endWidth; width += step)
    {
        std::vector<IVec2> candidate(sizes.size());
        IVec2 used{};
        bool isValid = false;
        for (int height = std::max(maxSize.y, (int)std::ceil((double)totalArea / width));
             height <= sumSize.y && !isValid; ++height)
        {
            std::vector<Rect> freeRects{{0, 0, width, height}};
            used = {};
            isValid = true;
            for (int i = 0; i < (int)sizes.size() && isValid; ++i)
            {
                Rect rect = {};
                isValid = rect_insert(freeRects, sizes[i], mode, rect);
                candidate[i] = {rect.x, rect.y};
                used = vec_max(used, IVec2(rect.x + rect.w, rect.y + rect.h));
            }
        }
        if (!isValid)
            continue;

        int area = used.x * used.y;
        int squareDelta = std::abs(used.x - used.y);
        if (squareDelta > bestSquareDelta || (squareDelta == bestSquareDelta && area >= bestArea))
            continue;
        bestSquareDelta = squareDelta;
        bestArea = area;
        packedSize = used;
        positions = std::move(candidate);
        if (bestArea == totalArea && bestSquareDelta == 0)
            break;
    }

    return bestArea != std::numeric_limits<int>::max();
}

// Keeps the ordered layout unless the tight one is smaller by more than the tolerance.
bool rects_pack(const std::vector<IVec2>& sizes, IVec2& packedSize, std::vector<IVec2>& positions)
{
    IVec2 tightSize{};
    std::vector<IVec2> tightPositions{};
    auto isOrdered = rects_pack(sizes, PackMode::ORDERED, packedSize, positions);
    auto isTight = rects_pack(sizes, PackMode::TIGHT, tightSize, tightPositions);

    if (isTight && (!isOrdered || (double)tightSize.x * tightSize.y * ORDERED_AREA_TOLERANCE <
                                      (double)packedSize.x * packedSize.y))
    {
        packedSize = tightSize;
        positions = std::move(tightPositions);
    }
    return isOrdered || isTight;
}
