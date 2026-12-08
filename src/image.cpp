#include "image.hpp"

#include <iomanip>
#include <ostream>
#include <stdexcept>

namespace optics {
namespace {

double lineOpacity(double distance, double halfWidth) {
    return std::clamp(1.0 - distance / halfWidth, 0.0, 1.0);
}

Pixel grid(Vec p, double footprint) {
    const int ix = static_cast<int>(std::floor(p.x / 0.5));
    const int iy = static_cast<int>(std::floor(p.y / 0.5));
    const double major = std::max(lineOpacity(std::abs(std::remainder(p.x, 1.0)), 1.3 * footprint),
                                  lineOpacity(std::abs(std::remainder(p.y, 1.0)), 1.3 * footprint));
    const double minor = std::max(lineOpacity(std::abs(std::remainder(p.x, 0.5)), footprint),
                                  lineOpacity(std::abs(std::remainder(p.y, 0.5)), footprint));
    const double checker = ((ix + iy) % 2 == 0) ? 0.0 : 8.0;
    double r = 18.0 + checker + 23.0 * minor + 23.0 * major;
    double g = 37.0 + checker + 35.0 * minor + 36.0 * major;
    double b = 55.0 + checker + 43.0 * minor + 45.0 * major;
    const double marker = lineOpacity(std::abs(p.x), 2.65 * footprint);
    r += (255.0 - r) * marker;
    g += (174.0 - g) * marker;
    b += (53.0 - b) * marker;
    return 0xff000000u | (static_cast<Pixel>(r) << 16)
                       | (static_cast<Pixel>(g) << 8) | static_cast<Pixel>(b);
}

}

Image::Image() : pixels(width * height) {}

Pixel* Image::row(int y) {
    return pixels.data() + y * width;
}

const Pixel* Image::row(int y) const {
    return pixels.data() + y * width;
}

void fillViews(Views& views, const Scene& scene) {
    const Camera camera = makeCamera(scene.yaw);
    for (int y = 0; y < height; ++y) {
        Pixel* clearRow = views.clear.row(y);
        Pixel* glassRow = views.refracted.row(y);
        for (int x = 0; x < width; ++x) {
            const Vec ray = pixelRay(camera, x, y);
            const double footprint = background / (focal * ray.z * ray.z);
            clearRow[x] = grid(atPlane(camera.origin, ray, background), footprint);
            const auto path = throughPlate(camera.origin, ray, scene);
            glassRow[x] = path ? grid(path->hit, footprint) : 0xff0d1724u;
        }
    }
}

static double markerCenter(const Image& image) {
    const Pixel* center = image.row(height / 2);
    double weightedX = 0.0, total = 0.0;
    for (int x = 0; x < width; ++x) {
        const Pixel pixel = center[x];
        const int r = (pixel >> 16) & 255;
        const int g = (pixel >> 8) & 255;
        const int weight = std::max(0, r - g);
        weightedX += x * weight;
        total += weight;
    }
    if (total == 0.0) throw std::runtime_error("The grid marker is outside the image");
    return weightedX / total;
}

double measuredShift(const Views& views) {
    return markerCenter(views.refracted) - markerCenter(views.clear);
}

void checkModel(std::ostream& output) {
    output << "d,n,yaw,world_shift,lateral_shift,prediction_px,observed_px,error_percent\n";
    output << std::fixed << std::setprecision(6);
    Views views;
    const auto verify = [&views, &output](const Scene& s) {
        const auto p = predict(s);
        fillViews(views, s);
        const double observed = measuredShift(views);
        const Camera c = makeCamera(s.yaw);
        const auto ray = throughPlate(c.origin, c.forward, s);
        if (!ray || dot(c.forward - ray->outgoing, c.forward - ray->outgoing) > 1e-18
                 || std::abs(ray->hit.x + p.worldShift) > 1e-9
                 || std::abs(p.pixelShift - observed) > 0.35) {
            throw std::runtime_error("The analytical and rendered results disagree");
        }
        const double error = std::abs(p.pixelShift) > 1e-8
            ? 100.0 * std::abs(p.pixelShift - observed) / std::abs(p.pixelShift) : 0.0;
        output << s.thickness << ',' << s.index << ',' << s.yaw << ','
                  << p.worldShift << ',' << p.lateralShift << ','
                  << p.pixelShift << ',' << observed << ',' << error << '\n';
    };
    for (const Scene& preset : presets) verify(preset);
    verify({1.15, 1.60, 0.0});
    verify({1.15, 1.00, 40.0});
    verify({1.15, 1.60, -40.0});
    verify({1.75, 2.00, 50.0});
    const double angle = radians(50.0);
    if (refract({std::sin(angle), 0.0, std::cos(angle)}, {0, 0, -1}, 1.5, 1.0)) {
        throw std::runtime_error("Total internal reflection check failed");
    }
}

}

