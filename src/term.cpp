#include "term.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr const char *kSocketName = "term.sock";
constexpr const char *kEventsSocketName = "events.sock";
constexpr const char *kMachineCtl = "/usr/bin/machinectl";
constexpr const char *kWsMagic = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
constexpr std::size_t kMaxHttp = 8192;
constexpr std::size_t kMaxFrame = 32 * 1024;
constexpr std::size_t kMaxSessions = 16;
constexpr std::size_t kMaxStreams = 16;
// Changes within this window go out as one event.
constexpr std::int64_t kSettleMs = 250;
constexpr std::int64_t kHeartbeatMs = 25000;
constexpr std::int64_t kRewatchMs = 5000;
volatile sig_atomic_t g_running = 1;

void OnStop(int) { g_running = 0; }

bool ValidMachineName(std::string_view name) {
  if (name.empty() || name.size() > 64)
    return false;
  if (!std::isalnum(static_cast<unsigned char>(name[0])))
    return false;
  for (const unsigned char character : name) {
    if (!std::isalnum(character) && character != '-' && character != '_')
      return false;
  }
  return true;
}

void Sha1(const std::uint8_t *data, std::size_t length, std::uint8_t out[20]) {
  std::uint32_t h0 = 0x67452301, h1 = 0xEFCDAB89, h2 = 0x98BADCFE,
                h3 = 0x10325476, h4 = 0xC3D2E1F0;
  const std::uint64_t bit_length = static_cast<std::uint64_t>(length) * 8;
  std::vector<std::uint8_t> message(data, data + length);
  message.push_back(0x80);
  while ((message.size() % 64) != 56)
    message.push_back(0);
  for (int i = 7; i >= 0; --i)
    message.push_back(static_cast<std::uint8_t>((bit_length >> (i * 8)) & 0xff));
  auto rotl = [](std::uint32_t value, int bits) {
    return (value << bits) | (value >> (32 - bits));
  };
  for (std::size_t offset = 0; offset < message.size(); offset += 64) {
    std::uint32_t w[80];
    for (int i = 0; i < 16; ++i) {
      w[i] = (static_cast<std::uint32_t>(message[offset + i * 4]) << 24) |
             (static_cast<std::uint32_t>(message[offset + i * 4 + 1]) << 16) |
             (static_cast<std::uint32_t>(message[offset + i * 4 + 2]) << 8) |
             static_cast<std::uint32_t>(message[offset + i * 4 + 3]);
    }
    for (int i = 16; i < 80; ++i)
      w[i] = rotl(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    std::uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
    for (int i = 0; i < 80; ++i) {
      std::uint32_t f, k;
      if (i < 20) {
        f = (b & c) | ((~b) & d);
        k = 0x5A827999;
      } else if (i < 40) {
        f = b ^ c ^ d;
        k = 0x6ED9EBA1;
      } else if (i < 60) {
        f = (b & c) | (b & d) | (c & d);
        k = 0x8F1BBCDC;
      } else {
        f = b ^ c ^ d;
        k = 0xCA62C1D6;
      }
      const std::uint32_t temp = rotl(a, 5) + f + e + k + w[i];
      e = d;
      d = c;
      c = rotl(b, 30);
      b = a;
      a = temp;
    }
    h0 += a;
    h1 += b;
    h2 += c;
    h3 += d;
    h4 += e;
  }
  const std::uint32_t digest[5] = {h0, h1, h2, h3, h4};
  for (int i = 0; i < 5; ++i) {
    out[i * 4] = static_cast<std::uint8_t>(digest[i] >> 24);
    out[i * 4 + 1] = static_cast<std::uint8_t>(digest[i] >> 16);
    out[i * 4 + 2] = static_cast<std::uint8_t>(digest[i] >> 8);
    out[i * 4 + 3] = static_cast<std::uint8_t>(digest[i]);
  }
}

std::string Base64(const std::uint8_t *data, std::size_t length) {
  static const char kTable[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve(((length + 2) / 3) * 4);
  for (std::size_t i = 0; i < length; i += 3) {
    const std::uint32_t n = (static_cast<std::uint32_t>(data[i]) << 16) |
                            ((i + 1 < length ? data[i + 1] : 0) << 8) |
                            (i + 2 < length ? data[i + 2] : 0);
    out.push_back(kTable[(n >> 18) & 63]);
    out.push_back(kTable[(n >> 12) & 63]);
    out.push_back(i + 1 < length ? kTable[(n >> 6) & 63] : '=');
    out.push_back(i + 2 < length ? kTable[n & 63] : '=');
  }
  return out;
}

bool HeaderEquals(std::string_view left, std::string_view right) {
  if (left.size() != right.size())
    return false;
  for (std::size_t i = 0; i < left.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(left[i])) !=
        std::tolower(static_cast<unsigned char>(right[i])))
      return false;
  }
  return true;
}

