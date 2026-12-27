// Pictures in a change: the old and the new one
#pragma once

#include "core/repository.h"

#include <QImage>

namespace civi {

struct Images {
    // Null if there is none, such as the old one of a new file, or if it cannot be read.
    QImage before;
    QImage after;
    // Size and format, or why there is no picture; empty if there is no such file
    QString beforeInfo;
    QString afterInfo;
    bool isConflict = false; // then these are the version of this branch and the incoming one

    bool isEmpty() const { return before.isNull() && after.isNull(); }
    bool operator==(const Images &) const = default;
};

/// Tells by the name of a file
bool isImage(const QString &path);
Images readImages(const Versions &versions);

} // namespace civi
