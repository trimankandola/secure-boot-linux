# The signed kernel, and the service that confirms a good boot (brings fw_printenv and fw_setenv)
IMAGE_INSTALL:append:qemuarm64-secureboot = " signed-fit boot-ok"
# Leave out the unsigned kernel that the kernel package recommends
PACKAGE_EXCLUDE:append:qemuarm64-secureboot = " kernel-image-*"

# A/B disk layout; slot A is the first partition
WKS_FILE:qemuarm64-secureboot = "ab-qemuarm64.wks"
QB_KERNEL_ROOT:qemuarm64-secureboot = "/dev/vda1"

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
