#pragma once
#include "player.hpp"
#include "utils/logger.hpp"
#include <chrono>
#include <functional>
#include <netinet/in.h>
#include <nlohmann/json.hpp>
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
// 1023 "effective" bytes to keep the 1024th for the \0
constexpr std::size_t BUFFER_SIZE{1023};

constexpr int MAX_CLIENTS_IN_QUEUE{5};
static constexpr std::string_view not_in_group{"ERR 401 NOT_IN_GROUP\n"};

enum class ConState { Disconnected, Connected, Authenticated, Terminated };

// A player's ongoing fight: each player fights their own copy of the NPC
struct Fight {
  std::string npc_id{}; // empty when not fighting
  int npc_hp{};
  bool riposte{}; // set by DEFEND: the next ATTACK deals 50% more damage
};

// The place world.json gives an item: a room, or the stock of a vendor NPC
struct ItemHome {
  std::string room{};   // empty if the item is in a stock
  std::string vendor{}; // empty if the item is in a room
};

// A quest the player accepted (data in world.json "quests")
struct QuestProgress {
  std::string id{};
  int progress{};
  int goal{1};
  bool completed{};
};

// Counts actions in a fixed time window, for abuse detection (README
// "Server Logging"). hit() returns true once per window, when the count
// first goes over the limit, so a flood is logged once and not per line.
struct RateWindow {
  std::chrono::steady_clock::time_point start{};
  int count{};
  bool reported{};

  bool hit(std::chrono::steady_clock::time_point now,
           std::chrono::steady_clock::duration window, int limit) {
    if (now - start >= window) {
      start = now;
      count = 0;
      reported = false;
    }
    if (++count > limit && !reported) {
      reported = true;
      return true;
    }
    return false;
  }
};

// Abuse thresholds: legitimate play stays far below them (the GUI sends at
// most 6 commands for one action: the action, then the refreshes).
constexpr int FLOOD_MAX_COMMANDS{20}; // per client, per FLOOD_WINDOW
constexpr std::chrono::seconds FLOOD_WINDOW{1};
constexpr int RAPID_MAX_CONNECTIONS{10}; // per IP, per RAPID_WINDOW
constexpr std::chrono::seconds RAPID_WINDOW{60};

class Client {
public:
  explicit Client(int p_fd, std::string p_ipv4)
      : fd{p_fd}, ipv4{std::move(p_ipv4)} {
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
  RateWindow commands_rate{};  // command flooding detection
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
  static std::string_view extract_command_type(std::string_view line);
  static std::string_view extract_command_payload(std::string_view line);

private:
};

class Server {
public:
  explicit Server();
  ~Server();
  // Owns the sockets: never copied or moved
  Server(const Server &) = delete;
  Server &operator=(const Server &) = delete;
  Server(Server &&) = delete;
  Server &operator=(Server &&) = delete;
  void start_listening();
  void run();
  std::vector<pollfd> clients_poll{};
  Logger logger{"logfile"};
  std::unordered_map<int, Client> clients{};
  std::unordered_map<std::string, Group> groups{};
  unsigned int group_counter{}; // to build unique group ids
  std::unordered_map<std::string, std::vector<std::string>> room_items{};
  // Items a vendor can hand out (BUY), per NPC id, like room_items
  std::unordered_map<std::string, std::vector<std::string>> npc_stock{};
  // Where world.json places each item: a used item goes back there (USE)
  std::unordered_map<std::string, ItemHome> item_home{};
  // Rapid connection detection, per IP address
  std::unordered_map<std::string, RateWindow> connections_rate{};

private:
  void validate_world();
  void report_command_failure(Client &client, const Command &command,
                              std::string_view error);
  void check_command_flood(Client &client);
  void log_world(std::string_view event, const Client &client,
                 nlohmann::json fields);
  void check_rapid_connections(const std::string &ip);
  void log_rejected_line(const Client &client, std::string_view reason,
                         nlohmann::json details = nlohmann::json::object());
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
  static const nlohmann::json *current_enemy(const Client &client);
  void finish_combat_round(Client &client, int damage, int taken,
                           std::string_view status);
  void change_room(Client &client, std::string destination);
  void quest(Client &client, Command &command);
  void quests(Client &client, Command &command);
  void advance_quests(Client &client, std::string_view type,
                      std::string_view target);
  const nlohmann::json *accept_next_quest(Client &client,
                                          const std::string &giver);
  int held_for_quest(const Client &client, const nlohmann::json &quest) const;
  void finish_quest(Client &client, QuestProgress &quest,
                    const nlohmann::json &data);
  void take(Client &client, Command &command);
  void drop(Client &client, Command &command);
  void use(Client &client, Command &command);
  void buy(Client &client, Command &command);
  void train(Client &client, Command &command);
  void rest(Client &client, Command &command);
  void return_home(const std::string &item);
  void drop_on_disconnect(const std::string &room,
                          std::vector<std::string> &inventory);
  void load_room_items();
};
