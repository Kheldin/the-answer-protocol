#include "network/network.hpp"
#include "utils/logger.hpp"
#include "utils/utils.hpp"
#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <format>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <string_view>
#include <sys/poll.h>
#include <sys/socket.h>
#include <system_error>
#include <unistd.h>

namespace {

// The RFC commands, then this server's extensions (README)
constexpr std::array<std::string_view, 21> COMMANDS{
    "CONNECT",   "LOOK",   "QUIT", "WHO",    "GROUP",  "MOVE",  "TALK",
    "INVENTORY", "TAKE",   "DROP", "STATUS", "ATTACK", "QUEST", "QUESTS",
    "CHAT",      "DEFEND", "FLEE", "USE",    "BUY",    "TRAIN", "REST"};

// Cleared by the SIGINT handler to stop the main loop
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
std::atomic<bool> is_running{false};

} // namespace

Server::Server() {
  // Before opening the socket: a broken world makes the constructor throw,
  // and nothing is left to close.
  validate_world();
  load_room_items();
  // AF_INET: IPv4 protocol
  // SOCK_STREAM: 2-way connection-based byte streams
  errno = 0;

  int sockfd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
  int opt{1};
  if (sockfd == -1 ||
      setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) != 0) {
    throw std::runtime_error("socket() failed.");
  }
  sockaddr_in server_address{};
  socklen_t addr_len = sizeof(server_address);
  // sin_family: The address family for the transport address. This member
  // should always be set to AF_INET.
  server_address.sin_family = AF_INET;
  // sin_port: A transport protocol port number.
  // htons: Convert a uint16 host endian into the network endian.
  server_address.sin_port = htons(8080);
  // sin_addr: An IN_ADDR structure that contains an IPv4 transport address.
  // INADDR_ANY: A wildcard.
  server_address.sin_addr.s_addr = INADDR_ANY;
  // Assign the Address to the socket.
  if (bind(sockfd, reinterpret_cast<sockaddr *>(&server_address),
           sizeof(server_address)) == -1) {
    close(sockfd);
    throw std::runtime_error("bind() failed.");
  }
  pollfd monitor{};
  monitor.fd = sockfd;
  monitor.events = POLLIN;
  monitor.revents = 0;
  clients_poll.emplace_back(monitor);
  char buf[INET6_ADDRSTRLEN] = "";
  ::getpeername(sockfd, reinterpret_cast<sockaddr *>(&server_address),
                &addr_len);
  ::inet_ntop(AF_INET, &server_address.sin_addr, buf, sizeof(buf));

  add_client(monitor.fd, static_cast<std::string>(buf));
}

Server::~Server() {
  errno = 0;
  for (pollfd sock : clients_poll) {
    if (close(sock.fd) == -1) {
      // NOLINTNEXTLINE(modernize-use-std-print): std::println may throw here
      std::fprintf(stderr, "An error happened when closing fd %d: %s\n",
                   sock.fd, std::strerror(errno));
    }
  }
}

void Server::add_client(int fd, std::string ipv4) {
  clients.try_emplace(fd, fd, ipv4);
  // We do not log the server itself as a new client.
  if (clients_poll[0].fd == fd) {
    return;
  }
  logger.event(LogLevel::Info, "client_connected",
               {{"fd", fd}, {"ip", clients.at(fd).ipv4}});
  check_rapid_connections(clients.at(fd).ipv4);
}

void Server::remove_client(int fd) {
  Player &player{clients.at(fd).player};
  nlohmann::json fields{{"fd", fd}, {"ip", clients.at(fd).ipv4}};
  if (!player.username.empty()) {
    fields["player"] = player.username;
    fields["room"] = player.room;
    fields["items_dropped"] = player.inventory; // left in the room
  }
  logger.event(LogLevel::Info, "client_disconnected", std::move(fields));
  // A username is only set by a successful CONNECT (the state may already
  // be Terminated after QUIT).
  const bool was_playing{!player.username.empty()};
  const std::string username{player.username};
  const std::string room{player.room};
  std::vector<std::string> &items{room_items[room]};
  items.insert(items.end(), player.inventory.begin(), player.inventory.end());
  player.inventory.clear();
  if (!player.group.empty()) {
    remove_from_group(clients.at(fd)); // sends EVT GROUP LEAVE
  }
  // The player is gone before the others are told: no event can reach the
  // leaving connection, and the count no longer includes it.
  clients.erase(fd);
  if (was_playing) {
    broadcast(std::format("EVT ROOM PRESENCE LEAVE {}\n", username),
              [&](const Client &other) { return other.player.room == room; });
    broadcast(std::format("EVT STATS players={}\n", count_players()),
              [](const Client &) { return true; });
  }
}

