#include "screen.hpp"

#include <algorithm>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

namespace fs = std::filesystem;
using optics::Scene;
using optics::presets;
using ui::Action;
using ui::Page;
using ui::Screen;

class SDLSession {
public:
    SDLSession() {
        SDL_SetMainReady();
        ui::requireSDL(SDL_Init(SDL_INIT_VIDEO) == 0);
    }

    ~SDLSession() {
        SDL_Quit();
    }
};

void exportPictures(Screen& screen, const fs::path& dir) {
    fs::create_directories(dir);
    auto save = [&](const Scene& scene, const char* name, Page page = Page::comparison) {
        screen.update(scene);
        screen.draw(scene, page);
        screen.screenshot(dir / name);
    };
    save(presets[0], "01-thinner.bmp");
    save(presets[1], "02-thicker.bmp");
    save(presets[2], "03-index.bmp");
    save(presets[2], "04-rays.bmp", Page::diagram);
    Scene normal = presets[2];
    normal.yaw = 0.0;
    save(normal, "05-normal.bmp");
}

void exportDemo(Screen& screen, const fs::path& dir) {
    fs::create_directories(dir);
    for (int i = 0; i < 112; ++i) {
        Scene scene = presets[0];
        if (i >= 14) scene = presets[1];
        if (i >= 28) scene = presets[2];
        if (i >= 44 && i < 69) scene.yaw = 40.0 * (68 - i) / 24.0;
        if (i >= 69 && i < 85) scene.yaw = 0.0;
        screen.update(scene);
        screen.draw(scene, i >= 85 ? Page::diagram : Page::comparison);

        std::ostringstream name;
        name << "frame-" << std::setw(3) << std::setfill('0') << i << ".bmp";
        screen.screenshot(dir / name.str());
    }
}

Action keyAction(SDL_Scancode key) {
    switch (key) {
        case SDL_SCANCODE_A: case SDL_SCANCODE_LEFT: return Action::left;
        case SDL_SCANCODE_D: case SDL_SCANCODE_RIGHT: return Action::right;
        case SDL_SCANCODE_W: return Action::thicker;
        case SDL_SCANCODE_S: return Action::thinner;
        case SDL_SCANCODE_E: return Action::higherIndex;
        case SDL_SCANCODE_Q: return Action::lowerIndex;
        case SDL_SCANCODE_1: return Action::first;
        case SDL_SCANCODE_2: return Action::second;
        case SDL_SCANCODE_3: return Action::third;
        case SDL_SCANCODE_R: return Action::normal;
        default: return Action::none;
    }
}

void changeScene(Action action, Scene& scene) {
    switch (action) {
        case Action::left: scene.yaw -= 2.0; break;
        case Action::right: scene.yaw += 2.0; break;
        case Action::thicker: scene.thickness += 0.05; break;
        case Action::thinner: scene.thickness -= 0.05; break;
        case Action::higherIndex: scene.index += 0.05; break;
        case Action::lowerIndex: scene.index -= 0.05; break;
        case Action::first: scene = presets[0]; break;
        case Action::second: scene = presets[1]; break;
        case Action::third: scene = presets[2]; break;
        case Action::normal: scene.yaw = 0.0; break;
        default: return;
    }
    scene.yaw = std::clamp(scene.yaw, -50.0, 50.0);
    scene.thickness = std::clamp(scene.thickness, 0.25, 1.75);
    scene.index = std::clamp(scene.index, 1.0, 2.0);
}

void runInteractive(Screen& screen) {
    Scene scene = presets[1];
    Page page = Page::comparison;
    screen.update(scene);

    const auto redraw = [&]() {
        screen.draw(scene, page);
        screen.present();
    };
    const auto perform = [&](Action action) {
        if (action == Action::none) return;
        if (action == Action::compare) page = Page::comparison;
        else if (action == Action::diagram) page = Page::diagram;
        else {
            changeScene(action, scene);
            screen.update(scene);
        }
        redraw();
    };

    redraw();
    SDL_Event event;
    while (SDL_WaitEvent(&event)) {
        switch (event.type) {
            case SDL_QUIT:
                return;
            case SDL_WINDOWEVENT:
                if (event.window.event == SDL_WINDOWEVENT_LEAVE) screen.clearHover();
                redraw();
                break;
            case SDL_MOUSEMOTION:
                if (screen.hoverAt(event.motion.x, event.motion.y)) redraw();
                break;
            case SDL_MOUSEBUTTONDOWN:
                if (event.button.button == SDL_BUTTON_LEFT) {
                    perform(screen.actionAt(event.button.x, event.button.y));
                }
                break;
            case SDL_KEYDOWN: {
                const SDL_Scancode key = event.key.keysym.scancode;
                if (key == SDL_SCANCODE_ESCAPE) return;
                if (key == SDL_SCANCODE_TAB && !event.key.repeat) {
                    perform(page == Page::diagram ? Action::compare : Action::diagram);
                } else if (key == SDL_SCANCODE_F12 && !event.key.repeat) {
                    screen.draw(scene, page);
                    screen.screenshot("optika-screenshot.bmp");
                    screen.present();
                } else {
                    perform(keyAction(key));
                }
                break;
            }
        }
    }
    throw std::runtime_error(SDL_GetError());
}

}

int main(int argc, char** argv) {
    try {
        const std::string mode = argc > 1 ? argv[1] : "";
        if (argc == 2 && mode == "--check") {
            optics::checkModel(std::cout);
            return 0;
        }
        if (argc == 2 && mode == "--help") {
            std::cout << "optika [--check | --capture DIRECTORY | --frames DIRECTORY]\n";
            return 0;
        }
        const bool capture = argc == 3 && mode == "--capture";
        const bool demo = argc == 3 && mode == "--frames";
        if (argc != 1 && !capture && !demo) {
            throw std::runtime_error("Run optika --help for valid options");
        }

        SDLSession sdl;
        Screen screen(capture || demo);
        if (capture) exportPictures(screen, fs::u8path(argv[2]));
        else if (demo) exportDemo(screen, fs::u8path(argv[2]));
        else runInteractive(screen);
    } catch (const std::exception& error) {
        std::cerr << "Optika: " << error.what() << '\n';
        return 1;
    }
}