std::string HeaderValue(std::string_view request, std::string_view name) {
  std::size_t line = 0;
  while (line < request.size()) {
    const auto end = request.find("\r\n", line);
    if (end == std::string_view::npos)
      break;
    const std::string_view row = request.substr(line, end - line);
    const auto colon = row.find(':');
    if (colon != std::string_view::npos && HeaderEquals(row.substr(0, colon), name)) {
      std::size_t begin = colon + 1;
      while (begin < row.size() &&
             (row[begin] == ' ' || row[begin] == '\t'))
        ++begin;
      return std::string(row.substr(begin));
    }
    line = end + 2;
  }
  return {};
}

std::string QueryValue(std::string_view target, std::string_view key) {
  const auto query = target.find('?');
  if (query == std::string_view::npos)
    return {};
  std::string_view rest = target.substr(query + 1);
  while (!rest.empty()) {
    const auto amp = rest.find('&');
    const std::string_view pair =
        amp == std::string_view::npos ? rest : rest.substr(0, amp);
    const auto eq = pair.find('=');
    if (eq != std::string_view::npos && pair.substr(0, eq) == key)
      return std::string(pair.substr(eq + 1));
    if (amp == std::string_view::npos)
      break;
    rest = rest.substr(amp + 1);
  }
  return {};
}

bool DecodeQueryValue(std::string_view encoded, std::string &value) {
  value.clear();
  auto hex = [](char character) {
    if (character >= '0' && character <= '9') return character - '0';
    if (character >= 'a' && character <= 'f') return character - 'a' + 10;
    if (character >= 'A' && character <= 'F') return character - 'A' + 10;
    return -1;
  };
  for (std::size_t index = 0; index < encoded.size(); ++index) {
    if (encoded[index] == '%') {
      if (index + 2 >= encoded.size()) return false;
      const int high = hex(encoded[index + 1]), low = hex(encoded[index + 2]);
      if (high < 0 || low < 0) return false;
      value.push_back(static_cast<char>(high * 16 + low));
      index += 2;
    } else {
      value.push_back(encoded[index] == '+' ? ' ' : encoded[index]);
    }
  }
  return true;
}

