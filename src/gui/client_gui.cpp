#include "gui/game_app.hpp"
#include "raylib.h"
#include "utils/utils.hpp"
#include <cstdio>
#include <string>

// ./gui.out [IP [PORT [USERNAME]]]
int main(int argc, char **argv) {
  try {
    const std::string ip = (argc >= 2) ? argv[1] : "127.0.0.1";
    const int port = (argc >= 3) ? parse_port(argv[2]) : 8080;
    const std::string username = (argc >= 4) ? argv[3] : "Antoine";
    if (port == -1) {
      std::fprintf(stderr, "Error: invalid port '%s'\n", argv[2]);
      return 1;
    }

    GameApp app;
    if (!app.Init(ip, port, username)) {
      return 1;
    }
    while (!WindowShouldClose() && !app.ShouldQuit()) {
      app.Update(GetFrameTime());
      app.Present();
    }
    app.Shutdown();
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "Error: %s\n", e.what());
  }
  return 1;
}
