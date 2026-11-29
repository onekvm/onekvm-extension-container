#include "term.hpp"

#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <net/if.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::string_view kExtensionID = "container";
constexpr std::size_t kMaxControllerInput = 1U << 20;
constexpr int kCommandTimeoutSeconds = 8;

void SkipWhitespace(std::string_view input, std::size_t &position) {
  while (position < input.size() &&
         std::isspace(static_cast<unsigned char>(input[position])))
    ++position;
}

bool ParseJSONString(std::string_view input, std::size_t &position,
                     std::string &output);

bool SkipJSONValue(std::string_view input, std::size_t &position,
                   unsigned depth) {
  if (depth > 32)
    return false;
  SkipWhitespace(input, position);
  if (position >= input.size())
    return false;
  if (input[position] == '"') {
    std::string ignored;
    return ParseJSONString(input, position, ignored);
  }
  if (input[position] == '{') {
    ++position;
    SkipWhitespace(input, position);
    if (position < input.size() && input[position] == '}') {
      ++position;
      return true;
    }
    while (position < input.size()) {
      std::string key;
      if (!ParseJSONString(input, position, key))
        return false;
      SkipWhitespace(input, position);
      if (position >= input.size() || input[position++] != ':' ||
          !SkipJSONValue(input, position, depth + 1))
        return false;
      SkipWhitespace(input, position);
      if (position < input.size() && input[position] == ',') {
        ++position;
        SkipWhitespace(input, position);
        continue;
      }
      if (position < input.size() && input[position] == '}') {
        ++position;
        return true;
      }
      return false;
    }
    return false;
  }
  if (input[position] == '[') {
    ++position;
    SkipWhitespace(input, position);
    if (position < input.size() && input[position] == ']') {
      ++position;
      return true;
    }
    while (SkipJSONValue(input, position, depth + 1)) {
      SkipWhitespace(input, position);
      if (position < input.size() && input[position] == ',') {
        ++position;
        SkipWhitespace(input, position);
        continue;
      }
      if (position < input.size() && input[position] == ']') {
        ++position;
        return true;
      }
      return false;
    }
    return false;
  }
  if (input.compare(position, 4, "true") == 0) {
    position += 4;
    return true;
  }
  if (input.compare(position, 5, "false") == 0) {
    position += 5;
    return true;
  }
  if (input.compare(position, 4, "null") == 0) {
    position += 4;
    return true;
  }
  if (input[position] == '-' ||
      std::isdigit(static_cast<unsigned char>(input[position]))) {
    if (input[position] == '-')
      ++position;
    if (position >= input.size() ||
        !std::isdigit(static_cast<unsigned char>(input[position])))
      return false;
    while (position < input.size() &&
           std::isdigit(static_cast<unsigned char>(input[position])))
      ++position;
    return true;
  }
  return false;
}

bool ParseJSONString(std::string_view input, std::size_t &position,
                     std::string &output) {
  if (position >= input.size() || input[position++] != '"')
    return false;
  output.clear();
  while (position < input.size()) {
    const unsigned char character =
        static_cast<unsigned char>(input[position++]);
    if (character == '"')
      return true;
    if (character < 0x20)
      return false;
    if (character != '\\') {
      output.push_back(static_cast<char>(character));
      continue;
    }
    if (position >= input.size())
      return false;
    switch (input[position++]) {
    case '"':
    case '\\':
    case '/':
      output.push_back(input[position - 1]);
      break;
    case 'b':
      output.push_back('\b');
      break;
    case 'f':
      output.push_back('\f');
      break;
    case 'n':
      output.push_back('\n');
      break;
    case 'r':
      output.push_back('\r');
      break;
    case 't':
      output.push_back('\t');
      break;
    default:
      return false;
    }
  }
  return false;
}

bool FindObjectMember(std::string_view object, std::string_view key,
                      std::string_view &value) {
  std::size_t position = 0;
  SkipWhitespace(object, position);
  if (position >= object.size() || object[position++] != '{')
    return false;
  SkipWhitespace(object, position);
  while (position < object.size() && object[position] != '}') {
    std::string member;
    if (!ParseJSONString(object, position, member))
      return false;
    SkipWhitespace(object, position);
    if (position >= object.size() || object[position++] != ':')
      return false;
    SkipWhitespace(object, position);
    const std::size_t begin = position;
    if (!SkipJSONValue(object, position, 1))
      return false;
    if (member == key) {
      value = object.substr(begin, position - begin);
      return true;
    }
    SkipWhitespace(object, position);
    if (position < object.size() && object[position] == ',') {
      ++position;
      SkipWhitespace(object, position);
    }
  }
  return false;
}

bool ObjectString(std::string_view object, std::string_view key,
                  std::string &value) {
  std::string_view encoded;
  if (!FindObjectMember(object, key, encoded))
    return false;
  std::size_t position = 0;
  if (!ParseJSONString(encoded, position, value))
    return false;
  SkipWhitespace(encoded, position);
  return position == encoded.size();
}

bool ObjectBool(std::string_view object, std::string_view key, bool &value) {
  std::string_view encoded;
  if (!FindObjectMember(object, key, encoded))
    return false;
  std::size_t position = 0;
  SkipWhitespace(encoded, position);
  if (encoded.compare(position, 4, "true") == 0) {
    value = true;
    position += 4;
  } else if (encoded.compare(position, 5, "false") == 0) {
    value = false;
    position += 5;
  } else {
    return false;
  }
  SkipWhitespace(encoded, position);
  return position == encoded.size();
}

std::string JSONEscape(std::string_view input) {
  std::string output;
  output.reserve(input.size() + 8);
  for (const unsigned char character :
       std::string_view(input.data(), input.size())) {
    switch (character) {
    case '"':
      output += "\\\"";
      break;
    case '\\':
      output += "\\\\";
      break;
    case '\n':
      output += "\\n";
      break;
    case '\r':
      output += "\\r";
      break;
    case '\t':
      output += "\\t";
      break;
    default:
      if (character < 0x20) {
        char buffer[8];
        std::snprintf(buffer, sizeof(buffer), "\\u%04x", character);
        output += buffer;
      } else {
        output.push_back(static_cast<char>(character));
      }
    }
  }
  return output;
}

bool FileExists(const char *path) {
  struct stat info {};
  return stat(path, &info) == 0 && S_ISREG(info.st_mode);
}

bool PidNamespaceAvailable() {
  struct stat info {};
  return lstat("/proc/self/ns/pid", &info) == 0;
}

bool RunCommand(const std::vector<std::string> &arguments, std::string &output,
                std::string &error, int timeout_seconds = kCommandTimeoutSeconds,
                std::size_t output_limit = 8192, bool keep_tail = false) {
  if (arguments.empty() || arguments.size() > 32)
    return false;
  if (timeout_seconds < 1)
    timeout_seconds = 1;
  int pipefd[2];
  if (pipe(pipefd) != 0) {
    error = std::strerror(errno);
    return false;
  }
  const pid_t child = fork();
  if (child < 0) {
    close(pipefd[0]);
    close(pipefd[1]);
    error = std::strerror(errno);
    return false;
  }
  if (child == 0) {
    close(pipefd[0]);
    if (dup2(pipefd[1], STDOUT_FILENO) < 0 ||
        dup2(pipefd[1], STDERR_FILENO) < 0)
      _exit(127);
    close(pipefd[1]);
    std::vector<char *> argv;
    argv.reserve(arguments.size() + 1);
    for (const std::string &argument : arguments)
      argv.push_back(const_cast<char *>(argument.c_str()));
    argv.push_back(nullptr);
    execv(argv[0], argv.data());
    _exit(127);
  }
  close(pipefd[1]);
  const int flags = fcntl(pipefd[0], F_GETFL, 0);
  if (flags >= 0)
    fcntl(pipefd[0], F_SETFL, flags | O_NONBLOCK);
  output.clear();
  auto append_output = [&](const char *buffer, std::size_t size) {
    if (keep_tail) {
      output.append(buffer, size);
      if (output.size() > output_limit)
        output.erase(0, output.size() - output_limit);
    } else if (output.size() + size <= output_limit) {
      output.append(buffer, size);
    }
  };
  const std::time_t deadline = std::time(nullptr) + timeout_seconds;
  int status = 0;
  bool reaped = false;
  while (!reaped) {
    const std::time_t now = std::time(nullptr);
    if (now >= deadline) {
      kill(child, SIGKILL);
      waitpid(child, &status, 0);
      close(pipefd[0]);
      error = "command timed out";
      return false;
    }
    struct pollfd pfd = {pipefd[0], POLLIN, 0};
    int wait_ms = static_cast<int>((deadline - now) * 1000);
    if (wait_ms > 1000)
      wait_ms = 1000;
    if (wait_ms < 1)
      wait_ms = 1;
    const int ready = poll(&pfd, 1, wait_ms);
    if (ready > 0 && (pfd.revents & POLLIN)) {
      char buffer[512];
      const ssize_t n = read(pipefd[0], buffer, sizeof(buffer));
      if (n > 0)
        append_output(buffer, static_cast<std::size_t>(n));
    }
    const pid_t done = waitpid(child, &status, WNOHANG);
    if (done == child)
      reaped = true;
    else if (done < 0) {
      close(pipefd[0]);
      error = std::strerror(errno);
      return false;
    }
  }
  for (;;) {
    char buffer[512];
    const ssize_t n = read(pipefd[0], buffer, sizeof(buffer));
    if (n > 0) {
      append_output(buffer, static_cast<std::size_t>(n));
      continue;
    }
    break;
  }
  close(pipefd[0]);
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    error = output.empty() ? "command failed" : output;
    return false;
  }
  return true;
}

