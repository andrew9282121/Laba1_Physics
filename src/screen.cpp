#include "screen.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace ui {
namespace {

using namespace optics;
namespace fs = std::filesystem;

constexpr int windowW = 1200;
constexpr int windowH = 675;
constexpr int glyphW = 52;
constexpr int glyphH = 56;
constexpr int pixelBytes = sizeof(Pixel);

constexpr Pixel paper = 0xffffffff;
constexpr Pixel canvas = 0xfff0f0f0;
constexpr Pixel ink = 0xff202020;
constexpr Pixel muted = 0xff535353;
constexpr Pixel outline = 0xffb5b5b5;
constexpr Pixel activeOutline = 0xff666666;
constexpr Pixel activeFill = 0xffdedede;
constexpr Pixel hoverFill = 0xffe9e9e9;
constexpr Pixel glassFill = 0xffe7edf1;
constexpr Pixel teal = 0xff146d66;
constexpr Pixel amber = 0xffad492b;
constexpr Pixel gold = 0xffffae35;

struct Button {
    SDL_Rect bounds;
    Action action;
    std::u32string_view label;
};

constexpr std::array tabs{
    Button{{32, 74, 151, 36}, Action::compare, U"Сетка"},
    Button{{193, 74, 151, 36}, Action::diagram, U"Ход луча"},
    Button{{646, 74, 113, 36}, Action::first, U"Опыт 1"},
    Button{{769, 74, 111, 36}, Action::second, U"Опыт 2"},
    Button{{890, 74, 120, 36}, Action::third, U"Опыт 3"},
    Button{{1020, 74, 148, 36}, Action::normal, U"По нормали"}
};

constexpr std::array adjustments{
    Button{{290, 135, 38, 34}, Action::thinner, U"−"},
    Button{{338, 135, 38, 34}, Action::thicker, U"+"},
    Button{{678, 135, 38, 34}, Action::lowerIndex, U"−"},
    Button{{726, 135, 38, 34}, Action::higherIndex, U"+"},
    Button{{1066, 135, 38, 34}, Action::left, U"←"},
    Button{{1114, 135, 38, 34}, Action::right, U"→"}
};

std::u32string number(double value, int precision = 2) {
    if (std::abs(value) < 0.5 * std::pow(10.0, -precision)) value = 0.0;
    std::ostringstream stream;
    stream << std::fixed << std::setprecision(precision) << value;
    const std::string ascii = stream.str();
    return {ascii.begin(), ascii.end()};
}

void setColor(SDL_Renderer* renderer, Pixel color) {
    SDL_SetRenderDrawColor(renderer, (color >> 16) & 255, (color >> 8) & 255, color & 255, color >> 24);
}

bool contains(SDL_Rect bounds, int x, int y) {
    return x >= bounds.x && x < bounds.x + bounds.w && y >= bounds.y && y < bounds.y + bounds.h;
}

bool sameScene(const Scene& a, const Scene& b) {
    return std::abs(a.thickness - b.thickness) < 1e-9
        && std::abs(a.index - b.index) < 1e-9 && std::abs(a.yaw - b.yaw) < 1e-9;
}

}

void requireSDL(bool success) {
    if (!success) throw std::runtime_error(SDL_GetError());
}

Screen::Screen(bool hidden) {
    window.reset(SDL_CreateWindow("Преломление света", SDL_WINDOWPOS_CENTERED,
                 SDL_WINDOWPOS_CENTERED, windowW, windowH,
                 hidden ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE));
    requireSDL(bool(window));
    if (!hidden) {
        SDL_SetWindowMinimumSize(window.get(), 780, 475);
        renderer.reset(SDL_CreateRenderer(window.get(), -1,
                       SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC));
    }
    if (!renderer) renderer.reset(SDL_CreateRenderer(window.get(), -1, SDL_RENDERER_SOFTWARE));
    requireSDL(bool(renderer));
    requireSDL(SDL_RenderSetLogicalSize(renderer.get(), windowW, windowH) == 0);
    std::unique_ptr<char, decltype(&SDL_free)> base(SDL_GetBasePath(), SDL_free);
    const fs::path assets = base ? fs::u8path(base.get()) : fs::current_path();
    loadFont(assets / "font.bin");
    direct = makeTexture(width, height);
    refracted = makeTexture(width, height);
}

void Screen::update(const Scene& scene) {
    fillViews(views, scene);
    requireSDL(SDL_UpdateTexture(direct.get(), nullptr, views.clear.row(0), Image::strideBytes) == 0);
    requireSDL(SDL_UpdateTexture(refracted.get(), nullptr, views.refracted.row(0), Image::strideBytes) == 0);
    markerShift = measuredShift(views);
}

