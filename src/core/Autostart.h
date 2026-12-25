#pragma once

// "Start at login": the standard Linux way, a .desktop file in ~/.config/autostart.
namespace autostart {
bool isEnabled();
bool setEnabled(bool enabled);   // false: could not write or remove the file
}