bool ValidMachineName(std::string_view name) {
  if (name.empty() || name.size() > 64)
    return false;
  const unsigned char first = static_cast<unsigned char>(name[0]);
  if (!std::islower(first) && !std::isdigit(first))
    return false;
  for (const unsigned char character : name) {
    if (!std::islower(character) && !std::isdigit(character) &&
        character != '-' && character != '_')
      return false;
  }
  return true;
}

bool ValidImageRef(std::string_view ref) {
  if (ref.empty() || ref.size() > 256)
    return false;
  for (const unsigned char character : ref) {
    if (character < 0x20 || character == ' ' || character == '"' ||
        character == '\\')
      return false;
  }
  return true;
}

std::string ImageNameFromRef(std::string_view ref) {
  if (!ValidImageRef(ref))
    return {};
  std::string_view rest = ref;
  const auto digest = rest.rfind('@');
  if (digest != std::string_view::npos)
    rest = rest.substr(0, digest);
  const auto slash = rest.rfind('/');
  if (slash != std::string_view::npos)
    rest = rest.substr(slash + 1);
  const auto colon = rest.rfind(':');
  if (colon != std::string_view::npos)
    rest = rest.substr(0, colon);
  std::string name;
  for (unsigned char character : rest) {
    if (std::isupper(character))
      character = static_cast<unsigned char>(std::tolower(character));
    if (std::islower(character) || std::isdigit(character) ||
        character == '-' || character == '_')
      name.push_back(static_cast<char>(character));
    else if (character == '.' || character == '+')
      name.push_back('-');
  }
  while (!name.empty() && (name.front() == '-' || name.front() == '_'))
    name.erase(name.begin());
  if (name.size() > 64)
    name.resize(64);
  if (!ValidMachineName(name))
    return {};
  return name;
}

std::string DataDir() {
  const char *directory = std::getenv("ONEKVM_EXTENSION_DATA");
  if (directory == nullptr || *directory == '\0')
    return {};
  return directory;
}

std::string PullsDir() {
  const std::string directory = DataDir();
  if (directory.empty())
    return {};
  return directory + "/pulls";
}

std::string PullStatePath(const std::string &name) {
  const std::string directory = PullsDir();
  if (directory.empty() || name.empty())
    return {};
  return directory + "/" + name + ".json";
}

std::string NspawnDir() {
  const std::string directory = DataDir();
  if (directory.empty())
    return {};
  return directory + "/nspawn";
}

std::string MachinesDir() {
  const std::string directory = DataDir();
  if (directory.empty())
    return {};
  return directory + "/machines";
}

std::string SpecPath(const std::string &name) {
  const std::string directory = MachinesDir();
  if (directory.empty() || name.empty())
    return {};
  return directory + "/" + name + ".json";
}

bool ReadFile(const std::string &path, std::string &body) {
  std::ifstream input(path, std::ios::binary);
  if (!input)
    return false;
  body.assign((std::istreambuf_iterator<char>(input)),
              std::istreambuf_iterator<char>());
  return true;
}

bool PathExists(const std::string &path) {
  struct stat info {};
  return stat(path.c_str(), &info) == 0;
}

bool EnsureDirectory(const std::string &path) {
  if (path.empty())
    return false;
  if (mkdir(path.c_str(), 0750) != 0 && errno != EEXIST)
    return false;
  return true;
}

std::string PullInstanceName(std::string_view name) {
  std::string id = "pull_";
  for (unsigned char character : name) {
    if (character == '-')
      character = '_';
    else if (std::isupper(character))
      character = static_cast<unsigned char>(std::tolower(character));
    if (!std::islower(character) && !std::isdigit(character) && character != '_')
      continue;
    id.push_back(static_cast<char>(character));
  }
  if (id.size() > 63)
    id.resize(63);
  if (id == "pull_")
    id = "pull_machine";
  return id;
}

std::string LastDetailLine(std::string_view text) {
  std::string line;
  std::size_t end = text.size();
  while (end > 0) {
    const std::size_t start = text.rfind('\n', end - 1);
    const std::size_t begin = start == std::string_view::npos ? 0 : start + 1;
    std::string candidate(text.substr(begin, end - begin));
    while (!candidate.empty() &&
           (candidate.back() == '\r' || candidate.back() == ' '))
      candidate.pop_back();
    std::string cleaned;
    for (const unsigned char character : candidate) {
      if (character == '\r' || character == '\b' || character == '\033') {
        cleaned.clear();
        continue;
      }
      if (character >= 0x20)
        cleaned.push_back(static_cast<char>(character));
    }
    if (!cleaned.empty() && cleaned != "Total:") {
      line = cleaned.size() > 240 ? cleaned.substr(cleaned.size() - 240) : cleaned;
      break;
    }
    if (start == std::string_view::npos)
      break;
    end = start;
  }
  return line;
}

int LastPercent(std::string_view text) {
  int found = -1;
  for (std::size_t i = 1; i < text.size(); ++i) {
    if (text[i] != '%' || !std::isdigit(static_cast<unsigned char>(text[i - 1])))
      continue;
    std::size_t begin = i;
    while (begin > 0 && std::isdigit(static_cast<unsigned char>(text[begin - 1])))
      --begin;
    int value = 0;
    for (std::size_t j = begin; j < i; ++j)
      value = value * 10 + (text[j] - '0');
    if (value <= 100)
      found = value;
  }
  const auto progress = text.rfind("\"progress\"");
  if (progress != std::string_view::npos) {
    std::size_t i = progress + 10;
    while (i < text.size() && text[i] != ':' && text[i] != ',')
      ++i;
    if (i < text.size() && text[i] == ':')
      ++i;
    while (i < text.size() &&
           std::isspace(static_cast<unsigned char>(text[i])))
      ++i;
    if (i < text.size() &&
        (std::isdigit(static_cast<unsigned char>(text[i])) || text[i] == '.')) {
      double value = 0;
      while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
        value = value * 10 + (text[i] - '0');
        ++i;
      }
      if (i < text.size() && text[i] == '.') {
        ++i;
        double place = 0.1;
        while (i < text.size() &&
               std::isdigit(static_cast<unsigned char>(text[i]))) {
          value += (text[i] - '0') * place;
          place *= 0.1;
          ++i;
        }
      }
      if (value <= 1.0)
        value *= 100;
      if (value >= 0 && value <= 100)
        found = static_cast<int>(value + 0.5);
    }
  }
  return found;
}

void WritePullState(const std::string &name, const std::string &image,
                    const std::string &state, int percent,
                    const std::string &detail) {
  if (!EnsureDirectory(PullsDir()))
    return;
  const std::string path = PullStatePath(name);
  if (path.empty())
    return;
  const std::string tmp = path + ".tmp";
  std::ofstream output(tmp, std::ios::binary | std::ios::trunc);
  if (!output)
    return;
  output << "{\"name\":\"" << JSONEscape(name) << "\",\"image\":\""
         << JSONEscape(image) << "\",\"state\":\"" << JSONEscape(state)
         << "\",\"percent\":" << (percent < 0 ? 0 : percent > 100 ? 100 : percent)
         << ",\"detail\":\"" << JSONEscape(detail) << "\"}";
  output.close();
  if (!output)
    return;
  std::rename(tmp.c_str(), path.c_str());
}

