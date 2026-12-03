# Lab 5 提示词记录

按模块汇总 Lab 5 的规格与提示词。提示词中的前置状态来自发出任务时的源码，实际交付和验收结果见 [实验报告](report.md)。

## 模块一 用户态系统调用

梁靖泽（2412852）。

```text
[PROMPT]
任务：把 Lab 5 的 RV64 用户态 ecall 接到内核分发、进程服务和 Trap 返回。完成 code/kern/trap/trap.c 的模块一异常入口、code/kern/syscall/syscall.c 的分发与九个处理函数。必要时修正 code/user/libs/syscall.c 中同一 ABI 的发起端，或在 code/kern/mm/pmm.c 末尾补齐已有的 print_pgdir 声明所对应的只读诊断实现。由同一独立子 agent 按下方模块四提示词实现进程控制及所需的用户态时钟调度。
操作要求：直接编辑真实工作区。保留 lab5 注释，用 2412852 替换所属 YOUR CODE。保留模块二的 ELF、wait 和模块三的 copy_mm、do_fork、dup_mmap、copy_range；不写 COW 或其测试，不改课程测试或 Makefile，不写报告，不提交 Git。代码辅助函数保持文件内部作用域。可在 /tmp 建独立副本，以免测试构建或临时代码污染工作区。
输出要求：逐项给出实际改动、交叉编译和 QEMU 验证结果、遇到的 bug 及未覆盖部分。请记录编译器和 QEMU 版本。遇到其他模块依赖时明确区分真实代码和临时联调层。

[RELY]
libs/unistd.h 中课程已注册 exit、fork、wait、exec、yield、kill、getpid、putc、pgdir，syscalls 用指定下标建稀疏表。a0 为调用号，a1–a5 为五个 XLEN 参数槽。trap() 在派发前将当前帧挂到 current->tf，结束时恢复旧帧，用户态返回前处理 PF_EXITING 与 need_resched。trapentry.S 已根据 SPP 恢复上下文和 sscratch，不需要改动。CAUSE_USER_ECALL 是 8，ecall 长 4 字节。
proc.h 已声明 do_exit、do_fork、do_wait、do_execve、do_yield、do_kill。copy_thread 令子进程保存的 a0 为 0。do_wait 和 do_execve 在实际使用指针前借助 mapped_mem_check 校验 VMA 与有效用户 PTE，do_wait 另用 copy_to_user。load_icode 成功时就地将当前帧替换为新程序的入口、栈和状态。cputchar 可输出控制台字符。pmm.h 声明 print_pgdir(void)，当前树还没有对应定义，核对实际代码。tools/test_lab5.c 检查 getpid、非法编号和 epc；tools/grade.sh 有用户程序现有输出约束。

[GUARANTEE]
void exception_handler(struct trapframe *tf);
void syscall(void);
static int sys_exit(uint64_t arg[]);
static int sys_fork(uint64_t arg[]);
static int sys_wait(uint64_t arg[]);
static int sys_exec(uint64_t arg[]);
static int sys_yield(uint64_t arg[]);
static int sys_kill(uint64_t arg[]);
static int sys_getpid(uint64_t arg[]);
static int sys_putc(uint64_t arg[]);
static int sys_pgdir(uint64_t arg[]);
如需补全已有 print_pgdir 或修正用户库，保留其已有公开接口和调用号。

[SPECIFICATION]
exception_handler
Pre-Condition：tf 为同步异常现场；U 态系统调用具有有效的 current 和 current->tf。
Post-Condition：U 态 ecall 令保存的 epc 前移 4，再进入 syscall。返回时使用交付给 Trap 恢复的现场。
Case：Lab 3 的内核态非法指令、断点及其他诊断行为保持原语义，S 态 ecall 不进入用户分发表。无法处理的用户异常终止故障进程，以免在同一故障指令上循环。普通缺页的兜底退出路径应便于模块三在此前接入可恢复的 COW 缺页处理，不实现 COW。用户故障后 init 仍应回收进程并通过空闲页检查。
syscall
Pre-Condition：当前 PCB 挂有 Trapframe，寄存器来自用户态。
Post-Condition：使用完整 XLEN 宽度验证下标，已注册调用派发一次；正常返回将 int 结果携带至保存的 a0。未知、空洞、负值位形和超出表长的编号返回 -E_INVAL。
Requirements：验证必须在任何下标访问前完成。成功 exec 的新入口、sp、status 不被旧帧覆盖。返回负数应保留有符号语义。
sys_exit、sys_fork、sys_wait、sys_exec、sys_yield、sys_kill
Pre-Condition：arg 至少有 a1–a5 的快照。
Post-Condition：依次转交 error_code，fork 的默认 flags/当前用户 sp/当前帧，wait 的 pid/可选退出码指针，exec 的 name/len/binary/size，yield，以及 kill 的 pid；传递服务返回值。指针和长度按 RV64 宽度传递，复用 do_wait/do_execve 的校验，封装不解引用用户指针。传入超出 int 表示范围的 wait/kill PID 应拒绝，避免截断到另一个有效 PID。
sys_getpid、sys_putc、sys_pgdir
Pre-Condition：current 有效。
Post-Condition：分别返回当前 PID、写出一个字符后返回 0、只读展示当前用户页表后返回 0。页表展示限定于已映射的用户页与权限；不分配页表，也不暴露内核地址或物理地址。
用户侧调用桩
Pre-Condition：维持现有用户库入口类型和 a0/a1–a5 约定。
Post-Condition：仅依赖实参提供的值，未用参数明确初始化；汇编对 C 编译器声明寄存器数据流，返回 32 位 int 时不以 64 位访存覆盖相邻栈数据。用实际反汇编或优化级别下的执行验证，避免裸 va_arg 读取未传入参数和违规宽度写回。
```

