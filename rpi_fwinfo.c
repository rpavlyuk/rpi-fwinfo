// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2026 Roman Pavlyuk
 */

#include <linux/string.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/of.h>
#include <linux/err.h>
#include <linux/kobject.h>
#include <linux/sysfs.h>
#include <linux/slab.h>
#include <soc/bcm2835/raspberrypi-firmware.h>

#define DRIVER_NAME "rpi_fwinfo"
#define RPI_FWINFO_GET_GENCMD_RESULT 0x00030080
#define RPI_FWINFO_GENCMD_BUFSIZE 1024

/*
 * Cached firmware information.
 *
 * Populated during module initialization and immutable
 * for the remainder of the module lifetime.
 */

static struct {
    u32 board_revision;
    u32 board_model;
    u64 bootloader_timestamp;

    char bootloader_version[RPI_FWINFO_GENCMD_BUFSIZE];
    char bootloader_config[RPI_FWINFO_GENCMD_BUFSIZE];

    bool board_revision_valid;
    bool board_model_valid;
    bool bootloader_version_valid;
    bool bootloader_timestamp_valid;
    bool bootloader_config_valid;
} fwinfo;

static struct kobject *fwinfo_kobj;

/*
 * Execute a firmware GENCMD query.
 *
 * This helper is internal to the module. No arbitrary
 * command execution interface is exposed to userspace.
 */

static int rpi_fwinfo_gencmd(struct rpi_firmware *fw,
                            const char *command,
                            char *output,
                            size_t output_size)
{
    struct {
        u32 status;
        char text[RPI_FWINFO_GENCMD_BUFSIZE];
    } *response;

    int ret;

    response = kzalloc(sizeof(*response), GFP_KERNEL);

    if (!response)
        return -ENOMEM;

    ret = strscpy(response->text, command,
                  sizeof(response->text));

    if (ret < 0)
        goto out;

    ret = rpi_firmware_property(
        fw,
        RPI_FWINFO_GET_GENCMD_RESULT,
        response,
        sizeof(*response));

    if (ret) {
        pr_err(DRIVER_NAME
               ": GENCMD '%s' failed: %d\n",
               command, ret);
        goto out;
    }

    if (response->status) {
        pr_err(DRIVER_NAME
               ": GENCMD '%s' returned status: %u\n",
               command, response->status);

        ret = -EIO;
        goto out;
    }

    /*
     * Reject a response without a terminating NUL.
     * Do not silently expose potentially truncated data.
     */

    if (!memchr(response->text, '\0',
                sizeof(response->text))) {
        ret = -EOVERFLOW;
        goto out;
    }

    ret = strscpy(output, response->text, output_size);

    if (ret < 0)
        goto out;

    if (!ret) {
        ret = -ENODATA;
        goto out;
    }

    ret = 0;

out:
    kfree(response);

    return ret;
}

/*
 * Extract the Unix timestamp from the multiline
 * bootloader_version response.
 */

static int rpi_fwinfo_parse_timestamp(void)
{
    const char *line = fwinfo.bootloader_version;
    const char *end;
    const char *value;

    char timestamp[32];
    size_t len;
    int ret;

    while (*line) {
        if (!strncmp(line, "timestamp ", 10)) {
            value = line + 10;

            end = strchr(value, '\n');

            if (!end)
                end = value + strlen(value);

            len = end - value;

            if (!len || len >= sizeof(timestamp))
                return -EINVAL;

            memcpy(timestamp, value, len);
            timestamp[len] = '\0';

            ret = kstrtou64(strim(timestamp), 10,
                            &fwinfo.bootloader_timestamp);

            if (ret)
                return ret;

            if (!fwinfo.bootloader_timestamp)
                return -EINVAL;

            fwinfo.bootloader_timestamp_valid = true;

            return 0;
        }

        line = strchr(line, '\n');

        if (!line)
            break;

        line++;
    }

    return -ENODATA;
}