void Server::start_listening() {
  errno = 0;
  if (listen(clients_poll.at(0).fd, MAX_CLIENTS_IN_QUEUE) == -1) {
    throw std::runtime_error("listen() failed.");
  }
  logger.event(LogLevel::Info, "server_started", {{"port", 8080}});
  is_running = true;
}

void Server::accept_new_client() {
  // Create a socket and a pollfd for the new client.
  // Ask the kernel to check POLLIN event.
  // Add it to the list so it will be watched at the next poll.
  errno = 0;

  // struct that represent IPv4 adresses
  struct sockaddr_in client_addr{};
  socklen_t addr_len = sizeof(client_addr);

  int clientSocket{accept(clients_poll.at(0).fd,
                          reinterpret_cast<sockaddr *>(&client_addr),
                          &addr_len)};
  if (clientSocket == -1) {
    const int err = errno;
    logger.log(LogLevel::Critical,
               "An error happened when accepting new client: {}\n",
               std::generic_category().message(err));
    return;
  }
  pollfd pollstruct{};
  pollstruct.events = POLLIN;
  pollstruct.revents = 0;
  pollstruct.fd = clientSocket;
  clients_poll.emplace_back(pollstruct);

  char buf[INET6_ADDRSTRLEN] = "";
  ::getpeername(clientSocket, reinterpret_cast<sockaddr *>(&client_addr),
                &addr_len);
  ::inet_ntop(AF_INET, &client_addr.sin_addr, buf, sizeof(buf));
  std::string ipv4{buf};
  add_client(clientSocket, ipv4);
  static constexpr std::string_view greeting = "OK hello proto=1\n";
  send_msg(clients.at(clientSocket), greeting);
}

// `line` is a single command, without its trailing newline.
std::string_view Command::extract_command_type(std::string_view line) {
  std::string_view type{line.substr(0, line.find(' '))};
  // Case-insensitive: "look" and "Look" give the canonical "LOOK"
  for (std::string_view command : COMMANDS) {
    if (iequals(command, type)) {
      return (command);
    }
  }
  return "unknown";
}

std::string_view Command::extract_command_payload(std::string_view line) {
  size_t index{line.find(' ')};
  if (index == std::string::npos) {
    return ("");
  }
  return (line.substr(index + 1));
}