void Screen::draw(const Scene& scene, Page page) {
    setColor(renderer.get(), canvas);
    SDL_RenderClear(renderer.get());
    drawHeader(scene, page);
    if (page == Page::comparison) drawComparison(scene);
    else drawDiagram(scene);

    line({32, 647}, {1168, 647}, outline);
    text(34, 651, 14, muted, U"W / S  Толщина    E / Q  Показатель    A / D  Камера");
    text(868, 651, 14, muted, U"Tab  Вид    F12  Скриншот    Esc  Выход");
}

void Screen::present() {
    SDL_RenderPresent(renderer.get());
}

void Screen::screenshot(const fs::path& path) {
    int w = 0, h = 0;
    requireSDL(SDL_GetRendererOutputSize(renderer.get(), &w, &h) == 0);
    std::vector<Pixel> pixels(static_cast<std::size_t>(w) * h);
    requireSDL(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_ARGB8888,
                                  pixels.data(), w * pixelBytes) == 0);
    std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> image(
        SDL_CreateRGBSurfaceWithFormatFrom(pixels.data(), w, h, 32, w * pixelBytes,
                                          SDL_PIXELFORMAT_ARGB8888), SDL_FreeSurface);
    requireSDL(bool(image));
    requireSDL(SDL_SaveBMP(image.get(), path.u8string().c_str()) == 0);
}

Action Screen::actionAt(int x, int y) const {
    for (const auto& button : tabs) if (contains(button.bounds, x, y)) return button.action;
    for (const auto& button : adjustments) if (contains(button.bounds, x, y)) return button.action;
    return Action::none;
}

bool Screen::hoverAt(int x, int y) {
    const auto next = actionAt(x, y);
    if (next == hover) return false;
    hover = next;
    return true;
}

bool Screen::clearHover() {
    return hoverAt(-1, -1);
}

Screen::Texture Screen::makeTexture(int w, int h) {
    Texture result(SDL_CreateTexture(renderer.get(), SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STATIC, w, h), SDL_DestroyTexture);
    requireSDL(bool(result));
    return result;
}

void Screen::loadFont(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    constexpr int atlasW = glyphW * 16;
    constexpr int atlasH = glyphH * ((glyphCount + 15) / 16);
    std::vector<Pixel> atlas(atlasW * atlasH);
    for (int g = 0; g < glyphCount; ++g) {
        advances[g] = file.get();
        for (int y = 0; y < glyphH; ++y) {
            for (int x = 0; x < glyphW; ++x) {
                const int alpha = file.get();
                if (alpha == EOF) throw std::runtime_error("Missing or invalid font.bin");
                atlas[(g / 16 * glyphH + y) * atlasW + g % 16 * glyphW + x]
                    = (static_cast<Pixel>(alpha) << 24) | 0xffffff;
            }
        }
    }
    font = makeTexture(atlasW, atlasH);
    requireSDL(SDL_UpdateTexture(font.get(), nullptr, atlas.data(), atlasW * pixelBytes) == 0);
    requireSDL(SDL_SetTextureBlendMode(font.get(), SDL_BLENDMODE_BLEND) == 0);
    requireSDL(SDL_SetTextureScaleMode(font.get(), SDL_ScaleModeLinear) == 0);
}

void Screen::text(double x, double y, int size, Color color, std::u32string_view label,
                  bool bold, bool centered) {
    auto index = [bold](char32_t c) {
        const int face = bold ? glyphCount / 2 : 0;
        if (c >= U' ' && c <= U'~') return face + int(c - U' ');
        if (c >= U'А' && c <= U'я') return face + 95 + int(c - U'А');
        const auto found = extraGlyphs.find(c);
        return face + (found == extraGlyphs.npos ? int(U'?' - U' ') : 159 + int(found));
    };
    const double scale = size / 40.0;
    if (centered) {
        for (const auto c : label) x -= advances[index(c)] * scale / 2.0;
    }
    SDL_SetTextureColorMod(font.get(), (color >> 16) & 255, (color >> 8) & 255, color & 255);
    for (const auto c : label) {
        const int glyph = index(c);
        if (c != U' ') {
            const SDL_Rect source{glyph % 16 * glyphW, glyph / 16 * glyphH, glyphW, glyphH};
            const SDL_FRect dest{float(x), float(y), float(scale * glyphW), float(scale * glyphH)};
            SDL_RenderCopyF(renderer.get(), font.get(), &source, &dest);
        }
        x += advances[glyph] * scale;
    }
}

void Screen::fill(SDL_Rect bounds, Color color) {
    setColor(renderer.get(), color);
    SDL_RenderFillRect(renderer.get(), &bounds);
}

