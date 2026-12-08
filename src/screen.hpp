#pragma once

#include <SDL.h>

#include "image.hpp"

#include <array>
#include <filesystem>
#include <memory>
#include <string_view>

namespace ui {

enum class Action {
    none, compare, diagram, first, second, third, normal,
    thinner, thicker, lowerIndex, higherIndex, left, right
};

enum class Page { comparison, diagram };

void requireSDL(bool success);

class Screen {
public:
    explicit Screen(bool hidden);
    void update(const optics::Scene& scene);
    void draw(const optics::Scene& scene, Page page);
    void present();
    void screenshot(const std::filesystem::path& path);
    Action actionAt(int x, int y) const;
    bool hoverAt(int x, int y);
    bool clearHover();

private:
    using Color = optics::Pixel;
    using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;
    struct Point { double x, y; };

    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{nullptr, SDL_DestroyWindow};
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer{nullptr, SDL_DestroyRenderer};
    Texture direct{nullptr, SDL_DestroyTexture};
    Texture refracted{nullptr, SDL_DestroyTexture};
    Texture font{nullptr, SDL_DestroyTexture};

    static constexpr std::u32string_view extraGlyphs = U"ЁёθΔ°→−±←";
    static constexpr int glyphCount = (95 + 64 + int(extraGlyphs.size())) * 2;
    std::array<int, glyphCount> advances{};
    optics::Views views;
    double markerShift = 0.0;
    Action hover = Action::none;

    Texture makeTexture(int width, int height);
    void loadFont(const std::filesystem::path& path);
    void text(double x, double y, int size, Color color, std::u32string_view label,
              bool bold = false, bool centered = false);
    void fill(SDL_Rect bounds, Color color);
    void box(SDL_Rect bounds, Color color, Color border);
    void line(Point a, Point b, Color color, int weight = 1);
    void dash(Point a, Point b, Color color);
    void arrow(Point a, Point b, Color color);
    void arc(Point center, double radius, double start, double end, Color color);

    void drawHeader(const optics::Scene& scene, Page page);
    void drawComparison(const optics::Scene& scene);
    void drawDiagram(const optics::Scene& scene);
};

}