// Send an event (RFC 6.2) to every logged-in player for whom `to` is true.
void Server::broadcast(std::string_view event,
                       const std::function<bool(const Client &)> &to) {
  int count{0};
  for (const auto &[fd, other] : clients) {
    if (other.state == ConState::Authenticated && to(other)) {
      ::send(fd, event.data(), event.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
      ++count;
    }
  }
  std::string_view text{event};
  if (text.ends_with('\n')) {
    text.remove_suffix(1);
  }
  logger.event(LogLevel::Info, "event_sent",
               {{"text", text}, {"recipients", count}});
}

// Logged-in players only: `clients` also holds the listening socket and
// connections that have not sent CONNECT yet.
int Server::count_players() const {
  return static_cast<int>(std::ranges::count_if(clients, [](const auto &pair) {
    return pair.second.state == ConState::Authenticated;
  }));
}

void Server::send_unknown_command(Client &client) {
  static constexpr std::string_view unknown_command{
      "ERR 500 UNKNOWN_COMMAND\n"};
  send_msg(client, unknown_command, LogLevel::Warning);
}

// Abuse detection (subject V.1): a client sending more than
// FLOOD_MAX_COMMANDS lines in FLOOD_WINDOW. Only logged: the commands are
// still answered.
void Server::check_command_flood(Client &client) {
  if (client.commands_rate.hit(std::chrono::steady_clock::now(), FLOOD_WINDOW,
                               FLOOD_MAX_COMMANDS)) {
    nlohmann::json fields{{"fd", client.fd},
                          {"ip", client.ipv4},
                          {"limit", FLOOD_MAX_COMMANDS},
                          {"window_s", FLOOD_WINDOW.count()}};
    if (!client.player.username.empty()) {
      fields["player"] = client.player.username;
    }
    logger.event(LogLevel::Warning, "abuse_command_flood", std::move(fields));
  }
}

// Abuse detection: more than RAPID_MAX_CONNECTIONS connections from one IP
// in RAPID_WINDOW (reconnection loops, connection floods).
void Server::check_rapid_connections(const std::string &ip) {
  const auto now{std::chrono::steady_clock::now()};
  // Forget idle addresses so the map cannot grow without bound
  if (connections_rate.size() > 1024) {
    std::erase_if(connections_rate, [&](const auto &entry) {
      return now - entry.second.start >= RAPID_WINDOW;
    });
  }
  if (connections_rate[ip].hit(now, RAPID_WINDOW, RAPID_MAX_CONNECTIONS)) {
    logger.event(LogLevel::Warning, "abuse_rapid_connections",
                 {{"ip", ip},
                  {"limit", RAPID_MAX_CONNECTIONS},
                  {"window_s", RAPID_WINDOW.count()}});
  }
}

// A command that threw: the client gets ERR 902 (9xx: the server's fault,
// RFC 7.3), the log gets the command and the error.
void Server::report_command_failure(Client &client, const Command &command,
                                    std::string_view error) {
  nlohmann::json fields{{"fd", client.fd}, {"ip", client.ipv4}};
  if (!client.player.username.empty()) {
    fields["player"] = client.player.username;
  }
  fields["command"] = command.type;
  fields["args"] = command.payload;
  fields["error"] = error;
  logger.event(LogLevel::Error, "command_failed", std::move(fields));
  static constexpr std::string_view internal_error{"ERR 902 INTERNAL_ERROR\n"};
  send_msg(client, internal_error);
}

// A line answered with ERR 500 before reaching a command handler
void Server::log_rejected_line(const Client &client, std::string_view reason,
                               nlohmann::json details) {
  details["fd"] = client.fd;
  details["ip"] = client.ipv4;
  if (!client.player.username.empty()) {
    details["player"] = client.player.username;
  }
  details["reason"] = reason;
  logger.event(LogLevel::Warning, "command_rejected", std::move(details));
}

// Handle every complete line in the buffer, one command per line (RFC 9.2:
// several commands may arrive in one packet, one may be split across
// several). An incomplete line stays in the buffer until the rest arrives.
void Server::process_msg(Client &client) {
  size_t end{};
  while (client.state != ConState::Terminated &&
         (end = client.buffer.find('\n')) != std::string::npos) {
    // Copy the line out first: `command` points into it, and the buffer can
    // then be shortened safely.
    std::string line{client.buffer.substr(0, end)};
    client.buffer.erase(0, end + 1);
    if (client.discarding_line) { // end of a line that was too long
      client.discarding_line = false;
      continue;
    }
    if (line.ends_with('\r')) {
      line.pop_back();
    }
    check_command_flood(client);
    // A long line can also arrive whole in two reads without ever filling
    // the buffer: the limit (RFC 9.2) is checked on each line too.
    if (line.size() > BUFFER_SIZE) {
      log_rejected_line(client, "line_too_long", {{"bytes", line.size()}});
      send_unknown_command(client);
      continue;
    }
    // RFC 9.2: messages MUST be UTF-8. Invalid bytes would otherwise be
    // forwarded to other players (chat, names in events). They are not
    // logged either, only the line's size.
    if (!is_valid_utf8(line)) {
      log_rejected_line(client, "invalid_utf8", {{"bytes", line.size()}});
      send_unknown_command(client);
      continue;
    }
    Command command{line};
    if (command.type == "unknown") {
      log_rejected_line(client, "unknown_command",
                        {{"command", line.substr(0, line.find(' '))}});
      send_unknown_command(client);
      continue;
    }
    // Every command received, with the player and its parameters
    nlohmann::json fields{{"fd", client.fd}, {"ip", client.ipv4}};
    if (!client.player.username.empty()) {
      fields["player"] = client.player.username;
    }
    fields["command"] = command.type;
    fields["args"] = command.payload;
    logger.event(LogLevel::Info, "command", std::move(fields));
    // A bug in one command must not stop the server for every player: the
    // command fails alone, and the next lines are still handled.
    try {
      dispatch_command(client, command);
    } catch (const std::exception &e) {
      report_command_failure(client, command, e.what());
    } catch (...) {
      report_command_failure(client, command, "unknown exception");
    }
  }
  // No newline in a full buffer: the line is too long. Reject it once and
  // ignore the rest of it until its newline arrives.
  if (client.buffer.size() > BUFFER_SIZE) {
    if (!client.discarding_line) {
      log_rejected_line(client, "line_too_long",
                        {{"bytes", client.buffer.size()}});
      send_unknown_command(client);
    }
    client.discarding_line = true;
    client.buffer.clear();
  }
}

// Return false if the client terminated the connection
bool Server::receive_msg(int fd) {
  ssize_t check{0};
  char buffer[BUFFER_SIZE]{0};
  Client &client{clients.at(fd)};
  // Check contains the number of bytes received.
  errno = 0;
  check = ::recv(clients.at(fd).fd, buffer, sizeof(buffer), MSG_DONTWAIT);
  if (check == 0) {
    return (false);
  }
  if (check < 0) {
    // We have to check these errors even if check event with poll() because of
    // spurious wakeup
    if (errno == EWOULDBLOCK || errno == EAGAIN) {
      return (true);
    }
    logger.event(LogLevel::Error, "recv_failed",
                 {{"fd", fd}, {"error", std::strerror(errno)}});
    return (false);
  }
  client.buffer.append(buffer, check);
  process_msg(clients.at(fd));
  return (client.state != ConState::Terminated);
}

void Server::run() {
  while (is_running) {
    // std::vector::data() return a pointer to the first elem of the
    // container. poll() is a system call. The kernel will fill the
    // pollfd.revents with what happended. poll() return:
    //  The number of fds that received an events/errors.
    //  0 means the system calls timed out before any fds is ready.
    //  -1 = errors and errno is set to indicate the error.
    // nb: Explain in readMe the choice of poll instead of epoll.
    errno = 0;
    if (::poll(clients_poll.data(), clients_poll.size(), -1) < 0) {
      if (errno == EINTR) {
        logger.log(LogLevel::Warning,
                   "A signal occurred before any requested event.\n");
      } else {
        const int err = errno;
        logger.log(LogLevel::Critical, "Error on poll(): {}\n",
                   std::generic_category().message(err));
        is_running = false;
      }
    }

    // We go through the list to see which fd moved
    for (size_t i{0}; i < clients_poll.size(); ++i) {
      const int err{errno};
      if (clients_poll[i].revents & (POLLERR | POLLNVAL | POLLHUP)) {
        if (clients_poll[i].revents & POLLHUP) {
          logger.log(LogLevel::Debug, "Connection terminated for fd {}\n",
                     clients_poll[i].fd);
        } else {
          logger.log(LogLevel::Critical, "Error on fd {}: {}\n",
                     clients_poll[i].fd, std::generic_category().message(err));
        }
        remove_client(clients_poll[i].fd);
        close(clients_poll[i].fd);
        clients_poll.erase(clients_poll.begin() + i);
        i--;
      } else if (clients_poll[i].revents & POLLIN) {
        // The index 0 is the server socket.
        // If the server socket is readable, it means that a client wants to
        // connect to the server.
        if (i == 0) {
          accept_new_client();
        } else {
          if (!receive_msg(clients_poll[i].fd)) {
            remove_client(clients_poll[i].fd);
            close(clients_poll[i].fd);
            clients_poll.erase(clients_poll.begin() + i);
            i--;
          }
        }
      }
    }
  }
}

namespace {
void handle_sigint(int /*signal*/) {
  is_running = false;
  const char *msg = "\nCTRL+C CAPTURED: Stopping the server cleanly.\n";
  write(STDOUT_FILENO, msg, strlen(msg));
}
} // namespace

int main() {
  // Handle CTRL+C
  struct sigaction sa{};
  sa.sa_handler = &handle_sigint;
  sigfillset(&sa.sa_mask);
  if (sigaction(SIGINT, &sa, nullptr) == -1) {
    std::fputs("sigaction error\n", stderr);
    return (EXIT_FAILURE);
  }
  // Nothing may escape main(): errors are printed with C stdio, which does
  // not throw.
  try {
    Server server{};
    server.start_listening();
    server.run();
    return (EXIT_SUCCESS);
  } catch (const std::exception &e) {
    // NOLINTNEXTLINE(modernize-use-std-print): std::println may throw here
    std::fprintf(stderr, "Error: %s\n", e.what());
  } catch (...) {
    std::fputs("Error: unknown exception\n", stderr);
  }
  return (EXIT_FAILURE);
}
