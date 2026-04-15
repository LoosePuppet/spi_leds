#include <linux/init.h>
#include <linux/module.h>
#include <linux/spi/spi.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>
#include <linux/gpio.h>
#include <linux/gpio/consumer.h>
#include <linux/delay.h>

#define SPI_BUS_NUM 0
#define LED_SER_PIN 10
#define LED_CLK_PIN 11
#define LED_RCLK_PIN 24
#define DEV_NAME "tel,spi-led"
#define DRIVER_NAME "Spi led"

struct spi_led_dev {
    char *buffer;
    struct spi_device *spi;
    struct cdev cdev;
    struct class *dev_class;
    dev_t chdev;
    struct gpio_desc *reg_gpio;
    __u8 data;
    __u8 bit;
};

static int spi_fopen(struct inode *inode , struct file *flip)
{
    struct spi_led_dev *ldev;
    ldev = container_of(inode->i_cdev, struct spi_led_dev, cdev);
    flip->private_data = ldev;

    return 0;
}

static int spi_frelease(struct inode *inode, struct file *flip)
{
    return 0;
}

static ssize_t spi_fread(struct file *flip, char __user *user_buffer, size_t size, loff_t *offset)
{
    struct spi_led_dev *ldev = (struct spi_led_dev *)flip->private_data;
    __u8 rx = 0x00;
    if(ldev->bit)
        ldev->bit = 0;
    else
        ldev->bit = 1;
    
    ldev->data = (ldev->data << 1) + ldev->bit;
    struct spi_transfer tr = {
        .tx_buf = &ldev->data,
        .rx_buf = &rx,
        .len = 1,
    };
    spi_sync_transfer(ldev->spi, &tr, 1);
    gpiod_set_value(ldev->reg_gpio, 1);
    msleep(100);
    gpiod_set_value(ldev->reg_gpio, 0);
    return 0;
}

static ssize_t spi_fwrite(struct file *flip, const char __user *user_buffer, size_t size, loff_t *offset)
{
    return 0;
}

static struct file_operations fops = {
    .owner = THIS_MODULE,
    .read = spi_fread,
    .write = spi_fwrite,
    .open = spi_fopen,
    .release = spi_frelease,
};

static int spi_probe(struct spi_device *spi)
{
    struct spi_led_dev *ldev;
    ldev= kzalloc(sizeof(*ldev), GFP_KERNEL);
    ldev->spi = spi;
    ldev->data = 0x55;
    ldev->bit = 1;
    dev_set_drvdata(&spi->dev, ldev);

    dev_info(&spi->dev, "Probe reached\n");
    if(alloc_chrdev_region(&ldev->chdev, 0, 1, "spi_led_dev") < 0){
        dev_err(&spi->dev, "Cannot alloc a major number");
        goto r_unreg;
    }

    cdev_init(&ldev->cdev, &fops);

    if(cdev_add(&ldev->cdev, ldev->chdev, 1) < 0){
        dev_err(&spi->dev, "Cannot add device\n");
        goto r_del;
    }

    if(IS_ERR(ldev->dev_class = class_create(THIS_MODULE, "spi_class"))){
        dev_err(&spi->dev, "Cannot create struct class\n");
        goto r_class;
    }

    if(IS_ERR(device_create(ldev->dev_class, NULL, ldev->chdev, NULL, "spi_device"))){
        dev_err(&spi->dev,"Cannot create device\n");
        goto r_device;
    }

    if(IS_ERR(ldev->reg_gpio = gpiod_get(&spi->dev, "rclk", GPIOD_OUT_HIGH))){
        dev_err(&spi->dev, "Failed to get GPIO descriptor\n");
        goto r_device;
    }
    gpiod_direction_output(ldev->reg_gpio, 0);
    gpiod_set_value(ldev->reg_gpio, 0);
    __u8 rx = 0x00;

    struct spi_transfer tr = {
        .tx_buf = &ldev->data,
        .rx_buf = &rx,
        .len = 1,
    };
    spi_sync_transfer(ldev->spi, &tr, 1);

    gpiod_set_value(ldev->reg_gpio, 1);
    msleep(100);
    gpiod_set_value(ldev->reg_gpio, 0);

    dev_info(&spi->dev, "Probe ended\n");
    return 0;

r_device:
    device_destroy(ldev->dev_class, ldev->chdev);
r_class:
    class_destroy(ldev->dev_class);
r_del:
    cdev_del(&ldev->cdev);
r_unreg:
    unregister_chrdev_region(ldev->chdev, 1);
    return -EINVAL;
}

static void spi_remove(struct spi_device *spi)
{
    struct spi_led_dev *ldev = dev_get_drvdata(&spi->dev);
    device_destroy(ldev->dev_class, ldev->chdev);
    class_destroy(ldev->dev_class);
    cdev_del(&ldev->cdev);
    unregister_chrdev_region(ldev->chdev, 1);
    gpiod_put(ldev->reg_gpio);
    pr_info("Remove reached\n");
}

static const struct of_device_id my_spi_id[] = {
    { .compatible = DEV_NAME},
    {}
};

MODULE_DEVICE_TABLE(of, my_spi_id);

static struct spi_driver driver_info = {
    .driver = {
        .name = DRIVER_NAME,
        .of_match_table = my_spi_id,
    },
    .probe = spi_probe,
    .remove = spi_remove,
};

module_spi_driver(driver_info);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Tel dev");
MODULE_DESCRIPTION("I2C dev test");