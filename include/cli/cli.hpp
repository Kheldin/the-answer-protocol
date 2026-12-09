#pragma once

#include <atomic>
#include <mutex>
#include <optional>
#include <queue>
#include <string>
#include <string_view>
#include <thread>

// The port given on the command line of the CLI and the GUI: a number from
// 1 to 65535 and nothing else. std::nullopt otherwise.
std::optional<int> parse_port(std::string_view text);

// A connection to a TAP server, shared by both clients:
// - the CLI (interactive) calls run(): every line typed is sent to the server
//   as is (RFC 42TAP syntax), and every line received is printed at once;
// - the GUI uses sendToServer() and popReceivedMessage() from its own loop.
// A thread reads the server, so events arrive while the user types.
class Cli {
public:
  Cli(const std::string &ip, int port, bool interactive = false);
  ~Cli();
  Cli(const Cli &) = delete;
  Cli &operator=(const Cli &) = delete;
  Cli(Cli &&) = delete;
  Cli &operator=(Cli &&) = delete;

  void run();
  void sendToServer(const std::string &msg);
  bool popReceivedMessage(std::string &outMsg);
  bool isConnected() const { return fd != -1 && isRunning; }

private:
  int fd{-1};
  const bool interactive;
  const bool tty; // prompt and line clearing only on a terminal
  std::atomic<bool> isRunning{false}; // true once connected
  std::thread listenerThread;

  std::mutex outputMutex; // the prompt and server lines share the terminal
  std::mutex queueMutex;
  std::queue<std::string> incomingMessages; // GUI only
  std::string recvBuffer;                   // listener thread only

  void listenToServer();
  void receiveLine(std::string line);
  void handleInput(const std::string &line);
  void prompt();
};
