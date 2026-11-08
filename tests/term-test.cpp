#include "../src/term.cpp"

#include <cassert>
#include <fstream>
#include <sys/prctl.h>

struct HandshakeResult {
  bool accepted = false;
  std::string name;
  std::string shell;
  int cols = 0;
  int rows = 0;
  std::string response;
};

HandshakeResult Request(const std::string &query) {
  int sockets[2];
  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
  const std::string request = "GET /term?name=demo&cols=100&rows=40" + query +
      " HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
      "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n";
  assert(WriteAll(sockets[0], request.data(), request.size()));
  HandshakeResult result;
  result.accepted = Handshake(sockets[1], result.name, result.shell, result.cols, result.rows);
  char buffer[1024];
  const auto size = read(sockets[0], buffer, sizeof(buffer));
  assert(size > 0);
  result.response.assign(buffer, static_cast<std::size_t>(size));
  close(sockets[0]);
  close(sockets[1]);
  return result;
}

void ConcurrentSessions() {
  char directory[] = "/tmp/onekvm-term-test-XXXXXX";
  assert(mkdtemp(directory));
  const std::string path = std::string(directory) + "/term.sock";
  const pid_t server = fork();
  assert(server >= 0);
  if (server == 0) {
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    setenv("ONEKVM_EXTENSION_SOCKET", directory, 1);
    _exit(RunTerm());
  }
  auto connect = [&]() {
    const int client = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    assert(client >= 0);
    sockaddr_un address {};
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
    bool connected = false;
    for (int attempt = 0; attempt < 100; ++attempt) {
      if (::connect(client, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0) {
        connected = true;
        break;
      }
      usleep(10000);
    }
    assert(connected);
    return client;
  };
  auto response = [](int client) {
    pollfd ready = {client, POLLIN, 0};
    assert(poll(&ready, 1, 1500) > 0);
    char buffer[1024];
    const auto size = read(client, buffer, sizeof(buffer));
    assert(size > 0);
    return std::string(buffer, static_cast<std::size_t>(size));
  };
  std::vector<int> held = {connect()};
  assert(WriteAll(held[0], "GET /", 5));
  // A stalled handshake must not block the next container's WebSocket.
  const int websocket = connect();
  const std::string request = "GET /term?name=demo HTTP/1.1\r\nUpgrade: websocket\r\n"
      "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n";
  assert(WriteAll(websocket, request.data(), request.size()));
  assert(response(websocket).find("101 Switching Protocols") != std::string::npos);
  close(websocket);
  usleep(100000);

  while (held.size() < kMaxSessions) held.push_back(connect());
  const int excess = connect();
  assert(response(excess).find("503 Service Unavailable") != std::string::npos);
  close(excess);
  close(held.back());
  held.pop_back();
  bool recovered = false;
  for (int attempt = 0; attempt < 100; ++attempt) {
    const int client = connect();
    const std::string invalid = "POST / HTTP/1.1\r\n\r\n";
    assert(WriteAll(client, invalid.data(), invalid.size()));
    recovered = response(client).find("405 Method Not Allowed") != std::string::npos;
    close(client);
    if (recovered) break;
    usleep(10000);
  }
  assert(recovered);
  // Shutdown interrupts blocked readers and reaps every worker.
  std::vector<pid_t> workers;
  std::ifstream children("/proc/" + std::to_string(server) + "/task/" + std::to_string(server) + "/children");
  for (pid_t worker; children >> worker;) workers.push_back(worker);
  assert(!workers.empty());
  assert(kill(server, SIGTERM) == 0);
  int status = 0;
  pid_t stopped = 0;
  for (int attempt = 0; attempt < 120 && stopped == 0; ++attempt) {
    stopped = waitpid(server, &status, WNOHANG);
    if (stopped == 0) usleep(25000);
  }
  assert(stopped == server && WIFEXITED(status) && WEXITSTATUS(status) == 0);
  for (const pid_t worker : workers) assert(kill(worker, 0) < 0 && errno == ESRCH);
  for (const int client : held) {
    pollfd ready = {client, POLLIN, 0};
    assert(poll(&ready, 1, 100) > 0);
    char byte;
    assert(read(client, &byte, 1) <= 0);
    close(client);
  }
  assert(access(path.c_str(), F_OK) < 0);
  assert(rmdir(directory) == 0);
}

int main() {
  for (const auto *path : {"/bin/sh", "/bin/bash", "/usr/bin/fish", "/usr/local/bin/python3.12", "/opt/c++"})
    assert(ValidShellPath(path));
  for (const auto *path : {"", "/", "bash", "//bin/sh", "/bin/../sh", "/bin/./sh", "/bin/sh/",
                           "/bin/sh -c id", "/bin/sh;id", "/bin/sh\n", "/bin/sh&name=host"})
    assert(!ValidShellPath(path));
  assert(ValidShellPath("/" + std::string(255, 'a')));
  assert(!ValidShellPath("/" + std::string(256, 'a')));

  const auto legacy = Request("");
  assert(legacy.accepted && legacy.shell == "/bin/sh");
  assert(legacy.name == "demo" && legacy.cols == 100 && legacy.rows == 40);
  assert(legacy.response.find("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") != std::string::npos);
  const auto bash = Request("&shell=%2Fbin%2Fbash");
  assert(bash.accepted && bash.shell == "/bin/bash");
  const auto custom = Request("&shell=%2fusr%2flocal%2fbin%2fpython3.12");
  assert(custom.accepted && custom.shell == "/usr/local/bin/python3.12");
  assert(Request("&shell=%2Fopt%2Fc%2B%2B").shell == "/opt/c++");
  for (const auto *encoded : {"sh", "%2F", "%2Fbin%2Fsh+-c+id", "%2Fbin%2F..%2Fsh",
                              "%2Fbin%2Fsh%00", "%2Fbin%2Fsh%0A", "%252Fbin%252Fsh", "%2", "%gg"}) {
    const auto rejected = Request(std::string("&shell=") + encoded);
    assert(!rejected.accepted && rejected.response.find("400 Bad Request") != std::string::npos);
  }

  int ready[2];
  assert(pipe(ready) == 0);
  const pid_t child = fork();
  assert(child >= 0);
  if (child == 0) {
    close(ready[0]);
    if (setsid() < 0) _exit(1);
    signal(SIGHUP, SIG_IGN);
    WriteAll(ready[1], "1", 1);
    close(ready[1]);
    for (;;) pause();
  }
  close(ready[1]);
  char byte;
  assert(read(ready[0], &byte, 1) == 1);
  close(ready[0]);
  StopShell(child);
  int status;
  assert(waitpid(child, &status, WNOHANG) == -1 && errno == ECHILD);
  ConcurrentSessions();
}
