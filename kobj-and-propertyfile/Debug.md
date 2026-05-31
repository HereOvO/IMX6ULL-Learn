# 5-type-property 调试说明

## 当前源码状态

这次检查的是当前版本的 [5-type-property.c](/home/ubuntu/my_driver/imx6ull/5-type-property/5-type-property.c:1)。

和之前相比，下面两个问题已经被修掉了：

1. `kset_create_and_add()` 返回值已经做了空指针检查，不再直接解引用 `NULL`
2. `my_kobject_exit()` 里已经调用了 `kobject_put()` 和 `kset_unregister()`

所以，之前 `insmod 5-type-property.ko` 出现的 `Segmentation fault` 主因，在当前这份源码里已经不是第一优先级问题了。

## 新问题结论

现在 `echo 1 > my_kobject1/...` 之后“卡死”或看起来一直不返回，主因在 `my_store()` 的返回值语义错误。

对应位置：

- [5-type-property.c](/home/ubuntu/my_driver/imx6ull/5-type-property/5-type-property.c:102)
- [5-type-property.c](/home/ubuntu/my_driver/imx6ull/5-type-property/5-type-property.c:109)
- [5-type-property.c](/home/ubuntu/my_driver/imx6ull/5-type-property/5-type-property.c:118)

当前实现：

```c
ssize_t my_store(struct kobject *kobj, struct attribute *attr,
                 const char *buf, size_t size)
{
    ssize_t ret;
    struct my_obj_container *temp_container =
        container_of(kobj, struct my_obj_container, my_kobject1);

    if (strcmp(attr->name, "my_property_1") == 0) {
        ret = sscanf(buf, "%d", &temp_container->label1);
    } else if (strcmp(attr->name, "my_property_2") == 0) {
        ret = sscanf(buf, "%d", &temp_container->label2);
    } else if (strcmp(attr->name, "my_property_3") == 0) {
        ret = sscanf(buf, "%d", &temp_container->label3);
    } else {
        goto err_process;
    }
    return ret;
}
```

这里返回的是 `sscanf()` 的返回值，而不是 sysfs `.store()` 要求的“本次已经消费的字节数”。

## 为什么会卡住

### 1. sysfs `.store()` 的正确返回值不是 `1`

当你执行：

```sh
echo 1 > my_property_1
```

shell 实际写入的通常不是 1 个字节，而是：

```text
"1\n"
```

也就是 2 个字节。

但是当前 `my_store()` 中：

```c
ret = sscanf(buf, "%d", &temp_container->label1);
return ret;
```

`sscanf("1\n", "%d", ...)` 成功时返回的是“成功匹配的项目数”，也就是 `1`，不是写入长度 `size`。

### 2. 内核把 `.store()` 返回值当作“实际写入了多少字节”

在 `Linux 4.1.15` 的 `fs/sysfs/file.c` 里，sysfs 的写路径是：

```c
return ops->store(kobj, of->kn->priv, buf, count);
```

也就是说，sysfs 直接把你的 `my_store()` 返回值往上交给 VFS。

而在 `fs/kernfs/file.c` 的 `kernfs_fop_write()` 里：

```c
if (ops->write)
    len = ops->write(of, buf, len, *ppos);

if (len > 0)
    *ppos += len;
```

这说明内核会把 `.store()` 的返回值当成“这次真正写进去多少字节”。

你的写入长度如果是 2 字节，但 `my_store()` 只返回 1，用户态就会看到这是一次“短写入”。

### 3. `echo` / shell 对短写入通常会继续等待或重复补写

用户态程序一般期望普通文件写操作要么失败，要么把请求的字节写完。  
对于 sysfs 这种文本属性，`.store()` 也应该遵守这个约定。

当前模块只返回 `1`，等价于告诉用户态：

```text
你这次写了 2 个字节，但我只收下了 1 个字节
```

这样 `echo` 所在的写入路径就可能表现为：

1. 继续尝试把剩余字节写进去
2. 看起来命令一直不退出
3. 表面现象就是“卡死”

所以，这里不是死循环写在你模块代码里，而是你把 sysfs 的 `.store()` 返回值写错了，导致用户态写操作进入异常的“短写入”行为。

## 这次问题的直接主因

最直接的链路如下：

1. 执行 `echo 1 > my_property_1`
2. shell 实际写入 `"1\n"`，长度通常是 2
3. `my_store()` 用 `sscanf()` 解析成功，返回值是 `1`
4. sysfs/kernfs 把这个 `1` 当作“只写入了 1 个字节”
5. 用户态看到短写入，命令表现为卡住或不正常返回

## `my_store()` 里的其他问题

### 1. `container_of()` 不会返回 `NULL`

当前代码有这段：

```c
if(temp_container==NULL){
    goto err_process;
}
```

这段判断基本没有意义。

原因是 `container_of()` 只是按地址偏移做指针换算，不会像 `kzalloc()` 那样返回 `NULL`。  
如果传入的 `kobj` 本身非法，这里通常不是得到 `NULL`，而是得到一个无效地址。

所以这段检查不能真正保护你。

### 2. 错误返回值不规范

当前错误路径返回的是：

```c
return -1;
```

在内核里更规范的写法应该返回明确的 errno，比如：

- `-EINVAL`
- `-EFAULT`

对 sysfs 属性写入场景，这里通常应该返回 `-EINVAL`。

### 3. 属性文件名和对象目录名不要混淆

你提到：

```sh
echo 1 > my_kobject1
```

如果你写的真的是目录 `my_kobject1`，那本身就不是合法写法，因为 `my_kobject1` 是 kobject 目录，不是属性文件。  
真正应该写的是目录下的属性文件，例如：

```sh
echo 1 > /sys/.../my_kobject1/my_property_1
```

如果你实际操作的是属性文件，只是描述时省略了文件名，那么主因仍然是上面说的 `.store()` 返回值错误。

## 建议修复

`my_store()` 应该改成“解析成功返回 `size`，解析失败返回负错误码”：

```c
ssize_t my_store(struct kobject *kobj, struct attribute *attr,
                 const char *buf, size_t size)
{
    struct my_obj_container *temp_container;
    int value;

    if (!kobj || !attr || !buf)
        return -EINVAL;

    temp_container = container_of(kobj, struct my_obj_container, my_kobject1);

    if (sscanf(buf, "%d", &value) != 1)
        return -EINVAL;

    if (strcmp(attr->name, "my_property_1") == 0) {
        temp_container->label1 = value;
    } else if (strcmp(attr->name, "my_property_2") == 0) {
        temp_container->label2 = value;
    } else if (strcmp(attr->name, "my_property_3") == 0) {
        temp_container->label3 = value;
    } else {
        return -EINVAL;
    }

    return size;
}
```

## 总结

当前版本里，“`echo 1 > ...` 后卡死”的最主要问题，不是 `kobject` 初始化，也不是 `kset` 释放，而是：

```c
my_store() 返回了 sscanf() 的结果，而不是 size
```

这违反了 sysfs `.store()` 的约定，直接导致用户态看到短写入，表现成写命令卡住。