## 模块二 创建并加载第一个用户进程

崔迪（2412439）。以下四段式内容整理自任务约束与阶段实现记录，用于说明当时的需求和验收条件。

```text
[PROMPT]
补全 崔迪 负责的 Lab 5 模块二以及 Challenge 2。从 proc.c 的 lab5 function2 标记入手，尽量复用现有框架。在临时副本中联调并记录实测结果。

[RELY]
沿用 proc_init、kernel_thread 及现有 PCB 和内核栈结构。用 mm_create、mm_map、pgdir_alloc_page 创建用户地址空间，复用 forkrets 恢复 Trapframe。do_wait 依赖调度器、WT_CHILD、进程链表与退出方发布的僵尸状态。

[GUARANTEE]
保留 proc_init、do_execve 和 do_wait 的函数接口，保留按 TEST 选择嵌入程序的构建方式。以 2412439 补上所属 lab5 标记。复用现有的页表接口并保持其他模块的任务边界。

[SPECIFICATION]
proc_init 启动 init，init 创建 user_main 并等待回收。load_icode 检查 ELF 的头部、段和入口范围，将 PT_LOAD 按权限映射，复制文件数据并清零 BSS，建立用户栈。do_execve 检查源指针，新映像准备成功后才切换并释放旧地址空间，失败时清理已分配的页面。kernel_execve 经 forkrets 和 sret 从 ELF 入口进入 U 态。
do_wait(0, ...) 等待任意直接子进程，正 PID 只等待指定的子进程。先验证写回指针，再写退出码并回收登记、PCB 和内核栈。非法指针返回错误，调用者可重试。
用 hello、testbss 和定向测试验证进入 U 态、等待回收、ELF 部分装载失败后的资源清理，以及从旧地址空间执行新映像。Challenge 2 结合 Makefile、链接脚本和装载链路，说明构建期嵌入、启动期载入与常用系统按文件装载的区别。
```

## 模块三与 Challenge 1

李子谦（2412819）。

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
已有 fork、waitpid、yield、exit、getpid、assert、cprintf；父 fork 返回子 PID，子返回 0。进程退出码可由 waitpid 获取，非法写入应以 -E_FAULT 退出。本实验检验 uCore 自身的 COW 权限和隔离。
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
Case 5：对真正只读的共享页请求内核写回，断言 copy_to_user 拒绝该请求，两个地址空间观察到的内容、权限和页引用保持一致。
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

## 模块四 进程退出、让出与终止

梁靖泽（2412852）。