bool ValidShellPath(std::string_view path) {
  if (path.size() < 2 || path.size() > 256 || path.front() != '/' || path.back() == '/') return false;
  for (const unsigned char character : path) {
    if (!((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
          (character >= '0' && character <= '9') || character == '/' || character == '_' ||
          character == '-' || character == '.' || character == '+')) return false;
  }
  std::size_t begin = 1;
  while (begin < path.size()) {
    const auto end = path.find('/', begin);
    const auto part = path.substr(begin, end == std::string_view::npos ? end : end - begin);
    if (part.empty() || part == "." || part == "..") return false;
    if (end == std::string_view::npos) break;
    begin = end + 1;
  }
  return true;
}

int ParsePositive(const std::string &text, int fallback, int max_value) {
  if (text.empty())
    return fallback;
  int value = 0;
  for (const unsigned char character : text) {
    if (!std::isdigit(character))
      return fallback;
    value = value * 10 + (character - '0');
    if (value > max_value)
      return max_value;
  }
  return value < 1 ? fallback : value;
}

bool WriteAll(int fd, const void *data, std::size_t length) {
  const auto *bytes = static_cast<const std::uint8_t *>(data);
  std::size_t written = 0;
  while (g_running && written < length) {
    const ssize_t n = write(fd, bytes + written, length - written);
    if (n < 0) {
      if (errno == EINTR)
        continue;
      return false;
    }
    if (n == 0)
      return false;
    written += static_cast<std::size_t>(n);
  }
  return written == length;
}

bool SendHttp(int fd, int status, const char *reason, const char *body) {
  char header[256];
  const int body_length = static_cast<int>(std::strlen(body));
  const int n = std::snprintf(
      header, sizeof(header),
      "HTTP/1.1 %d %s\r\nContent-Type: text/plain\r\nContent-Length: %d\r\n"
      "Connection: close\r\n\r\n",
      status, reason, body_length);
  if (n < 0 || static_cast<std::size_t>(n) >= sizeof(header))
    return false;
  return WriteAll(fd, header, static_cast<std::size_t>(n)) &&
         WriteAll(fd, body, static_cast<std::size_t>(body_length));
}

bool SendWsFrame(int fd, std::uint8_t opcode, const void *data,
                 std::size_t length) {
  std::uint8_t header[10];
  header[0] = static_cast<std::uint8_t>(0x80 | opcode);
  std::size_t header_length = 2;
  if (length < 126) {
    header[1] = static_cast<std::uint8_t>(length);
  } else if (length <= 0xffff) {
    header[1] = 126;
    header[2] = static_cast<std::uint8_t>(length >> 8);
    header[3] = static_cast<std::uint8_t>(length);
    header_length = 4;
  } else {
    return false;
  }
  return WriteAll(fd, header, header_length) &&
         (length == 0 || WriteAll(fd, data, length));
}

bool ReadExact(int fd, void *data, std::size_t length) {
  auto *bytes = static_cast<std::uint8_t *>(data);
  std::size_t got = 0;
  while (g_running && got < length) {
    const ssize_t n = read(fd, bytes + got, length - got);
    if (n < 0) {
      if (errno == EINTR)
        continue;
      return false;
    }
    if (n == 0)
      return false;
    got += static_cast<std::size_t>(n);
  }
  return got == length;
}

bool ReadWsFrame(int fd, std::uint8_t &opcode, std::string &payload) {
  std::uint8_t header[2];
  if (!ReadExact(fd, header, 2))
    return false;
  opcode = header[0] & 0x0f;
  const bool masked = (header[1] & 0x80) != 0;
  std::uint64_t length = header[1] & 0x7f;
  if (length == 126) {
    std::uint8_t ext[2];
    if (!ReadExact(fd, ext, 2))
      return false;
    length = (static_cast<std::uint64_t>(ext[0]) << 8) | ext[1];
  } else if (length == 127) {
    return false;
  }
  if (length > kMaxFrame)
    return false;
  std::uint8_t mask[4] = {};
  if (masked && !ReadExact(fd, mask, 4))
    return false;
  payload.assign(static_cast<std::size_t>(length), '\0');
  if (length > 0 && !ReadExact(fd, payload.data(), static_cast<std::size_t>(length)))
    return false;
  if (masked) {
    for (std::size_t i = 0; i < payload.size(); ++i)
      payload[i] = static_cast<char>(static_cast<unsigned char>(payload[i]) ^
                                     mask[i % 4]);
  }
  return true;
}

void ApplyWinsize(int fd, int cols, int rows) {
  if (cols < 2 || rows < 2)
    return;
  struct winsize size {};
  size.ws_col = static_cast<unsigned short>(cols);
  size.ws_row = static_cast<unsigned short>(rows);
  ioctl(fd, TIOCSWINSZ, &size);
}

int OpenPty(int cols, int rows) {
  const int master = posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
  if (master < 0)
    return -1;
  if (grantpt(master) != 0 || unlockpt(master) != 0) {
    close(master);
    return -1;
  }
  ApplyWinsize(master, cols, rows);
  return master;
}

std::string MachineLeader(const std::string &name) {
  int pipefd[2];
  if (pipe(pipefd) != 0)
    return {};
  const pid_t child = fork();
  if (child < 0) {
    close(pipefd[0]);
    close(pipefd[1]);
    return {};
  }
  if (child == 0) {
    close(pipefd[0]);
    if (dup2(pipefd[1], STDOUT_FILENO) < 0)
      _exit(127);
    close(pipefd[1]);
    execl(kMachineCtl, "machinectl", "show", "-p", "Leader", "--value",
          name.c_str(), static_cast<char *>(nullptr));
    _exit(127);
  }
  close(pipefd[1]);
  char buffer[64];
  const ssize_t n = read(pipefd[0], buffer, sizeof(buffer) - 1);
  close(pipefd[0]);
  int status = 0;
  waitpid(child, &status, 0);
  if (n <= 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
    return {};
  buffer[n] = 0;
  std::string pid;
  for (ssize_t i = 0; i < n; ++i) {
    if (buffer[i] >= '0' && buffer[i] <= '9')
      pid.push_back(buffer[i]);
  }
  return pid;
}

pid_t SpawnShell(int master, const std::string &name, const std::string &shell) {
  const char *slave_path = ptsname(master);
  if (slave_path == nullptr)
    return -1;
  const std::string leader = MachineLeader(name);
  const pid_t child = fork();
  if (child < 0)
    return -1;
  if (child > 0)
    return child;
  if (setsid() < 0)
    _exit(127);
  const int slave = open(slave_path, O_RDWR);
  if (slave < 0)
    _exit(127);
  ioctl(slave, TIOCSCTTY, 0);
  dup2(slave, STDIN_FILENO);
  dup2(slave, STDOUT_FILENO);
  dup2(slave, STDERR_FILENO);
  if (slave > STDERR_FILENO)
    close(slave);
  close(master);
  setenv("TERM", "xterm-256color", 1);
  setenv("PATH", "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin", 1);
  setenv("HOME", "/root", 1);
  if (!leader.empty())
    execl("/usr/bin/nsenter", "nsenter", "-t", leader.c_str(), "-m", "-u", "-i",
          "-n", "-p", "--root", "--wdns=/", "--", shell.c_str(), static_cast<char *>(nullptr));
  execl(kMachineCtl, "machinectl", "shell", "--quiet", name.c_str(), shell.c_str(),
        static_cast<char *>(nullptr));
  dprintf(STDERR_FILENO, "cannot start interpreter %s: %s\r\n", shell.c_str(), std::strerror(errno));
  _exit(127);
}

void StopShell(pid_t child) {
  if (child <= 0) return;
  int status = 0;
  const pid_t result = waitpid(child, &status, WNOHANG);
  if (result == child || (result < 0 && errno == ECHILD)) return;
  kill(-child, SIGHUP);
  for (int attempt = 0; attempt < 20; ++attempt) {
    const pid_t stopped = waitpid(child, &status, WNOHANG);
    if (stopped == child || (stopped < 0 && errno == ECHILD)) return;
    usleep(25000);
  }
  kill(-child, SIGKILL);
  waitpid(child, &status, 0);
}

void ReapWorkers(std::vector<pid_t> &workers) {
  workers.erase(std::remove_if(workers.begin(), workers.end(), [](pid_t worker) {
    const pid_t result = waitpid(worker, nullptr, WNOHANG);
    return result == worker || (result < 0 && errno == ECHILD);
  }), workers.end());
}

void StopWorkers(std::vector<pid_t> &workers) {
  for (const pid_t worker : workers) kill(worker, SIGTERM);
  // Allow each worker to close its PTY and reap its interpreter first.
  for (int attempt = 0; attempt < 80 && !workers.empty(); ++attempt) {
    ReapWorkers(workers);
    if (!workers.empty()) usleep(25000);
  }
  for (const pid_t worker : workers) {
    kill(worker, SIGKILL);
    while (waitpid(worker, nullptr, 0) < 0 && errno == EINTR) {}
  }
  workers.clear();
}

bool ServeSession(int client, const std::string &name, const std::string &shell, int cols, int rows) {
  const int master = OpenPty(cols, rows);
  if (master < 0) {
    SendWsFrame(client, 1, "pty unavailable\r\n", 16);
    return false;
  }
  const pid_t child = SpawnShell(master, name, shell);
  if (child < 0) {
    close(master);
    constexpr std::string_view message = "failed to start terminal\r\n";
    SendWsFrame(client, 1, message.data(), message.size());
    return false;
  }
  ApplyWinsize(master, cols, rows);
  while (g_running) {
    struct pollfd fds[2] = {{client, POLLIN, 0}, {master, POLLIN, 0}};
    const int ready = poll(fds, 2, 1000);
    if (ready < 0) {
      if (errno == EINTR)
        continue;
      break;
    }
    if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL))
      break;
    if (fds[1].revents & (POLLERR | POLLNVAL))
      break;
    if (fds[0].revents & POLLIN) {
      std::uint8_t opcode = 0;
      std::string payload;
      if (!ReadWsFrame(client, opcode, payload))
        break;
      if (opcode == 8)
        break;
      if (opcode == 9) {
        SendWsFrame(client, 10, payload.data(), payload.size());
        continue;
      }
      if (opcode == 1 && !payload.empty() && payload[0] == '{') {
        const auto cols_at = payload.find("\"cols\":");
        const auto rows_at = payload.find("\"rows\":");
        if (cols_at != std::string::npos && rows_at != std::string::npos) {
          ApplyWinsize(master, ParsePositive(payload.substr(cols_at + 7), cols, 240),
                       ParsePositive(payload.substr(rows_at + 7), rows, 120));
        }
        continue;
      }
      if ((opcode == 1 || opcode == 2) && !payload.empty()) {
        if (!WriteAll(master, payload.data(), payload.size()))
          break;
      }
    }
    if (fds[1].revents & POLLIN) {
      char buffer[1024];
      const ssize_t n = read(master, buffer, sizeof(buffer));
      if (n <= 0)
        break;
      if (!SendWsFrame(client, 2, buffer, static_cast<std::size_t>(n)))
        break;
    }
    if (fds[1].revents & POLLHUP)
      break;
  }
  close(master);
  StopShell(child);
  SendWsFrame(client, 8, "", 0);
  return true;
}

