/*
 * 对应的设备树节点在 topeet_emmc_hdmi.dts 中大致如下:
 *
 * my_pwm: my_pwm {
 *     compatible = "my_pwm";
 *     pwms = <&pwm1 0 5000000 1>;
 *     status = "okay";
 * };
 *
 * 这个驱动的职责是:
 * 1. 通过 platform_driver 和 compatible = "my_pwm" 绑定到设备树节点
 * 2. 通过 pwms 属性拿到 pwm1 这个 PWM consumer
 * 3. 导出一个字符设备, 用户态通过 write("状态 频率 占空比") 控制 PWM
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/types.h>
#include <linux/device.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pwm.h>
#include <linux/uaccess.h>
#include <linux/string.h>
#include <linux/mutex.h>
#include <linux/err.h>
#include <linux/math64.h>

#define MY_PWM_NAME "my_pwm"
#define MY_PWM_CLASS_NAME "my_pwm_class"
#define MY_PWM_BUF_SIZE 64
#define MY_PWM_NSEC_PER_SEC 1000000000ULL

struct my_pwm_status {
	/*
	 * 原代码:
	 * static struct my_pwm_status{
	 *    ulong frq;
	 *    uint duty;
	 *    uint8_t is_running;
	 * };
	 *
	 * 问题1: 这里只是定义结构体类型, 不应该写 static, 这样写没有任何意义, 还容易让人误解成定义了变量。
	 * 问题2: ulong / uint 不是内核里最推荐的可移植类型, 用 unsigned int / u8 更清楚。
	 */
	unsigned int frq;   /* 频率, 单位 Hz */
	unsigned int duty;  /* 占空比, 范围 0~100 */
	u8 is_running;      /* 0: 停止, 1: 运行 */
};

struct my_pwm_device {
	dev_t dev_num;
	int major_num;
	int minor_num;

	struct class *my_pwm_class;
	struct device *my_pwm_device;

	struct cdev my_pwm_cdev;
	struct mutex lock;
	struct pwm_device *pwm;

	/*
	 * 原代码把结构体定义和全局变量揉在一行:
	 * struct my_pwm_device{
	 *     ...
	 *     struct my_pwm_status my_pwm_status;
	 * }my_pwm_device_1;
	 *
	 * 这种写法虽然勉强能用, 但可读性很差, 也不利于后面单独声明对象。
	 * 这里把“类型定义”和“对象定义”拆开, 代码更清晰。
	 */
	struct my_pwm_status my_pwm_status;
};

static struct my_pwm_device my_pwm_device_1;

static const struct of_device_id my_pwm_of_match[] = {
	{ .compatible = MY_PWM_NAME, },
	{ }
};
MODULE_DEVICE_TABLE(of, my_pwm_of_match);

static int my_open(struct inode *inode, struct file *file)
{
	struct cdev *cdev_temp = inode->i_cdev;
	struct my_pwm_device *dev;

	/*
	 * 原代码:
	 * struct my_device *dev = container_of(cdev_temp, struct my_pwm_device, my_pwm_cdev);
	 *
	 * 问题1: struct my_device 根本没有定义, 这里会直接编译失败。
	 * 问题2: container_of 的类型参数必须和外层真实结构体一致, 这里应当是 struct my_pwm_device。
	 */
	dev = container_of(cdev_temp, struct my_pwm_device, my_pwm_cdev);
	file->private_data = dev; /* 把设备对象挂到 private_data, 后面的 read/write 才能取到同一个设备。 */

	pr_info("my_pwm: open\n");
	return 0;
}

static ssize_t my_read(struct file *fp, char __user *ch, size_t n, loff_t *fpos)
{
	struct my_pwm_device *pwm_device_temp = fp->private_data;
	char ch_kn[MY_PWM_BUF_SIZE];
	int len;

	mutex_lock(&pwm_device_temp->lock);
	len = scnprintf(ch_kn, sizeof(ch_kn), "%u %u %u\n",
			pwm_device_temp->my_pwm_status.is_running,
			pwm_device_temp->my_pwm_status.frq,
			pwm_device_temp->my_pwm_status.duty);
	mutex_unlock(&pwm_device_temp->lock);

	/*
	 * 原代码:
	 * if ((snprintf(...) ) == 0) { ... }
	 *
	 * 问题: snprintf 返回 0 只说明生成了空串, 不代表 copy_to_user 出错。
	 * 这里真正需要关心的是“读给用户多少字节”, 所以直接记录格式化后的长度即可。
	 */

	/*
	 * 原代码:
	 * if ((copy_to_user(ch, ch_kn, 100)) == 0) {
	 *     printk("copy_to_user err\n");
	 *     return -1;
	 * }
	 *
	 * 问题1: copy_to_user 返回 0 表示“全部拷贝成功”, 原代码把成功当成失败了。
	 * 问题2: 固定拷贝 100 字节, 会把字符串后面的垃圾数据也一起拷给用户。
	 * 问题3: read 应该返回“实际读出的字节数”, 不是固定返回 0。
	 */
	return simple_read_from_buffer(ch, n, fpos, ch_kn, len);
}

