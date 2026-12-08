#include "network/network.hpp"
#include "utils/logger.hpp"
#include "utils/utils.hpp"
#include <algorithm>
#include <charconv>
#include <format>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <unordered_map>

namespace {
static constexpr std::string_view already_in_group{
    "ERR 402 ALREADY_IN_GROUP\n"};
} // namespace

// Every reply to a client goes through here, so every reply is logged
// (subject V.1): event "response", with the error code for an ERR.
void Server::send_msg(const Client &client, std::string_view msg,
                      LogLevel level) {
  ::send(client.fd, msg.data(), msg.size(), MSG_DONTWAIT | MSG_NOSIGNAL);

  std::string_view reply{msg};
  if (reply.ends_with('\n')) {
    reply.remove_suffix(1);
  }
  nlohmann::json fields{{"fd", client.fd}, {"ip", client.ipv4}};
  if (!client.player.username.empty()) {
    fields["player"] = client.player.username;
  }
  fields["reply"] = reply;
  if (reply.starts_with("ERR ")) {
    int code{};
    std::from_chars(reply.data() + 4, reply.data() + reply.size(), code);
    fields["error_code"] = code;
    if (code >= 900) { // 9xx: the server's fault (RFC 7.3)
      level = LogLevel::Error;
    }
  }
  logger.event(level, "response", std::move(fields));
}

// RFC 5.3: GROUP CREATE | GROUP INVITE <username> | GROUP JOIN <leader-name>
//          | GROUP LEAVE
void Server::group(Client &client, Command &command) {
  // Split "<SUBCOMMAND> [argument]"; the subcommand is case-insensitive
  std::string_view payload{command.payload};
  const size_t space{payload.find(' ')};
  const std::string_view sub{payload.substr(0, space)};
  const std::string_view arg{
      space == std::string_view::npos ? "" : payload.substr(space + 1)};

  if (iequals(sub, "CREATE") && space == std::string_view::npos) {
    group_create(client);
  } else if (iequals(sub, "INVITE") && !arg.empty()) {
    group_invite(client, arg);
  } else if (iequals(sub, "JOIN") && !arg.empty()) {
    join_group(client, arg);
  } else if (iequals(sub, "LEAVE") && space == std::string_view::npos) {
    leave_group(client);
  } else {
    send_unknown_command(client);
  }
}

// The server picks the group id; the creator becomes the leader.
void Server::group_create(Client &client) {
  if (!client.player.group.empty()) {
    send_msg(client, already_in_group, LogLevel::Warning);
    return;
  }
  std::string id{std::format("group{}", ++group_counter)};
  groups.try_emplace(id, id, client.fd);
  client.player.group = id;
  send_msg(client, std::format("OK group={}\n", id));
  log_world("group_created", client, {{"group", id}});
}

int Server::retrieve_fd_by_username(std::string_view username) {
  for (const auto &[fd, client] : clients) {
    if (client.state == ConState::Authenticated &&
        iequals(client.player.username, username)) {
      return (fd);
    }
  }
  return (-1);
}

// Any member can invite. The invitation is stored on the target, who is
// told who leads the group (the name to give to GROUP JOIN).
void Server::group_invite(Client &client, std::string_view username) {
  static constexpr std::string_view player_not_connected{
      "ERR 206 PLAYER_NOT_CONNECTED\n"};

  if (client.player.group.empty()) {
    send_msg(client, not_in_group, LogLevel::Warning);
    return;
  }
  int fd{retrieve_fd_by_username(username)};
  if (fd == -1) {
    send_msg(client, player_not_connected);
    return;
  }
  Client &target{clients.at(fd)};
  if (!target.player.group.empty()) {
    send_msg(client, already_in_group);
    return;
  }
  const Group &group{groups.at(client.player.group)};
  target.group_invites.insert(group.id);
  send_msg(client, "OK\n");
  send_msg(target, std::format("EVT GROUP INVITE {}\n",
                               clients.at(group.leader_fd).player.username));
}

void Server::join_group(Client &client, std::string_view leader_name) {
  static constexpr std::string_view group_not_exist{
      "ERR 208 GROUP_DO_NOT_EXIST\n"};
  static constexpr std::string_view not_invited{"ERR 403 NOT_INVITED\n"};

  if (!client.player.group.empty()) {
    send_msg(client, already_in_group);
    return;
  }
  auto entry{std::ranges::find_if(groups, [&](const auto &pair) {
    return iequals(clients.at(pair.second.leader_fd).player.username,
                   leader_name);
  })};
  if (entry == groups.end()) {
    send_msg(client, group_not_exist);
    return;
  }
  Group &group{entry->second};
  if (!client.group_invites.contains(group.id)) {
    send_msg(client, not_invited);
    return;
  }
  client.group_invites.erase(group.id);
  group.members_fd.insert(client.fd);
  client.player.group = group.id;
  send_msg(client, std::format("OK group={}\n", group.id));
  log_world("group_joined", client, {{"group", group.id}});
  broadcast(std::format("EVT GROUP JOIN {}\n", client.player.username),
            [&](const Client &other) {
              return other.fd != client.fd && other.player.group == group.id;
            });
}

void Server::leave_group(Client &client) {
  if (client.player.group.empty()) {
    send_msg(client, not_in_group, LogLevel::Warning);
    return;
  }
  remove_from_group(client);
  send_msg(client, "OK\n");
}

// Shared by GROUP LEAVE and disconnection. If the leader leaves, another
// member takes over; an empty group is deleted.
void Server::remove_from_group(Client &client) {
  auto entry{groups.find(client.player.group)};
  log_world("group_left", client, {{"group", client.player.group}});
  client.player.group.clear();
  if (entry == groups.end()) {
    return;
  }
  Group &group{entry->second};
  group.members_fd.erase(client.fd);
  if (group.members_fd.empty()) {
    groups.erase(entry);
    return;
  }
  if (group.leader_fd == client.fd) {
    group.leader_fd = *group.members_fd.begin();
  }
  broadcast(
      std::format("EVT GROUP LEAVE {}\n", client.player.username),
      [&](const Client &other) { return other.player.group == group.id; });
}
