#pragma once

#include <QColor>

class QImage;

// The "main colour" of a cover: used for the island's outline, equalizer and highlights.
// Picks the most noticeable hue and fits it to the dark UI (not too dark and not white).
// An empty image gives an invalid colour.
QColor dominantColor(const QImage &image);
