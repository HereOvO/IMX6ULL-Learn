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

ssize_t  my_show_1 (struct kobject *kobj, struct kobj_attribute *attr,char *buf){
    ssize_t ret;
    ret=sprintf(buf,"this is my_show_1\n");
    return ret;
}
ssize_t my_store_1(struct kobject *kobj, struct kobj_attribute *attr,const char *buf, size_t count){
    printk( "this is my_store_1\n" );
    return count;
}

ssize_t  my_show_2 (struct kobject *kobj, struct kobj_attribute *attr,char *buf){
    ssize_t ret;
    ret=sprintf(buf,"this is my_show_2\n");
    return ret;
}
ssize_t my_store_2(struct kobject *kobj, struct kobj_attribute *attr,const char *buf, size_t count){
    printk( "this is my_store_2\n" );
    return count;
}

ssize_t  my_show_3 (struct kobject *kobj, struct kobj_attribute *attr,char *buf){
    ssize_t ret;
    ret=sprintf(buf,"this is my_show_3\n");
    return ret;
}
ssize_t my_store_3(struct kobject *kobj, struct kobj_attribute *attr,const char *buf, size_t count){
    printk( "this is my_store_3\n" );
    return count;
}
 
struct kobj_attribute kobj_attribute_1={
    .attr={
        .name="my_attribute1",
        .mode=0664,
    },
    .show=my_show_1,
    .store=my_store_1,
};

struct kobj_attribute kobj_attribute_2={
    .attr={
        .name="my_attribute2",
        .mode=0664,
    },
    .show=my_show_2,
    .store=my_store_2,
};

struct kobj_attribute kobj_attribute_3={
    .attr={
        .name="my_attribute3",
        .mode=0664,    
    },
    .show=my_show_3,
    .store=my_store_3,
};
 

struct attribute *my_attribute1_p_arr[]={
    &kobj_attribute_1.attr,
    &kobj_attribute_2.attr,
    &kobj_attribute_3.attr,
    NULL,  
};

struct attribute_group my_attribute_group={
    .attrs=my_attribute1_p_arr,
    .name="my_attribute_group"
};

 

struct kobject *my_object_1;

static int my_kobject_init(void){

    my_object_1=kobject_create_and_add("my_kobject1",NULL);
    if(my_object_1==NULL){
        goto err;
    }
 

//    static struct kobj_attribute kobj_attribute_1 = __ATTR(mykobj_attribute_1,0664,my_show_1,my_store_1);
//    static struct kobj_attribute kobj_attribute_2 = __ATTR(mykobj_attribute_2,0664,my_show_2,my_store_2);
    
    if(sysfs_create_group(my_object_1,&my_attribute_group)!=0){
        goto err;
    }
 
    
    
    return 0;
    
    err:
        printk("err in my_kobject_init\n");
        return -1;
}


static void my_kobject_exit(void){
    kobject_put(my_object_1);
}

module_init(my_kobject_init);
module_exit(my_kobject_exit);


MODULE_LICENSE("GPL");
MODULE_AUTHOR("Here");
MODULE_VERSION("1.0");

