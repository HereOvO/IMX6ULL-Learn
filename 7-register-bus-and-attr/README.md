# 在/sys/bus下创建自己的总线目录

在Linux系统中，所有的外设都要链接到总线上，Linux中总线类型用`bus_type`结构体表示。
该结构体定义在include/linux/device.h头文件当中。

`bus_type`的作用有点类似于`kproject`, 用来确定创建目录的名称等等属性

`bus_type`里比较重要的几个成员

​	`name`: 总线名称

​	`match`: 匹配的时候调用,每次有**驱动**或者**设备**被注册,都会调用`match`

​	`probe`: 当驱动和设备被匹配的时候调用[^ 1]

**注册和注销总线**:

`bus_register(&my_bus_type)`

`bus_unregister(&my_bus_type)`

**生成和删除属性文件**

` bus_create_file(&my_bus_type, &my_bus_attr);`

` bus_remove_file(&my_bus_type, &my_bus_attr);`



[^ 1]: 驱动和设备应该在同一总线上