std::vector<std::string_view> JsonArrayObjects(std::string_view json) {
  std::vector<std::string_view> objects;
  std::size_t position = 0;
  SkipWhitespace(json, position);
  if (position >= json.size() || json[position] != '[')
    return objects;
  ++position;
  SkipWhitespace(json, position);
  while (position < json.size() && json[position] != ']') {
    SkipWhitespace(json, position);
    if (position >= json.size() || json[position] != '{')
      break;
    const std::size_t begin = position;
    if (!SkipJSONValue(json, position, 1))
      break;
    objects.push_back(json.substr(begin, position - begin));
    SkipWhitespace(json, position);
    if (position < json.size() && json[position] == ',') {
      ++position;
      continue;
    }
    break;
  }
  return objects;
}

bool ValidAbsPath(std::string_view path) {
  if (path.size() < 2 || path.size() > 256 || path[0] != '/')
    return false;
  if (path.find("..") != std::string_view::npos)
    return false;
  if (path.find(':') != std::string_view::npos)
    return false;
  for (const unsigned char character : path) {
    if (character < 0x20 || character == '\\' || character == '"')
      return false;
  }
  return true;
}

bool ValidPortToken(std::string_view token) {
  if (token.empty() || token.size() > 32)
    return false;
  std::string_view rest = token;
  if (rest.compare(0, 4, "tcp:") == 0)
    rest.remove_prefix(4);
  else if (rest.compare(0, 4, "udp:") == 0)
    rest.remove_prefix(4);
  int parts = 1;
  int value = 0;
  bool digit = false;
  for (const unsigned char character : rest) {
    if (character == ':') {
      if (!digit || value < 1 || value > 65535)
        return false;
      ++parts;
      value = 0;
      digit = false;
      continue;
    }
    if (!std::isdigit(character))
      return false;
    value = value * 10 + (character - '0');
    digit = true;
    if (value > 65535)
      return false;
  }
  return digit && value >= 1 && parts <= 2;
}

std::string NspawnPortLine(std::string_view token) {
  std::string spec(token);
  if (spec.compare(0, 4, "tcp:") != 0 && spec.compare(0, 4, "udp:") != 0)
    spec = "tcp:" + spec;
  return spec;
}

struct MachineMount {
  std::string source;
  std::string target;
  bool read_only = false;
};

struct MachineSpec {
  std::string name;
  std::string image;
  std::string network;
  std::string ports;
  std::string command;
  int cpu_quota = 0;
  int memory_mb = 0;
  std::vector<MachineMount> mounts;
};

bool ValidSpec(const MachineSpec &spec, std::string &error);
bool NspawnPathApplied(const std::string &path);

int ParseResourceLimit(std::string_view object, std::string_view key, int maximum) {
  std::string_view encoded;
  if (!FindObjectMember(object, key, encoded)) return 0;
  if (encoded.empty()) return -1;
  std::size_t end = static_cast<std::size_t>(encoded.data() - object.data()) + encoded.size();
  SkipWhitespace(object, end);
  if (end < object.size() && object[end] != ',' && object[end] != '}') return -1;
  int value = 0;
  for (const char character : encoded) {
    if (character < '0' || character > '9') return -1;
    value = value * 10 + character - '0';
    if (value > maximum) return -1;
  }
  return value;
}

MachineSpec ParseMachineObject(std::string_view object) {
  MachineSpec spec;
  ObjectString(object, "name", spec.name);
  ObjectString(object, "image", spec.image);
  ObjectString(object, "network", spec.network);
  ObjectString(object, "ports", spec.ports);
  ObjectString(object, "command", spec.command);
  spec.cpu_quota = ParseResourceLimit(object, "cpu_quota", 6400);
  spec.memory_mb = ParseResourceLimit(object, "memory_mb", 1048576);
  if (spec.network != "port-forward")
    spec.network = "host";
  std::string_view mounts;
  if (FindObjectMember(object, "mounts", mounts)) {
    for (const std::string_view item : JsonArrayObjects(mounts)) {
      MachineMount mount;
      ObjectString(item, "source", mount.source);
      ObjectString(item, "target", mount.target);
      ObjectBool(item, "read_only", mount.read_only);
      if (spec.mounts.size() >= 8)
        break;
      if (ValidAbsPath(mount.source) && ValidAbsPath(mount.target))
        spec.mounts.push_back(mount);
    }
  }
  return spec;
}

bool ParseSpec(std::string_view object, MachineSpec &spec, std::string &error) {
  spec = ParseMachineObject(object);
  std::string_view mounts;
  if (FindObjectMember(object, "mounts", mounts)) {
    spec.mounts.clear();
    for (const std::string_view item : JsonArrayObjects(mounts)) {
      MachineMount mount;
      ObjectString(item, "source", mount.source);
      ObjectString(item, "target", mount.target);
      ObjectBool(item, "read_only", mount.read_only);
      if (mount.source.empty() && mount.target.empty())
        continue;
      if (!ValidAbsPath(mount.source) || !ValidAbsPath(mount.target)) {
        error = "bind mounts must be absolute paths without '..' or ':'";
        return false;
      }
      if (spec.mounts.size() >= 8) {
        error = "at most 8 bind mounts are allowed";
        return false;
      }
      spec.mounts.push_back(mount);
    }
  }
  return ValidSpec(spec, error);
}

std::string SerializeSpec(const MachineSpec &spec) {
  std::ostringstream body;
  body << "{\"name\":\"" << JSONEscape(spec.name) << "\",\"image\":\""
       << JSONEscape(spec.image) << "\",\"network\":\""
       << JSONEscape(spec.network == "port-forward" ? "port-forward" : "host")
       << "\",\"ports\":\"" << JSONEscape(spec.ports)
       << "\",\"command\":\"" << JSONEscape(spec.command)
       << "\",\"cpu_quota\":" << spec.cpu_quota
       << ",\"memory_mb\":" << spec.memory_mb << ",\"mounts\":[";
  bool first = true;
  for (const MachineMount &mount : spec.mounts) {
    if (!first)
      body << ',';
    first = false;
    body << "{\"source\":\"" << JSONEscape(mount.source) << "\",\"target\":\""
         << JSONEscape(mount.target)
         << "\",\"read_only\":" << (mount.read_only ? "true" : "false") << '}';
  }
  body << "]}";
  return body.str();
}

bool WriteSpec(const MachineSpec &spec) {
  if (!EnsureDirectory(MachinesDir()))
    return false;
  const std::string path = SpecPath(spec.name);
  if (path.empty())
    return false;
  const std::string tmp = path + ".tmp";
  std::ofstream output(tmp, std::ios::binary | std::ios::trunc);
  if (!output)
    return false;
  output << SerializeSpec(spec);
  output.close();
  if (!output) {
    unlink(tmp.c_str());
    return false;
  }
  if (std::rename(tmp.c_str(), path.c_str()) != 0) {
    unlink(tmp.c_str());
    return false;
  }
  return true;
}

bool LoadSpec(const std::string &name, MachineSpec &spec) {
  std::string body;
  if (!ReadFile(SpecPath(name), body))
    return false;
  spec = ParseMachineObject(body);
  spec.name = name;
  return ValidMachineName(spec.name);
}

std::vector<MachineSpec> ListSavedSpecs() {
  std::vector<MachineSpec> specs;
  const std::string directory = MachinesDir();
  if (directory.empty())
    return specs;
  DIR *dir = opendir(directory.c_str());
  if (dir == nullptr)
    return specs;
  while (const dirent *entry = readdir(dir)) {
    const std::string filename = entry->d_name;
    if (filename.size() < 6 ||
        filename.compare(filename.size() - 5, 5, ".json") != 0)
      continue;
    MachineSpec spec;
    const std::string name = filename.substr(0, filename.size() - 5);
    if (!LoadSpec(name, spec))
      continue;
    specs.push_back(spec);
    if (specs.size() >= 16)
      break;
  }
  closedir(dir);
  std::sort(specs.begin(), specs.end(),
            [](const MachineSpec &left, const MachineSpec &right) {
              return left.name < right.name;
            });
  return specs;
}

bool ValidPorts(std::string_view ports) {
  if (ports.empty())
    return true;
  if (ports.size() > 128)
    return false;
  std::size_t begin = 0;
  int count = 0;
  while (begin < ports.size()) {
    const std::size_t comma = ports.find(',', begin);
    std::string token = std::string(ports.substr(
        begin, comma == std::string_view::npos ? std::string_view::npos
                                               : comma - begin));
    while (!token.empty() && token.front() == ' ')
      token.erase(token.begin());
    while (!token.empty() && token.back() == ' ')
      token.pop_back();
    if (!token.empty()) {
      if (!ValidPortToken(token) || count >= 8)
        return false;
      ++count;
    }
    if (comma == std::string_view::npos)
      break;
    begin = comma + 1;
  }
  return true;
}

