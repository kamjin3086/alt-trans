#pragma once

#include <QString>

// Download the pinned packs atomically file by file. Normal inference never calls this.
void installModels(const QString &root);
