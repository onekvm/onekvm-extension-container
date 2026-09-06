SUMMARY = "IPKS bundle of the container extension and nspawn kernel modules"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"
PR = "r1"

SRC_URI = "file://pack-ipks.py"
S = "${UNPACKDIR}"

inherit deploy python3native

# The IPKS inspector only accepts gzip data.tar.gz kernel module packages.
do_compile[noexec] = "1"
do_install[noexec] = "1"
do_deploy[depends] += " \
    onekvm-extension-container:do_package_write_ipk \
    virtual/kernel:do_package_write_ipk \
"

python do_deploy() {
    import glob
    import os
    import subprocess

    deploy_ipk = d.getVar("DEPLOY_DIR_IPK")
    script = os.path.join(d.getVar("UNPACKDIR"), "pack-ipks.py")
    output = os.path.join(d.getVar("DEPLOYDIR"), "onekvm-extension-container.ipks")

    def find_ipk(pattern):
        matches = glob.glob(os.path.join(deploy_ipk, "*", pattern))
        if not matches:
            bb.fatal("missing IPK matching %s under %s" % (pattern, deploy_ipk))
        matches.sort()
        return matches[-1]

    extension = find_ipk("onekvm-extension-container_*.ipk")
    modules = find_ipk("onekvm-kernel-module-container_*.ipk")
    os.makedirs(d.getVar("DEPLOYDIR"), exist_ok=True)
    result = subprocess.run(
        ["python3", script, output, "onekvm-extension-container", extension, modules],
        check=False,
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        bb.fatal("pack-ipks failed: %s%s" % (result.stdout, result.stderr))
}

addtask deploy after do_unpack before do_build

COMPATIBLE_MACHINE = "^onekvm-nanokvm$"
PACKAGE_ARCH = "${MACHINE_ARCH}"
ALLOW_EMPTY:${PN} = "1"