bool ValidSpec(const MachineSpec &spec, std::string &error) {
  if (spec.cpu_quota < 0 || spec.cpu_quota > 6400 || spec.memory_mb < 0 ||
      spec.memory_mb > 1048576 || (spec.memory_mb > 0 && spec.memory_mb < 16)) {
    error = "CPU quota must be 0-6400 percent; memory must be 0 or 16-1048576 MiB";
    return false;
  }
  if (spec.command.size() > 1024 || std::any_of(spec.command.begin(), spec.command.end(),
      [](unsigned char c) { return c < 0x20 || c == 0x7f; })) {
    error = "command must be a single line of at most 1024 characters";
    return false;
  }
  if (!ValidMachineName(spec.name)) {
    error = "machine name must be 1-64 lowercase letters, digits, '-' or '_'";
    return false;
  }
  if (!ValidImageRef(spec.image)) {
    error = "OCI image reference is empty or contains control characters";
    return false;
  }
  if (spec.network != "host" && spec.network != "port-forward") {
    error = "network must be host or port-forward";
    return false;
  }
  if (!ValidPorts(spec.ports)) {
    error = "ports must be a comma-separated list such as 8080:80,443:443";
    return false;
  }
  if (spec.mounts.size() > 8) {
    error = "at most 8 bind mounts are allowed";
    return false;
  }
  return true;
}

void RemoveNspawnFiles(const std::string &name) {
  const std::string paths[] = {
      NspawnDir() + "/" + name + ".nspawn",
      "/etc/systemd/nspawn/" + name + ".nspawn",
  };
  for (const std::string &path : paths) {
    if (!path.empty())
      unlink(path.c_str());
  }
}

void RemovePullState(const std::string &name) {
  const std::string path = PullStatePath(name);
  if (!path.empty())
    unlink(path.c_str());
}

std::vector<MachineSpec> LegacySpecs(std::string_view input) {
  std::string_view settings;
  std::string machines_json;
  if (FindObjectMember(input, "settings", settings))
    ObjectString(settings, "machines_json", machines_json);
  std::vector<MachineSpec> specs;
  for (const auto object : JsonArrayObjects(machines_json)) {
    MachineSpec spec = ParseMachineObject(object);
    std::string error;
    if (ValidSpec(spec, error))
      specs.push_back(std::move(spec));
  }
  return specs;
}

void MigrateSettings(std::string_view input) {
  if (!EnsureDirectory(MachinesDir()))
    return;
  const std::string marker = MachinesDir() + "/.migrated";
  if (PathExists(marker))
    return;
  for (const MachineSpec &spec : LegacySpecs(input)) {
    MachineSpec saved;
    if (!LoadSpec(spec.name, saved) && !WriteSpec(spec))
      return;
  }
  const std::string tmp = marker + ".tmp";
  std::ofstream output(tmp, std::ios::binary | std::ios::trunc);
  if (!output)
    return;
  output << "1\n";
  output.close();
  if (!output || std::rename(tmp.c_str(), marker.c_str()) != 0)
    unlink(tmp.c_str());
}

void RunMachineCtl(const std::vector<std::string> &arguments, std::string &output,
                   std::string &error) {
  std::vector<std::string> json_command = {"/usr/bin/machinectl", "--output=json",
                                           "--no-pager"};
  json_command.insert(json_command.end(), arguments.begin(), arguments.end());
  if (RunCommand(json_command, output, error, 3) && !output.empty() &&
      output.front() == '[')
    return;
  std::vector<std::string> text_command = {"/usr/bin/machinectl", "--no-pager"};
  text_command.insert(text_command.end(), arguments.begin(), arguments.end());
  RunCommand(text_command, output, error, 3);
}

std::set<std::string> ParseMachineNames(const std::string &output) {
  std::set<std::string> names;
  for (const std::string_view object : JsonArrayObjects(output)) {
    std::string name;
    ObjectString(object, "machine", name);
    if (name.empty())
      ObjectString(object, "name", name);
    if (name.empty())
      ObjectString(object, "image", name);
    if (ValidMachineName(name))
      names.insert(name);
  }
  if (!names.empty())
    return names;
  std::istringstream lines(output);
  std::string line;
  while (std::getline(lines, line)) {
    if (line.empty() || line.compare(0, 7, "MACHINE") == 0 ||
        line.compare(0, 5, "IMAGE") == 0 || line.compare(0, 4, "NAME") == 0 ||
        line.compare(0, 2, "No") == 0)
      continue;
    std::string name;
    for (const unsigned char character : line) {
      if (std::isspace(character))
        break;
      name.push_back(static_cast<char>(character));
    }
    if (ValidMachineName(name))
      names.insert(name);
  }
  return names;
}

bool ImagePresent(const std::string &name, const std::set<std::string> &images) {
  if (images.count(name) != 0)
    return true;
  return PathExists("/var/lib/machines/" + name) ||
         PathExists("/var/lib/machines/" + name + ".raw") ||
         PathExists("/var/lib/machines/" + name + ".tar") ||
         PathExists("/var/lib/machines/" + name + ".mstack");
}

std::string NspawnWarning(const std::string &nspawn_path) {
  if (NspawnPathApplied(nspawn_path))
    return {};
  return "nspawn settings were saved in extension data; systemd ignores host/"
         "port-forward/mounts until a drop-in can be written to "
         "/etc/systemd/nspawn";
}

std::string MachineResponseJSON(const std::string &name,
                                const std::string &nspawn_path, bool queued) {
  const std::string warning = NspawnWarning(nspawn_path);
  std::ostringstream body;
  body << "{\"ok\":true,\"name\":\"" << JSONEscape(name) << "\",\"nspawn\":\""
       << JSONEscape(nspawn_path)
       << "\",\"nspawn_applied\":" << (NspawnPathApplied(nspawn_path) ? "true" : "false");
  if (queued)
    body << ",\"queued\":true";
  if (!warning.empty())
    body << ",\"warning\":\"" << JSONEscape(warning) << '"';
  body << '}';
  return body.str();
}

void PrintQueuePull(const MachineSpec &spec, const std::string &nspawn_path) {
  WritePullState(spec.name, spec.image, "queued", 0, "queued");
  std::cout << "{\"actions\":[{\"type\":\"ensure\",\"name\":\""
            << PullInstanceName(spec.name)
            << "\",\"command\":[\"bin/onekvm-container\",\"--pull\",\""
            << JSONEscape(spec.name) << "\",\"" << JSONEscape(spec.image)
            << "\"],\"restart\":\"no\"}],\"response\":"
            << MachineResponseJSON(spec.name, nspawn_path, true) << '}';
}

void PrintQueueImagePull(const std::string &name, const std::string &image) {
  WritePullState(name, image, "queued", 0, "queued");
  std::cout << "{\"actions\":[{\"type\":\"ensure\",\"name\":\""
            << PullInstanceName(name)
            << "\",\"command\":[\"bin/onekvm-container\",\"--pull\",\""
            << JSONEscape(name) << "\",\"" << JSONEscape(image)
            << "\"],\"restart\":\"no\"}],\"response\":{\"ok\":true,"
               "\"queued\":true,\"name\":\""
            << JSONEscape(name) << "\"}}";
}

// The systemd OCI puller translates Entrypoint, Cmd, Env and WorkingDir into [Exec].
// Keep that translation intact; only the extension's own settings go in /etc.
std::string ImageExecSettings(const std::string &settings) {
  std::istringstream input(settings);
  std::string line, output;
  bool exec = false;
  while (std::getline(input, line)) {
    if (!line.empty() && line.front() == '[')
      exec = line == "[Exec]";
    if (exec)
      output += line + '\n';
  }
  return output;
}

