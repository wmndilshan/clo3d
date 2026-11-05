#pragma once
/**
 * Phase 23 — Exact Geometry Kernel (C++ API Contract)
 * Pillar 1: ExactLine, ExactArc, ExactBezier, ExactSpline
 * Pillar 2: TopologyGraph
 * Pillar 9: NumericalRobustnessLayer
 *
 * NOTE: Full GPU-accelerated implementation is on the production roadmap.
 * The Python cad/ module provides all semantics for testing and AI integration.
 */

#include <glm/glm.hpp>
#include <vector>
#include <optional>
#include <string>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace clo3d::cad {

// ─────────────────────────────────────────────────────────────────────────────
// Numerical Robustness Layer
// ─────────────────────────────────────────────────────────────────────────────

struct NumericalRobustnessLayer {
    static constexpr double BASE_EPS      = 1e-9;
    static constexpr double COLLINEAR_EPS = 1e-7;
    static constexpr double COINCIDENT_EPS = 1e-6;

    static double eps(double scale = 1.0) {
        return BASE_EPS * std::max(1.0, std::abs(scale));
    }

    static bool eq(double a, double b, double scale = 1.0) {
        return std::abs(a - b) <= eps(scale);
    }

    static bool lt(double a, double b, double scale = 1.0) {
        return (b - a) > eps(scale);
    }

    /// Returns +1 (CCW), -1 (CW), 0 (collinear).
    static int orientation(glm::dvec2 o, glm::dvec2 a, glm::dvec2 b) {
        double cross = (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
        double scale = std::max({std::abs(a.x), std::abs(a.y), std::abs(b.x), std::abs(b.y), 1.0});
        if (std::abs(cross) <= COLLINEAR_EPS * scale * scale) return 0;
        return cross > 0 ? 1 : -1;
    }

    static std::optional<double> safe_div(double num, double denom) {
        if (std::abs(denom) <= BASE_EPS) return std::nullopt;
        return num / denom;
    }
};

// ─────────────────────────────────────────────────────────────────────────────
// Intersection Result
// ─────────────────────────────────────────────────────────────────────────────

enum class IntersectionConfidence { EXACT, APPROXIMATE, DEGENERATE, NONE };

struct CurveIntersection {
    std::optional<glm::dvec2> point;
    double t_a = 0.0;
    double t_b = 0.0;
    IntersectionConfidence confidence = IntersectionConfidence::NONE;
    bool is_tangent = false;
};

// ─────────────────────────────────────────────────────────────────────────────
// ExactLine
// ─────────────────────────────────────────────────────────────────────────────

struct ExactLine {
    std::string entity_id;
    glm::dvec2 p0{0.0, 0.0};
    glm::dvec2 p1{1.0, 0.0};

    glm::dvec2 direction() const {
        auto d = p1 - p0;
        double len = glm::length(d);
        return len > NumericalRobustnessLayer::BASE_EPS ? d / len : glm::dvec2(1, 0);
    }

    glm::dvec2 normal() const {
        auto d = direction();
        return {-d.y, d.x};
    }

    double length() const { return glm::distance(p0, p1); }

    glm::dvec2 point_at(double t) const {
        return p0 + (p1 - p0) * t;
    }

    CurveIntersection intersect_line(const ExactLine& other) const;
    std::pair<ExactLine, ExactLine> split_at(double t) const;
    ExactLine offset(double distance) const;
};

// ─────────────────────────────────────────────────────────────────────────────
// ExactArc
// ─────────────────────────────────────────────────────────────────────────────

struct ExactArc {
    std::string entity_id;
    glm::dvec2 center{0.0, 0.0};
    double radius = 1.0;
    double start_angle = 0.0;   // radians
    double end_angle   = M_PI;
    bool ccw = true;

    double sweep() const {
        double s = end_angle - start_angle;
        if (ccw && s < 0) s += 2.0 * M_PI;
        else if (!ccw && s > 0) s -= 2.0 * M_PI;
        return s;
    }

    glm::dvec2 point_at(double t) const {
        double angle = start_angle + sweep() * t;
        return {center.x + radius * std::cos(angle),
                center.y + radius * std::sin(angle)};
    }

