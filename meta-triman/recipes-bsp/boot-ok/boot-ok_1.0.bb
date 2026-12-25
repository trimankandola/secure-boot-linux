SUMMARY = "A/B update from Linux: writes the other slot, and confirms a good boot to U-Boot"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "file://boot-ok.sh file://boot-ok.service file://ab-update.sh file://fw_env.config"
S = "${WORKDIR}"

inherit systemd
SYSTEMD_SERVICE:${PN} = "boot-ok.service"

COMPATIBLE_MACHINE = "qemuarm64-secureboot"
PACKAGE_ARCH = "${MACHINE_ARCH}"

do_configure[noexec] = "1"
do_compile[noexec] = "1"

do_install() {
    install -D -m 0755 boot-ok.sh ${D}${sbindir}/boot-ok
    install -D -m 0755 ab-update.sh ${D}${sbindir}/ab-update
    install -D -m 0644 boot-ok.service ${D}${systemd_system_unitdir}/boot-ok.service
    install -D -m 0644 fw_env.config ${D}${sysconfdir}/fw_env.config
}

# u-boot-env holds U-Boot's defaults. With blank flash, fw_setenv starts from them;
# without them it would save settings that have no boot command.
# libdevmapper brings dmsetup.
RDEPENDS:${PN} = "libubootenv-bin u-boot-env libdevmapper"