// Reads one GET request head. Other methods and truncated heads get an error reply.
bool ReadRequest(int client, std::string &request, std::string &target) {
  request.clear();
  request.reserve(1024);
  char buffer[512];
  while (g_running && request.size() < kMaxHttp && request.find("\r\n\r\n") == std::string::npos) {
    const ssize_t n = read(client, buffer, sizeof(buffer));
    if (n < 0) {
      if (errno == EINTR)
        continue;
      return false;
    }
    if (n == 0)
      return false;
    request.append(buffer, static_cast<std::size_t>(n));
  }
  if (!g_running) return false;
  if (request.find("\r\n\r\n") == std::string::npos)
    return SendHttp(client, 400, "Bad Request", "truncated request\n"), false;
  if (request.compare(0, 4, "GET ") != 0)
    return SendHttp(client, 405, "Method Not Allowed", "GET only\n"), false;
  const auto target_end = request.find(' ', 4);
  if (target_end == std::string::npos)
    return false;
  target = request.substr(4, target_end - 4);
  return true;
}

bool Handshake(int client, std::string &name, std::string &shell, int &cols, int &rows) {
  std::string request;
  std::string target;
  if (!ReadRequest(client, request, target))
    return false;
  name = QueryValue(target, "name");
  cols = ParsePositive(QueryValue(target, "cols"), 80, 240);
  rows = ParsePositive(QueryValue(target, "rows"), 24, 120);
  if (!ValidMachineName(name))
    return SendHttp(client, 400, "Bad Request", "invalid machine name\n"), false;
  const std::string encoded_shell = QueryValue(target, "shell");
  shell = "/bin/sh";
  if ((!encoded_shell.empty() && !DecodeQueryValue(encoded_shell, shell)) || !ValidShellPath(shell))
    return SendHttp(client, 400, "Bad Request", "invalid interpreter path\n"), false;
  const std::string upgrade = HeaderValue(request, "Upgrade");
  const std::string key = HeaderValue(request, "Sec-WebSocket-Key");
  if (upgrade.empty() || key.empty())
    return SendHttp(client, 426, "Upgrade Required", "websocket required\n"),
           false;
  std::string accept_src = key + kWsMagic;
  std::uint8_t digest[20];
  Sha1(reinterpret_cast<const std::uint8_t *>(accept_src.data()),
       accept_src.size(), digest);
  const std::string accept = Base64(digest, sizeof(digest));
  char response[256];
  const int n = std::snprintf(
      response, sizeof(response),
      "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
      "Connection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n",
      accept.c_str());
  if (n < 0 || static_cast<std::size_t>(n) >= sizeof(response))
    return false;
  return WriteAll(client, response, static_cast<std::size_t>(n));
}

