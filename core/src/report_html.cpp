#include "report_html.h"

#include <array>
#include <cmath>
#include <cstdio>

namespace chemlab {

namespace {

std::string escape(std::string_view text) {
    std::string safe;
    for (const char c : text) {
        switch (c) {
        case '&': safe += "&amp;"; break;
        case '<': safe += "&lt;"; break;
        case '>': safe += "&gt;"; break;
        case '"': safe += "&quot;"; break;
        case '\'': safe += "&#39;"; break;
        case '\n': safe += "<br>"; break;
        default:
            if (static_cast<unsigned char>(c) >= 0x20) {
                safe += c;
            }
        }
    }
    return safe;
}

// As a student would have written it.
std::string plain(double number) {
    std::array<char, 40> text{};
    std::snprintf(text.data(), text.size(), "%.8g", number);
    return text.data();
}

std::string cell(std::string_view text, const char *attributes = "") {
    return std::string("<td") + attributes + ">" + escape(text) + "</td>";
}

constexpr const char *style = R"(
body{font:16px/1.5 system-ui,sans-serif;color:#1c2430;background:#fff;max-width:46rem;margin:2rem auto;padding:0 1rem}
h1{font-size:1.6rem;margin-bottom:.2rem}h2{font-size:1.15rem;margin-top:2rem;border-bottom:1px solid #c9d1dc}
table{border-collapse:collapse;width:100%}th,td{text-align:left;vertical-align:top;padding:.35rem .6rem .35rem 0;border-bottom:1px solid #e6eaf0}
.n{text-align:right;white-space:nowrap}.big{font-size:1.4rem;font-weight:600}.quiet{color:#59657a}
@media print{body{margin:0;max-width:none}tr{page-break-inside:avoid}}
)";

} // namespace

std::string report_html(const Lab &lab, const GuidedRun &guided, const HazardWatch &hazards) {
    const GuidedExperiment *experiment = guided.experiment();
    const std::string title = experiment != nullptr ? experiment->title : "Sandbox Session";
    std::string page = "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">"
                       "<meta name=\"viewport\" content=\"width=device-width\"><title>" +
                       escape(title) + " - ChemLab report</title><style>" + style +
                       "</style></head><body>\n<h1>" + escape(title) + "</h1>\n";
    page += "<p class=\"quiet\">ChemLab report. Time in the lab: " + clock_text(lab.clock()) +
            " (minutes:seconds).</p>\n";
    if (experiment != nullptr) {
        page += "<p>" + escape(experiment->objective) + "</p>\n<h2>Grade</h2>\n";
        if (guided.is_finished()) {
            page += "<p class=\"big\">" + number_text(guided.total(), 0) + " of 100</p>\n<table>"
                    "<tr><th>Part</th><th class=\"n\">Points</th><th>Comment</th></tr>\n";
            for (const GuidedRun::Part &part : guided.parts()) {
                page += "<tr>" + cell(part.name) +
                        cell(number_text(part.score, 1) + " / " + number_text(part.max, 1),
                             " class=\"n\"") +
                        cell(part.comment) + "</tr>\n";
            }
            page += "</table>\n";
        } else {
            page += "<p>Not graded yet.</p>\n";
        }
        page += "<h2>Answers</h2>\n<table>";
        for (const GuidedAnswer &answer : experiment->answers) {
            const auto value = guided.answer(answer.id);
            page += "<tr>" + cell(answer.prompt) +
                    cell(value ? plain(*value) + " " + answer.unit : "no answer", " class=\"n\"") +
                    "</tr>\n";
        }
        page += "</table>\n";
    }
    page += "<h2>Readings</h2>\n";
    if (guided.readings().empty()) {
        page += "<p>None were written down.</p>\n";
    } else {
        page += "<table><tr><th>Time</th><th>What</th><th class=\"n\">Reading</th></tr>\n";
        for (const GuidedRun::Reading &one : guided.readings()) {
            page += "<tr>" + cell(clock_text(one.time)) + cell(one.label) +
                    cell((one.written.empty() ? plain(one.value) : one.written) + " " + one.unit, " class=\"n\"") + "</tr>\n";
        }
        page += "</table>\n";
    }
    page += "<h2>Notes</h2>\n";
    if (guided.notes().empty()) {
        page += "<p>None were written down.</p>\n";
    } else {
        page += "<table>";
        for (const GuidedRun::Note &one : guided.notes()) {
            page += "<tr>" + cell(clock_text(one.time)) + cell(one.text) + "</tr>\n";
        }
        page += "</table>\n";
    }
    page += "<h2>Safety Score</h2>\n<p class=\"big\">" + number_text(hazards.score(), 1) +
            " of 100</p>\n";
    if (!hazards.deductions().empty()) {
        page += "<table>";
        for (const HazardWatch::Deduction &one : hazards.deductions()) {
            page += "<tr>" + cell(clock_text(one.time)) + cell(one.text) +
                    cell((one.change > 0.0 ? "+" : "") + number_text(one.change, 1),
                         " class=\"n\"") +
                    "</tr>\n";
        }
        page += "</table>\n";
    }
    if (const Record &incident = hazards.incident_report(); !incident.fields().empty()) {
        page += "<h2>Incident Report: " + escape(incident.text("title")) + "</h2>\n<p>" +
                escape(incident.text("what_happened")) + "</p>\n<p>" +
                escape(incident.text("why")) + "</p>\n<p>" +
                escape(incident.text("correct_practice")) + "</p>\n<table>";
        for (const Value &value : std::get<List>(incident.find("timeline")->is)) {
            const Record &line = std::get<Record>(value.is);
            page += "<tr>" + cell(clock_text(line.number("time"))) + cell(line.text("text")) +
                    "</tr>\n";
        }
        page += "</table>\n";
    }
    page += "</body></html>\n";
    return page;
}

} // namespace chemlab
