# rpi-fwinfo
[![License: GPL v2](https://img.shields.io/badge/License-GPL_v2-blue.svg)](LICENSE)[![Stand With Ukraine](https://raw.githubusercontent.com/vshymanskyy/StandWithUkraine/main/badges/StandWithUkraine.svg)](https://u24.gov.ua)

A native Linux kernel module for retrieving Raspberry Pi firmware and EEPROM bootloader information using the upstream Raspberry Pi firmware API.

Designed for Fedora Linux and other distributions running mainline Linux kernels without the /dev/vcio interface.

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

## vcgencmd compatibility utility

The bin/vcgencmd utility provides a limited compatibility
interface for official Raspberry Pi EEPROM management tools.

Supported commands:

- bootloader_version
- bootloader_config
- otp_dump (board revision, OTP word 30 only)

The utility requires the rpi_fwinfo kernel module to be
loaded. It reads cached firmware information through sysfs
and does not require root privileges.

Unsupported commands return a nonzero exit status.

The utility is not a full replacement for the official
Raspberry Pi vcgencmd implementation.

## EEPROM updater compatibility

A detailed guide on how to update EEPROM using your running Fedora Linux installation with help of this kernel driver is available [here](RPI4-FIRMWARE.md). Use that method if either [standard tools](https://github.com/raspberrypi/rpi-eeprom) fail to work out of the box or you're not willing to boot under Raspberry PI OS.

Successfully tested with the official Raspberry Pi rpi-eeprom-update and rpi-eeprom-config utilities on Fedora Linux 43 (aarch64).

Board identification, EEPROM version detection, configuration retrieval and update availability detection work without modifications to the upstream EEPROM tools.

Actual EEPROM update using this compatibility layer has not yet been validated.

## License

Copyright (C) 2026 Roman Pavlyuk

This project is licensed under the GNU General Public
License version 2 only (GPL-2.0-only).

See the LICENSE file for the full license text.