void ServeTerminal(int client) {
  std::string name, shell;
  int cols = 80;
  int rows = 24;
  if (Handshake(client, name, shell, cols, rows) && g_running)
    ServeSession(client, name, shell, cols, rows);
}

std::int64_t NowMs() {
  timespec now {};
  clock_gettime(CLOCK_MONOTONIC, &now);
  return static_cast<std::int64_t>(now.tv_sec) * 1000 + now.tv_nsec / 1000000;
}

constexpr std::string_view kEventStreamHead =
    "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\n"
    "X-Accel-Buffering: no\r\nConnection: close\r\nTransfer-Encoding: chunked\r\n\r\n";

bool SendChunk(int fd, std::string_view data) {
  if (data.empty())
    return true;
  char prefix[24];
  const int n = std::snprintf(prefix, sizeof(prefix), "%zx\r\n", data.size());
  return n > 0 && WriteAll(fd, prefix, static_cast<std::size_t>(n)) &&
         WriteAll(fd, data.data(), data.size()) && WriteAll(fd, "\r\n", 2);
}

void EndStream(int fd) { WriteAll(fd, "0\r\n\r\n", 5); }

bool StartStream(int fd) {
  // Reconnect after a dropped stream sooner than the 5 s browser default.
  return WriteAll(fd, kEventStreamHead.data(), kEventStreamHead.size()) &&
         SendChunk(fd, "retry: 3000\n\n");
}

