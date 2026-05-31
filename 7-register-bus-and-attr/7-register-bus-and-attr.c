#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/moduleparam.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/types.h>
#include <linux/device.h>
#include <linux/kobject.h>
#include <linux/slab.h>
#include <linux/container.h>
#include <linux/sysfs.h>  

ssize_t  bus_show_1 (struct bus_type *bus, char *buf){
    ssize_t ret;
    ret=sprintf(buf,"this is bus_show_1\n");
    return ret;
}
ssize_t bus_store_1(struct bus_type *bus, const char *buf, size_t count){
    printk( "this is bus_store_1\n" );
    return 0;
}


struct bus_attribute my_bus_attr={
    .attr={
        .mode=0664,
        .name="my_bus_attr"
    },
    .show=bus_show_1,
    .store=bus_store_1,
};


int my_match(struct device *dev, struct device_driver *drv){
    if(strcmp(dev_name(dev),drv->name)==0)
        printk("this is my_match\n");
    printk("match!\n");
    return 1;
}
 

int my_probe(struct device *dev){
    printk("this is my_probe\n");
    return 0;
}
 
struct bus_type my_bus_type={
    .name="my_bus",
    .match=my_match,
    .probe=my_probe,
};


static int my_bus_init(void){
    int ret;
    ret=bus_register(&my_bus_type);
    if(ret) 
        goto err;
    ret=bus_create_file(&my_bus_type, &my_bus_attr);
    if(ret)
        goto err;
    return 0;

    err:
        printk("my_bus_init\n");
        return -1;
}

static void my_bus_exit(void){
    bus_remove_file(&my_bus_type, &my_bus_attr);
    bus_unregister(&my_bus_type);
}

module_init(my_bus_init);
module_exit(my_bus_exit);


MODULE_LICENSE("GPL");
MODULE_AUTHOR("Here");
MODULE_VERSION("1.0");

