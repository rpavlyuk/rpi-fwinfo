# Updating Raspberry Pi 4 EEPROM firmware on Fedora Linux 43+

This guide demonstrates how to use `rpi-fwinfo` with the official Raspberry Pi EEPROM tools (e.g., to update EEPROM from your Fedora installation) on Fedora Linux 43 (aarch64), without installing Raspberry Pi OS or replacing the Fedora kernel.

## 1. The problem

Cloning the official `rpi-eeprom` repository is not always sufficient on Fedora. Depending on the firmware and boot chain, the running system may not expose the board revision, bootloader timestamp or configuration through the device tree or NVMEM. The Raspberry Pi-specific `/dev/vcio` interface may also be absent.

Typical errors include:

```text
No Raspberry Pi board info found
```

```text
vcgencmd not found. Try installing the raspi-utils package.
```

The underlying Raspberry Pi firmware mailbox driver may nevertheless be available in the Fedora kernel. `rpi-fwinfo` uses that existing kernel API to retrieve the missing information.

```text
Official rpi-eeprom tools
          |
          v
bin/vcgencmd (limited compatibility utility)
          |
          v
/sys/kernel/rpi_fwinfo/ (read-only cached attributes)
          |
          v
rpi_fwinfo.ko -> Linux Raspberry Pi firmware driver
          |
          v
VideoCore firmware / mailbox interface
```

The module does not write EEPROM contents. The official updater prepares the update, and the Raspberry Pi recovery mechanism performs the actual flashing at reboot.

## 2. Prerequisites and precautions

- Raspberry Pi 4 Model B running Fedora 43+ aarch64, with a working Raspberry Pi firmware driver.
- Matching kernel development files and permission to load an external kernel module.
- A mounted, writable Raspberry Pi boot partition. This guide assumes `/boot/efi` on microSD; verify your own layout.
- Stable power, current system backups, and physical access or a reliable on-site recovery option. Prepare a spare recovery SD card using Raspberry Pi Imager before updating a remote system.

**Warning:** An EEPROM update can leave the board unbootable. Do not proceed if recovery is unavailable. This guide covers the conventional microSD recovery-based update, not secure-boot provisioning, Compute Modules or immediate SPI flashing.

Run commands as a normal user, using `sudo` only where shown. Review both repositories before executing their code with elevated privileges.

## 3. Install dependencies

```bash
sudo dnf install git gcc make binutils python3 pciutils \
    elfutils-libelf-devel "kernel-devel-$(uname -r)"

test -d "/lib/modules/$(uname -r)/build" && echo "Kernel build tree available"
```

If the matching kernel-devel package is unavailable, update Fedora and reboot into a kernel for which the development package is available before continuing. `pciutils` supplies `lspci`, used by the official updater for VL805 detection.

## 4. Obtain the source code

```bash
mkdir -p ~/src
cd ~/src
git clone https://github.com/rpavlyuk/rpi-fwinfo.git
git clone https://github.com/raspberrypi/rpi-eeprom.git

cd ~/src/rpi-fwinfo
git rev-parse HEAD

cd ~/src/rpi-eeprom
git rev-parse HEAD
```

Record both commit IDs for reproducibility. The compatibility utility in v0.4.0 was used for the successful update described below. The upstream EEPROM repository evolves independently; inspect its current help and release notes before proceeding. If the repositories already exist, reuse them rather than cloning over them.

## 5. Build and load the module

```bash
cd ~/src/rpi-fwinfo
make
modinfo ./rpi_fwinfo.ko
sudo insmod ./rpi_fwinfo.ko
sudo dmesg | grep rpi_fwinfo | tail -20
```

The module must be built for the running kernel. Unsigned external modules may taint the kernel; systems enforcing module signatures may reject the module entirely. Do not disable security controls merely to load it; use an appropriately signed module where required.

Verify the read-only sysfs interface:

```bash
ls -l /sys/kernel/rpi_fwinfo/
cat /sys/kernel/rpi_fwinfo/board_revision
cat /sys/kernel/rpi_fwinfo/bootloader_timestamp
cat /sys/kernel/rpi_fwinfo/bootloader_config
```

The attributes are cached when the module loads. Reload it to refresh the information. An unavailable attribute may return an error rather than a value.

