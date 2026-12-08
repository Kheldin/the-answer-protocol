#pragma once
#include "player.hpp"
#include "utils/logger.hpp"
#include <nlohmann/json.hpp>
#include <functional>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <string_view>
#include <sys/poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#define BUFFER_SIZE 1023 // 1023 "effective" bytes to keep the 1024th for the \0

constexpr int MAX_CLIENTS_IN_QUEUE{5};
static constexpr std::string_view not_in_group{"ERR 401 NOT_IN_GROUP\n"};

enum class ConState { Disconnected, Connected, Authenticated, Terminated };

// A player's ongoing fight: each player fights their own copy of the NPC
struct Fight {
  std::string npc_id{}; // empty when not fighting
  int npc_hp{};
  bool riposte{}; // set by DEFEND: the next ATTACK deals 50% more damage
};

// A quest the player accepted (data in world.json "quests")
struct QuestProgress {
  std::string id{};
  int progress{};
  int goal{1};
  bool completed{};
};

class Client {
public:
  explicit Client(int p_fd, std::string p_ipv4) {
    fd = p_fd;
    ipv4 = p_ipv4;
    buffer.reserve(BUFFER_SIZE);
  }
  // Client(const Client &) = delete;
  // Client &operator=(const Client &) = delete;
  // Client(Client &&) noexcept = default;
  // Client &operator=(Client &&) noexcept = default;
  int fd{};
  std::string ipv4{};
  std::string buffer{};
  bool discarding_line{false}; // skipping the rest of a too-long line
  ConState state{ConState::Connected};
  Player player{};
  Fight fight{};
  std::vector<QuestProgress> quests{}; // in the order they were accepted
  std::unordered_set<std::string> group_invites{}; // ids of inviting groups
  std::string ip{};

private:
};

class Group {
public:
  Group(std::string p_id, int p_leader_fd)
      : id{std::move(p_id)}, leader_fd{p_leader_fd} {
    members_fd.insert(leader_fd);
  }
  std::string id{};
  int leader_fd{}; // GROUP JOIN <leader-name> finds the group by its leader
  std::unordered_set<int> members_fd{};
};

class Command {
public:
  Command(std::string_view command) {
    type = extract_command_type(command);
    payload = extract_command_payload(command);
  }
  std::string_view type{};
  std::string_view payload{};
  std::string_view extract_command_type(std::string_view line);
  std::string_view extract_command_payload(std::string_view line);

private:
};

class Server {
public:
  explicit Server();
  ~Server();
  void start_listening();
  void run();
  std::vector<pollfd> clients_poll{};
  Logger logger{"logfile"};
  std::unordered_map<int, Client> clients{};
  std::unordered_map<std::string, Group> groups{};
  unsigned int group_counter{}; // to build unique group ids
  std::unordered_map<std::string, std::vector<std::string>> room_items{};

private:
  void accept_new_client();
  void add_client(int fd, std::string ipv4);
  void remove_client(int fd);
  void send_not_auth_err(int fd);
  bool receive_msg(int fd);
  void process_msg(Client &client);
  void send_unknown_command(Client &client);
  void dispatch_command(Client &client, Command &command);
  void connect(Client &client, Command &command);
  void quit(Client &client, Command &command);
  void who(Client &client, Command &command);
  void group(Client &client, Command &command);
  void group_create(Client &client);
  void group_invite(Client &client, std::string_view username);
  int retrieve_fd_by_username(std::string_view username);
  void join_group(Client &client, std::string_view leader_name);
  void leave_group(Client &client);
  void remove_from_group(Client &client);
  void send_msg(const Client &client, std::string_view msg,
                LogLevel level = LogLevel::Info);
  void broadcast(std::string_view event,
                 const std::function<bool(const Client &)> &to);
  int count_players() const;
  void chat(Client &client, Command &command);
  void move(Client &client, Command &command);
  void talk(Client &client, Command &command);
  void inventory(Client &client, Command &command);
  void look(Client &client, Command &command);
  void status(Client &client, Command &command);
  void attack(Client &client, Command &command);
  void defend(Client &client, Command &command);
  void flee(Client &client, Command &command);
  const nlohmann::json *current_enemy(const Client &client);
  void finish_combat_round(Client &client, int damage, int taken,
                           std::string_view status);
  void change_room(Client &client, std::string destination);
  void quest(Client &client, Command &command);
  void quests(Client &client, Command &command);
  void advance_quests(Client &client, std::string_view type,
                      std::string_view target);
  void take(Client &client, Command &command);
  void drop(Client &client, Command &command);
  void load_room_items();
};
