# 操作系统 Lab 5 用户程序

本分支包含 Lab 5 的四个功能模块、两项 Challenge 和双重 GDB 分支任务。实验代码位于 `code/`。

| 成员 | 分工 |
| --- | --- |
| 崔迪（2412439） | 模块二、Challenge 2 |
| 李子谦（2412819） | 模块三、Challenge 1 |
| 梁靖泽（2412852） | 模块一、模块四、双重 GDB |

- [Lab 5 实验报告](report/report.md)
- [Lab 5 规格与提示词](report/prompt.md)

在集成代码 `0a18276` 上复测，课程评分为 **130/130**。`forktree` 的 31 个节点均正常退出，`cowtest` 在 128 MiB 和 64 MiB 下均通过。 [测试记录](report/report.md#测试与验证)

在课程 QEMU 环境中可运行 `make -C code grade`。若 OpenSBI 使用 `-device loader` 启动时把下一跳设成 `0x0`，单项验证可以构建对应程序后用 `-kernel` 启动。

```sh
make -C code build-hello
qemu-system-riscv64 -machine virt -nographic -bios default -kernel code/bin/ucore.img
```