// One server-sent event. Each line becomes a data field; CR would also end a
// line, so it is dropped.
std::string EventFrame(std::string_view event, std::string_view data) {
  std::string frame;
  frame.reserve(data.size() + event.size() + 16);
  if (!event.empty())
    frame.append("event: ").append(event).push_back('\n');
  frame += "data: ";
  for (const char character : data) {
    if (character == '\n')
      frame += "\ndata: ";
    else if (character != '\r')
      frame.push_back(character);
  }
  frame += "\n\n";
  return frame;
}

// The browser only reads from this connection when it closes it.
bool ClientClosed(int client) {
  char buffer[256];
  const ssize_t n = recv(client, buffer, sizeof(buffer), MSG_DONTWAIT);
  return n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR);
}

int PollTimeout(std::int64_t wake, std::int64_t now) {
  return static_cast<int>(std::clamp<std::int64_t>(wake - now, 0, kHeartbeatMs));
}

struct WatchedDirectory {
  std::string path;
  bool pulls = false;
  int wd = -1;
};

// Sends the inventory and pull progress once, then again whenever a watched
// directory changes and the result differs from what the page already has.
bool ServeStatus(int client, const StatusFeed &feed) {
  const int notify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
  if (notify < 0)
    return SendHttp(client, 503, "Service Unavailable", "cannot watch containers\n"), false;
  std::vector<WatchedDirectory> watches;
  for (const std::string &path : feed.inventory_paths)
    if (!path.empty()) watches.push_back({path, false});
  for (const std::string &path : feed.pull_paths)
    if (!path.empty()) watches.push_back({path, true});
  constexpr std::uint32_t mask = IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO |
                                 IN_CLOSE_WRITE | IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR;
  bool inventory_dirty = true;
  bool pulls_dirty = true;
  // A directory created later, such as machined's state directory before the
  // first container starts, is watched once it exists.
  const auto watch_missing = [&] {
    bool missing = false;
    for (WatchedDirectory &watch : watches) {
      if (watch.wd >= 0) continue;
      watch.wd = inotify_add_watch(notify, watch.path.c_str(), mask);
      if (watch.wd < 0) missing = true;
      else (watch.pulls ? pulls_dirty : inventory_dirty) = true;
    }
    return missing;
  };
  bool missing = watch_missing();
  bool ok = StartStream(client);
  std::string list, images, pulls;
  std::int64_t now = NowMs();
  std::int64_t settle_at = now;
  std::int64_t last_write = now;
  std::int64_t rewatch_at = now + kRewatchMs;
  while (ok && g_running) {
    now = NowMs();
    const bool dirty = inventory_dirty || pulls_dirty;
    if (dirty && now >= settle_at) {
      std::string frames;
      if (inventory_dirty && feed.inventory != nullptr) {
        std::string next_list, next_images;
        feed.inventory(next_list, next_images);
        if (next_list != list) frames += EventFrame("list", list = std::move(next_list));
        if (next_images != images) frames += EventFrame("images", images = std::move(next_images));
      }
      if (pulls_dirty && feed.pulls != nullptr) {
        std::string next = feed.pulls();
        if (next != pulls) frames += EventFrame("pulls", pulls = std::move(next));
      }
      inventory_dirty = pulls_dirty = false;
      if (!frames.empty()) {
        ok = SendChunk(client, frames);
        last_write = NowMs();
      }
      continue;
    }
    if (missing && now >= rewatch_at) {
      missing = watch_missing();
      rewatch_at = now + kRewatchMs;
      if (!dirty && (inventory_dirty || pulls_dirty)) settle_at = now;
      continue;
    }
    if (now - last_write >= kHeartbeatMs) {
      ok = SendChunk(client, ":\n\n");
      last_write = now;
      continue;
    }
    std::int64_t wake = last_write + kHeartbeatMs;
    if (dirty) wake = std::min(wake, settle_at);
    if (missing) wake = std::min(wake, rewatch_at);
    struct pollfd fds[2] = {{client, POLLIN, 0}, {notify, POLLIN, 0}};
    const int ready = poll(fds, 2, PollTimeout(wake, now));
    if (ready < 0) {
      if (errno == EINTR)
        continue;
      break;
    }
    if ((fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) ||
        ((fds[0].revents & POLLIN) && ClientClosed(client)))
      break;
    if (!(fds[1].revents & POLLIN))
      continue;
    alignas(inotify_event) char buffer[4096];
    for (;;) {
      const ssize_t n = read(notify, buffer, sizeof(buffer));
      if (n <= 0)
        break;
      for (const char *at = buffer; at < buffer + n;) {
        const auto *event = reinterpret_cast<const inotify_event *>(at);
        at += sizeof(inotify_event) + event->len;
        if (event->mask & IN_Q_OVERFLOW) {
          inventory_dirty = pulls_dirty = true;
          continue;
        }
        for (WatchedDirectory &watch : watches) {
          if (watch.wd != event->wd) continue;
          (watch.pulls ? pulls_dirty : inventory_dirty) = true;
          if (event->mask & IN_IGNORED) {
            watch.wd = -1;
            if (!missing) rewatch_at = NowMs() + kRewatchMs;
            missing = true;
          }
        }
      }
    }
    // Settle from the first change, so a steady series still goes out.
    if (!dirty && (inventory_dirty || pulls_dirty)) settle_at = NowMs() + kSettleMs;
  }
  close(notify);
  if (ok) EndStream(client);
  return ok;
}