bool CloneMountStack(const std::filesystem::path &source,
                     const std::filesystem::path &target, std::string &error) {
  namespace fs = std::filesystem;
  std::error_code ec;
  if (!fs::is_directory(fs::symlink_status(source, ec)))
    return false;
  if (!fs::create_directory(target, ec)) {
    error = ec ? ec.message() : "destination image already exists";
    return false;
  }
  // Share immutable OCI layers. Each machine starts with a fresh writable
  // layer; never copy the source container's live overlay or follow links.
  for (const auto &entry : fs::directory_iterator(source, ec)) {
    const auto name = entry.path().filename().string();
    if (name.rfind("layer@", 0) != 0)
      continue;
    const auto link = fs::read_symlink(entry.path(), ec);
    if (ec || link.string().rfind("../.oci-", 0) != 0 ||
        link.string().find('/', 3) != std::string::npos) {
      error = "invalid OCI layer link";
      break;
    }
    fs::create_symlink(link, target / name, ec);
    if (ec) break;
  }
  // Presence of rw selects a writable mount stack. nspawn creates its data
  // and work subdirectories; without rw the cloned root stays read-only.
  if (!ec && error.empty()) fs::create_directory(target / "rw", ec);
  if (ec || !error.empty()) {
    if (error.empty()) error = ec.message();
    fs::remove_all(target, ec);
    return false;
  }
  return true;
}

std::string WriteNspawnFile(const MachineSpec &spec) {
  std::string image_settings;
  ReadFile("/var/lib/machines/" + spec.name + ".nspawn", image_settings);
  std::ostringstream body;
  body << ImageExecSettings(image_settings);
  body << "\n[Exec]\nPrivateUsers=no\nResolvConf=copy-uplink\n";
  if (image_settings.empty() && spec.command.empty())
    body << "Boot=yes\n";
  if (!spec.command.empty())
    body << "Boot=no\nParameters=\nParameters=" << spec.command << '\n';
  body << "\n[Network]\n";
  if (spec.network == "port-forward") {
    body << "Private=yes\nVirtualEthernet=yes\n";
    std::string ports = spec.ports;
    std::size_t begin = 0;
    while (begin < ports.size()) {
      const std::size_t comma = ports.find(',', begin);
      std::string token = ports.substr(
          begin, comma == std::string::npos ? std::string::npos : comma - begin);
      while (!token.empty() && token.front() == ' ')
        token.erase(token.begin());
      while (!token.empty() && token.back() == ' ')
        token.pop_back();
      if (ValidPortToken(token))
        body << "Port=" << NspawnPortLine(token) << "\n";
      if (comma == std::string::npos)
        break;
      begin = comma + 1;
    }
  } else {
    body << "Private=no\nVirtualEthernet=no\n";
  }
  body << "\n[Files]\n";
  for (const MachineMount &mount : spec.mounts) {
    if (mount.read_only)
      body << "BindReadOnly=" << mount.source << ":" << mount.target << "\n";
    else
      body << "Bind=" << mount.source << ":" << mount.target << "\n";
  }
  const std::string content = body.str();
  std::vector<std::string> destinations;
  if (EnsureDirectory(NspawnDir()))
    destinations.push_back(NspawnDir() + "/" + spec.name + ".nspawn");
  destinations.push_back("/etc/systemd/nspawn/" + spec.name + ".nspawn");
  std::string written;
  for (const std::string &path : destinations) {
    const std::string parent = path.substr(0, path.rfind('/'));
    EnsureDirectory(parent);
    const std::string tmp = path + ".tmp";
    std::ofstream output(tmp, std::ios::binary | std::ios::trunc);
    if (!output)
      continue;
    output << content;
    output.close();
    if (!output || std::rename(tmp.c_str(), path.c_str()) != 0) {
      unlink(tmp.c_str());
      continue;
    }
    written = path;
    if (NspawnPathApplied(path))
      break;
  }
  return written;
}

bool NspawnPathApplied(const std::string &path) {
  return path.rfind("/etc/systemd/nspawn/", 0) == 0 ||
         path.rfind("/run/systemd/nspawn/", 0) == 0 ||
         path.rfind("/var/lib/machines/", 0) == 0;
}

unsigned ObjectUnsigned(std::string_view object, std::string_view key) {
  std::string_view encoded;
  if (!FindObjectMember(object, key, encoded)) return 0;
  const std::string value(encoded);
  char *end = nullptr;
  const unsigned long number = std::strtoul(value.c_str(), &end, 10);
  return end != value.c_str() && *end == '\0' && number <= UINT32_MAX
      ? static_cast<unsigned>(number) : 0;
}

bool GuestIPv4(const std::string &host, unsigned prefix, std::string &guest) {
  in_addr address{};
  if (prefix == 0 || prefix > 30 || inet_pton(AF_INET, host.c_str(), &address) != 1)
    return false;
  const uint32_t ip = ntohl(address.s_addr);
  const uint32_t mask = UINT32_MAX << (32 - prefix);
  uint32_t candidate = (ip & mask) + 1;
  if (candidate == ip) ++candidate;
  if (candidate >= ((ip & mask) | ~mask)) return false;
  address.s_addr = htonl(candidate);
  char buffer[INET_ADDRSTRLEN];
  if (!inet_ntop(AF_INET, &address, buffer, sizeof(buffer))) return false;
  guest = buffer;
  return true;
}

std::string MachineUnit(const std::string &name) {
  return "systemd-nspawn@" + name + ".service";
}

std::vector<std::string> ResourceProperties(const MachineSpec &spec) {
  return {"CPUQuota=" + (spec.cpu_quota ? std::to_string(spec.cpu_quota) + "%" : ""),
          "MemoryMax=" + (spec.memory_mb ? std::to_string(spec.memory_mb) + "M" : "infinity")};
}

bool ConfigureResources(const MachineSpec &spec, std::string &error) {
  std::vector<std::string> command = {"/usr/bin/systemctl", "--runtime", "set-property", MachineUnit(spec.name)};
  const auto properties = ResourceProperties(spec);
  command.insert(command.end(), properties.begin(), properties.end());
  std::string output;
  return RunCommand(command, output, error, 3);
}

bool StopMachine(const std::string &name, std::string &output, std::string &error) {
  const std::string registration = "/run/systemd/machines/" + name;
  const std::string unit = MachineUnit(name);
  if (!PathExists(registration)) {
    // A start can be queued before machined publishes its registration.
    RunCommand({"/usr/bin/systemctl", "is-active", unit}, output, error, 2);
    const std::string state = LastDetailLine(output);
    if (state != "active" && state != "activating" && state != "deactivating")
      return true;
  }
  auto stopped = [&]() {
    std::string ignored, ignored_error;
    // Wait for supervisor cleanup before clearing the exit status of a
    // deliberately terminated PID 1. A successful user stop is not a failure.
    if (!RunCommand({"/usr/bin/systemctl", "stop", unit}, output, error, 3))
      return false;
    RunCommand({"/usr/bin/systemctl", "reset-failed", unit}, ignored, ignored_error, 2);
    return true;
  };
  // machinectl stop requests an init-system shutdown, which OCI applications
  // do not implement. Stopping nspawn forwards the image's KillSignal instead.
  if (!RunCommand({"/usr/bin/systemctl", "--no-block", "stop", unit}, output, error))
    return !PathExists(registration) && error.find("not loaded") != std::string::npos;
  for (unsigned attempt = 0; attempt < 50; ++attempt) {
    if (!PathExists(registration)) return stopped();
    usleep(100000);
  }
  // A program such as sleep may ignore termination when it is namespace PID 1.
  if (!RunCommand({"/usr/bin/machinectl", "terminate", name}, output, error))
    return !PathExists(registration) && stopped();
  for (unsigned attempt = 0; attempt < 20; ++attempt) {
    if (!PathExists(registration)) return stopped();
    usleep(100000);
  }
  error = "container did not stop";
  return false;
}