static ssize_t my_write(struct file *fp, const char __user *ch, size_t n, loff_t *fpos)
{
	struct my_pwm_device *pwm_device_temp = fp->private_data;
	char ch_kn[MY_PWM_BUF_SIZE];
	unsigned int expect_status_uint;
	unsigned int expect_frq;
	unsigned int expect_duty;
	unsigned int period_ns;
	unsigned int duty_ns;
	size_t copy_len;
	int parsed;
	int ret = 0;

	mutex_lock(&pwm_device_temp->lock);

	copy_len = min_t(size_t, n, sizeof(ch_kn) - 1);

	/*
	 * 原代码:
	 * if ((copy_from_user(ch_kn, ch, 100)) == 0) {
	 *     printk("copy_from_user err\n");
	 * }
	 *
	 * 问题1: copy_from_user 返回 0 表示成功, 原代码把成功当成失败。
	 * 问题2: 固定拷贝 100 字节, 完全忽略用户这次实际写入长度 n。
	 * 问题3: 没有手动补 '\0', 后面的 sscanf 可能越界读到旧栈内容。
	 */
	if (copy_from_user(ch_kn, ch, copy_len)) {
		ret = -EFAULT;
		goto out_unlock;
	}
	ch_kn[copy_len] = '\0';

	/*
	 * 原代码:
	 * sscanf(ch_kn, "%d %d %d", &expect_status_uint, &expect_frq, &expect_duty);
	 *
	 * 问题: 没有检查 sscanf 返回值。
	 * 如果用户输入格式不对, 这 3 个变量可能带着未初始化值继续往下跑, 风险很大。
	 */
	parsed = sscanf(ch_kn, "%u %u %u",
			&expect_status_uint, &expect_frq, &expect_duty);
	if (parsed != 3) {
		ret = -EINVAL;
		goto out_unlock;
	}

	if (expect_status_uint > 1) {
		/* 原代码虽然最后判断了 0/1, 但前面已经先把 PWM 配置改掉了, 顺序不合理。 */
		ret = -EINVAL;
		goto out_unlock;
	}

	if (expect_frq == 0) {
		/* 原代码没有检查频率是否为 0, 后面的 1 / expect_frq 会直接除 0。 */
		ret = -EINVAL;
		goto out_unlock;
	}

	if (expect_duty > 100) {
		/* 占空比本来就应该限制在 0~100, 原代码完全没校验。 */
		ret = -EINVAL;
		goto out_unlock;
	}

	/*
	 * 原代码:
	 * unsigned int period_ns = (1.0/expect_frq)*1000000000;
	 * unsigned int duty_ns = expect_duty/100.0*period_ns;
	 *
	 * 问题1: 内核代码不能用浮点, 这在很多架构/编译配置下都会直接出问题。
	 * 问题2: 频率越大, 周期越小, 必须用整数运算做单位换算。
	 */
	period_ns = DIV_ROUND_CLOSEST_ULL(MY_PWM_NSEC_PER_SEC, expect_frq);
	if (period_ns == 0) {
		/* 频率高到 1ns 都表示不了时, 就不能再配了。 */
		ret = -ERANGE;
		goto out_unlock;
	}

	duty_ns = div_u64((u64)period_ns * expect_duty, 100);

	/*
	 * 原代码:
	 * struct pwm_state state;
	 * pwm_get_state(my_pwm, &state);
	 *
	 * 问题: 这套 4.1 内核只有 pwm_config/pwm_enable/pwm_disable, 并没有你这里用的 pwm_state 流程。
	 * 这里直接删掉, 用当前内核已经提供的 API 即可。
	 */

	/*
	 * 原代码:
	 * pwm_disable(my_pwm);
	 * pwm_config(my_pwm, duty_ns, period_ns);
	 *
	 * 问题1: my_pwm 是全局指针, 但 probe 里没有检查它是否获取成功。
	 * 问题2: pwm_config 的返回值没有检查, 配置失败时代码还会继续往下执行。
	 *
	 * 修正:
	 * 1. 把 pwm 句柄放到 pwm_device_temp->pwm 里, 避免到处依赖裸全局变量。
	 * 2. 先 disable, 再 config, 最后按状态决定要不要 enable。
	 */
	pwm_disable(pwm_device_temp->pwm);

	ret = pwm_config(pwm_device_temp->pwm, duty_ns, period_ns);
	if (ret)
		goto out_unlock;

	/*
	 * 原代码:
	 * pwm_device_temp->my_pwm_status.duty = expect_frq;
	 * pwm_device_temp->my_pwm_status.frq = expect_duty;
	 *
	 * 问题: 频率和占空比写反了, read 读回来的结果会完全错误。
	 */
	pwm_device_temp->my_pwm_status.frq = expect_frq;
	pwm_device_temp->my_pwm_status.duty = expect_duty;

	if (expect_status_uint == 1) {
		ret = pwm_enable(pwm_device_temp->pwm);
		if (ret) {
			pwm_device_temp->my_pwm_status.is_running = 0;
			goto out_unlock;
		}
		pwm_device_temp->my_pwm_status.is_running = 1;
	} else {
		/*
		 * 原代码这里虽然设置了 is_running = 0,
		 * 但它在更前面就已经 unlock 了, 逻辑顺序比较乱。
		 * 这里把所有状态更新都放在同一个锁保护区里完成。
		 */
		pwm_device_temp->my_pwm_status.is_running = 0;
	}

	/*
	 * write 的标准返回值应该是“成功消费了多少字节”。
	 * 原代码总是返回 0, 用户态会误以为本次没有写入任何数据。
	 */
	ret = n;

out_unlock:
	mutex_unlock(&pwm_device_temp->lock);
	return ret;
}

