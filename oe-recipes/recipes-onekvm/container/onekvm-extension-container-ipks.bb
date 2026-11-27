SUMMARY = "IPKS bundle of the container extension and nspawn kernel modules"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"
PR = "r2"

SRC_URI = "file://pack-ipks.py file:///work/signing/feed-public.asc"
S = "${UNPACKDIR}"

inherit deploy python3native
DEPENDS += "gnupg-native"

# The IPKS inspector only accepts gzip data.tar.gz kernel module packages.
do_compile[noexec] = "1"
do_install[noexec] = "1"
do_deploy[depends] += " \
    onekvm-extension-container:do_package_write_ipk \
    virtual/kernel:do_package_write_ipk \
"

python do_deploy() {
    import os
    import subprocess
    import oe.packagedata

    deploy_ipk = d.getVar("DEPLOY_DIR_IPK")
    unpack = d.getVar("UNPACKDIR")
    script = os.path.join(unpack, "pack-ipks.py")
    output = os.path.join(d.getVar("DEPLOYDIR"), "onekvm-extension-container.ipks")

    def find_ipk(name, arch):
        data = oe.packagedata.read_subpkgdata_dict(name, d)
        filename = "%s_%s-%s_%s.ipk" % (data["PKG"], data["PKGV"], data["PKGR"], arch)
        path = os.path.join(deploy_ipk, arch, filename)
        if not os.path.isfile(path):
            bb.fatal("missing IPK %s" % path)
        return path

    root = "onekvm-extension-container"
    extension = find_ipk(root, d.getVar("TUNE_PKGARCH"))
    modules = find_ipk("onekvm-kernel-module-container", d.getVar("MACHINE_ARCH"))
    os.makedirs(d.getVar("DEPLOYDIR"), exist_ok=True)
    result = subprocess.run(
        [
            "python3", script,
            "--signing-home", d.getVar("GPG_PATH"),
            "--signing-key", d.getVar("PACKAGE_FEED_GPG_NAME"),
            "--passphrase-file", d.getVar("PACKAGE_FEED_GPG_PASSPHRASE_FILE"),
            "--public-key", os.path.join(unpack, "work/signing/feed-public.asc"),
            output, root, extension, modules,
        ],
        check=False,
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        bb.fatal("pack-ipks failed: %s%s" % (result.stdout, result.stderr))
}

addtask deploy after do_unpack do_prepare_recipe_sysroot before do_package_write_ipk do_build

COMPATIBLE_MACHINE = "^onekvm-"
PACKAGE_ARCH = "${MACHINE_ARCH}"
ALLOW_EMPTY:${PN} = "1"
