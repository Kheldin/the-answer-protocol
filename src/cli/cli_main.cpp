#include "cli/cli.hpp"
#include <cstdio>
#include <iostream>
#include <string>

namespace {

int run_client(int argc, char **argv) {
  std::string ip{"127.0.0.1"};
  int port{8080};

  if (argc == 3) {
    ip = argv[1];
    const std::optional<int> parsed{parse_port(argv[2])};
    if (!parsed) {
      std::cerr << "Error: invalid port '" << argv[2]
                << "': expected a number from 1 to 65535.\n";
      return 1;
    }
    port = *parsed;
  } else if (argc != 1) {
    std::cerr << "Usage: " << argv[0] << " [IP PORT]\n";
    return 1;
  }

  Cli client(ip, port, true);
  if (!client.isConnected()) {
    return 1;
  }
  client.run();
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
