# Lab 5 提示词记录

## 2412819—李子谦

负责模块三“复制用户进程”和 Challenge 1“写时复制”。以下按实际任务分别给出提示词，代码以仓库的真实接口为准。

### 一、复制用户进程

````text
[PROMPT]
任务：我负责 Lab5 复制用户进程这一块。请补全 code/kern/process/proc.c 的 copy_mm() 和 do_fork()，让用户态 fork 真正可用。
操作要求：用 apply_patch 直接改这两个函数及必要的 static 声明，保留 lab5 标记并署名 2412819。别改队友的装载、等待、退出和调度，也别新建文件、改文档或提交 Git。先不要构建，等我统一测试。
输出要求：按下面规格和真实代码完成，最后说清改动、失败清理及还没验证的地方。

[RELY]
先读 proc.c、proc.h、vmm.h、sync.h 和 error.h，不用读其他报告或会话记录。
已有 alloc_proc、setup_kstack/put_kstack、setup_pgdir/put_pgdir、copy_thread、get_pid、set_links、hash_proc、wakeup_proc，以及 mm_create、dup_mmap、exit_mmap、mm_destroy、mm_count_inc、lock_mm/unlock_mm。proc->pgdir 存物理地址，mm->pgdir 存内核虚拟地址；CLONE_VM 表示共享整个 mm。copy_thread 已把子现场 a0 设成 0。set_links 已维护父子关系、进程链表和进程数，不能再重复登记。dup_mmap 和 COW 由另一部分实现。

[GUARANTEE]
static int copy_mm(uint32_t clone_flags, struct proc_struct *proc);
int do_fork(uint32_t clone_flags, uintptr_t stack, struct trapframe *tf);
公开接口不变，必要辅助函数设为 static。

[SPECIFICATION]
## copy_mm
Pre-Condition：current 有效，新 proc 已有独立内核栈但未登记，页表和分配器可用。
Post-Condition：成功返回 0，proc 的 mm、pgdir 和引用计数一致。
Case 1：父进程 mm 为 NULL，子进程继续使用内核页表。
Case 2：CLONE_VM 共享父 mm，只增加 mm 引用，不复制 VMA。
Case 3：普通 fork 创建独立 mm 和根页表，调用 dup_mmap 继承用户映像；页级复制/COW 由该接口负责。
Case 4：申请或复制失败，释放新 mm 的映射、各级页表和 VMA，返回真实错误；父 mm 不被释放，proc 不留下悬空指针。
Requirements：复制时保护父 mm；失败后的父页允许保留合法的单引用 COW 状态。

## do_fork
Pre-Condition：单核环境，current、tf 和进程管理结构有效，stack 是 0 或合法的恢复栈指针。
Post-Condition：父进程得到唯一正 PID，子进程有独立 PCB、内核栈和现场，子现场返回 0，并已可调度。
Case：进程达到上限或准备失败，返回相应错误，按逆序释放本次资源；PID 哈希、父子链和进程数不留下半成品。
Requirements：所有可能失败的准备都在登记之前完成；登记和唤醒保护中断状态，不在这里调度，不重复修改 set_links 已维护的计数。
````

### 二、地址空间复制与 COW

````text
[PROMPT]
任务：请完成我在 Lab5 的地址空间复制和 COW Challenge，让普通 fork 先共享物理页、写入时再分开。
操作要求：用 apply_patch 改 code/kern/mm/pmm.c、vmm.c、mmu.h、vmm.h；trap.c 只增加 COW 写缺页的接入，不改队友的系统调用和退出逻辑。保留 lab5 标记，新增处署名 2412819，不改 proc.c、课程测试或其他文档，不新建文件、不提交 Git。先不要构建。
输出要求：以真实接口为准，说明修改文件、共享/复制的选择、权限与失败行为，不把未运行的测试说成通过。

[RELY]
先读上述文件、pmm.h、memlayout.h 和 sync.h，不用读其他报告或会话记录。
现有 copy_range(to,from,start,end,share)、dup_mmap(to,from) 声明但未实现。VMA 有起止和 VM_READ/WRITE/EXEC/STACK；mm 有 pgdir、mmap_list 和引用计数。可用 get_pte、pte2page、page_ref、page_insert/remove、alloc_page/free_page、page2kva、tlb_invalidate、vma_create、insert_vma_struct 和 local_intr_save/restore。
页大小 PGSIZE=4096，PTE_SOFT=0x300，软件位 0x100 可定义 PTE_COW。用户写缺页原因是 CAUSE_STORE_PAGE_FAULT，地址在 tf->tval。现在 copy_to_user 直接 memcpy，do_wait 通过它写回退出码。页表回收已有引用计数，不需要另一套释放机制。

[GUARANTEE]
int copy_range(pde_t *to, pde_t *from, uintptr_t start, uintptr_t end, bool share);
int dup_mmap(struct mm_struct *to, struct mm_struct *from);
int do_pgfault(struct mm_struct *mm, uint32_t cause, uintptr_t addr);
bool copy_to_user(struct mm_struct *mm, void *dst, const void *src, size_t len);
允许同模块 static 辅助函数和必要头文件声明。PTE_COW 只用于叶子项；不要新增系统调用或改变公共结构。

