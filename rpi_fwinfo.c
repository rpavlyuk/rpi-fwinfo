
#include <linux/string.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/of.h>
#include <linux/err.h>
#include <soc/bcm2835/raspberrypi-firmware.h>

#define DRIVER_NAME "rpi_fwinfo"
#define RPI_FWINFO_GET_GENCMD_RESULT 0x00030080
#define RPI_FWINFO_GENCMD_BUFSIZE 1024

static int rpi_fwinfo_query_bootloader(struct rpi_firmware *fw)
{
    struct {
        u32 status;
        char text[RPI_FWINFO_GENCMD_BUFSIZE];
    } response = { 0 };

    int ret;

    strscpy(response.text, "bootloader_version",
            sizeof(response.text));

    ret = rpi_firmware_property(
        fw,
        RPI_FWINFO_GET_GENCMD_RESULT,
        &response,
        sizeof(response));

    if (ret) {
        pr_err(DRIVER_NAME
               ": Bootloader query failed: %d\n", ret);
        return ret;
    }

    if (response.status) {
        pr_err(DRIVER_NAME
               ": Firmware returned status: %u\n",
               response.status);
        return -EIO;
    }

    response.text[sizeof(response.text) - 1] = '\0';

    pr_info(DRIVER_NAME ": Bootloader version:\n%s\n",
            response.text);

    return 0;
}

static int __init rpi_fwinfo_init(void)
{
    struct device_node *node;
    struct rpi_firmware *fw;
    u32 revision = 0;
    u32 model = 0;
    int ret;

    pr_info(DRIVER_NAME ": Initializing\n");

    node = of_find_compatible_node(
        NULL, NULL, "raspberrypi,bcm2835-firmware");

    if (!node) {
        pr_err(DRIVER_NAME ": Firmware DT node not found\n");
        return -ENODEV;
    }

    fw = rpi_firmware_get(node);
    of_node_put(node);

    if (IS_ERR(fw))
        return PTR_ERR(fw);

    if (!fw) {
        pr_err(DRIVER_NAME ": Firmware interface unavailable\n");
        return -ENODEV;
    }

    ret = rpi_firmware_property(
        fw,
        RPI_FIRMWARE_GET_BOARD_REVISION,
        &revision,
        sizeof(revision));

    if (ret) {
        pr_err(DRIVER_NAME
               ": Board revision query failed: %d\n", ret);
        rpi_firmware_put(fw);
        return ret;
    }

    pr_info(DRIVER_NAME
            ": Board revision: 0x%08x\n", revision);

    ret = rpi_firmware_property(
        fw,
        RPI_FIRMWARE_GET_BOARD_MODEL,
        &model,
        sizeof(model));

    if (ret)
        pr_warn(DRIVER_NAME
                ": Board model query failed: %d\n", ret);
    else
        pr_info(DRIVER_NAME
                ": Board model: 0x%08x\n", model);

    ret = rpi_fwinfo_query_bootloader(fw);

    if (ret)
        pr_warn(DRIVER_NAME
                ": Bootloader information unavailable\n");

    rpi_firmware_put(fw);

    pr_info(DRIVER_NAME ": Firmware queries completed\n");

    return 0;
}

static void __exit rpi_fwinfo_exit(void)
{
    pr_info(DRIVER_NAME ": Unloaded\n");
}

module_init(rpi_fwinfo_init);
module_exit(rpi_fwinfo_exit);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Raspberry Pi firmware diagnostic module");
MODULE_VERSION("0.2.0");