static int my_release(struct inode *inode, struct file *file)
{
	pr_info("my_pwm: release\n");
	return 0;
}

static const struct file_operations my_pwm_operations = {
	.owner = THIS_MODULE,
	.open = my_open,
	.read = my_read,
	.write = my_write,
	.release = my_release,
};

static int my_probe(struct platform_device *pdev)
{
	struct my_pwm_device *mydev = &my_pwm_device_1;
	struct device_node *pwm_node;
	int ret;

	mutex_init(&mydev->lock);

	/*
	 * 原代码:
	 * my_pwm = devm_pwm_get(&dev->dev, NULL);
	 *
	 * 问题: 没有检查返回值。
	 * 如果 DTS 里的 pwms 配错了, 或者 pwm1 还没准备好, 后面直接用就会崩。
	 */
	mydev->pwm = devm_pwm_get(&pdev->dev, NULL);
	if (IS_ERR(mydev->pwm)) {
		ret = PTR_ERR(mydev->pwm);
		dev_err(&pdev->dev, "failed to get pwm from dts: %d\n", ret);
		return ret;
	}

	/*
	 * 原代码下面这一整段设备树遍历有很多问题, 我保留在注释里逐条说明:
	 *
	 * struct device_node *pwm_node = of_find_node_by_name(NULL, "my_pwm");
	 * if (pwm_node == NULL) {
	 *     goto ERR;
	 * }
	 * printk("get dev node by of_find_node_by_name: %s\n", pwm_node->name);
	 *
	 * struct device_node *pwm_node = of_find_compatible_node(NULL, NULL, "my_pwm");
	 * printk("get dev node by of_find_compatible_node: %s\n", pwm_node->name);
	 *
	 * struct device_node *parent_node = of_find_node_by_name(NULL, pwm_node);
	 * printk("get dev parent_node : %s\n", parent_node->name);
	 *
	 * struct device_node *child_node = of_get_next_child(NULL, pwm_node);
	 * printk("get dev child_node : %s\n", child_node->name);
	 *
	 * struct property *pwm_property = of_find_property("my_pwm", "compatible", 6);
	 * printk("get dev compatible : %s\n", pwm_property);
	 *
	 * int count = of_property_count_elems_of_size("my_pwm", "compatible", sizeof("my_pwm"));
	 * printk("get compatible count : %d\n", count);
	 *
	 * 问题1: 同一作用域里重复定义 pwm_node, 编译直接报错。
	 * 问题2: of_find_node_by_name 的第二个参数应该是名字字符串, 不是 device_node 指针。
	 * 问题3: of_get_next_child 的第一个参数应该是父节点, 原代码把 NULL 和 pwm_node 位置/含义都弄错了。
	 * 问题4: of_find_property / of_property_count_elems_of_size 的第一个参数应该是 device_node 指针,
	 *        原代码传的是字符串 "my_pwm", 参数类型完全不对。
	 * 问题5: compatible 本来就是字符串属性, 不应该拿它当“固定大小数组元素”去 count。
	 * 问题6: 这些查询对本驱动并不是必须的, 因为 devm_pwm_get() 已经会基于当前节点的 pwms 属性拿到 PWM。
	 *
	 * 修正:
	 * 直接使用 pdev->dev.of_node 表示当前已经匹配成功的设备树节点, 既简单也不会写错参数。
	 */
	pwm_node = pdev->dev.of_node;
	if (!pwm_node) {
		dev_err(&pdev->dev, "platform device has no of_node\n");
		return -ENODEV;
	}
	dev_info(&pdev->dev, "matched dts node: %s\n", pwm_node->full_name);

	ret = alloc_chrdev_region(&mydev->dev_num, 0, 1, MY_PWM_NAME);
	if (ret) {
		dev_err(&pdev->dev, "alloc_chrdev_region failed: %d\n", ret);
		return ret;
	}

	mydev->major_num = MAJOR(mydev->dev_num);
	mydev->minor_num = MINOR(mydev->dev_num);

	cdev_init(&mydev->my_pwm_cdev, &my_pwm_operations);
	mydev->my_pwm_cdev.owner = THIS_MODULE;

	ret = cdev_add(&mydev->my_pwm_cdev, mydev->dev_num, 1);
	if (ret) {
		dev_err(&pdev->dev, "cdev_add failed: %d\n", ret);
		goto err_unregister_chrdev;
	}

	mydev->my_pwm_class = class_create(THIS_MODULE, MY_PWM_CLASS_NAME);
	if (IS_ERR(mydev->my_pwm_class)) {
		ret = PTR_ERR(mydev->my_pwm_class);
		dev_err(&pdev->dev, "class_create failed: %d\n", ret);
		goto err_cdev_del;
	}

	mydev->my_pwm_device = device_create(mydev->my_pwm_class, NULL,
					     mydev->dev_num, NULL, MY_PWM_NAME);
	if (IS_ERR(mydev->my_pwm_device)) {
		ret = PTR_ERR(mydev->my_pwm_device);
		dev_err(&pdev->dev, "device_create failed: %d\n", ret);
		goto err_class_destroy;
	}

	platform_set_drvdata(pdev, mydev);
	dev_info(&pdev->dev, "probe success, char dev major=%d minor=%d\n",
		 mydev->major_num, mydev->minor_num);

	return 0;

err_class_destroy:
	class_destroy(mydev->my_pwm_class);
err_cdev_del:
	cdev_del(&mydev->my_pwm_cdev);
err_unregister_chrdev:
	unregister_chrdev_region(mydev->dev_num, 1);
	return ret;
}

