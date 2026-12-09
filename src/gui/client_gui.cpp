#include "cli/cli.hpp"
#include "gui/game_app.hpp"
#include "raylib.h"
#include <cstdio>
#include <iostream>
#include <optional>

namespace {

int run_client(int argc, char **argv) {
  std::string ip = (argc >= 2) ? argv[1] : "127.0.0.1";
  int port = 8080;
  if (argc >= 3) {
    const std::optional<int> parsed = parse_port(argv[2]);
    if (!parsed) {
      std::cerr << "Error: invalid port '" << argv[2]
                << "': expected a number from 1 to 65535.\n";
      return 1;
    }
    port = *parsed;
  }
  std::string username = (argc >= 4) ? argv[3] : "Antoine";

  GameApp app;
  if (!app.Init(ip, port, username)) {
    return 1;
  }

  while (!WindowShouldClose() && !app.ShouldQuit()) {
    app.Update(GetFrameTime());

    BeginDrawing();
    ClearBackground(WHITE);
    app.Draw();
    EndDrawing();
  }

  app.Shutdown();
  return 0;
}

} // namespace

// Nothing may escape main(): errors are printed with C stdio, which does not
// throw.
int main(int argc, char **argv) {
  try {
    return run_client(argc, argv);
  } catch (const std::exception &e) {
    // NOLINTNEXTLINE(modernize-use-std-print): std::println may throw here
    std::fprintf(stderr, "Error: %s\n", e.what());
  } catch (...) {
    std::fputs("Error: unknown exception\n", stderr);
  }
  return 1;
}