[SPECIFICATION]
## copy_range / dup_mmap
Pre-Condition：源、目标是独立有效页表，目标用户区间为空；调用方保护源 mm，区间合法且按页对齐。
Post-Condition：VMA 顺序、范围和权限保留，未映射的洞不凭空分配。
Case 1：share=0 时真正复制已存在页，内容相同但物理页独立，恢复原 COW 页的私有可写语义。
Case 2：share=1 时共享物理页并增加引用；原可写页在父子两侧清 W、置 COW；已有 COW 继续共享，真正只读页只共享且不冒充可写页。普通 dup_mmap 使用这一 COW 路径。
Case 3：中途失败返回错误，已建子映射可由调用者统一回收，不泄漏未插入的物理页；父映射仍合法。
Requirements：父页降权及时刷新 TLB，子进程就绪前不能留下旧可写翻译。

## do_pgfault
Pre-Condition：单核环境，mm 有效，cause 和 addr 来自实际缺页或受控测试。
Post-Condition：只处理合法可写 VMA 中、有效用户叶子项上的 COW 写故障，成功后重试原指令，不能前移 epc。
Case 1：引用大于 1，复制整页，只替换当前映射，旧页和其他进程内容不变。
Case 2：只剩一个引用，直接恢复 W 并清 COW，无需复制。
Case 3：只读 VMA、缺少 COW 标志、非法地址或其他缺页返回错误；内存不足不改变旧映射、内容和引用。
Requirements：引用判断、PTE 更新和 TLB 失效保持一致，处理窗口不能被调度打断；失败仍走原异常退出路径，不把所有缺页都当成 COW。

## copy_to_user
Pre-Condition：mm 为调用者当前地址空间，src 是有效内核缓冲区。
Post-Condition：只有合法可写用户区间才写入；逐页处理 COW 后，经对应物理页的内核映射复制，不能绕过 COW 改到别人的页。
Case：跨页、长度溢出、未映射页和只读页正确检查；失败返回 0，不承诺跨多页写入的事务回滚。mm=NULL 保留原内核地址检查语义。
Requirements：权限来自 VMA 与 PTE 一起判断，不能仅凭 COW 标志给真正只读页提权。
````

### 三、COW 用户测试

````text
[PROMPT]
任务：请给我的 Lab5 COW 写一份能实际跑的用户测试，只新增 code/user/cowtest.c。
操作要求：用 apply_patch 写真实文件，署名 lab5 2412819。不要改分配器、内核、课程原有测试、Makefile 或报告，不创建目录，不运行构建、不提交 Git。
输出要求：说明每组断言验证什么、哪些需要内核级测试，别靠只打印成功充当验证。

[RELY]
读 code/user/forktest.c、forktree.c、exit.c、badarg.c、user/libs/ulib.h、stdio.h 和 tools/user.ld，不用读其他报告或会话记录。
已有 fork、waitpid、yield、exit、getpid、assert、cprintf；父 fork 返回子 PID，子返回 0。进程退出码可由 waitpid 获取，非法写入应以 -E_FAULT 退出。没有 mmap、madvise、文件系统或 Linux /proc 接口，不能在这个实验里直接复现原版 Dirty COW。
内核另外实现 PTE_COW、写缺页和 copy_to_user；用户程序看不到 PTE、引用计数，不要伪造这些观测。

[GUARANTEE]
int main(void);
辅助测试函数设为 static，不依赖新增系统调用。

[SPECIFICATION]
## main / 各测试
Pre-Condition：用户 fork、wait、exit 已接入，单核调度可用。
Post-Condition：所有子孙进程正常等待回收，父子返回值和数据隔离均通过断言后才输出 cowtest pass.。
Case 1：覆盖独立数据页、栈以及跨页写入；父和子各自改内容，核对另一方仍保留原值，不能仅检查退出码。
Case 2：多次 fork 和孙进程 fork 后各自写页，检查多级共享隔离；子进程退出后父再写仍正常。
Case 3：把 waitpid 的退出码写回地址放在 fork 后尚未被父写过的独立数据页，验证内核写回不会绕过 COW。
Case 4：子进程尝试写真正只读的段，父检查它以 -E_FAULT 结束；重复 fork/退出/等待后继续可用。
Requirements：用 volatile、明确页对齐和 yield/等待组织顺序，避免编译器消掉写入或父在验证前已覆盖原值。普通用户态结果不能证明实际共享物理页或 OOM 回滚，这些留给内核自检。
````

### 四、COW 内核自检

````text
[PROMPT]
任务：用户态测试看不到页表，请再给我的 Lab5 COW 加一组内核自检，验证实际共享、引用和失败清理。
操作要求：只用 apply_patch 改 code/kern/mm/vmm.c，新增 static 测试函数，在现有 check_vmm() 中用 LAB5_COW_CHECK 宏控制调用，默认构建不运行。保留课程原有测试，署名 lab5 2412819，不新建文件、改实现或提交 Git，也先不要构建。
输出要求：说明每组断言及测试边界，发现实现问题就报告，不为通过测试修改分配器。

