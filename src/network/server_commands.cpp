#include "network/network.hpp"
#include "player.hpp"
#include "utils/logger.hpp"
#include "utils/utils.hpp"
#include <algorithm>
#include <cctype>
#include <format>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <unistd.h>
#include <unordered_map>

void Server::dispatch_command(Client &client, Command &command) {
  if ((command.type != "CONNECT" && command.type != "QUIT") &&
      client.state != ConState::Authenticated) {
    send_not_auth_err(client.fd);
    return;
  }
  if (command.type == "CONNECT") {
    connect(client, command);
  } else if (command.type == "QUIT") {
    quit(client, command);
  } else if (command.type == "WHO") {
    who(client, command);
  } else if (command.type == "GROUP") {
    group(client, command);
  } else if (command.type == "MOVE") {
    move(client, command);
  } else {
    send_unknown_command(client);
  }
  return;
}

void Server::send_not_auth_err(int fd) {
  static constexpr std::string_view err{"ERR 205 NOT_AUTHENTICATED\n"};
  ::send(fd, err.data(), err.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Warning, "File descriptor {}: {}", fd, err);
}

void Server::connect(Client &client, Command &command) {
  static constexpr std::string_view name_used{"ERR 201 NAME_IN_USE\n"};
  static constexpr std::string_view space_in_name{
      "ERR 202 WHITESPACE_IN_NAME\n"};
  static constexpr std::string_view empty_payload{"ERR 204 EMPTY_NAME\n"};
  static constexpr std::string_view already_connected{
      "ERR 203 ALREADY_CONNECTED\n"};
  static constexpr std::string_view connected{"OK connected\n"};
  if (client.state == ConState::Authenticated) {
    ::send(client.fd, already_connected.data(), already_connected.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Warning, "Player {}: {}", client.player.username,
               already_connected);
    return;
  }
  if (command.payload == "") {
    ::send(client.fd, empty_payload.data(), empty_payload.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Warning, "File descriptor {}: {}", client.fd,
               empty_payload);
    return;
  };
  if (has_whitespace(command.payload)) {
    ::send(client.fd, space_in_name.data(), space_in_name.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Warning, "File descriptor {}: {}", client.fd,
               space_in_name);
    return;
  }
  for (const auto &[fd, p_client] : clients) {
    if (p_client.player.username == command.payload) {
      ::send(client.fd, name_used.data(), name_used.size(),
             MSG_DONTWAIT | MSG_NOSIGNAL);
      logger.log(LogLevel::Error, "File descriptor {}: {}", client.fd,
                 name_used);
      return;
    }
  }
  client.player.username = command.payload;
  ::send(client.fd, connected.data(), connected.size(),
         MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username,
             connected);
  client.state = ConState::Authenticated;
}

void Server::quit(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
  }
  static constexpr std::string_view bye{"OK bye\n"};
  ::send(client.fd, bye.data(), bye.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, bye);
}

void Server::who(Client &client, Command &command) {
  if (!command.payload.empty()) {
    send_unknown_command(client);
    return;
  }
  std::string res{
      std::format("OK players={}\n", std::to_string(clients.size() - 1))};
  ::send(client.fd, res.data(), res.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, res);
}

void Server::move(Client &client, Command &command) {
  std::string_view target{command.payload};
  static constexpr std::string_view already_in_room{
      "ERR 302 ALREADY_IN_ROOM\n"};
  static constexpr std::string_view no_exit{"ERR 301 NO_EXIT\n"};

  if (std::find(ROOMS.begin(), ROOMS.end(), target) == ROOMS.end()) {
    ::send(client.fd, no_exit.data(), no_exit.size(),
           MSG_DONTWAIT | MSG_NOSIGNAL);
    logger.log(LogLevel::Info, "Player {}: {}", client.player.username,
               no_exit);
    return;
  }
  if (client.player.room == target) {
    ::send(client.fd, already_in_room.data(), already_in_room.size(),
           MSG_NOSIGNAL | MSG_DONTWAIT);
    logger.log(LogLevel::Info, "Player {}: {}", client.player.username,
               already_in_room);
    return;
  }
  std::string_view res{std::format("OK room={}\n", target)};
  client.player.room = target;
  ::send(client.fd, res.data(), res.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(LogLevel::Info, "Player {}: {}", client.player.username, target);
}
