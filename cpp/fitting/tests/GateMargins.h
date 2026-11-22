#pragma once
// Threshold-distance diagnostics for the motion acceptance gates (2026-11-22). Reporting only: nothing here changes a
// limit, a waiver or a PASS/FAIL outcome; the tests still decide with their own Limits / SareeLimits comparisons.
//
// For each gated metric of a row: value, limit, absolute margin (limit - value; negative = over the limit), relative
// margin (margin / limit), the metric's own status (PASS, FAIL, or WAIVED when a documented known limitation waives
// exactly this metric), the time of the worst frame, and where it was measured when known.
//
// NEAR_LIMIT is an extra flag, never a replacement for the outcome: a row that passes stays PASS and is printed as
// PASS_NEAR_LIMIT; a row that fails stays FAIL (FAIL_NEAR_LIMIT). A metric is near its limit when |margin| is smaller
// than that metric's numerical sensitivity band: the 90th percentile of the per-row range (max - min) of the metric
// over five builds that differ ONLY in floating-point rounding (identical physics: the attribution variants of
// SHARED_SOLVER_REGRESSION_ATTRIBUTION.md section 4), measured on shorts, boxer shorts and briefs, 66 rows, both modes
// (docs/engineering/GPU_CPU_SOLVER_VERIFICATION.md section 4). A metric without such a measurement has no band and is
// printed with near_limit=unknown.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace clo3d::test {

struct SensitivityBand {
    // 90th percentile of the per-row range over the rounding ensemble (see above). Units as the metric.
    static constexpr double stretchP95 = 0.015;          // strain
    static constexpr double penetrationFraction = 0.0054; // fraction of particles
    static constexpr double depth = 0.00325;             // m
    static constexpr double seamGap = 0.00121;           // m
};

struct GateMetric {
    const char* name;
    double value;
    double limit;
    bool waived;
    float timeSeconds;      // worst frame; < 0 if not recorded
    double band;            // numerical sensitivity band; <= 0 if unknown
    std::string region;     // empty if unknown
};

// Prints one GATE line per metric and one GATE_ROW line. `outcome` is the test's own decision for the row (with its
// waivers); `gated` is false for reported-only rows (Interactive).
inline void printGateMargins(const char* tag, const std::string& clip, const std::vector<GateMetric>& metrics, bool gated, bool outcome) {
    bool near = false, nearUnknown = false;
    for (const GateMetric& m : metrics) {
        const double margin = m.limit - m.value;
        const bool pass = m.value <= m.limit;   // the same comparison as Limits::within / SareeLimits::within
        const char* status = m.waived ? "WAIVED" : pass ? "PASS" : "FAIL";
        std::string nearText = "unknown";
        if (m.band > 0.0) {
            const bool n = std::fabs(margin) < m.band;
            nearText = n ? "1" : "0";
            if (n && !m.waived) near = true;
        } else if (!m.waived) {
            nearUnknown = true;
        }
        std::printf("GATE %s clip=\"%s\" metric=%s value=%.6g limit=%.6g abs_margin=%+.6g rel_margin=%+.4f status=%s band=%.4g near_limit=%s",
                    tag, clip.c_str(), m.name, m.value, m.limit, margin, m.limit != 0.0 ? margin / m.limit : 0.0, status, m.band > 0.0 ? m.band : 0.0,
                    nearText.c_str());
        if (m.timeSeconds >= 0.0f) std::printf(" time_s=%.3f", m.timeSeconds);
        if (!m.region.empty()) std::printf(" region=%s", m.region.c_str());
        std::printf("\n");
    }
    const char* cls = outcome ? (near ? "PASS_NEAR_LIMIT" : "PASS") : (near ? "FAIL_NEAR_LIMIT" : "FAIL");
    std::printf("GATE_ROW %s clip=\"%s\" gated=%d outcome=%s class=%s%s\n", tag, clip.c_str(), gated ? 1 : 0, outcome ? "PASS" : "FAIL", cls,
                nearUnknown ? " (metrics without a sensitivity band not assessed)" : "");
    std::fflush(stdout);
}

} // namespace clo3d::test
