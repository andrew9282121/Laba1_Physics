#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace optics {

constexpr int width = 545;
constexpr int height = 331;
constexpr double focal = 390.0;
constexpr double front = 1.0;
constexpr double background = 5.0;
constexpr double pi = 3.14159265358979323846;

struct Vec {
    double x{}, y{}, z{};
    Vec operator+(Vec b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec operator-(Vec b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec operator*(double k) const { return {x * k, y * k, z * k}; }
};

inline double dot(Vec a, Vec b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
inline Vec normalized(Vec a) { return a * (1.0 / std::sqrt(dot(a, a))); }
inline double radians(double degrees) { return degrees * pi / 180.0; }
inline double degrees(double radians) { return radians * 180.0 / pi; }

struct Scene {
    double thickness, index, yaw;
};

constexpr std::array<Scene, 3> presets{{
    {0.50, 1.30, 40.0}, {1.15, 1.30, 40.0}, {1.15, 1.60, 40.0}
}};

struct Camera {
    Vec origin, forward, right;
};

inline Camera makeCamera(double yaw) {
    const double a = radians(yaw);
    return {{-background * std::tan(a), 0.0, 0.0},
            {std::sin(a), 0.0, std::cos(a)}, {std::cos(a), 0.0, -std::sin(a)}};
}

inline Vec pixelRay(const Camera& c, int x, int y) {
    const double u = (x - (width - 1) / 2.0) / focal;
    const double v = ((height - 1) / 2.0 - y) / focal;
    return normalized(c.forward + c.right * u + Vec{0.0, v, 0.0});
}

// The caller supplies a unit normal pointing into the incident medium.
inline std::optional<Vec> refract(Vec incident, Vec normal, double nFrom, double nTo) {
    const double cosine = -dot(incident, normal);
    const Vec tangent = (incident + normal * cosine) * (nFrom / nTo);
    const double normalSquared = 1.0 - dot(tangent, tangent);
    if (normalSquared < -1e-12) return std::nullopt;
    return tangent - normal * std::sqrt(std::max(0.0, normalSquared));
}

inline Vec atPlane(Vec origin, Vec direction, double z) {
    return origin + direction * ((z - origin.z) / direction.z);
}

struct RayPath {
    Vec entry, exit, hit, inside, outgoing;
};

inline std::optional<RayPath> throughPlate(Vec origin, Vec incident, const Scene& s) {
    const Vec normal{0.0, 0.0, -1.0};
    if (incident.z <= 1e-9) return std::nullopt;
    const Vec entry = atPlane(origin, incident, front);
    const auto inside = refract(incident, normal, 1.0, s.index);
    if (!inside || inside->z <= 1e-9) return std::nullopt;
    const Vec exit = atPlane(entry, *inside, front + s.thickness);
    const auto outgoing = refract(*inside, normal, s.index, 1.0);
    if (!outgoing || outgoing->z <= 1e-9) return std::nullopt;
    const Vec hit = atPlane(exit, *outgoing, background);
    return RayPath{entry, exit, hit, *inside, *outgoing};
}

inline double angleToNormal(Vec direction) {
    return degrees(std::atan2(std::hypot(direction.x, direction.y), direction.z));
}

struct Prediction {
    double worldShift, lateralShift, pixelShift;
};

inline Prediction predict(const Scene& s) {
    const double a = radians(s.yaw);
    auto glassAngle = [&s](double incidence) {
        return std::asin(std::sin(incidence) / s.index);
    };
    const double r = glassAngle(a);
    const double dx = s.thickness * (std::tan(a) - std::tan(r));

    // Find the incident angle of the ray that lands on X=0 with glass in place.
    double lo = radians(-85.0);
    double hi = radians(85.0);
    for (int i = 0; i < 60; ++i) {
        const double mid = (lo + hi) / 2.0;
        const double hitX = (background - s.thickness) * std::tan(mid)
                          + s.thickness * std::tan(glassAngle(mid))
                          - background * std::tan(a);
        if (hitX < 0.0) lo = mid;
        else hi = mid;
    }
    const double beta = (lo + hi) / 2.0;
    return {dx, dx * std::cos(a), focal * std::tan(beta - a)};
}

}
