#pragma once

#include <atomic>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

// Connection to a TAP server, used two ways:
// - interactive (cli.out): run() sends each typed line, and every line
//   received is printed as soon as it arrives;
// - by the GUI: sendToServer() sends, popReceivedMessage() reads the lines
//   received (a background thread fills the queue).
class Cli {
public:
  Cli(const std::string &ip, int port, bool interactive = false);
  ~Cli();
  Cli(const Cli &) = delete;
  Cli &operator=(const Cli &) = delete;

  void run();

  void sendToServer(const std::string &msg);
  bool popReceivedMessage(std::string &outMsg);
  bool isConnected() const { return fd != -1 && isRunning; }

private:
  int fd{-1};
  bool interactive{false};
  std::atomic<bool> isRunning{true};
  std::thread listenerThread;

  std::mutex queueMutex;
  std::queue<std::string> incomingMessages;

  void listenToServer();
  void handleLine(const std::string &line);
};
