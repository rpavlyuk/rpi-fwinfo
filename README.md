# rpi-fwinfo

A native Linux kernel module for retrieving Raspberry Pi
firmware and EEPROM bootloader information using the
upstream Raspberry Pi firmware API.

Designed for Fedora Linux and other distributions running
mainline Linux kernels without the /dev/vcio interface.

## Features

- Hardware board revision retrieval
- Hardware board model retrieval
- EEPROM bootloader version retrieval via GENCMD
- Read-only firmware queries
- No modifications to the existing kernel required

## Build

    make

## Load and test

    sudo insmod ./rpi_fwinfo.ko
    sudo dmesg | tail -n 30
    sudo rmmod rpi_fwinfo

## Tested environment

- Raspberry Pi 4 Model B Rev 1.5 (4 GB)
- Fedora Linux 43 (aarch64)
- Linux kernel 7.3.6-100.fc43.aarch64

## License

GPL (see module source).

## Sysfs interface

The module exposes cached firmware information through
read-only attributes under /sys/kernel/rpi_fwinfo/.

| Attribute | Description |
|---|---|
| board_revision | Hardware revision in hexadecimal |
| board_model | Hardware model in hexadecimal |
| bootloader_version | Full EEPROM bootloader version |
| bootloader_timestamp | EEPROM build timestamp in Unix seconds |
| bootloader_config | EEPROM bootloader configuration |

All attributes have permissions 0444 and can be read
without root privileges.

Firmware information is queried and cached during module
initialization. Reading attributes does not trigger
additional firmware mailbox transactions.

Unavailable attributes return ENODATA rather than
fabricated or default values.

The sysfs interface is removed when the module is unloaded.
