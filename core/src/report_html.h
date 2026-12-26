#pragma once

#include "guided_run.h"

#include <string>

namespace chemlab {

// The Session as one HTML file that needs nothing else: answers, grade, readings, notes and
// Safety Score. No true values, and nothing from the Experiment Log beyond what the student wrote.
std::string report_html(const Lab &lab, const GuidedRun &guided, const HazardWatch &hazards);

} // namespace chemlab
