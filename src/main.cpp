#include "term.hpp"

#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cctype>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iostream>
#include <iterator>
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
                std::string &error) {
  if (arguments.empty() || arguments.size() > 8)
    return false;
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
  const std::time_t deadline = std::time(nullptr) + kCommandTimeoutSeconds;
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
      if (n > 0 && output.size() + static_cast<std::size_t>(n) <= 8192)
        output.append(buffer, static_cast<std::size_t>(n));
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
      if (output.size() + static_cast<std::size_t>(n) <= 8192)
        output.append(buffer, static_cast<std::size_t>(n));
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
  if (!std::isalnum(static_cast<unsigned char>(name[0])))
    return false;
  for (const unsigned char character : name) {
    if (!std::isalnum(character) && character != '-' && character != '_')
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

std::string DataDir() {
  const char *directory = std::getenv("ONEKVM_EXTENSION_DATA");
  if (directory == nullptr || *directory == '\0')
    return {};
  return directory;
}

std::string PullStatePath() {
  const std::string directory = DataDir();
  if (directory.empty())
    return {};
  return directory + "/pull.json";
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
  const std::string path = PullStatePath();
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

std::string ReadPullState() {
  const std::string path = PullStatePath();
  if (path.empty())
    return {};
  std::ifstream input(path, std::ios::binary);
  if (!input)
    return {};
  return std::string((std::istreambuf_iterator<char>(input)),
                     std::istreambuf_iterator<char>());
}

int RunPull(const std::string &name, const std::string &image) {
  WritePullState(name, image, "running", 0, "starting importctl");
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
    execl("/usr/bin/importctl", "importctl", "--class=machine", "pull-oci", "--",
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
    return 0;
  }
  WritePullState(name, image, "failed", percent,
                 detail.empty() ? "importctl failed" : detail);
  return 1;
}

std::string ProgressBody() {
  std::string stored = ReadPullState();
  std::string name;
  std::string image;
  std::string state = "idle";
  int percent = 0;
  std::string detail;
  ObjectString(stored, "name", name);
  ObjectString(stored, "image", image);
  ObjectString(stored, "state", state);
  ObjectString(stored, "detail", detail);
  std::string_view percent_value;
  if (FindObjectMember(stored, "percent", percent_value)) {
    std::size_t position = 0;
    SkipWhitespace(percent_value, position);
    int value = 0;
    while (position < percent_value.size() &&
           std::isdigit(static_cast<unsigned char>(percent_value[position]))) {
      value = value * 10 + (percent_value[position] - '0');
      ++position;
    }
    percent = value > 100 ? 100 : value;
  }
  std::string transfers;
  std::string transfer_error;
  if (RunCommand({"/usr/bin/importctl", "--class=machine", "--json=short",
                  "--no-pager", "list-transfers"},
                 transfers, transfer_error)) {
    const int parsed = LastPercent(transfers);
    if (parsed >= 0 && (state == "running" || state == "queued" || name.empty()))
      percent = parsed;
    if (state == "idle" && parsed >= 0)
      state = "running";
  } else if (detail.empty()) {
    detail = transfer_error;
  }
  std::ostringstream body;
  body << "{\"ok\":true,\"name\":\"" << JSONEscape(name) << "\",\"image\":\""
       << JSONEscape(image) << "\",\"state\":\"" << JSONEscape(state)
       << "\",\"percent\":" << percent << ",\"detail\":\"" << JSONEscape(detail)
       << "\",\"transfers\":\"" << JSONEscape(transfers) << "\"}";
  return body.str();
}

int Health() {
  if (!FileExists("/usr/bin/systemd-nspawn") ||
      !FileExists("/usr/bin/importctl") || !FileExists("/usr/bin/machinectl")) {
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
    std::string output;
    std::string command_error;
    if (!RunCommand({"/usr/bin/machinectl", "list", "--no-pager"}, output,
                    command_error)) {
      PrintInvoke("{\"ok\":false,\"error\":\"" + JSONEscape(command_error) +
                  "\"}");
      return true;
    }
    PrintInvoke("{\"ok\":true,\"machines\":\"" + JSONEscape(output) + "\"}");
    return true;
  }

  if (method == "progress") {
    PrintInvoke(ProgressBody());
    return true;
  }

  std::string name;
  ObjectString(request, "name", name);
  if (!ValidMachineName(name)) {
    error = "machine name must be 1-64 letters, digits, '-' or '_'";
    return false;
  }

  if (method == "start" || method == "stop") {
    std::string output;
    std::string command_error;
    const char *verb = method == "start" ? "start" : "stop";
    if (!RunCommand({"/usr/bin/machinectl", verb, name}, output,
                    command_error)) {
      PrintInvoke("{\"ok\":false,\"error\":\"" + JSONEscape(command_error) +
                  "\"}");
      return true;
    }
    PrintInvoke("{\"ok\":true,\"name\":\"" + JSONEscape(name) + "\"}");
    return true;
  }

  if (method == "pull") {
    std::string image;
    ObjectString(request, "image", image);
    if (!ValidImageRef(image)) {
      error = "OCI image reference is empty or contains control characters";
      return false;
    }
    std::cout << "{\"actions\":[{\"type\":\"ensure\",\"name\":\"pull\","
                 "\"command\":[\"bin/onekvm-container\",\"--pull\",\""
              << JSONEscape(name) << "\",\"" << JSONEscape(image)
              << "\"],\"restart\":\"no\"}],\"response\":{\"ok\":true,"
                 "\"queued\":true,\"name\":\""
              << JSONEscape(name) << "\"}}";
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
    return RunTerm();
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
