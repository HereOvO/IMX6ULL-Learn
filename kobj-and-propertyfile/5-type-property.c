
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

// struct kobj_type {
// 	//void (*release)(struct kobject *kobj);
// 	const struct sysfs_ops *sysfs_ops;
// 	struct attribute **default_attrs;
// 	const struct kobj_ns_type_operations *(*child_ns_type)(struct kobject *kobj);
// 	const void *(*namespace)(struct kobject *kobj);
// };

// struct kobject {
// 	const char		*name;
// 	struct list_head	entry;
// 	struct kobject		*parent;
// 	struct kset		*kset;
// 	struct kobj_type	*ktype;
// 	struct kernfs_node	*sd;
// 	struct kref		kref;
// #ifdef CONFIG_DEBUG_KOBJECT_RELEASE
// 	struct delayed_work	release;
// #endif
// 	unsigned int state_initialized:1;
// 	unsigned int state_in_sysfs:1;
// 	unsigned int state_add_uevent_sent:1;
// 	unsigned int state_remove_uevent_sent:1;
// 	unsigned int uevent_suppress:1;
// };

static struct  kset * my_kset1;
static struct kobj_type my_kobj_type;

struct my_obj_container{
    struct  kobject my_kobject1;
    int label1, label2, label3;
};

struct my_obj_container *container1;

void my_release(struct kobject *kobj){
       struct my_obj_container *container;
    container = container_of(kobj, struct my_obj_container, my_kobject1);
    kfree(container);
    printk(KERN_INFO "container released\n");
}

 

struct attribute my_attr_1={
    .mode=0666,
    .name="my_property_1"
};
struct attribute my_attr_2={
    .mode=0666,
    .name="my_property_2"
};
struct attribute my_attr_3={
    .mode=0666,
    .name="my_property_3"
};

struct attribute *my_attr_arr[]={
    &my_attr_1,
    &my_attr_2,
    &my_attr_3,
    NULL,
};


ssize_t	my_show(struct kobject * kobj, struct attribute * attr, char * buf){

    if (!kobj || !attr || !buf) {
        printk(KERN_ERR "Invalid parameters in my_show\n");
        return -EINVAL;
    }
    ssize_t ret;
    struct my_obj_container *temp_container=container_of(kobj,struct my_obj_container,my_kobject1);

    if(strcmp(attr->name,"my_property_1")==0){
        ret=sprintf(buf,"label1 is %d \n",temp_container->label1);
    }else if(strcmp(attr->name,"my_property_2")==0){
        ret=sprintf(buf,"label2 is %d \n",temp_container->label2);
    }else if(strcmp(attr->name,"my_property_3")==0){
        ret=sprintf(buf,"label3 is %d \n",temp_container->label3);
    }else {
        sprintf(buf,"lable is err\n");
        return -EINVAL;  // 无效参数
    }
    return ret;
}

ssize_t	my_store(struct kobject *kobj, struct attribute *attr, const char * buf, size_t size){

    if (!kobj || !attr || !buf)
    return -EINVAL;

    struct my_obj_container *temp_container=container_of(kobj,struct my_obj_container,my_kobject1);
    if(temp_container==NULL){
        goto err_process;
    }

    int value;
    if (sscanf(buf, "%d", &value) != 1)
    return -EINVAL;

    if(strcmp(attr->name,"my_property_1")==0){
        temp_container->label1=value;
    }else if(strcmp(attr->name,"my_property_2")==0){
        temp_container->label2=value;
    }else if(strcmp(attr->name,"my_property_3")==0){
        temp_container->label3=value;
    }else {
         goto err_process;
    }
    return size;

    err_process:
        printk(KERN_WARNING "my_store fault !\n");
        return -EINVAL;
}

struct sysfs_ops my_sysfs_ops={
    .show=my_show,
    .store=my_store,
};





static int my_kobject_init(void){

    int ret;

    container1=kzalloc(sizeof(struct my_obj_container),GFP_KERNEL);
    if(container1==NULL){
        printk("kzalloc err\n");
        return -1;
    }

    container1->label1=0;
    container1->label2=0;
    container1->label3=0;
    my_kobj_type.release=my_release;
    my_kobj_type.sysfs_ops=&my_sysfs_ops;
    my_kobj_type.default_attrs=my_attr_arr;
    
    my_kset1=kset_create_and_add("my_kset1",NULL,NULL);
    if(my_kset1==NULL){
        printk("create set err!\n");
        return -1;
    }


    
    ret = kobject_init_and_add(&container1->my_kobject1, 
                               &my_kobj_type,
                               &my_kset1->kobj,  // parent = kset 的 kobject
                               "my_kobject1");
    if(ret<0){
        printk("init fault !\n");
        kobject_put(&container1->my_kobject1);
        kset_unregister(my_kset1);
        return ret;
    }
    printk("init success!\n");
    
    return 0;
}


static void my_kobject_exit(void){
    kobject_put(&container1->my_kobject1);
    kset_unregister(my_kset1);
    printk("exit\n");
}

module_init(my_kobject_init);
module_exit(my_kobject_exit);


MODULE_LICENSE("GPL");
MODULE_AUTHOR("Here");
MODULE_VERSION("1.0");