/*
 * Read-only sysfs attribute handlers.
 */

static ssize_t board_revision_show(
    struct kobject *kobj,
    struct kobj_attribute *attr,
    char *buf)
{
    if (!fwinfo.board_revision_valid)
        return -ENODATA;

    return sysfs_emit(buf, "%08x\n",
                      fwinfo.board_revision);
}

static ssize_t board_model_show(
    struct kobject *kobj,
    struct kobj_attribute *attr,
    char *buf)
{
    if (!fwinfo.board_model_valid)
        return -ENODATA;

    return sysfs_emit(buf, "%08x\n",
                      fwinfo.board_model);
}

static ssize_t bootloader_timestamp_show(
    struct kobject *kobj,
    struct kobj_attribute *attr,
    char *buf)
{
    if (!fwinfo.bootloader_timestamp_valid)
        return -ENODATA;

    return sysfs_emit(buf, "%llu\n",
                      (unsigned long long)
                      fwinfo.bootloader_timestamp);
}

/*
 * Emit cached multiline text with exactly one
 * terminating newline if one is not already present.
 */
static ssize_t rpi_fwinfo_emit_text(char *buf,
                                    const char *text)
{
    size_t len = strlen(text);

    while (len && text[len - 1] == '\n')
        len--;

    if (!len)
        return -ENODATA;

    return sysfs_emit(buf, "%.*s\n", (int)len, text);
}

static ssize_t bootloader_version_show(
    struct kobject *kobj,
    struct kobj_attribute *attr,
    char *buf)
{
    if (!fwinfo.bootloader_version_valid)
        return -ENODATA;

    return rpi_fwinfo_emit_text(
        buf, fwinfo.bootloader_version);
}

static ssize_t bootloader_config_show(
    struct kobject *kobj,
    struct kobj_attribute *attr,
    char *buf)
{
    if (!fwinfo.bootloader_config_valid)
        return -ENODATA;

    return rpi_fwinfo_emit_text(
        buf, fwinfo.bootloader_config);
}

/*
 * Attribute declarations.
 * __ATTR_RO creates attributes with mode 0444.
 */

static struct kobj_attribute board_revision_attr =
    __ATTR_RO(board_revision);

static struct kobj_attribute board_model_attr =
    __ATTR_RO(board_model);

static struct kobj_attribute bootloader_version_attr =
    __ATTR_RO(bootloader_version);

static struct kobj_attribute bootloader_timestamp_attr =
    __ATTR_RO(bootloader_timestamp);

static struct kobj_attribute bootloader_config_attr =
    __ATTR_RO(bootloader_config);

static struct attribute *fwinfo_attrs[] = {
    &board_revision_attr.attr,
    &board_model_attr.attr,
    &bootloader_version_attr.attr,
    &bootloader_timestamp_attr.attr,
    &bootloader_config_attr.attr,
    NULL
};

static const struct attribute_group fwinfo_attr_group = {
    .attrs = fwinfo_attrs
};

/*
 * Query and cache firmware information.
 */