## 6. Test the vcgencmd compatibility utility

```bash
cd ~/src/rpi-fwinfo
./bin/vcgencmd --version
./bin/vcgencmd otp_dump
./bin/vcgencmd bootloader_version
./bin/vcgencmd bootloader_config
```

Example from a Pi 4B Rev 1.5 before its update:

```text
30:00c03115
2023/01/11 17:40:52
version 8ba17717fbcedd4c3b6d4bce7e50c7af4155cba9 (release)
timestamp 1673458852
update-time 0
capabilities 0x0000007f
```

`otp_dump` provides only OTP word 30 (board revision), not a full OTP dump. Other vcgencmd commands are not implemented. Stop if the required queries fail.

## 7. Configure the official EEPROM tools

In the same shell:

```bash
cd ~/src/rpi-eeprom
export PATH="$HOME/src/rpi-fwinfo/bin:$PWD:$PATH"
command -v vcgencmd
vcgencmd --version
./rpi-eeprom-update -h
```

The resolved `vcgencmd` should be the compatibility utility from `rpi-fwinfo/bin`. This PATH change is temporary and does not replace system binaries. Passing it to sudo makes user-writable executables available to root; do this only with reviewed, trusted repositories and PATH entries.

Check the actual boot filesystem:

```bash
findmnt --mountpoint /boot/efi
df -h /boot/efi
lsblk -f
sudo ls -la /boot/efi
```

Confirm that this is the firmware-readable boot partition containing files such as `config.txt` and `start4.elf`, not simply an unmounted directory. If `recovery.bin`, `pieeprom.upd` or other pending update files already exist, investigate before proceeding.

Check for local updater overrides:

```bash
if sudo test -f /etc/default/rpi-eeprom-update; then
    sudo cat /etc/default/rpi-eeprom-update
else
    echo "No local EEPROM updater configuration"
fi
```

Resolve any conflicting settings, especially `EEPROM_CONFIG_HOOK`, `BOOTFS` and `RPI_EEPROM_IMMEDIATE_UPDATE`, before staging. Do not use immediate flashing for this procedure.

## 8. Back up the configuration and check for updates

```bash
mkdir -p ~/eeprom-backup
vcgencmd bootloader_config > ~/eeprom-backup/bootloader-config.txt
vcgencmd bootloader_version > ~/eeprom-backup/bootloader-version.txt
./rpi-eeprom-config

sudo env PATH="$PATH" BOOTFS=/boot/efi \
    FIRMWARE_RELEASE_STATUS=default \
    RPI_EEPROM_IMMEDIATE_UPDATE=0 \
    ./rpi-eeprom-update
```

Answer `N` if prompted to install. Example diagnostic output:

```text
BOOTLOADER: update available
   CURRENT: Wed Jan 11 05:40:52 PM UTC 2023 (1673458852)
    LATEST: Tue Nov 17 08:39:59 PM UTC 2026 (1794947999)
   RELEASE: default

  VL805_FW: Using bootloader EEPROM
     VL805: up to date
   CURRENT: 000138c0
    LATEST: 000138c0
```

Actual versions depend on the board and repository revision. The `default` channel is used here rather than `latest`. Review the selected image and release notes:

```bash
sudo env PATH="$PATH" BOOTFS=/boot/efi \
    FIRMWARE_RELEASE_STATUS=default ./rpi-eeprom-update -l
```

The configuration backup is not a full binary backup of the installed EEPROM. Keep a copy off the device.

## 9. Stage the update

Only continue if the diagnostic succeeded, an update is needed, and recovery is available.

```bash
sudo env PATH="$PATH" BOOTFS=/boot/efi \
    FIRMWARE_RELEASE_STATUS=default \
    RPI_EEPROM_IMMEDIATE_UPDATE=0 \
    ./rpi-eeprom-update -a
```

