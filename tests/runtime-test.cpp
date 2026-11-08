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
