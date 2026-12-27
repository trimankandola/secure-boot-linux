# The service that confirms a good boot (brings fw_printenv and fw_setenv). The signed kernel is not
# in here: its initramfs holds this image's root hash, and a hash cannot be inside what it covers.
IMAGE_INSTALL:append:qemuarm64-secureboot = " boot-ok"
# For veritysetup, to show the state of dm-verity
IMAGE_INSTALL:append:qemuarm64-secureboot = " cryptsetup"
# Unlocks the encrypted folder /data/secure (brings fscryptctl)
IMAGE_INSTALL:append:qemuarm64-secureboot = " data-unlock"
# Leave out the unsigned kernel that the kernel package recommends
PACKAGE_EXCLUDE:append:qemuarm64-secureboot = " kernel-image-*"

# A/B disk layout. It needs the signed FIT, which is built after this image's root filesystem and hash tree.
WKS_FILE:qemuarm64-secureboot = "ab-qemuarm64.wks.in"
QB_KERNEL_ROOT:qemuarm64-secureboot = "/dev/vda3"
do_image_wic[depends] += "${@'signed-fit:do_deploy' if d.getVar('MACHINE') == 'qemuarm64-secureboot' else ''}"

# Nothing may write to a slot: dm-verity will check every block of it. Yocto then keeps /var in memory.
IMAGE_FEATURES:append:qemuarm64-secureboot = " read-only-rootfs"

# Mounted from the image itself, not by wic, so that an update written to a slot has it too
ab_data_mount() {
    install -d ${IMAGE_ROOTFS}/data
    echo "PARTLABEL=data  /data  ext4  defaults,nofail  0  2" >> ${IMAGE_ROOTFS}${sysconfdir}/fstab
}
ROOTFS_POSTPROCESS_COMMAND:append:qemuarm64-secureboot = " ab_data_mount"

# Shows which version of the system a slot holds
AB_IMAGE_VERSION ?= "1"
ab_image_version() {
    echo "${AB_IMAGE_VERSION}" > ${IMAGE_ROOTFS}${sysconfdir}/image-version
}
ROOTFS_POSTPROCESS_COMMAND:append:qemuarm64-secureboot = " ab_image_version"
# OP-TEE's helper in Linux (tee-supplicant), and example applications for the secure world
IMAGE_INSTALL:append:qemuarm64-secureboot = " optee-client optee-examples"
# The driver for the demo device, and a program that uses it. udev loads the driver: the device tree has a match.
IMAGE_INSTALL:append:qemuarm64-secureboot = " kernel-module-triman-demo demo-wait demo-wait-ptest"