static int rpi_fwinfo_query(struct rpi_firmware *fw)
{
    int ret;

    ret = rpi_firmware_property(
        fw,
        RPI_FIRMWARE_GET_BOARD_REVISION,
        &fwinfo.board_revision,
        sizeof(fwinfo.board_revision));

    if (ret) {
        pr_err(DRIVER_NAME
               ": Board revision query failed: %d\n",
               ret);
        return ret;
    }

    fwinfo.board_revision_valid = true;

    pr_info(DRIVER_NAME
            ": Board revision: 0x%08x\n",
            fwinfo.board_revision);

    ret = rpi_firmware_property(
        fw,
        RPI_FIRMWARE_GET_BOARD_MODEL,
        &fwinfo.board_model,
        sizeof(fwinfo.board_model));

    if (ret) {
        pr_warn(DRIVER_NAME
                ": Board model query failed: %d\n",
                ret);
    } else {
        fwinfo.board_model_valid = true;

        pr_info(DRIVER_NAME
                ": Board model: 0x%08x\n",
                fwinfo.board_model);
    }

    ret = rpi_fwinfo_gencmd(
        fw,
        "bootloader_version",
        fwinfo.bootloader_version,
        sizeof(fwinfo.bootloader_version));

    if (ret) {
        pr_warn(DRIVER_NAME
                ": Bootloader version unavailable: %d\n",
                ret);
    } else {
        fwinfo.bootloader_version_valid = true;

        pr_info(DRIVER_NAME
                ": Bootloader version:\n%s\n",
                fwinfo.bootloader_version);

        ret = rpi_fwinfo_parse_timestamp();

        if (ret)
            pr_warn(DRIVER_NAME
                    ": Timestamp parsing failed: %d\n",
                    ret);
        else
            pr_info(DRIVER_NAME
                    ": Bootloader timestamp: %llu\n",
                    (unsigned long long)
                    fwinfo.bootloader_timestamp);
    }

    ret = rpi_fwinfo_gencmd(
        fw,
        "bootloader_config",
        fwinfo.bootloader_config,
        sizeof(fwinfo.bootloader_config));

    if (ret) {
        pr_warn(DRIVER_NAME
                ": Bootloader config unavailable: %d\n",
                ret);
    } else {
        fwinfo.bootloader_config_valid = true;

        pr_info(DRIVER_NAME
                ": Bootloader configuration retrieved\n");
    }

    return 0;
}

/*
 * Module initialization.
 */

static int __init rpi_fwinfo_init(void)
{
    struct device_node *node;
    struct rpi_firmware *fw;
    int ret;

    pr_info(DRIVER_NAME ": Initializing v0.3.1\n");

    node = of_find_compatible_node(
        NULL, NULL, "raspberrypi,bcm2835-firmware");

    if (!node) {
        pr_err(DRIVER_NAME
               ": Firmware DT node not found\n");
        return -ENODEV;
    }

    fw = rpi_firmware_get(node);
    of_node_put(node);

    if (IS_ERR(fw))
        return PTR_ERR(fw);

    if (!fw) {
        pr_err(DRIVER_NAME
               ": Firmware interface unavailable\n");
        return -ENODEV;
    }

    ret = rpi_fwinfo_query(fw);

    rpi_firmware_put(fw);

    if (ret)
        return ret;

    /*
     * Publish sysfs attributes only after all
     * firmware queries have completed.
     */

    fwinfo_kobj = kobject_create_and_add(
        DRIVER_NAME, kernel_kobj);

    if (!fwinfo_kobj) {
        pr_err(DRIVER_NAME
               ": Failed to create sysfs kobject\n");
        return -ENOMEM;
    }

    ret = sysfs_create_group(
        fwinfo_kobj, &fwinfo_attr_group);

    if (ret) {
        pr_err(DRIVER_NAME
               ": Failed to create sysfs attributes: %d\n",
               ret);

        kobject_put(fwinfo_kobj);
        fwinfo_kobj = NULL;

        return ret;
    }

    pr_info(DRIVER_NAME
            ": Sysfs interface available at "
            "/sys/kernel/" DRIVER_NAME "\n");

    pr_info(DRIVER_NAME ": Initialization completed\n");

    return 0;
}

/*
 * Module cleanup.
 */

static void __exit rpi_fwinfo_exit(void)
{
    if (fwinfo_kobj) {
        sysfs_remove_group(
            fwinfo_kobj, &fwinfo_attr_group);

        kobject_put(fwinfo_kobj);
        fwinfo_kobj = NULL;
    }

    pr_info(DRIVER_NAME ": Unloaded\n");
}

module_init(rpi_fwinfo_init);
module_exit(rpi_fwinfo_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Raspberry Pi firmware information module");
MODULE_VERSION("0.3.1");