    glm::dvec2 start_point() const { return point_at(0.0); }
    glm::dvec2 end_point()   const { return point_at(1.0); }
    double length() const { return std::abs(sweep()) * radius; }

    std::vector<CurveIntersection> intersect_arc(const ExactArc& other) const;
    std::vector<CurveIntersection> intersect_line(const ExactLine& line) const;
    std::pair<ExactArc, ExactArc> split_at(double t) const;
    ExactArc offset(double distance) const;
};

// ─────────────────────────────────────────────────────────────────────────────
// ExactBezier (cubic)
// ─────────────────────────────────────────────────────────────────────────────

struct ExactBezier {
    std::string entity_id;
    glm::dvec2 p0, p1, p2, p3;

    glm::dvec2 point_at(double t) const {
        double u = 1.0 - t;
        return p0*(u*u*u) + p1*(3.0*u*u*t) + p2*(3.0*u*t*t) + p3*(t*t*t);
    }

    glm::dvec2 tangent_at(double t) const {
        double u = 1.0 - t;
        auto d = (p1-p0)*(3.0*u*u) + (p2-p1)*(6.0*u*t) + (p3-p2)*(3.0*t*t);
        double len = glm::length(d);
        return len > NumericalRobustnessLayer::BASE_EPS ? d/len : glm::dvec2(1,0);
    }

    std::pair<ExactBezier, ExactBezier> split_at(double t) const;
    bool validate_g1(const ExactBezier& next) const;
    bool validate_g2(const ExactBezier& next) const;
    ExactBezier trim(double t_start, double t_end) const;
    std::vector<CurveIntersection> intersect_bezier(const ExactBezier& other,
                                                    double tol = 1e-4) const;
    glm::dvec2 start_point() const { return p0; }
    glm::dvec2 end_point()   const { return p3; }
};

// ─────────────────────────────────────────────────────────────────────────────
// ExactSpline (G1-connected sequence of cubic Bezier segments)
// ─────────────────────────────────────────────────────────────────────────────

struct ExactSpline {
    std::string entity_id;
    std::vector<ExactBezier> segments;

    glm::dvec2 point_at(double global_t) const;
    std::vector<std::string> validate_continuity() const;
    double length() const;
};

// ─────────────────────────────────────────────────────────────────────────────
// Topology
// ─────────────────────────────────────────────────────────────────────────────

struct TopoVertex { std::string id; glm::dvec2 position; };
struct TopoEdge {
    std::string id;
    std::string start_vid, end_vid;
    std::vector<std::string> face_ids;
    bool is_seam = false;
};
struct TopoFace {
    std::string id;
    std::vector<std::string> edge_ids;
    bool is_inverted = false;
};

struct TopologyValidationIssue {
    std::string issue_type;
    std::string entity_id;
    std::string description;
};

class TopologyGraph {
public:
    TopoVertex& add_vertex(const glm::dvec2& pos);
    TopoEdge& add_edge(const std::string& sv, const std::string& ev);
    TopoFace& add_face(const std::vector<std::string>& edge_ids);

    int euler_characteristic() const;
    std::vector<TopologyValidationIssue> validate() const;

    size_t vertex_count() const { return vertices_.size(); }
    size_t edge_count()   const { return edges_.size(); }
    size_t face_count()   const { return faces_.size(); }

private:
    std::unordered_map<std::string, TopoVertex> vertices_;
    std::unordered_map<std::string, TopoEdge>   edges_;
    std::unordered_map<std::string, TopoFace>   faces_;
};

// ─────────────────────────────────────────────────────────────────────────────
// Offset Engine
// ─────────────────────────────────────────────────────────────────────────────

enum class JoinStyle { MITER, ROUND, BEVEL };

struct OffsetResult {
    std::vector<ExactLine> line_segments;  // approximation for Bezier offsets
    int self_intersections_removed = 0;
    bool valid = true;
};

class CurveOffsetEngine {
public:
    ExactLine  offset_line(const ExactLine& line, double distance, JoinStyle join = JoinStyle::MITER) const;
    ExactArc   offset_arc(const ExactArc& arc, double distance, JoinStyle join = JoinStyle::ROUND) const;
    OffsetResult offset_bezier(const ExactBezier& bez, double distance,
                               JoinStyle join = JoinStyle::ROUND, int samples = 16) const;
};

} // namespace clo3d::cad
