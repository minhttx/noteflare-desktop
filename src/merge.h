#pragma once

#include <QString>

// Three-way merge for note bodies, line by line. A change made only by one
// side is taken as is; when both sides changed overlapping lines the merge
// refuses rather than guessing, and the app asks the user.
namespace Merge {

// Returns false when the two edits overlap. The text is only meaningful when
// the merge succeeded.
bool text(const QString &base, const QString &mine, const QString &theirs, QString &merged);

} // namespace Merge
