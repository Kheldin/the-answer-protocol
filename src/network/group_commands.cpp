#include "network/network.hpp"
#include "utils/logger.hpp"
#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <unordered_map>

namespace {
static constexpr std::string_view already_in_group{
    "ERR 402 ALREADY_IN_GROUP\n"};
} // namespace

void Server::send_msg(const Client &client, std::string_view msg,
                      LogLevel level) {
  ::send(client.fd, msg.data(), msg.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  logger.log(level, "Player {}: {}", client.player.username, msg);
}

// RFC 5.3: GROUP CREATE | GROUP INVITE <username> | GROUP JOIN <leader-name>
//          | GROUP LEAVE
void Server::group(Client &client, Command &command) {
  std::string_view payload{command.payload};
  if (payload == "CREATE") {
    group_create(client);
  } else if (payload.starts_with("INVITE ") && payload.size() > 7) {
    group_invite(client, payload.substr(7)); // 7 = "INVITE ".size()
  } else if (payload.starts_with("JOIN ") && payload.size() > 5) {
    join_group(client, payload.substr(5)); // 5 = "JOIN ".size()
  } else if (payload == "LEAVE") {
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
}

int Server::retrieve_fd_by_username(std::string_view username) {
  for (const auto &[fd, client] : clients) {
    if (client.state == ConState::Authenticated &&
        client.player.username == username) {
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
    return clients.at(pair.second.leader_fd).player.username == leader_name;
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
}
