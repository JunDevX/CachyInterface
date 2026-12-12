#pragma once

bool IsAutostartEnabled();
bool ApplyAutostart(bool enabled);
bool SetNativeTaskbarVisible(bool visible, bool secondary = true);
bool IsNativeTaskbarVisible();
int NativeTaskbarThickness();
