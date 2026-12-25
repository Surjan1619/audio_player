#pragma once

#include <QPainterPath>

// Vector icons for the island, drawn with QPainter: no QML and no SVG library needed.
// The shapes come from Material Icons (Google, Apache 2.0 licence), on a 24×24 canvas.
enum class Icon { Play, Pause, Previous, Next, Shuffle, Repeat, RepeatOne, Speaker, Volume, Muted, Music, Heart, HeartOutline, Queue,
                  Moon, Check, Open };

const QPainterPath &iconPath(Icon icon);

// Parses the subset of SVG path data these icons use: M L H V C S Z (absolute and relative).
QPainterPath pathFromSvg(const char *data);
