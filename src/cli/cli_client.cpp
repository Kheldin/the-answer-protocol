#include "cli/cli.hpp"
#include "utils/utils.hpp"
#include <arpa/inet.h>
#include <iostream>
#include <sys/socket.h>
#include <unistd.h>

namespace {

constexpr const char *kHelp =
    "Commands are sent as typed, in any case (RFC 42TAP):\n"
    "  CONNECT <name>   LOOK   MOVE <direction|room>   QUIT\n"
    "  TAKE <item>   DROP <item>   INVENTORY\n"
    "  TALK <npc>   QUEST <npc>   QUESTS   STATUS\n"
    "  ATTACK <npc>   DEFEND   FLEE\n"
    "  CHAT <GLOBAL|ROOM|GROUP> <message>   WHO\n"
    "  GROUP CREATE | GROUP INVITE <user> | GROUP JOIN <leader> | GROUP LEAVE\n"
    "Local: help (this list), exit (same as QUIT)\n";

} // namespace

Cli::Cli(const std::string &ip, int port, bool interactive)
    : interactive{interactive} {
  fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd == -1) {
    std::cerr << "Error: socket creation failed.\n";
    isRunning = false;
    return;
  }

  sockaddr_in serverAddr{};
  serverAddr.sin_family = AF_INET;
  serverAddr.sin_port = htons(port);
  if (inet_pton(AF_INET, ip.c_str(), &serverAddr.sin_addr) != 1 ||
      connect(fd, reinterpret_cast<sockaddr *>(&serverAddr),
              sizeof(serverAddr)) == -1) {
    std::cerr << "Error: cannot connect to " << ip << ":" << port
              << " (is the server running? make run-server)\n";
    close(fd);
    fd = -1;
    isRunning = false;
    return;
  }
  if (interactive) {
    std::cout << "Connected to " << ip << ":" << port
              << ". Type help for the commands.\n";
  }
  listenerThread = std::thread(&Cli::listenToServer, this);
}

Cli::~Cli() {
  isRunning = false;
  if (fd != -1) {
    shutdown(fd, SHUT_RDWR); // wakes up the listener blocked in recv()
  }
  if (listenerThread.joinable()) {
    listenerThread.join();
  }
  if (fd != -1) {
    close(fd);
  }
}

// Interactive mode: the CLI sends each line as typed (subject V.3, choice 1).
// The server accepts commands in any case and checks them, so the CLI does
// not need to know them, and new commands work without changing it.
void Cli::run() {
  std::string input;
  while (isRunning) {
    std::cout << "> " << std::flush;
    if (!std::getline(std::cin, input)) {
      input = "QUIT"; // Ctrl+D
    }
    if (input.empty()) {
      continue;
    }
    if (input == "help") {
      std::cout << kHelp;
      continue;
    }
    if (iequals(input, "exit")) {
      input = "QUIT";
    }
    sendToServer(input);
    if (iequals(input, "QUIT")) {
      // The server answers "OK bye" then closes: wait for the listener to
      // print the answer and stop.
      listenerThread.join();
      return;
    }
  }
}

bool Cli::popReceivedMessage(std::string &outMsg) {
  std::lock_guard<std::mutex> lock(queueMutex);
  if (incomingMessages.empty()) {
    return false;
  }
  outMsg = incomingMessages.front();
  incomingMessages.pop();
  return true;
}

void Cli::sendToServer(const std::string &msg) {
  if (fd != -1) {
    const std::string packet = msg + "\n";
    send(fd, packet.data(), packet.size(), MSG_NOSIGNAL);
  }
}

// Background thread: split what arrives into lines (one message per line)
void Cli::listenToServer() {
  std::string pending;
  char buffer[1024];
  while (isRunning) {
    const ssize_t received = recv(fd, buffer, sizeof(buffer), 0);
    if (received <= 0) {
      break;
    }
    pending.append(buffer, static_cast<size_t>(received));
    size_t end;
    while ((end = pending.find('\n')) != std::string::npos) {
      std::string line = pending.substr(0, end);
      pending.erase(0, end + 1);
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      handleLine(line);
    }
  }
  if (interactive && isRunning) {
    std::cout << "\r\033[2KConnection closed by the server.\n" << std::flush;
  }
  isRunning = false;
}

void Cli::handleLine(const std::string &line) {
  if (interactive) {
    // Erase the prompt, print the message, then draw the prompt again
    std::cout << "\r\033[2K" << line << "\n> " << std::flush;
    return;
  }
  std::lock_guard<std::mutex> lock(queueMutex);
  incomingMessages.push(line);
}
