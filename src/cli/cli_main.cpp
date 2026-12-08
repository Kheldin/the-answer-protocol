#include "cli/cli.hpp"
#include "utils/utils.hpp"
#include <cstdio>
#include <string>

// ./cli.out [IP PORT]
int main(int argc, char **argv) {
  try {
    if (argc != 1 && argc != 3) {
      std::fputs("Usage: ./cli.out [IP PORT]\n", stderr);
      return 1;
    }
    const std::string ip = (argc == 3) ? argv[1] : "127.0.0.1";
    const int port = (argc == 3) ? parse_port(argv[2]) : 8080;
    if (port == -1) {
      std::fprintf(stderr, "Error: invalid port '%s'\n", argv[2]);
      return 1;
    }
    Cli client(ip, port, true);
    if (!client.isConnected()) {
      return 1;
    }
    client.run();
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "Error: %s\n", e.what());
  }
  return 1;
}
