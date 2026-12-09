#pragma once
#include <kernel/xdm.h>
namespace IOSTouch {
  void DrawOverlay();
    void SetCustomizeMode(bool enabled);
    bool IsCustomizeMode();
    void ResetCustomLayout();
  void MergeInput(XAMINPUT_GAMEPAD& pad);
  bool IsActive();
  void NotifyOnFootCamera();
}