bool ConfigureNetwork(const MachineSpec &spec, std::string &error) {
  if (spec.network != "port-forward") return true;
  std::string output;
  if (!RunCommand({"/usr/bin/machinectl", "show", "--property=Leader", "--value", spec.name},
                  output, error)) return false;
  const std::string leader = LastDetailLine(output);
  if (leader.empty() || leader == "0" || leader.find_first_not_of("0123456789") != std::string::npos) {
    error = "container exited before networking was ready";
    return false;
  }
  const std::string ip = FileExists("/usr/sbin/ip") ? "/usr/sbin/ip" : "/sbin/ip";
  auto guest_command = [&](const std::vector<std::string> &args) {
    std::vector<std::string> command = {"/usr/bin/nsenter", "--target", leader, "--net", ip};
    command.insert(command.end(), args.begin(), args.end());
    return RunCommand(command, output, error);
  };
  if (!guest_command({"link", "set", "host0", "up"}) ||
      !guest_command({"-j", "link", "show", "host0"})) return false;
  const auto links = JsonArrayObjects(output);
  if (links.empty()) { error = "container has no veth interface"; return false; }
  const unsigned index = ObjectUnsigned(links.front(), "link_index");
  char interface[IF_NAMESIZE];
  if (!index || !if_indextoname(index, interface)) {
    error = "could not find container host interface";
    return false;
  }
  // Appliance images release udev after boot; newly created veth devices
  // otherwise remain pending in networkd. Use the same coldplug as AP setup.
  if (FileExists("/usr/lib/systemd/system/onekvm-udev-coldplug.service") &&
      !RunCommand({"/usr/bin/systemctl", "start", "onekvm-udev-coldplug.service"}, output, error, 6))
    return false;
  if (!if_indextoname(index, interface)) {
    error = "container interface disappeared during network setup";
    return false;
  }
  std::string settings;
  ReadFile("/var/lib/machines/" + spec.name + ".nspawn", settings);
  if (settings.find("Boot=no") == std::string::npos && spec.command.empty())
    return true; // System containers run their own DHCP client.
  // OCI application images have no network daemon. Assign a guest address
  // from networkd's per-veth subnet; nspawn then installs its Port= rules.
  std::string gateway, guest;
  unsigned prefix = 0;
  for (unsigned attempt = 0; attempt < 40; ++attempt) {
    if (!RunCommand({ip, "-j", "-4", "addr", "show", "dev", interface}, output, error)) return false;
    for (const auto link : JsonArrayObjects(output)) {
      std::string_view addresses;
      if (!FindObjectMember(link, "addr_info", addresses)) continue;
      for (const auto address : JsonArrayObjects(addresses)) {
        std::string family, scope;
        ObjectString(address, "family", family);
        ObjectString(address, "scope", scope);
        if (family != "inet" || scope != "global") continue;
        ObjectString(address, "local", gateway);
        prefix = ObjectUnsigned(address, "prefixlen");
        if (GuestIPv4(gateway, prefix, guest)) break;
      }
    }
    if (!guest.empty()) break;
    usleep(100000);
  }
  if (guest.empty()) { error = "container network did not receive a host subnet"; return false; }
  return guest_command({"addr", "replace", guest + "/" + std::to_string(prefix), "dev", "host0"}) &&
      guest_command({"route", "replace", "default", "via", gateway});
}

class PullWriteLease {
public:
  ~PullWriteLease() {
    if (fd_ >= 0)
      close(fd_);
  }

  bool Open() {
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::strcpy(address.sun_path, "/run/onekvm/extension-userdata-write.sock");
    fd_ = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd_ < 0)
      return false;
    const timeval timeout{30, 0};
    return setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0 &&
           connect(fd_, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0 &&
           send(fd_, "R", 1, MSG_NOSIGNAL) == 1 && ReadReply();
  }

  bool Finish() { return shutdown(fd_, SHUT_WR) == 0 && ReadReply(); }

private:
  bool ReadReply() const {
    for (char expected : std::string_view("ok\n")) {
      char byte;
      if (read(fd_, &byte, 1) != 1 || byte != expected)
        return false;
    }
    return true;
  }
  int fd_ = -1;
};

int RunPull(const std::string &name, const std::string &image) {
  PullWriteLease lease;
  if (!lease.Open()) {
    std::cerr << "userdata write access is unavailable for image pull\n";
    return 1;
  }
  WritePullState(name, image, "running", 0, "starting OCI pull");
  int pipefd[2];
  if (pipe(pipefd) != 0) {
    WritePullState(name, image, "failed", 0, std::strerror(errno));
    return 1;
  }
  const pid_t child = fork();
  if (child < 0) {
    close(pipefd[0]);
    close(pipefd[1]);
    WritePullState(name, image, "failed", 0, std::strerror(errno));
    return 1;
  }
  if (child == 0) {
    close(pipefd[0]);
    if (dup2(pipefd[1], STDOUT_FILENO) < 0 ||
        dup2(pipefd[1], STDERR_FILENO) < 0)
      _exit(127);
    close(pipefd[1]);
    setenv("SYSTEMD_COLORS", "0", 1);
    setenv("SYSTEMD_URLIFY", "0", 1);
    // Keep the actual puller in this process group. importctl can detach its
    // importd transfer, which would otherwise outlive the write lease.
    execl("/usr/lib/systemd/systemd-pull", "systemd-pull", "--system",
          "--class=machine", "--image-root=/var/lib/machines", "oci", "--",
          image.c_str(), name.c_str(), static_cast<char *>(nullptr));
    _exit(127);
  }
  close(pipefd[1]);
  const int flags = fcntl(pipefd[0], F_GETFL, 0);
  if (flags >= 0)
    fcntl(pipefd[0], F_SETFL, flags | O_NONBLOCK);
  std::string log;
  int percent = 0;
  int status = 0;
  bool reaped = false;
  while (!reaped) {
    struct pollfd pfd = {pipefd[0], POLLIN, 0};
    const int ready = poll(&pfd, 1, 500);
    if (ready > 0 && (pfd.revents & POLLIN)) {
      char buffer[512];
      const ssize_t n = read(pipefd[0], buffer, sizeof(buffer));
      if (n > 0) {
        if (log.size() + static_cast<std::size_t>(n) > 8192)
          log.erase(0, log.size() + static_cast<std::size_t>(n) - 8192);
        log.append(buffer, static_cast<std::size_t>(n));
        const int parsed = LastPercent(log);
        if (parsed >= 0)
          percent = parsed;
        WritePullState(name, image, "running", percent, LastDetailLine(log));
      }
    }
    const pid_t done = waitpid(child, &status, WNOHANG);
    if (done == child)
      reaped = true;
    else if (done < 0) {
      close(pipefd[0]);
      WritePullState(name, image, "failed", percent, std::strerror(errno));
      return 1;
    }
  }
  for (;;) {
    char buffer[512];
    const ssize_t n = read(pipefd[0], buffer, sizeof(buffer));
    if (n > 0) {
      if (log.size() + static_cast<std::size_t>(n) > 8192)
        log.erase(0, log.size() + static_cast<std::size_t>(n) - 8192);
      log.append(buffer, static_cast<std::size_t>(n));
      continue;
    }
    break;
  }
  close(pipefd[0]);
  const int parsed = LastPercent(log);
  if (parsed >= 0)
    percent = parsed;
  const std::string detail = LastDetailLine(log);
  if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
    WritePullState(name, image, "done", 100, detail.empty() ? "done" : detail);
    return lease.Finish() ? 0 : 1;
  }
  WritePullState(name, image, "failed", percent,
                 detail.empty() ? "OCI pull failed" : detail);
  return 1;
}

std::string PullsJSON() {
  std::ostringstream pulls;
  pulls << '[';
  bool first = true;
  const std::string directory = PullsDir();
  if (!directory.empty()) {
    DIR *dir = opendir(directory.c_str());
    if (dir != nullptr) {
      while (const dirent *entry = readdir(dir)) {
        const std::string file = entry->d_name;
        if (file.size() < 6 || file.compare(file.size() - 5, 5, ".json") != 0)
          continue;
        std::ifstream input(directory + "/" + file, std::ios::binary);
        if (!input)
          continue;
        const std::string stored((std::istreambuf_iterator<char>(input)),
                                 std::istreambuf_iterator<char>());
        std::string name;
        if (!ObjectString(stored, "name", name))
          continue;
        if (!first)
          pulls << ',';
        first = false;
        pulls << stored;
      }
      closedir(dir);
    }
  }
  pulls << ']';
  return pulls.str();
}

std::string PullsBody() { return "{\"ok\":true,\"pulls\":" + PullsJSON() + "}"; }

std::string ProgressBody() {
  std::string transfers;
  std::string transfer_error;
  RunCommand({"/usr/bin/importctl", "--class=machine", "--json=short",
              "--no-pager", "list-transfers"},
             transfers, transfer_error);
  std::ostringstream body;
  body << "{\"ok\":true,\"pulls\":" << PullsJSON() << ",\"transfers\":\""
       << JSONEscape(transfers) << "\"}";
  return body.str();
}

struct ImageInfo {
  std::string name;
  std::string type;
  std::string path;
};

