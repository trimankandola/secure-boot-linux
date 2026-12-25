# Yocto adds this module by itself. It mounts root= WITHOUT verity if nothing else has mounted it,
# so leave it out: the verity script must be the only way to the root filesystem.
BAD_RECOMMENDATIONS += "initramfs-module-rootfs"
