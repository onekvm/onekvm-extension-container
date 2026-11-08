#define main container_main
#include "../src/main.cpp"
#undef main

#include <cassert>

int main() {
  const std::string generated =
      "# OCI\n[Exec]\nBoot=no\nEnvironment=FOO=bar\n"
      "Parameters=/docker-entrypoint.sh nginx -g \"daemon off;\"\n"
      "[Network]\nPrivate=yes\n";
  const std::string exec = ImageExecSettings(generated);
  assert(exec.find("Boot=no\n") != std::string::npos);
  assert(exec.find("Environment=FOO=bar\n") != std::string::npos);
  assert(exec.find("Parameters=/docker-entrypoint.sh") != std::string::npos);
  assert(exec.find("Private=yes") == std::string::npos);

  std::string guest;
  assert(GuestIPv4("192.168.242.129", 28, guest) && guest == "192.168.242.130");
  assert(GuestIPv4("10.0.0.2", 30, guest) && guest == "10.0.0.1");
  assert(!GuestIPv4("bad", 24, guest));
  assert(!GuestIPv4("10.0.0.1", 31, guest));

  MachineSpec spec;
  std::string error;
  assert(ParseSpec(R"({"name":"app","image":"alpine","command":"sleep infinity"})", spec, error));
  assert(spec.command == "sleep infinity");
  assert(SerializeSpec(spec).find("sleep infinity") != std::string::npos);
  assert(spec.cpu_quota == 0 && spec.memory_mb == 0);
  assert(ParseSpec(R"({"name":"app","image":"alpine","cpu_quota":150,"memory_mb":64})", spec, error));
  assert(spec.cpu_quota == 150 && spec.memory_mb == 64);
  const auto restored = ParseMachineObject(SerializeSpec(spec));
  assert(restored.cpu_quota == 150 && restored.memory_mb == 64);
  assert(ResourceProperties(spec) == std::vector<std::string>({"CPUQuota=150%", "MemoryMax=64M"}));
  assert(ResourceProperties(MachineSpec{}) == std::vector<std::string>({"CPUQuota=", "MemoryMax=infinity"}));
  for (const auto *invalid : {
      R"({"name":"app","image":"alpine","cpu_quota":-1})",
      R"({"name":"app","image":"alpine","cpu_quota":6401})",
      R"({"name":"app","image":"alpine","cpu_quota":"100"})",
      R"({"name":"app","image":"alpine","cpu_quota":1.5})",
      R"({"name":"app","image":"alpine","memory_mb":15})",
      R"({"name":"app","image":"alpine","memory_mb":1048577})",
      R"({"name":"app","image":"alpine","memory_mb":999999999999999999999999999})"})
    assert(!ParseSpec(invalid, spec, error));
  assert(MachineUnit("app-log_test") == "systemd-nspawn@app-log_test.service");
  assert(ParseSpec(R"({"name":"app","image":"alpine"})", spec, error));
  spec.command = "sleep infinity\n[Files]\nBind=/";
  assert(!ValidSpec(spec, error));

  namespace fs = std::filesystem;
  char temporary[] = "/tmp/onekvm-container-test-XXXXXX";
  assert(mkdtemp(temporary));
  const fs::path root(temporary);
  fs::create_directories(root / "source.mstack/rw");
  fs::create_directory(root / ".oci-sha256:abc");
  fs::create_symlink("../.oci-sha256:abc", root / "source.mstack/layer@0");
  std::ofstream(root / "source.mstack/rw/private-state") << "source-only";
  error.clear();
  assert(CloneMountStack(root / "source.mstack", root / "target.mstack", error));
  assert(fs::read_symlink(root / "target.mstack/layer@0") == "../.oci-sha256:abc");
  assert(fs::is_directory(root / "target.mstack/rw"));
  assert(!fs::exists(root / "target.mstack/rw/private-state"));
  assert(!CloneMountStack(root / "source.mstack", root / "target.mstack", error));
  fs::create_symlink("../../etc", root / "source.mstack/layer@1");
  error.clear();
  assert(!CloneMountStack(root / "source.mstack", root / "invalid.mstack", error));
  assert(!fs::exists(root / "invalid.mstack"));
  fs::remove_all(root);
}