std::vector<ImageInfo> ParseImageList(const std::string &output) {
  std::vector<ImageInfo> images;
  for (const std::string_view object : JsonArrayObjects(output)) {
    ImageInfo info;
    ObjectString(object, "name", info.name);
    if (info.name.empty())
      ObjectString(object, "image", info.name);
    ObjectString(object, "type", info.type);
    ObjectString(object, "path", info.path);
    if (!ValidMachineName(info.name))
      continue;
    images.push_back(info);
    if (images.size() >= 32)
      return images;
  }
  if (!images.empty())
    return images;
  std::istringstream lines(output);
  std::string line;
  while (std::getline(lines, line)) {
    if (line.empty() || line.compare(0, 7, "MACHINE") == 0 ||
        line.compare(0, 5, "IMAGE") == 0 || line.compare(0, 4, "NAME") == 0 ||
        line.compare(0, 2, "No") == 0)
      continue;
    ImageInfo info;
    std::istringstream fields(line);
    if (!(fields >> info.name >> info.type))
      continue;
    std::string token;
    if (fields >> token && token.front() == '/')
      info.path = token;
    if (!ValidMachineName(info.name))
      continue;
    images.push_back(info);
    if (images.size() >= 32)
      break;
  }
  std::sort(images.begin(), images.end(),
            [](const ImageInfo &left, const ImageInfo &right) {
              return left.name < right.name;
            });
  return images;
}

std::vector<ImageInfo> ListImages() {
  std::string output;
  std::string command_error;
  RunMachineCtl({"list-images"}, output, command_error);
  return ParseImageList(output);
}

std::string ImagesBody(const std::vector<ImageInfo> &images) {
  const std::vector<MachineSpec> specs = ListSavedSpecs();
  std::ostringstream body;
  body << "{\"ok\":true,\"images\":[";
  bool first = true;
  for (const ImageInfo &info : images) {
    int used = 0;
    for (const MachineSpec &spec : specs) {
      if (spec.name == info.name)
        ++used;
    }
    if (!first)
      body << ',';
    first = false;
    body << "{\"name\":\"" << JSONEscape(info.name) << "\",\"type\":\""
         << JSONEscape(info.type) << "\",\"path\":\"" << JSONEscape(info.path)
         << "\",\"used_by\":" << used << '}';
  }
  body << "]}";
  return body.str();
}

std::string ListBody(const std::vector<ImageInfo> &image_list,
                     std::string_view settings = {}) {
  std::vector<MachineSpec> specs = ListSavedSpecs();
  if (!PathExists(MachinesDir() + "/.migrated") && specs.empty())
    specs = LegacySpecs(settings);
  std::string running_output;
  std::string running_error;
  RunMachineCtl({"list"}, running_output, running_error);
  const std::set<std::string> running = ParseMachineNames(running_output);
  std::set<std::string> images;
  for (const ImageInfo &info : image_list)
    images.insert(info.name);
  std::ostringstream body;
  body << "{\"ok\":true,\"machines\":[";
  bool first = true;
  for (const MachineSpec &spec : specs) {
    const bool image_present = ImagePresent(spec.name, images);
    const char *state = "missing";
    if (running.count(spec.name) != 0)
      state = "running";
    else if (image_present)
      state = "stopped";
    std::string json = SerializeSpec(spec);
    if (json.size() < 2 || json.back() != '}')
      continue;
    json.pop_back();
    if (!first)
      body << ',';
    first = false;
    body << json << ",\"state\":\"" << state
         << "\",\"image_present\":" << (image_present ? "true" : "false")
         << '}';
  }
  body << "]}";
  return body.str();
}

void InventoryBodies(std::string &list, std::string &images) {
  const std::vector<ImageInfo> image_list = ListImages();
  list = ListBody(image_list);
  images = ImagesBody(image_list);
}

std::string LogUnit(const std::string &name) {
  MachineSpec spec;
  return LoadSpec(name, spec) ? MachineUnit(name) : std::string();
}

int Health() {
  if (!FileExists("/usr/bin/systemd-nspawn") ||
      !FileExists("/usr/bin/importctl") || !FileExists("/usr/bin/machinectl") ||
      !FileExists("/usr/lib/systemd/systemd-pull")) {
    std::cerr << "host systemd-container tools are missing\n";
    return 1;
  }
  return 0;
}

void PrintEnsureTerm() {
  std::cout << "{\"actions\":[{\"type\":\"ensure\",\"name\":\"term\","
               "\"command\":[\"bin/onekvm-container\",\"--term\"],"
               "\"restart\":\"always\"}]}";
}

void PrintRemoveAll() { std::cout << "{\"actions\":[{\"type\":\"remove_all\"}]}"; }

void PrintInvoke(const std::string &body) {
  std::cout << "{\"actions\":[],\"response\":" << body << "}";
}

