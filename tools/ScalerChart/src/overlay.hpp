// Draws the report onto an output frame: the row list with pass / fail colours and plots of the grating
// responses and the VT plate onset, in the chart's free areas.
#pragma once
#include "image.hpp"
#include "report.hpp"

namespace sc {

void draw_overlay(const Report& rep, Image& img);

} // namespace sc