// Sends the latest 200 journal lines of a container, then each new line.
bool ServeLogs(int client, const std::string &unit) {
  int output[2];
  if (pipe2(output, O_CLOEXEC) != 0)
    return SendHttp(client, 503, "Service Unavailable", "cannot read logs\n"), false;
  const pid_t child = fork();
  if (child < 0) {
    close(output[0]);
    close(output[1]);
    return SendHttp(client, 503, "Service Unavailable", "cannot read logs\n"), false;
  }
  if (child == 0) {
    setpgid(0, 0);
    signal(SIGPIPE, SIG_DFL);
    const int null = open("/dev/null", O_RDONLY | O_CLOEXEC);
    if (null < 0 || dup2(null, STDIN_FILENO) < 0 || dup2(output[1], STDOUT_FILENO) < 0 ||
        dup2(output[1], STDERR_FILENO) < 0)
      _exit(127);
    setenv("SYSTEMD_COLORS", "0", 1);
    const std::string unit_argument = "--unit=" + unit;
    execl("/usr/bin/journalctl", "journalctl", "--no-pager", "--quiet", "--no-hostname",
          "--output=short-iso", "--lines=200", "--follow", unit_argument.c_str(),
          static_cast<char *>(nullptr));
    _exit(127);
  }
  close(output[1]);
  bool ok = StartStream(client);
  bool ended = false;
  std::string pending;
  std::int64_t last_write = NowMs();
  while (ok && g_running) {
    const std::int64_t now = NowMs();
    if (now - last_write >= kHeartbeatMs) {
      ok = SendChunk(client, ":\n\n");
      last_write = now;
      continue;
    }
    struct pollfd fds[2] = {{client, POLLIN, 0}, {output[0], POLLIN, 0}};
    const int ready = poll(fds, 2, PollTimeout(last_write + kHeartbeatMs, now));
    if (ready < 0) {
      if (errno == EINTR)
        continue;
      break;
    }
    if ((fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) ||
        ((fds[0].revents & POLLIN) && ClientClosed(client)))
      break;
    if (!(fds[1].revents & (POLLIN | POLLHUP | POLLERR)))
      continue;
    char buffer[4096];
    const ssize_t n = read(output[0], buffer, sizeof(buffer));
    if (n < 0 && errno == EINTR)
      continue;
    if (n <= 0) {
      ended = true;
      break;
    }
    pending.append(buffer, static_cast<std::size_t>(n));
    // Complete lines only, unless one line alone outgrows the read size.
    const auto newline = pending.rfind('\n');
    if (newline == std::string::npos && pending.size() < sizeof(buffer))
      continue;
    const std::size_t length = newline == std::string::npos ? pending.size() : newline;
    ok = SendChunk(client, EventFrame("", std::string_view(pending).substr(0, length)));
    pending.erase(0, newline == std::string::npos ? length : length + 1);
    last_write = NowMs();
  }
  close(output[0]);
  StopShell(child);
  if (ok && ended) {
    if (!pending.empty()) ok = SendChunk(client, EventFrame("", pending));
    // The page stops instead of reconnecting to a log that cannot be read.
    if (ok) ok = SendChunk(client, EventFrame("end", ""));
  }
  if (ok) EndStream(client);
  return ok;
}

