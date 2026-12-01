#include "raylib.h"
#include "gui/game_app.hpp"
#include <stdexcept>
#include <iostream>

int main(int argc, char** argv)
{
    std::string ip = (argc >= 2) ? argv[1] : "127.0.0.1";
    int port = 8080;
    if (argc >= 3) {
        try {
            port = std::stoi(argv[2]);
        } catch (const std::exception&) {
            std::cerr << "Error: invalid port '" << argv[2] << "'\n";
            return 1;
        }
    }
    std::string username = (argc >= 4) ? argv[3] : "Antoine";

    GameApp app;
    if (!app.Init(ip, port, username)) {
        return 1;
    }

    while (!WindowShouldClose() && !app.ShouldQuit())
    {
        app.Update(GetFrameTime());

        BeginDrawing();
        ClearBackground(WHITE);
        app.Draw();
        EndDrawing();
    }

    app.Shutdown();
    return 0;
}