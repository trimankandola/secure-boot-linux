SUMMARY = "Linux kernel, dm-verity initramfs and device tree in one signed FIT, for the boot partition of an A/B slot"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "file://fit.its file://qemu-virt-demo.dts"
S = "${WORKDIR}"

DEPENDS = "u-boot-tools-native dtc-native"
inherit deploy nopackages

COMPATIBLE_MACHINE = "qemuarm64-secureboot"
PACKAGE_ARCH = "${MACHINE_ARCH}"

# Folder with dev.key and dev.crt. Set it in local.conf; keys are never kept in this layer.
FIT_SIGN_KEYDIR ?= ""

do_configure[noexec] = "1"

do_compile() {
    if [ ! -f "${FIT_SIGN_KEYDIR}/dev.key" ]; then
        bbfatal "No signing key: set FIT_SIGN_KEYDIR in local.conf to the folder with dev.key and dev.crt"
    fi
    cp ${DEPLOY_DIR_IMAGE}/Image ${B}/Image
    cp ${DEPLOY_DIR_IMAGE}/dm-verity-image-initramfs-${MACHINE}.cpio.gz ${B}/initramfs.cpio.gz
    dtc -I dts -O dtb -o qemu-virt-demo.dtb qemu-virt-demo.dts
    uboot-mkimage -f fit.its -k "${FIT_SIGN_KEYDIR}" fitImage
}
do_compile[depends] += "virtual/kernel:do_deploy dm-verity-image-initramfs:do_image_complete"
# Sign again when the certificate changes
do_compile[file-checksums] += "${@'${FIT_SIGN_KEYDIR}/dev.crt:True' if d.getVar('FIT_SIGN_KEYDIR') else ''}"

do_deploy() {
    install -m 0644 fitImage ${DEPLOYDIR}/fitImage
    # Whole 1 KB blocks, so that ab-update can copy it to a partition and read it back
    truncate -s %1024 ${DEPLOYDIR}/fitImage
}
addtask deploy after do_compile before do_build
