#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>
#include <unordered_set>

namespace MitaskaDesktop {
// UI-only placements; never allocate server IDs or alter server pagination.
struct InlineLivePosition {
    std::int64_t originalId = 0; // zero for non-server entries
    std::int64_t sent = 0;
};
struct InlineDeletedPosition {
    std::int64_t originalId = 0;
    std::int64_t sent = 0;
};
struct InlinePlacement {
    std::size_t before = 0;
    std::size_t copy = 0;
};
inline std::vector<InlinePlacement> placeDeletedCopies(
        const std::vector<InlineLivePosition> &live,
        const std::vector<InlineDeletedPosition> &copies,
        bool atTop, bool atBottom) {
    std::vector<InlinePlacement> result;
    std::int64_t first = 0, last = 0;
    for (const auto &row : live) if (row.originalId > 0) {
        if (!first || row.originalId < first) first = row.originalId;
        if (row.originalId > last) last = row.originalId;
    }
    if (!first && !(atTop && atBottom)) return result;
    for (std::size_t i = 0; i != copies.size(); ++i) {
        const auto &copy = copies[i];
        if (copy.originalId <= 0 || copy.sent <= 0) continue;
        if (first && ((!atTop && copy.originalId < first)
                || (!atBottom && copy.originalId > last))) continue;
        if (std::any_of(live.begin(), live.end(), [&](const auto &row) {
                return row.originalId == copy.originalId;
            })) continue;
        const auto before = std::find_if(live.begin(), live.end(), [&](const auto &row) {
            if (row.sent != copy.sent) return row.sent > copy.sent;
            return !row.originalId || row.originalId > copy.originalId;
        });
        result.push_back({std::size_t(before - live.begin()), i});
    }
    std::sort(result.begin(), result.end(), [&](const auto &a, const auto &b) {
        if (a.before != b.before) return a.before < b.before;
        const auto &left = copies[a.copy];
        const auto &right = copies[b.copy];
        return left.sent != right.sent ? left.sent < right.sent
            : left.originalId < right.originalId;
    });
    // Duplicate IDs should never occur in the archive; suppress defensively.
    std::unordered_set<std::int64_t> seen;
    result.erase(std::remove_if(result.begin(), result.end(), [&](const auto &row) {
        const auto id = copies[row.copy].originalId;
        return !seen.insert(id).second;
    }), result.end());
    return result;
}
}
