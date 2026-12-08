#include "merge.h"

#include <QStringList>
#include <QVector>

#include <algorithm>
#include <climits>

namespace {

// A replacement of base lines [start, end) with lines. An insertion has
// start == end.
struct Hunk {
    int start = 0;
    int end = 0;
    QStringList lines;
};

// Line diff against a longest-common-subsequence table. Notes are small; the
// cell cap keeps a pathological note from allocating an enormous table, and
// the merge then asks the user instead of guessing.
bool diff(const QStringList &base, const QStringList &other, QVector<Hunk> &hunks) {
    const int n = base.size(), m = other.size();
    if (qint64(n + 1) * qint64(m + 1) > 4000000)
        return false;

    const int width = m + 1;
    QVector<int> lcs((n + 1) * width);
    for (int i = n - 1; i >= 0; --i) {
        for (int j = m - 1; j >= 0; --j) {
            lcs[i * width + j] = base.at(i) == other.at(j)
                ? lcs[(i + 1) * width + j + 1] + 1
                : std::max(lcs[(i + 1) * width + j], lcs[i * width + j + 1]);
        }
    }

    int i = 0, j = 0;
    while (i < n && j < m) {
        if (base.at(i) == other.at(j)) {
            ++i;
            ++j;
            continue;
        }

        const int startI = i, startJ = j;
        // Walk the mismatch run, following the LCS table, until the texts
        // line up again.
        while (i < n && j < m && base.at(i) != other.at(j)) {
            if (lcs[(i + 1) * width + j] >= lcs[i * width + j + 1])
                ++i;
            else
                ++j;
        }
        hunks.append({startI, i, other.mid(startJ, j - startJ)});
    }
    if (i < n)
        hunks.append(Hunk{i, n, {}});
    else if (j < m)
        hunks.append({n, n, other.mid(j)});
    return true;
}

} // namespace

namespace Merge {

bool text(const QString &base, const QString &mine, const QString &theirs, QString &merged) {
    if (mine == theirs) {
        merged = mine;
        return true;
    }
    if (base == mine) {
        merged = theirs;
        return true;
    }
    if (base == theirs) {
        merged = mine;
        return true;
    }

    const QStringList baseLines = base.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    const QStringList mineLines = mine.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    const QStringList theirLines = theirs.split(QLatin1Char('\n'), Qt::KeepEmptyParts);

    QVector<Hunk> ours, others;
    if (!diff(baseLines, mineLines, ours) || !diff(baseLines, theirLines, others))
        return false;

    QStringList out;
    const int size = baseLines.size();
    int i = 0, a = 0, b = 0;
    while (i < size || a < ours.size() || b < others.size()) {
        const Hunk *oursHere = a < ours.size() ? &ours.at(a) : nullptr;
        const Hunk *theirsHere = b < others.size() ? &others.at(b) : nullptr;
        const int next = std::min(oursHere ? oursHere->start : INT_MAX,
                                  theirsHere ? theirsHere->start : INT_MAX);

        if (i < next) {
            for (; i < next; ++i)
                out.append(baseLines.at(i));
            continue;
        }
        // A hunk behind the cursor means it starts inside an earlier change
        // from the other side.
        if (i > next)
            return false;

        const bool mineStarts = oursHere && oursHere->start == i;
        const bool theirsStarts = theirsHere && theirsHere->start == i;
        if (mineStarts && theirsStarts) {
            // The same edit made on both devices is applied once.
            if (oursHere->end == theirsHere->end && oursHere->lines == theirsHere->lines) {
                out.append(oursHere->lines);
                i = oursHere->end;
                ++a;
                ++b;
            } else {
                return false;
            }
        } else if (mineStarts) {
            if (theirsHere && theirsHere->start < oursHere->end)
                return false;
            out.append(oursHere->lines);
            i = oursHere->end;
            ++a;
        } else if (theirsStarts) {
            out.append(theirsHere->lines);
            i = theirsHere->end;
            ++b;
        } else {
            // Both lists are exhausted but base lines remain; copy the tail.
            if (i < size) {
                out.append(baseLines.at(i));
                ++i;
            } else {
                break;
            }
        }
    }

    merged = out.join(QLatin1Char('\n'));
    return true;
}

} // namespace Merge