void Screen::box(SDL_Rect bounds, Color color, Color border) {
    fill(bounds, border);
    fill({bounds.x + 1, bounds.y + 1, bounds.w - 2, bounds.h - 2}, color);
}

void Screen::line(Point a, Point b, Color color, int weight) {
    setColor(renderer.get(), color);
    const double angle = std::atan2(b.y - a.y, b.x - a.x);
    for (int i = 0; i < weight; ++i) {
        const double offset = i - (weight - 1) * 0.5;
        const double dx = -std::sin(angle) * offset;
        const double dy = std::cos(angle) * offset;
        SDL_RenderDrawLineF(renderer.get(), float(a.x + dx), float(a.y + dy),
                           float(b.x + dx), float(b.y + dy));
    }
}

void Screen::dash(Point a, Point b, Color color) {
    const double length = std::hypot(b.x - a.x, b.y - a.y);
    auto at = [&](double d) {
        return Point{a.x + (b.x - a.x) * d / length, a.y + (b.y - a.y) * d / length};
    };
    for (double i = 0; i < length; i += 13.0) line(at(i), at(std::min(i + 7.0, length)), color);
}

void Screen::arrow(Point a, Point b, Color color) {
    line(a, b, color, 3);
    const double angle = std::atan2(b.y - a.y, b.x - a.x);
    const Point tip{a.x + 0.70 * (b.x - a.x), a.y + 0.70 * (b.y - a.y)};
    for (const double side : {-1.0, 1.0}) {
        const double theta = angle + side * 0.50;
        line({tip.x - 12.0 * std::cos(theta), tip.y - 12.0 * std::sin(theta)}, tip, color, 2);
    }
}

void Screen::arc(Point p, double radius, double a, double b, Color color) {
    auto at = [&](double angle) {
        return Point{p.x + radius * std::cos(angle), p.y + radius * std::sin(angle)};
    };
    for (int i = 0; i < 24; ++i) {
        line(at(a + (b - a) * i / 24.0), at(a + (b - a) * (i + 1) / 24.0), color, 2);
    }
}

void Screen::drawHeader(const Scene& scene, Page page) {
    text(32, 11, 27, ink, U"Преломление света в пластине", true);
    text(944, 23, 15, muted, U"Практическая работа 1, вариант 2");
    line({32, 60}, {1168, 60}, outline);

    const auto active = [&](Action action) {
        switch (action) {
            case Action::compare: return page == Page::comparison;
            case Action::diagram: return page == Page::diagram;
            case Action::first: return sameScene(scene, presets[0]);
            case Action::second: return sameScene(scene, presets[1]);
            case Action::third: return sameScene(scene, presets[2]);
            case Action::normal: return std::abs(scene.yaw) < 1e-9;
            default: return false;
        }
    };
    const auto button = [&](const Button& item, bool selected, int fontSize) {
        const auto& b = item.bounds;
        const auto fillColor = selected ? activeFill : (hover == item.action ? hoverFill : paper);
        box(b, fillColor, selected ? activeOutline : outline);
        text(b.x + b.w / 2.0, b.y + (b.h - fontSize) / 2.0 - 3.0, fontSize,
             ink, item.label, selected, true);
    };
    for (const auto& item : tabs) button(item, active(item.action), 15);

    box({32, 124, 360, 56}, paper, outline);
    box({420, 124, 360, 56}, paper, outline);
    box({808, 124, 360, 56}, paper, outline);
    text(47, 128, 14, muted, U"Толщина d", true);
    text(435, 128, 14, muted, U"Показатель n", true);
    text(823, 128, 14, muted, U"Угол камеры", true);
    text(47, 145, 21, ink, number(scene.thickness) + U" ед.", true);
    text(435, 145, 21, ink, number(scene.index), true);
    text(823, 145, 21, ink, number(scene.yaw, 1) + U"°", true);
    for (const auto& item : adjustments) button(item, false, 19);
}

void Screen::drawComparison(const Scene& scene) {
    const auto view = [&](int x, SDL_Texture* texture, std::u32string_view title) {
        box({x, 195, 556, 380}, paper, outline);
        fill({x + 1, 196, 554, 36}, canvas);
        text(x + 13, 204, 18, ink, title, true);
        line({double(x + 472), 216}, {double(x + 492), 216}, gold, 3);
        text(x + 500, 207, 14, muted, U"X = 0");
        const SDL_Rect bounds{x + 5, 238, width, height};
        SDL_RenderCopy(renderer.get(), texture, nullptr, &bounds);
        const double axis = bounds.x + width / 2;
        line({axis, 238}, {axis, 249}, paper, 2);
        line({axis, 557}, {axis, 568}, paper, 2);
    };
    view(32, direct.get(), U"Без стекла");
    view(612, refracted.get(), U"Через стекло");

    box({32, 590, 1136, 45}, paper, outline);
    text(49, 602, 17, ink, U"Сдвиг линии X = 0");
    text(205, 598, 21, ink, number(markerShift) + U" px", true);
    line({355, 600}, {355, 625}, outline);
    text(377, 602, 16, muted, U"Белые метки показывают центр кадра.");
    text(930, 602, 16, ink, U"Камера X = " + number(makeCamera(scene.yaw).origin.x) + U" ед.");
}