static int my_remove(struct platform_device *pdev)
{
	struct my_pwm_device *mydev = platform_get_drvdata(pdev);

	if (!mydev)
		return 0;

	if (!IS_ERR_OR_NULL(mydev->pwm))
		pwm_disable(mydev->pwm);

	/*
	 * 原代码:
	 * int my_remove(...) {
	 *     ...
	 *     printk("remove\n");
	 * }
	 *
	 * 问题: remove 的返回类型是 int, 但原代码没有 return, 编译器会告警, 严格一点会直接失败。
	 */
	device_destroy(mydev->my_pwm_class, mydev->dev_num);
	class_destroy(mydev->my_pwm_class);
	cdev_del(&mydev->my_pwm_cdev);
	unregister_chrdev_region(mydev->dev_num, 1);

	dev_info(&pdev->dev, "remove success\n");
	return 0;
}

static struct platform_driver my_pwm_driver = {
	.probe = my_probe,
	.remove = my_remove,
	.driver = {
		.name = "my_pwm_driver",
		.of_match_table = my_pwm_of_match,
		.owner = THIS_MODULE,
	},
};

static int __init my_pwm_init(void)
{
	return platform_driver_register(&my_pwm_driver);
}

static void __exit my_pwm_exit(void)
{
	platform_driver_unregister(&my_pwm_driver);
}

module_init(my_pwm_init);
module_exit(my_pwm_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("OpenAI");
MODULE_DESCRIPTION("Fixed platform PWM driver for i.MX6ULL");
