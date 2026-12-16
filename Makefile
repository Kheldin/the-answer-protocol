SERVER_NAME = server.out
CLI_NAME    = cli.out
GUI_NAME		= gui.out

CXX         = clang++ 

NLOHMANN_DIR     ?= $(HOME)/.brew/opt/nlohmann-json
NLOHMANN_MIN_VER  = 3.11.0
RAYLIB_DIR       ?= $(HOME)/.brew/opt/raylib
RAYLIB_MIN_VER    = 5.0
PKG_CONFIG_EXTRA := $(NLOHMANN_DIR)/share/pkgconfig:$(RAYLIB_DIR)/lib/pkgconfig:$(PKG_CONFIG_PATH)

NLOHMANN_INC := $(or $(if $(wildcard $(NLOHMANN_DIR)/include),-I$(NLOHMANN_DIR)/include),$(shell PKG_CONFIG_PATH="$(PKG_CONFIG_EXTRA)" pkg-config --cflags nlohmann_json 2>/dev/null))
CXXFLAGS     = -stdlib=libc++ -Wall -Wextra -Werror -g3 -std=c++23 -MMD -MP -Iinclude $(NLOHMANN_INC) -pthread

RAYLIB_INC   := $(or $(if $(wildcard $(RAYLIB_DIR)/include),-I$(RAYLIB_DIR)/include),$(shell PKG_CONFIG_PATH="$(PKG_CONFIG_EXTRA)" pkg-config --cflags raylib 2>/dev/null))
RAYLIB_LIB   := $(or $(wildcard $(RAYLIB_DIR)/lib/libraylib.a),$(shell PKG_CONFIG_PATH="$(PKG_CONFIG_EXTRA)" pkg-config --libs raylib 2>/dev/null),-lraylib)
CXXFLAGS     += $(RAYLIB_INC)
GUIFLAGS     = $(RAYLIB_LIB) -lGL -lm -lpthread -ldl -lrt -lX11

OBJ_DIR     = obj

SERVER_SRCS = src/network/server.cpp src/utils/logger.cpp src/network/server_commands.cpp src/utils/utils.cpp src/network/group_commands.cpp src/player.cpp \
			  src/network/world_check.cpp
CLI_SRCS    = src/cli/cli_client.cpp src/cli/cli_main.cpp
GUI_SRCS	= src/gui/client_gui.cpp src/gui/asset_manager.cpp src/gui/button.cpp \
			  src/gui/room.cpp src/gui/inventory.cpp src/gui/item.cpp src/gui/quest.cpp \
			  src/gui/quest_log.cpp src/player.cpp src/gui/world_controller.cpp src/gui/mini_games.cpp \
			  src/gui/hud_renderer.cpp src/gui/game_app.cpp src/cli/cli_client.cpp src/gui/chat_box.cpp

SERVER_OBJS = $(SERVER_SRCS:%.cpp=$(OBJ_DIR)/%.o)
CLI_OBJS    = $(CLI_SRCS:%.cpp=$(OBJ_DIR)/%.o)
GUI_OBJS    = $(GUI_SRCS:%.cpp=$(OBJ_DIR)/%.o)
DEPS        = $(SERVER_OBJS:.o=.d) $(CLI_OBJS:.o=.d) $(GUI_OBJS:.o=.d)

LLVM_BIN     ?= $(HOME)/.brew/opt/llvm/bin
CLANG_FORMAT ?= $(or $(shell command -v clang-format 2>/dev/null),$(LLVM_BIN)/clang-format)
CLANG_TIDY   ?= $(or $(shell command -v clang-tidy 2>/dev/null),$(LLVM_BIN)/clang-tidy)
LINT_SRCS    = $(sort $(SERVER_SRCS) $(CLI_SRCS) $(GUI_SRCS))
STYLE_FILES  = $(LINT_SRCS) $(sort $(wildcard include/*.hpp include/*/*.hpp))
LINT_FLAGS   = $(filter-out -MMD -MP -g3,$(CXXFLAGS))
TIDY_TARGETS = $(LINT_SRCS:%=tidy/%)
NPROC        := $(shell nproc 2>/dev/null || echo 4)