bool Controller(std::string &error) {
  std::string input((std::istreambuf_iterator<char>(std::cin)),
                    std::istreambuf_iterator<char>());
  if (input.size() > kMaxControllerInput) {
    error = "controller event exceeds 1 MiB";
    return false;
  }
  std::string event;
  std::string extension_id;
  if (!ObjectString(input, "event", event) ||
      !ObjectString(input, "extension_id", extension_id) ||
      extension_id != kExtensionID) {
    error = "unsupported controller event";
    return false;
  }
  if (event != "invoke") {
    if (event != "enable" && event != "disable" && event != "reconcile" &&
        event != "config_changed") {
      error = "unsupported controller lifecycle event " + event;
      return false;
    }
    bool enabled = true;
    ObjectBool(input, "enabled", enabled);
    if (event == "disable") {
      for (const MachineSpec &spec : ListSavedSpecs()) {
        std::string output;
        if (!StopMachine(spec.name, output, error)) {
          error = "cannot stop " + spec.name + ": " + error;
          return false;
        }
      }
    }
    if (event == "enable" || event == "config_changed")
      MigrateSettings(input);
    if (event == "disable" || !enabled)
      PrintRemoveAll();
    else
      PrintEnsureTerm();
    return true;
  }

  std::string method;
  ObjectString(input, "method", method);
  std::string_view request;
  FindObjectMember(input, "request", request);
  if (method == "create" || method == "update" || method == "remove" ||
      method == "start" || method == "pull")
    MigrateSettings(input);

  if (method == "status") {
    const bool nspawn = FileExists("/usr/bin/systemd-nspawn");
    const bool importctl = FileExists("/usr/bin/importctl");
    const bool machinectl = FileExists("/usr/bin/machinectl");
    const bool pid_ns = PidNamespaceAvailable();
    std::ostringstream body;
    body << "{\"nspawn\":" << (nspawn ? "true" : "false")
         << ",\"importctl\":" << (importctl ? "true" : "false")
         << ",\"machinectl\":" << (machinectl ? "true" : "false")
         << ",\"pid_ns\":" << (pid_ns ? "true" : "false")
         << ",\"term\":\"/api/plugins/container/term\"}";
    PrintInvoke(body.str());
    return true;
  }

  if (method == "list") {
    PrintInvoke(ListBody(ListImages(), input));
    return true;
  }

  if (method == "list_images") {
    PrintInvoke(ImagesBody(ListImages()));
    return true;
  }

  if (method == "progress") {
    PrintInvoke(ProgressBody());
    return true;
  }

  if (method == "pull_image") {
    std::string image;
    ObjectString(request, "image", image);
    if (!ValidImageRef(image)) {
      error = "OCI image reference is empty or contains control characters";
      return false;
    }
    std::string name;
    ObjectString(request, "name", name);
    if (name.empty())
      name = ImageNameFromRef(image);
    if (!ValidMachineName(name)) {
      error = "could not derive a local image name; set name explicitly";
      return false;
    }
    PrintQueueImagePull(name, image);
    return true;
  }

  if (method == "create" || method == "update") {
    MachineSpec spec;
    if (!ParseSpec(request, spec, error))
      return false;
    const std::vector<MachineSpec> existing = ListSavedSpecs();
    bool found = false;
    for (const MachineSpec &item : existing) {
      if (item.name == spec.name)
        found = true;
    }
    if (method == "create") {
      if (found) {
        PrintInvoke("{\"ok\":false,\"error\":\"machine already exists\"}");
        return true;
      }
      if (existing.size() >= 16) {
        error = "at most 16 machines are allowed";
        return false;
      }
    } else if (!found) {
      PrintInvoke("{\"ok\":false,\"error\":\"machine not found\"}");
      return true;
    }
    std::string from_image;
    ObjectString(request, "from_image", from_image);
    if (!from_image.empty()) {
      if (!ValidMachineName(from_image)) {
        error = "source image name is invalid";
        return false;
      }
      if (method == "create" && from_image != spec.name) {
        std::string output;
        std::string command_error;
        const std::string source = "/var/lib/machines/" + from_image;
        const std::string target = "/var/lib/machines/" + spec.name;
        bool cloned = false;
        if (PathExists((source + ".mstack").c_str())) {
          cloned = CloneMountStack(source + ".mstack", target + ".mstack", command_error);
          if (cloned) {
            std::error_code ec;
            for (const auto *suffix : {".nspawn", ".oci-config"}) {
              if (PathExists((source + suffix).c_str())) {
                std::filesystem::copy_file(source + suffix, target + suffix, ec);
                if (ec) { command_error = ec.message(); cloned = false; break; }
              }
            }
            if (!cloned) {
              std::filesystem::remove_all(target + ".mstack", ec);
              unlink((target + ".nspawn").c_str());
              unlink((target + ".oci-config").c_str());
            }
          }
        } else {
          cloned = RunCommand({"/usr/bin/machinectl", "clone", from_image, spec.name},
                              output, command_error);
        }
        if (!cloned) {
          PrintInvoke("{\"ok\":false,\"error\":\"" + JSONEscape(command_error) +
                      "\"}");
          return true;
        }
      }
    }
    if (!WriteSpec(spec)) {
      error = "cannot write machine spec";
      return false;
    }
    const std::string nspawn_path = WriteNspawnFile(spec);
    bool pull = method == "create" && from_image.empty();
    ObjectBool(request, "pull", pull);
    if (pull) {
      PrintQueuePull(spec, nspawn_path);
      return true;
    }
    PrintInvoke(MachineResponseJSON(spec.name, nspawn_path, false));
    return true;
  }

  std::string name;
  ObjectString(request, "name", name);
  if (!ValidMachineName(name)) {
    error = "machine name must be 1-64 lowercase letters, digits, '-' or '_'";
    return false;
  }

  if (method == "logs") {
    MachineSpec spec;
    if (!LoadSpec(name, spec)) {
      error = "container not found";
      return false;
    }
    std::string output, command_error;
    constexpr std::size_t limit = 64 * 1024;
    if (!RunCommand({"/usr/bin/journalctl", "--no-pager", "--quiet", "--no-hostname",
                     "--output=short-iso", "--lines=200", "--unit=" + MachineUnit(name)},
                    output, command_error, 4, limit, true)) {
      PrintInvoke("{\"ok\":false,\"error\":\"" + JSONEscape(command_error) + "\"}");
      return true;
    }
    if (output.size() == limit) {
      const auto newline = output.find('\n');
      if (newline != std::string::npos && newline + 1 < output.size()) output.erase(0, newline + 1);
      else while (!output.empty() && (static_cast<unsigned char>(output.front()) & 0xc0) == 0x80)
        output.erase(0, 1);
    }
    PrintInvoke("{\"ok\":true,\"name\":\"" + JSONEscape(name) +
                "\",\"output\":\"" + JSONEscape(output) + "\"}");
    return true;
  }

  if (method == "remove") {
    std::string output;
    std::string command_error;
    if (!StopMachine(name, output, command_error)) {
      PrintInvoke("{\"ok\":false,\"error\":\"" + JSONEscape(command_error) + "\"}");
      return true;
    }
    bool purge = true;
    ObjectBool(request, "purge", purge);
    if (purge && ImagePresent(name, {}) &&
        !RunCommand({"/usr/bin/machinectl", "remove", name}, output, command_error, 4)) {
      PrintInvoke("{\"ok\":false,\"error\":\"" + JSONEscape(command_error) + "\"}");
      return true;
    }
    unlink(SpecPath(name).c_str());
    RemoveNspawnFiles(name);
    RemovePullState(name);
    std::ostringstream body;
    body << "{\"actions\":[{\"type\":\"remove\",\"name\":\""
         << PullInstanceName(name) << "\"}],\"response\":{\"ok\":true,\"name\":\""
         << JSONEscape(name) << '"';
    body << "}}";
    std::cout << body.str();
    return true;
  }

  if (method == "remove_image") {
    std::string output;
    std::string command_error;
    if (!StopMachine(name, output, command_error)) {
      PrintInvoke("{\"ok\":false,\"error\":\"" + JSONEscape(command_error) + "\"}");
      return true;
    }
    if (!RunCommand({"/usr/bin/machinectl", "remove", name}, output,
                    command_error, 4)) {
      std::cout << "{\"actions\":[{\"type\":\"remove\",\"name\":\""
                << PullInstanceName(name)
                << "\"}],\"response\":{\"ok\":false,\"name\":\""
                << JSONEscape(name) << "\",\"error\":\""
                << JSONEscape(command_error) << "\"}}";
      return true;
    }
    RemovePullState(name);
    std::cout << "{\"actions\":[{\"type\":\"remove\",\"name\":\""
              << PullInstanceName(name)
              << "\"}],\"response\":{\"ok\":true,\"name\":\""
              << JSONEscape(name) << "\"}}";
    return true;
  }

  if (method == "start" || method == "stop") {
    MachineSpec spec;
    spec.name = name;
    spec.network = "host";
    if (method == "start" && !LoadSpec(name, spec)) {
      PrintInvoke("{\"ok\":false,\"error\":\"container not found\"}");
      return true;
    }
    spec.name = name;
    if (method == "start" && PathExists(("/run/systemd/machines/" + name).c_str())) {
      PrintInvoke("{\"ok\":true,\"name\":\"" + JSONEscape(name) + "\"}");
      return true;
    }
    std::string nspawn_path;
    if (method == "start") {
      nspawn_path = WriteNspawnFile(spec);
      if (!NspawnPathApplied(nspawn_path)) {
        PrintInvoke("{\"ok\":false,\"error\":\"cannot apply nspawn settings\"}");
        return true;
      }
    }
    std::string output;
    std::string command_error;
    if (method == "start" && !ConfigureResources(spec, command_error)) {
      PrintInvoke("{\"ok\":false,\"error\":\"" + JSONEscape(command_error) + "\"}");
      return true;
    }
    const bool success = method == "start"
        ? RunCommand({"/usr/bin/machinectl", "start", name}, output, command_error)
        : StopMachine(name, output, command_error);
    if (!success) {
      PrintInvoke("{\"ok\":false,\"error\":\"" + JSONEscape(command_error) +
                  "\",\"nspawn\":\"" + JSONEscape(nspawn_path) + "\"}");
      return true;
    }
    if (method == "start" && !ConfigureNetwork(spec, command_error)) {
      std::string ignored, stop_error;
      StopMachine(name, ignored, stop_error);
      PrintInvoke("{\"ok\":false,\"error\":\"" + JSONEscape(command_error) + "\"}");
      return true;
    }
    PrintInvoke("{\"ok\":true,\"name\":\"" + JSONEscape(name) +
                "\",\"nspawn\":\"" + JSONEscape(nspawn_path) + "\"}");
    return true;
  }

  if (method == "pull") {
    MachineSpec spec;
    spec.name = name;
    spec.network = "host";
    LoadSpec(name, spec);
    spec.name = name;
    std::string image;
    ObjectString(request, "image", image);
    if (!image.empty())
      spec.image = image;
    if (!ValidImageRef(spec.image)) {
      error = "OCI image reference is empty or contains control characters";
      return false;
    }
    WriteSpec(spec);
    const std::string nspawn_path = WriteNspawnFile(spec);
    PrintQueuePull(spec, nspawn_path);
    return true;
  }

  error = "unknown public method " + method;
  return false;
}

} // namespace

int main(int argc, char **argv) {
  std::string error;
  if (argc == 2 && std::string_view(argv[1]) == "--controller") {
    if (Controller(error))
      return 0;
  } else if (argc == 2 && std::string_view(argv[1]) == "--health") {
    return Health();
  } else if (argc == 2 && std::string_view(argv[1]) == "--term") {
    StatusFeed feed;
    feed.inventory = InventoryBodies;
    feed.pulls = PullsBody;
    feed.log_unit = LogUnit;
    // machined records running containers; images live in /var/lib/machines.
    feed.inventory_paths = {"/run/systemd/machines", "/var/lib/machines", MachinesDir()};
    feed.pull_paths = {PullsDir()};
    return RunTerm(feed);
  } else if (argc == 4 && std::string_view(argv[1]) == "--pull") {
    if (!ValidMachineName(argv[2]) || !ValidImageRef(argv[3])) {
      error = "invalid pull name or image reference";
    } else {
      return RunPull(argv[2], argv[3]);
    }
  } else {
    error = "usage: onekvm-container --controller|--health|--term|--pull NAME IMAGE";
  }
  std::cerr << "onekvm-container: " << error << '\n';
  return 1;
}
