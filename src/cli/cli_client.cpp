#include "cli/cli.hpp"
#include <arpa/inet.h>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <cstring>
#include <iostream>
#include <poll.h>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <unistd.h>

namespace {

constexpr std::string_view HELP{
    "Commands are sent to the server exactly as typed (RFC 42TAP), in any "
    "case:\n"
    "  CONNECT <username>              WHO\n"
    "  LOOK                            MOVE <direction>\n"
    "  CHAT <GLOBAL|ROOM|GROUP> <msg>  INVENTORY\n"
    "  TAKE <item>                     DROP <item>\n"
    "  TALK <npc>                      ATTACK <npc>\n"
    "  STATUS                          QUEST <npc>\n"
    "  QUESTS                          QUIT\n"
    "  GROUP CREATE | GROUP INVITE <player> | GROUP JOIN <leader> | "
    "GROUP LEAVE\n"
    "This server also has DEFEND and FLEE during a fight, and USE <item>,\n"
    "BUY <item>, TRAIN <machine> and REST.\n"
    "Local commands (not sent): help, exit (leave without QUIT).\n"};

// Case-insensitive (ASCII) comparison of a local command
bool is_local(std::string_view line, std::string_view command) {
  if (line.size() != command.size()) {
    return false;
  }
  for (std::size_t i{0}; i < line.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(line[i])) != command[i]) {
      return false;
    }
  }
  return true;
}

// Both ends of the CLI are a terminal (not a pipe or a file)
bool on_terminal() {
  return ::isatty(STDIN_FILENO) != 0 && ::isatty(STDOUT_FILENO) != 0;
}

} // namespace

std::optional<int> parse_port(std::string_view text) {
  int port{};
  const char *end{text.data() + text.size()};
  // The size is given by `end`: from_chars needs no terminating NUL
  // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
  const auto [last, error]{std::from_chars(text.data(), end, port)};
  if (text.empty() || error != std::errc{} || last != end || port < 1 ||
      port > 65535) {
    return std::nullopt;
  }
  return port;
}

Cli::Cli(const std::string &ip, int port, bool interactive)
    : interactive{interactive}, tty{interactive && on_terminal()} {
  sockaddr_in serverAddr{};
  serverAddr.sin_family = AF_INET;
  serverAddr.sin_port = htons(static_cast<uint16_t>(port));
  if (::inet_pton(AF_INET, ip.c_str(), &serverAddr.sin_addr) != 1) {
    std::cerr << "Error: invalid IPv4 address '" << ip << "'.\n";
    return;
  }
  fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd == -1) {
    std::cerr << "Error: socket creation failed: " << std::strerror(errno)
              << "\n";
    return;
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): socket API
  if (::connect(fd, reinterpret_cast<sockaddr *>(&serverAddr),
                sizeof(serverAddr)) == -1) {
    std::cerr << "Error: cannot connect to " << ip << ":" << port << " ("
              << std::strerror(errno)
              << "). Is the server running (make run-server)?\n";
    ::close(fd);
    fd = -1;
    return;
  }
  isRunning = true;
  if (interactive) {
    std::cout << "Connected to " << ip << ":" << port
              << ". Type help for the commands, exit to leave.\n";
  }
  listenerThread = std::thread(&Cli::listenToServer, this);
}

Cli::~Cli() {
  isRunning = false;
  if (fd != -1) {
    // Wakes the listener up from recv(); the fd is closed only once it has
    // stopped, so it never reads a reused descriptor.
    ::shutdown(fd, SHUT_RDWR);
  }
  if (listenerThread.joinable()) {
    listenerThread.join();
  }
  if (fd != -1) {
    ::close(fd);
  }
}

// Reads the keyboard without blocking on it: poll() wakes up regularly, so
// the CLI stops as soon as the server closes the connection (after QUIT).
void Cli::run() {
  std::string pending{}; // typed bytes not yet ending a line
  prompt();
  while (isRunning) {
    pollfd input{.fd = STDIN_FILENO, .events = POLLIN, .revents = 0};
    const int ready{::poll(&input, 1, 100)};
    if (ready < 0 && errno != EINTR) {
      break;
    }
    if (ready <= 0) {
      continue;
    }
    char buffer[1024];
    const ssize_t bytes{::read(STDIN_FILENO, buffer, sizeof(buffer))};
    if (bytes <= 0) { // end of input (Ctrl+D)
      break;
    }
    pending.append(buffer, static_cast<std::size_t>(bytes));
    std::size_t end{};
    while (isRunning && (end = pending.find('\n')) != std::string::npos) {
      std::string line{pending.substr(0, end)};
      pending.erase(0, end + 1);
      if (line.ends_with('\r')) {
        line.pop_back();
      }
      handleInput(line);
    }
  }
  if (tty) {
    std::cout << "\n";
  }
}

void Cli::handleInput(const std::string &line) {
  if (is_local(line, "exit")) {
    isRunning = false;
    return;
  }
  if (is_local(line, "help")) {
    const std::scoped_lock lock(outputMutex);
    std::cout << HELP;
  } else if (!line.empty()) {
    sendToServer(line);
  }
  prompt();
}

void Cli::prompt() {
  if (tty) {
    const std::scoped_lock lock(outputMutex);
    std::cout << "> " << std::flush;
  }
}

bool Cli::popReceivedMessage(std::string &outMsg) {
  const std::scoped_lock lock(queueMutex);
  if (incomingMessages.empty()) {
    return false;
  }
  outMsg = std::move(incomingMessages.front());
  incomingMessages.pop();
  return true;
}

void Cli::sendToServer(const std::string &msg) {
  if (fd == -1) {
    return;
  }
  const std::string packet{msg + "\n"};
  std::size_t sent{0};
  while (sent < packet.size()) { // send() may take only part of it
    const ssize_t bytes{
        ::send(fd, packet.data() + sent, packet.size() - sent, MSG_NOSIGNAL)};
    if (bytes < 0 && errno == EINTR) {
      continue;
    }
    if (bytes <= 0) {
      isRunning = false;
      return;
    }
    sent += static_cast<std::size_t>(bytes);
  }
}

// One line from the server: printed by the CLI, queued for the GUI.
void Cli::receiveLine(std::string line) {
  if (line.ends_with('\r')) {
    line.pop_back();
  }
  if (interactive) {
    const std::scoped_lock lock(outputMutex);
    if (tty) { // replace the prompt, then show it again below the line
      std::cout << "\r\033[2K" << line << "\n> " << std::flush;
    } else {
      std::cout << line << "\n" << std::flush;
    }
    return;
  }
  if (!line.empty()) {
    const std::scoped_lock lock(queueMutex);
    incomingMessages.push(std::move(line));
  }
}

void Cli::listenToServer() {
  char buffer[1024];
  while (isRunning) {
    const ssize_t bytes{::recv(fd, buffer, sizeof(buffer), 0)};
    if (bytes < 0 && errno == EINTR) {
      continue;
    }
    if (bytes <= 0) {
      break;
    }
    recvBuffer.append(buffer, static_cast<std::size_t>(bytes));
    std::size_t end{};
    while ((end = recvBuffer.find('\n')) != std::string::npos) {
      receiveLine(recvBuffer.substr(0, end));
      recvBuffer.erase(0, end + 1);
    }
  }
  if (interactive && isRunning) { // closed by the server, not by exit
    const std::scoped_lock lock(outputMutex);
    std::cout << (tty ? "\r\033[2K" : "") << "Disconnected from the server.\n"
              << std::flush;
  }
  isRunning = false;
}