all: $(SERVER_NAME) $(CLI_NAME) $(GUI_NAME)

$(SERVER_NAME): $(SERVER_OBJS)
	$(CXX) $(CXXFLAGS) $(SERVER_OBJS) -o $@

$(CLI_NAME): $(CLI_OBJS)
	$(CXX) $(CXXFLAGS) $(CLI_OBJS) -o $@

$(GUI_NAME): $(GUI_OBJS)
	$(CXX) $(CXXFLAGS) $(GUI_OBJS) -o $@ $(GUIFLAGS)

$(OBJ_DIR)/%.o: %.cpp Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Dependencies through Homebrew: nlohmann-json (server), raylib (GUI) and
# llvm (clang-format and clang-tidy, for lint and format)
install:
	@command -v brew >/dev/null 2>&1 || { echo "Homebrew not found: install nlohmann-json (>= $(NLOHMANN_MIN_VER)), raylib (>= $(RAYLIB_MIN_VER)) and llvm, then run make NLOHMANN_DIR=<prefix> RAYLIB_DIR=<prefix> LLVM_BIN=<prefix>/bin"; exit 1; }
	brew install nlohmann-json raylib llvm
	@$(MAKE) --no-print-directory check-deps

# Verify minimum library versions via pkg-config (works with Homebrew or system installs)
check-deps:
	@command -v pkg-config >/dev/null 2>&1 || { echo "pkg-config not found: skipping version check"; exit 0; }
	@PKG_CONFIG_PATH="$(PKG_CONFIG_EXTRA)" pkg-config --atleast-version=$(NLOHMANN_MIN_VER) nlohmann_json \
		|| { echo "Error: nlohmann_json >= $(NLOHMANN_MIN_VER) required (run make install)"; exit 1; }
	@PKG_CONFIG_PATH="$(PKG_CONFIG_EXTRA)" pkg-config --atleast-version=$(RAYLIB_MIN_VER) raylib \
		|| { echo "Error: raylib >= $(RAYLIB_MIN_VER) required (run make install)"; exit 1; }
	@echo "Dependencies OK: nlohmann_json $$(PKG_CONFIG_PATH="$(PKG_CONFIG_EXTRA)" pkg-config --modversion nlohmann_json), raylib $$(PKG_CONFIG_PATH="$(PKG_CONFIG_EXTRA)" pkg-config --modversion raylib)"

run-server: $(SERVER_NAME)
	./$(SERVER_NAME)

run-server-valgrind: $(SERVER_NAME)
	valgrind -s --leak-check=full --show-leak-kinds=all --track-fds=yes ./$(SERVER_NAME)

run-client: $(CLI_NAME)
	./$(CLI_NAME)

run-client-gui: $(GUI_NAME)
	./$(GUI_NAME)

clean:
	rm -rf $(OBJ_DIR)

fclean: clean
	rm -f $(SERVER_NAME) $(CLI_NAME) $(GUI_NAME)

re: fclean all

# Style: .clang-format (LLVM style) and .clang-tidy, on every built source and
# every header. lint changes nothing and fails on any problem; format rewrites
# the files in the clang-format style.
lint:
	$(CLANG_FORMAT) --dry-run --Werror $(STYLE_FILES)
	@$(MAKE) --no-print-directory -j$(NPROC) $(TIDY_TARGETS)

# One clang-tidy per source, run in parallel by lint
$(TIDY_TARGETS): tidy/%:
	@echo "clang-tidy $*"
	@$(CLANG_TIDY) --quiet $* -- $(LINT_FLAGS) 2>/dev/null

format:
	$(CLANG_FORMAT) -i $(STYLE_FILES)

-include $(DEPS)

.PHONY: all install check-deps clean fclean re run-server run-server-valgrind run-client run-client-gui lint format $(TIDY_TARGETS)
