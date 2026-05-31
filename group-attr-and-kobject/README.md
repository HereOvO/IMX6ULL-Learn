

## kobject的结构和嵌套

	struct kobject
	--name
	
	--ktype
	
		--release
	
		--**sysfs_ops**
	
		--attribute
	
			--**name**
	
			--**mode**

## kobj_attribute

```
struct kobj_attribute {
	struct attribute attr;
	ssize_t (*show)(struct kobject *kobj, struct kobj_attribute *attr,
			char *buf);
	ssize_t (*store)(struct kobject *kobj, struct kobj_attribute *attr,
			 const char *buf, size_t count);
};
```

用于绑定**属性文件**和**文件操作**

## 创建多个属性文件

1. 创建操作函数
   1. `store`
   2. `show`
2. 包装`struct kobj_attribute`
3. 用`struct kobj_attribute`填充`struct attribute **`
4. 包装`struct attribute_group`
5. `sysfs_create_group`创建group和group下的属性文件