Do not use `-d` (which selects the image's default configuration), downgrade overrides or manufacturing-check bypasses. The normal updater preserves the existing configuration unless a configuration hook changes it.

Expected result: `EEPROM updates pending. Please reboot to apply the update.`

**Do not reboot yet.**

## 10. Verify the staged files

```bash
sudo ls -lh /boot/efi/pieeprom.upd \
    /boot/efi/pieeprom.sig /boot/efi/recovery.bin

sudo ./rpi-eeprom-config /boot/efi/pieeprom.upd
sudo ./rpi-eeprom-config /boot/efi/pieeprom.upd | \
    diff -B -u ~/eeprom-backup/bootloader-config.txt -

sudo sha256sum /boot/efi/pieeprom.upd
sudo cat /boot/efi/pieeprom.sig
```

For the tested board, the staged EEPROM image was 512 KiB. Confirm the configuration comparison has no meaningful differences, the SHA256 digest matches the digest in `pieeprom.sig`, and `target-soc`, if present, is `2711`. The digest checks integrity, not authenticity. A trailing blank line in the extracted configuration is harmless; implicit defaults may still change between firmware releases.

If verification fails, cancel the pending update before rebooting:

```bash
sudo env PATH="$PATH" BOOTFS=/boot/efi \
    RPI_EEPROM_IMMEDIATE_UPDATE=0 ./rpi-eeprom-update -r
```

Cancellation is not a rollback after flashing.

## 11. Reboot and verify

With stable power and recovery available:

```bash
sudo sync
sudo reboot
```

Allow the recovery process to finish without interrupting power. After reconnecting:

```bash
uname -r
sudo ls -lh /boot/efi/ | grep -E 'pieeprom|recovery|vl805'

cd ~/src/rpi-fwinfo
sudo insmod ./rpi_fwinfo.ko
./bin/vcgencmd bootloader_version
./bin/vcgencmd bootloader_config
./bin/vcgencmd otp_dump
```

Rebuild the module first if the kernel changed. A successful recovery may leave `recovery.000` and the staged image files on the boot partition. Confirm the actual running version rather than relying solely on file names.

Example verified after the update:

```text
2026/11/17 20:39:59
version fed420a1c80559ebb4830efe4d8073976d3ae518 (release)
timestamp 1794947999
update-time 1797203183
capabilities 0x0000007f
```

The original configuration was preserved. Finally, repeat the official diagnostic:

```bash
cd ~/src/rpi-eeprom
export PATH="$HOME/src/rpi-fwinfo/bin:$PWD:$PATH"
sudo env PATH="$PATH" BOOTFS=/boot/efi \
    FIRMWARE_RELEASE_STATUS=default \
    RPI_EEPROM_IMMEDIATE_UPDATE=0 ./rpi-eeprom-update
```

Expect the bootloader to be reported as up to date if the selected release has not changed. Decline any unexpected update prompt. When finished, optionally unload the module:

```bash
sudo rmmod rpi_fwinfo
```

The module is not installed persistently by this guide and is not required for normal boot or runtime operation.

## 12. Validated environment and limitations

| Component | Tested value |
| --- | --- |
| Board | Raspberry Pi 4 Model B Rev 1.5, 4 GB |
| Board revision | `00c03115` |
| OS | Fedora Linux 43 aarch64 |
| Kernel | `7.3.6-100.fc43.aarch64` |
| Module | v0.3.1 |
| Compatibility utility | v0.4.0 |
| Previous EEPROM | 2023-01-11 |
| Updated EEPROM | 2026-11-17 |
| VL805 firmware | `000138c0` (unchanged) |

The official updater successfully staged the update, the board rebooted, and the module retrieved the new version and preserved configuration. The final official post-update diagnostic was recommended but its output was not recorded in this test report. Other boards, kernels, secure-boot configurations and firmware versions are not certified by this test. The compatibility utility is deliberately limited and the module uses a bounded firmware response buffer. An EEPROM update alone does not establish that runtime USB stability problems have been fixed.

## References

- [rpi-fwinfo project](https://github.com/rpavlyuk/rpi-fwinfo)
- [Official Raspberry Pi EEPROM tools](https://github.com/raspberrypi/rpi-eeprom)
- [BCM2711 firmware release notes](https://github.com/raspberrypi/rpi-eeprom/blob/master/firmware-2711/release-notes.md)
- [Raspberry Pi bootloader EEPROM documentation](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html#raspberry-pi-boot-eeprom)
- [Raspberry Pi Imager](https://www.raspberrypi.com/software/)
