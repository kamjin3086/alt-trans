#pragma once

#include <QString>

// How the installer reports progress: readable text for a terminal, JSON lines
// for the app, which drives the size and progress display.
enum class ModelProgressMode { Text, Json };

// Download the pinned packs, resuming interrupted files and verifying every SHA-256
// before a file is promoted into place. Normal inference never calls this.
void installModels(const QString &root, ModelProgressMode progress = ModelProgressMode::Text);