```text
[PROMPT]
任务：在 code/kern/process/proc.c 的模块四标记处让用户进程能够安全退出、主动让出 CPU、请求终止另一进程，与现有 do_wait 构成回收闭环。允许在 code/kern/trap/trap.c 中补充该功能所需的用户态时钟调度点，使纯用户忙循环可在单核上交回 CPU。
操作要求：直接编辑工作区并保留 lab5 注释，署名 2412852。沿用现有数据结构与调度方式，不改 do_wait、fork 复制、公开接口、Trap 汇编或课程测试。报告由主 agent 负责。允许用 /tmp 副本运行联调。本分支 copy_mm 目前拒绝用户 fork，独立副本可以使用只供测试的深复制接线；该接线不得进入交付文件。
输出要求：验证 yield 及 Process Control 自检；在可用的 fork 联调环境中验证 exit、badarg、spin、waitkill。至少从状态或日志验证退出码写回、挂起后唤醒、孤儿接管和页回收。说明修改前可重现的问题、修正和实际结果。

[RELY]
proc_struct 的 mm、pgdir、state、exit_code、flags、need_resched、wait_state、parent、cptr、optr、yptr 描述资源与进程树。cptr 指向最年轻的孩子，optr 指向更年长的兄弟，yptr 反向；set_links 和 remove_links 同时维护全局登记及 nr_process，单纯过继不得再次登记 PID 或改变计数。find_proc 仅查正 PID。WT_CHILD 带 WT_INTERRUPTED。wakeup_proc 唤醒非僵尸并清 wait_state，调用前先确认目标确实在相应状态。
vmm.h 提供 mm_count_dec、exit_mmap、mm_destroy，proc.c 有 put_pgdir，libs/riscv.h 的 lsatp 接收 Sv39 根页表物理地址，另有 flush_tlb。exit_mmap 和 mm_destroy 要求 mm 引用归零。do_wait 在关中断区检查关系与僵尸状态，复制退出码后移除 PID、PCB 与内核栈；被唤醒后若有 PF_EXITING 会 do_exit(-E_KILLED)。schedule 只选择 PROC_RUNNABLE，清除发起者的 need_resched。trap() 只在返回 U 态前处理 PF_EXITING 和 need_resched。当前 IRQ_S_TIMER 仅维护事件与计数，spin 和 waitkill 的忙循环没有 ecall，不设置用户态时钟调度请求就会卡住。

[GUARANTEE]
int do_exit(int error_code);
int do_yield(void);
int do_kill(int pid);
必要时更新 void interrupt_handler(struct trapframe *tf) 的 IRQ_S_TIMER 分支；保留已有时钟重装和日志的语义。

[SPECIFICATION]
do_exit
Pre-Condition：当前进程已登记，有合法父进程。idle 和 init 受保护，调用它们的退出路径属于内核错误。
Post-Condition：合法退出不再回到调用者。当前 PCB 脱离用户 mm，活动 satp 切回启动根页表并刷新 TLB，mm 共享引用减一次，仅最后一个所有者离开时回收用户页、页表和 mm。僵尸保留退出码、PID、PCB 与当前内核栈供父进程回收。
Case 1：父进程在 WT_CHILD 等待时可继续运行并看见完整的退出状态。
Case 2：仍有后代时，把全部直接孩子过继给 init，保持双向兄弟链接正确；已有僵尸孩子可唤醒正在等待的 init。过继前后子进程 PID、全局登记与计数一致。
Requirements：页表切换先于任何相关页表释放。退出码、僵尸发布、父进程唤醒和过继在受单核中断保护的临界区内一致地完成。已成为僵尸的当前进程立即交给调度器。
do_yield
Pre-Condition：current 有效。
Post-Condition：设置当前 need_resched 并返回 0，由现有用户态 Trap 返回路径调度。
do_kill
Pre-Condition：按 int PID 请求。
Post-Condition：有效目标首次收到请求后置 PF_EXITING 并返回 0；可中断睡眠的目标被唤醒以便自行执行退出；目标的退出码由终结路径设置为 -E_KILLED。
Case：非法、未登记、idle/init 和已成僵尸的目标返回错误且不修改状态。重复请求返回 -E_KILLED。tools/test_lab5.c 明确要求 do_kill(-1) == -E_INVAL。
Requirements：查询、状态检查、置位和唤醒在同一个临界区完成。请求者不释放目标仍可能持有的地址空间或内核栈。
时钟调度点
Pre-Condition：IRQ_S_TIMER 正常重装，tf 记录中断前特权级。
Post-Condition：来自 U 态的时钟中断登记重调度请求，沿既有 Trap 尾部进行切换或处理 PF_EXITING；S 态定时中断不引入异步内核抢占。保留计数、时钟和评分钩子的语义。
```

## 双重 GDB 分支任务

梁靖泽（2412852）。以下是根据调试记录整理的任务描述。

用宿主 GDB 跟踪 QEMU 的异常与特权级切换，用来宾 GDB 跟踪 uCore 和用户态调用桩。选择会返回的 `getpid`，用反汇编定位优化后的 `ecall`，记录 Trap 前后的寄存器、两栈交换和 `sret` 返回地址。根据 QEMU 现场和 TCG 日志说明指令翻译与续执行，并记录宿主与来宾 GDB 架构选择、条件断点和退出阶段的排查过程。