void ServeEvents(int client, const StatusFeed &feed) {
  std::string request;
  std::string target;
  if (!ReadRequest(client, request, target))
    return;
  const std::string path = target.substr(0, target.find('?'));
  if (path == "/") {
    ServeStatus(client, feed);
    return;
  }
  if (path == "/logs") {
    const std::string name = QueryValue(target, "name");
    if (!ValidMachineName(name)) {
      SendHttp(client, 400, "Bad Request", "invalid machine name\n");
      return;
    }
    const std::string unit = feed.log_unit != nullptr ? feed.log_unit(name) : std::string();
    if (unit.empty()) {
      SendHttp(client, 404, "Not Found", "container not found\n");
      return;
    }
    ServeLogs(client, unit);
    return;
  }
  SendHttp(client, 404, "Not Found", "not found\n");
}

int ListenSocket(const std::string &path) {
  unlink(path.c_str());
  const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0)
    return -1;
  sockaddr_un address {};
  address.sun_family = AF_UNIX;
  if (path.size() >= sizeof(address.sun_path)) {
    close(fd);
    return -1;
  }
  std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
  if (bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0 ||
      listen(fd, static_cast<int>(kMaxSessions)) != 0) {
    close(fd);
    return -1;
  }
  chmod(path.c_str(), 0660);
  return fd;
}

} // namespace

int RunTerm(const StatusFeed &feed) {
  const char *directory = std::getenv("ONEKVM_EXTENSION_SOCKET");
  if (directory == nullptr || *directory == '\0') {
    std::fprintf(stderr, "onekvm-container: ONEKVM_EXTENSION_SOCKET is unset\n");
    return 1;
  }
  const std::string paths[2] = {std::string(directory) + "/" + kSocketName,
                                std::string(directory) + "/" + kEventsSocketName};
  struct sigaction action {};
  action.sa_handler = OnStop;
  sigemptyset(&action.sa_mask);
  sigaction(SIGTERM, &action, nullptr);
  sigaction(SIGINT, &action, nullptr);
  signal(SIGPIPE, SIG_IGN);
  int listeners[2] = {-1, -1};
  for (int index = 0; index < 2; ++index) {
    listeners[index] = ListenSocket(paths[index]);
    if (listeners[index] < 0) {
      std::fprintf(stderr, "onekvm-container: cannot listen on %s: %s\n",
                   paths[index].c_str(), std::strerror(errno));
      if (index == 1) {
        close(listeners[0]);
        unlink(paths[0].c_str());
      }
      return 1;
    }
  }
  // Terminal sessions and event streams have separate limits.
  std::vector<pid_t> workers[2];
  while (g_running) {
    ReapWorkers(workers[0]);
    ReapWorkers(workers[1]);
    struct pollfd fds[2] = {{listeners[0], POLLIN, 0}, {listeners[1], POLLIN, 0}};
    const int ready = poll(fds, 2, 1000);
    if (ready < 0) {
      if (errno == EINTR)
        continue;
      break;
    }
    for (int index = 0; index < 2 && g_running; ++index) {
      if (!(fds[index].revents & POLLIN))
        continue;
      const int client = accept4(listeners[index], nullptr, nullptr, SOCK_CLOEXEC);
      if (client < 0)
        continue;
      const bool stream = index == 1;
      std::vector<pid_t> &pool = workers[index];
      ReapWorkers(pool);
      // Bound stalled requests and writes as well as active terminals.
      const timeval timeout = {10, 0};
      setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
      setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
      if (pool.size() >= (stream ? kMaxStreams : kMaxSessions)) {
        SendHttp(client, 503, "Service Unavailable",
                 stream ? "event stream limit reached\n" : "terminal session limit reached\n");
        close(client);
        continue;
      }
      const pid_t worker = fork();
      if (worker == 0) {
        close(listeners[0]);
        close(listeners[1]);
        if (stream) ServeEvents(client, feed);
        else ServeTerminal(client);
        close(client);
        _exit(0);
      }
      if (worker > 0) pool.push_back(worker);
      else SendHttp(client, 503, "Service Unavailable",
                    stream ? "cannot start event stream\n" : "cannot start terminal session\n");
      close(client);
    }
  }
  for (int index = 0; index < 2; ++index) {
    close(listeners[index]);
    unlink(paths[index].c_str());
  }
  StopWorkers(workers[0]);
  StopWorkers(workers[1]);
  return 0;
}
