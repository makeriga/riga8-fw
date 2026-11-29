#pragma once
// HDMI video mode for HSTX builds: which mode this boot uses, and the
// "Keep this picture?" probe that finds one the display accepts.
//
// The console cannot ask the display what it supports (no DDC on the boards that
// use this), so it asks the person instead, like a PC after a resolution change:
//
//   1. With no mode saved (first boot, or after a firmware update moved
//      FlashParams), or with SELECT held at power-on, the board starts the probe
//      in its current mode and shows "Keep this picture?" with a countdown.
//   2. A button press saves the mode in FlashParams (reboots, then boots
//      normally in that mode from then on).
//   3. No press before the countdown ends: reboot into the next mode
//      (640x480p60 -> 720x480p60 -> 720x576p50 -> 640x480p60 ...). The mode to
//      try travels across the reboot in a watchdog scratch register; a power
//      cycle clears it and the probe starts again from the saved or first mode.
//
// Only on boards that set VIDEO_MODE_PROBE (BoardConfigs.cmake, RIGA-8); the
// others always use HDMI_VIDEO_MODE (640x480p60 unless the build says otherwise).
//
// The mode has to be known before the clocks are set: the 720-wide modes need
// clk_hstx at 135 MHz instead of 126 (FrensHelpers.cpp setClocksAndStartStdio).
#include <stdint.h>

namespace videomode
{
    // Called by setClocksAndStartStdio(): decides this boot's mode and selects it
    // in the video driver. Returns the mode (VIDEO_MODE_*).
    int selectForBoot();

    // True when this boot is a probe step (no mode saved yet, or one in progress).
    bool probing();

    // Call once video and the controller ports are up (after Frens::initAll).
    // Runs the probe when this boot is a probe step, or when SELECT is held on a
    // controller (re-run on another display). Returns at once otherwise; while
    // probing it reboots, into the next mode or after saving this one.
    void runProbe();
} // namespace videomode