void Screen::drawDiagram(const Scene& scene) {
    const Camera camera = makeCamera(scene.yaw);
    const auto path = throughPlate(camera.origin, camera.forward, scene).value();
    const double a = radians(scene.yaw);
    const double r = std::atan2(path.inside.x, path.inside.z);
    const double halfHeight = 0.93 * std::abs(std::tan(a))
                            + 0.50 * scene.thickness * std::abs(std::tan(r));
    const double scale = std::min(204.0, 121.0 / std::max(halfHeight, 0.01));
    const double halfPlate = scene.thickness * scale / 2.0;
    const Point entry{windowW / 2.0 - halfPlate, 367.0 + halfPlate * std::tan(r)};
    const Point exit{windowW / 2.0 + halfPlate, 367.0 - halfPlate * std::tan(r)};
    const double segment = 0.93 * scale;
    const Point from{entry.x - segment, entry.y + segment * std::tan(a)};
    const Point to{exit.x + segment, exit.y - segment * std::tan(a)};

    box({32, 195, 1136, 337}, paper, outline);
    fill({int(entry.x), 239, int(exit.x) - int(entry.x), 257}, glassFill);
    line({entry.x, 239}, {entry.x, 496}, activeOutline, 2);
    line({exit.x, 239}, {exit.x, 496}, activeOutline, 2);
    text(entry.x - 105, 207, 17, muted, U"Воздух", true, true);
    text(windowW / 2.0, 207, 17, ink, U"Стекло", true, true);
    text(exit.x + 105, 207, 17, muted, U"Воздух", true, true);
    const double inner = std::min(120.0, (exit.x - entry.x) * 0.46);
    dash({entry.x - 130, entry.y}, {entry.x + inner, entry.y}, muted);
    dash({exit.x - inner, exit.y}, {exit.x + 130, exit.y}, muted);
    arrow(from, entry, amber);
    arrow(entry, exit, teal);
    arrow(exit, to, amber);
    fill({int(std::round(entry.x)) - 3, int(std::round(entry.y)) - 3, 7, 7}, ink);
    fill({int(std::round(exit.x)) - 3, int(std::round(exit.y)) - 3, 7, 7}, ink);

    if (std::abs(a) > 1e-9) {
        const double innerRadius = std::min(61.0, inner - 4.0);
        arc(entry, 81.0, pi, pi - a, amber);
        arc(entry, innerRadius, 0.0, -r, teal);
        arc(exit, innerRadius, pi, pi - r, teal);
        arc(exit, 81.0, 0.0, -a, amber);
        const double sign = scene.yaw < 0.0 ? -1.0 : 1.0;
        text(entry.x - 111, entry.y + sign * 21 - 12, 17, amber, U"θ1", true);
        text(entry.x + innerRadius - 5, entry.y + sign * 16 - 12, 17, teal, U"θ2", true);
        text(exit.x - innerRadius, exit.y - sign * 16 - 12, 17, teal, U"θ1", true, true);
        text(exit.x + 88, exit.y - sign * 21 - 12, 17, amber, U"θ2", true);
    }

    dash({52, 506}, {80, 506}, muted);
    text(89, 497, 15, muted, U"Нормали к границам");
    line({974, 506}, {997, 506}, teal, 2);
    text(1006, 497, 15, muted, U"Центральный луч");

    const auto incidence = number(angleToNormal(camera.forward)) + U"°";
    const auto inGlass = number(angleToNormal(path.inside)) + U"°";
    const auto outgoing = number(angleToNormal(path.outgoing)) + U"°";
    box({32, 550, 556, 85}, paper, outline);
    box({612, 550, 556, 85}, paper, outline);
    text(49, 561, 18, ink, U"Вход   Воздух → стекло", true);
    text(629, 561, 18, ink, U"Выход   Стекло → воздух", true);
    text(49, 592, 20, amber, U"θ1 = " + incidence, true);
    text(295, 592, 20, teal, U"θ2 = " + inGlass, true);
    text(629, 592, 20, teal, U"θ1 = " + inGlass, true);
    text(875, 592, 20, amber, U"θ2 = " + outgoing, true);
}

}
