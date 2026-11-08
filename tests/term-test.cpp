#include "../src/term.cpp"

#include <cassert>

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
}
