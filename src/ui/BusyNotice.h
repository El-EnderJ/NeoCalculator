// SPDX-License-Identifier: GPL-3.0-or-later
// BusyNotice.h — "Calculating…   AC cancels", over the bottom of the screen,
// while something takes longer than LongTask::NOTICE_MS.
//
// It is painted in the middle of a calculation, when the trees and the objects
// of the application may be half changed. So LVGL does not draw anything then:
// the strip is composed here and goes straight to the panel, and at the end
// LVGL draws again what it covered.
#pragma once

#include <lvgl.h>

#include "../math/LongTask.h"

namespace ui::busynotice {

constexpr int HEIGHT = 20;

// The flush function of the display, already running. Gives LongTask its notice.
void install(lv_display_flush_cb_t flush);

// The strip, 320 × HEIGHT pixels of RGB565. True when there was memory for it.
bool compose(uint16_t* pixels);

void stopped();              // "Stopped", for a moment in the status bar

// A calculation that the user asked for and waits for. False when AC or BACK
// stopped it (the status bar says so): the application stays where it was.
template <class Work> bool calculate(Work&& work) {
    numos::LongTask task(numos::LongTask::Kind::Asked);
    if (task.run(work)) return true;
    stopped();
    return false;
}

}  // namespace ui::busynotice