[RELY]
读 vmm.c/vmm.h、pmm.c/pmm.h、mmu.h、memlayout.h、error.h 和 sync.h，不用读其他报告或会话记录。
已有 dup_mmap、copy_range、do_pgfault、copy_to_user、mm_create/mm_map/exit_mmap/mm_destroy，以及 alloc_page/free_page、get_pte、page_insert、page_ref、page2kva 和 boot_pgdir_va。PTE_COW=0x100；普通复制使用 COW，copy_range 的 share=0 保留深复制。mm 的根页表可用一页独立分配并复制启动页表；测试结束先撤销用户映射和中间表，再释放根和 mm。只通过接口、PTE 和公开引用计数检查，不读取分配器私有链表。

[GUARANTEE]
static void check_cow(void);
允许必要的 static 测试辅助函数；测试在 vmm_init 阶段运行，不依赖用户程序或 current 已初始化。

[SPECIFICATION]
## check_cow
Pre-Condition：物理页与内核映射已初始化，单核，尚未运行普通用户进程。
Post-Condition：所有测试 mm、VMA、页面和页表都被回收，最终空闲页数与基线一致；所有断言通过才输出 check_cow() succeeded!。
Case 1：复制多个 VMA 和映射洞，直接核对父子物理页相同、引用增加、双方写位清除；只读页没有 COW 标志。
Case 2：核对共享写故障后物理页分离、整页内容一致、父内容不变；单引用恢复写权限不多分配页；再次 fork 和 share=0 的深复制仍正确。
Case 3：核对跨页 copy_to_user 的隔离，以及只读 VMA、假 COW 标记、非写故障和非法地址均不能获得写权限。
Case 4：用测试自身持有的页耗尽分配器，验证 COW 故障和复制失败不损坏原映射、引用和内容；归还所有持有页并清理部分目标地址空间，资源恢复。
Case 5：只在这组专用测试页上模拟“内核绕过权限直接写共享物理页”的错误，断言另一个 mm 的只读内容会被影响，再恢复；正常 copy_to_user 必须拒绝同样请求。这只是 Dirty COW 类权限绕过的受控模型，不冒充 Linux 原版竞态复现。
Requirements：不切换生产页表、不改当前进程、不注入永久分配失败开关；测试记录不占大内核栈，耗尽测试期间不申请需要额外内存的日志或对象。
````

### 五、测试后修正 SLOB 整页回收

````text
[PROMPT]
任务：我的 Lab5 测试里 forktest 能结束，但最后空闲页数对不上。请给 code/kern/mm/kmalloc.c 做最小修正，让 SLOB 归还完全空闲的整页。
操作要求：用 apply_patch 修改真实文件，新增处标注 lab5 2412819。只改这个文件，不动队友代码、课程测试和内存回收断言，不新建文件、不提交 Git，也先不要构建。
输出要求：按下面规格和源码完成，说明为何不会释放还在使用的块，以及哪些测试还需要我运行。

[RELY]
只读 kmalloc.c、kmalloc.h、pmm.h 和 sync.h，不读报告或其他会话记录。
目前 forktest 结束时物理空闲页少 3 页，SLOB 空闲块合计却多 12288 字节。slob_free 会合并相邻空闲块，但 kfree 没有归还其中的完整页面。slob_alloc 已有 size==PAGE_SIZE 时查找失败直接返回的收缩路径，却被入口断言挡住。可用 PAGE_SIZE、__slob_free_pages 和现有中断保护；空闲链表可能有跨页合并的块。

[GUARANTEE]
static void *slob_alloc(size_t size, gfp_t gfp, int align);
void kfree(void *block);
允许新增一个本文件内的 static 回收辅助函数，不改变公开接口或统计函数含义。

[SPECIFICATION]
## slob_alloc
Pre-Condition：分配器已初始化，普通调用仍满足原有小块大小约束。
Post-Condition：保留小块分配行为；允许内部请求一个页对齐的整页，用于从空闲链表取回页面。
Case：整页请求找不到完整空闲页时返回 NULL，不能为回收再申请新页。
Requirements：摘取、切分空闲块保持原有中断保护，不能破坏链表。

## kfree / 回收辅助函数
Pre-Condition：block 为 NULL 或本分配器尚未释放的合法对象。
Post-Condition：原对象释放完成后，将空闲链表里完全空闲且页对齐的整页归还物理页分配器，剩余碎片仍可分配。
Case 1：NULL 无操作；小块与大块对象都保持原来的释放语义。
Case 2：页内还有活对象时不能整页释放；跨页合并块只取出其中真正完整的空闲页。
Requirements：先从空闲链表摘掉整页再归还，避免重复释放；不通过删断言或调整测试基线掩盖问题。
````

## 其他成员

其余成员的 Lab5 提示词由本人维护，见 [梁靖泽的提示词](lab5-2412852-prompt.md) 和 [崔迪的模块记录](lab5-module2.md)。

