# Build it from zero

You get a disk image for a virtual ARM64 device in QEMU, a signed boot file, and the firmware. No hardware is needed.

> **Status:** these steps were followed word for word in a new, empty home folder on Ubuntu 22.04 (WSL2), with a new key, up to the end of the demo ([logs](integrate/logs/)). Two things were different from a first visit: the packages were already installed, and finished parts of an earlier build were reused. A complete build without them is **not verified**.

## What you need

- Linux, tested on Ubuntu 22.04, also in WSL2 on Windows. In WSL, work in your home folder, not under `/mnt/c`.
- About 100 GB of free disk space. The build folder here has 97 GB, with several versions in it.
- 12 GB of memory or more, and several hours for the first build. That was not measured. With a filled cache it took 15 minutes.

```bash
sudo apt install build-essential chrpath cpio debianutils diffstat file gawk gcc git iputils-ping libacl1 \
  liblz4-tool locales python3 python3-git python3-jinja2 python3-pexpect python3-pip python3-subunit socat texinfo \
  unzip wget xz-utils zstd device-tree-compiler u-boot-tools
```

## Steps

**1. Get the project and Yocto's layers.** The script takes the exact versions this project was tested with.

```bash
git clone https://github.com/trimankandola/secure-boot-linux.git ~/secure-boot-linux
~/secure-boot-linux/scripts/setup.sh
```

**2. Make your own signing key.** It belongs only to you and must never get into a repository.

```bash
~/secure-boot-linux/scripts/signing-key.sh create ~/lab3/keys
```

**3. Build.** This is the long step.

```bash
cd ~/yocto && source poky/oe-init-build-env build
bitbake core-image-minimal
```

**4. Give U-Boot the public half of your key.** QEMU passes it to U-Boot in a device tree.

```bash
~/secure-boot-linux/scripts/signing-key.sh dtb ~/lab3/keys ~/yocto ~/lab3/qemu-key.dtb
```

**5. Start the device,** run a command on it, and switch it off again:

```bash
cd ~/secure-boot-linux
scripts/qemu-run.py --log ~/first-boot.log --cmd 'sleep 30; cat /etc/image-version; systemctl is-active boot-ok'
grep -E 'Verifying Hash|boot-ok:' ~/first-boot.log
```

You should see `sha256,rsa2048:dev+ OK` from U-Boot and `slot A is healthy` from the device.

**6. Run the demo.** It builds a second version as an update, and then plays six scenes, good and bad ones:

```bash
~/secure-boot-linux/scripts/demo.sh build
~/secure-boot-linux/scripts/demo.sh
```

The labs in [docs](.) explain each part.

## Where things are

| What | Where |
|---|---|
| Build settings | [secure-boot.conf](../meta-triman/conf/secure-boot.conf), added to `~/yocto/build/conf/local.conf` by the setup script |
| Versions of the layers | [setup.sh](../scripts/setup.sh) |
| Your private key | `~/lab3/keys/dev.key`, a plain file. Good enough for a lab, not for a product |
| Images | `~/yocto/build/tmp/deploy/images/qemuarm64-secureboot/` |

Other folders are possible: `setup.sh YOCTO_DIR KEY_DIR`, and `--yocto` and `--dtb` for `qemu-run.py`.

## If something goes wrong

| Message | Reason |
|---|---|
| `is there in another version` | you already have this layer. The script never changes it; choose another folder |
| `No signing key: set FIT_SIGN_KEYDIR` | step 2 is missing, or the key is in another folder than the one given to `setup.sh` |
| `A/B: no required public key, refusing to boot` | step 4 is missing, or it used another key file |
| `Failed to verify required signature` | the image was signed with another key than the one in `qemu-key.dtb`. Repeat step 4 |
