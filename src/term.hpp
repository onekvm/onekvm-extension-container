#pragma once

#include <string>
#include <vector>

// Container state pushed to the page as server-sent events.
struct StatusFeed {
  // JSON bodies of the "list" and "images" events.
  void (*inventory)(std::string &list, std::string &images) = nullptr;
  // JSON body of the "pulls" event.
  std::string (*pulls)() = nullptr;
  // Journal unit of a saved container, or empty when there is none.
  std::string (*log_unit)(const std::string &name) = nullptr;
  // Directories whose entries change with the inventory or the pulls.
  std::vector<std::string> inventory_paths;
  std::vector<std::string> pull_paths;
};

// Listens on $ONEKVM_EXTENSION_SOCKET: term.sock bridges a selected container
// interpreter over WebSocket; events.sock streams the container inventory,
// pull progress and container logs.
int RunTerm(const StatusFeed &feed);
