/* Lab5 COW user tests -- lab5 2412819 */
#include <ulib.h>
#include <stdio.h>
#include <error.h>

/* user.ld aligns the writable segment to 0x1000. */
#define PAGE_SIZE       4096
#define CROSS_BYTES     8
#define TREE_CHILDREN   3
#define FAULT_ROUNDS    8
#define STATUS_ORIGINAL (-0x2412)
#define STATUS_EXIT     0x2819

/* Nonzero initializers keep these explicitly page-sized objects in .data. */
static volatile unsigned char data_pages[2][PAGE_SIZE]
    __attribute__((aligned(PAGE_SIZE))) = {{1}, {1}};
static volatile unsigned char cross_pages[3 * PAGE_SIZE]
    __attribute__((aligned(PAGE_SIZE))) = {1};
static volatile unsigned char tree_pages[2][PAGE_SIZE]
    __attribute__((aligned(PAGE_SIZE))) = {{1}, {1}};
static volatile int status_page[PAGE_SIZE / sizeof(int)]
    __attribute__((aligned(PAGE_SIZE))) = {STATUS_ORIGINAL};
static volatile unsigned char fault_page[PAGE_SIZE]
    __attribute__((aligned(PAGE_SIZE))) = {1};

static void
fill_bytes(volatile unsigned char *p, unsigned int count,
           unsigned char value) {
    unsigned int i;
    for (i = 0; i < count; i ++) {
        p[i] = value;
    }
}

static void
expect_bytes(const volatile unsigned char *p, unsigned int count,
             unsigned char value) {
    unsigned int i;
    for (i = 0; i < count; i ++) {
        assert(p[i] == value);
    }
}

static void
expect_child(int parent_pid) {
    assert(getpid() > 0 && getpid() != parent_pid);
}

static void
reap(int pid, int expected) {
    int code = ~expected;
    assert(pid > 0 && pid != getpid());
    assert(waitpid(pid, &code) == 0);
    assert(code == expected);
    /* A successful wait must also remove the child, not just report it. */
    assert(waitpid(pid, &code) != 0);
}

/*
 * Each side writes a different data page, a different offset of the same
 * stack page, and a different eight-byte window crossing a page boundary.
 * The cross-page windows share their middle page, but do not overlap.
 * Untouched bytes are checked before the parent ever overwrites them.
 */
static void
test_data_stack_cross_page(void) {
    volatile unsigned char stack_page[PAGE_SIZE]
        __attribute__((aligned(PAGE_SIZE)));
    int parent_pid = getpid();
    int pid;

    assert((uintptr_t)data_pages % PAGE_SIZE == 0);
    assert((uintptr_t)cross_pages % PAGE_SIZE == 0);
    assert((uintptr_t)stack_page % PAGE_SIZE == 0);
    fill_bytes(data_pages[0], PAGE_SIZE, 0x19);
    fill_bytes(data_pages[1], PAGE_SIZE, 0x19);
    fill_bytes(cross_pages, sizeof(cross_pages), 0x28);
    fill_bytes(stack_page, PAGE_SIZE, 0x37);

    pid = fork();
    if (pid == 0) {
        expect_child(parent_pid);
        yield();
        expect_bytes(data_pages[0], PAGE_SIZE, 0x19);
        expect_bytes(data_pages[1], PAGE_SIZE, 0x19);
        assert(stack_page[0] == 0x37 && stack_page[16] == 0x37);
        expect_bytes(cross_pages + PAGE_SIZE - 4, CROSS_BYTES, 0x28);
        expect_bytes(cross_pages + 2 * PAGE_SIZE - 4, CROSS_BYTES, 0x28);

        fill_bytes(data_pages[0], PAGE_SIZE, 0xa1);
        stack_page[16] = 0xa2;
        /* Byte stores cross the boundary without an unaligned word access. */
        fill_bytes(cross_pages + 2 * PAGE_SIZE - 4, CROSS_BYTES, 0xa3);
        yield();
        expect_bytes(data_pages[0], PAGE_SIZE, 0xa1);
        expect_bytes(data_pages[1], PAGE_SIZE, 0x19);
        assert(stack_page[0] == 0x37 && stack_page[16] == 0xa2);
        expect_bytes(cross_pages + PAGE_SIZE - 4, CROSS_BYTES, 0x28);
        expect_bytes(cross_pages + 2 * PAGE_SIZE - 4, CROSS_BYTES, 0xa3);
        /* Also checks that the parent's fork result was this child's PID. */
        exit(getpid());
    }
    assert(pid > 0 && pid != parent_pid && getpid() == parent_pid);
    expect_bytes(data_pages[0], PAGE_SIZE, 0x19);
    expect_bytes(data_pages[1], PAGE_SIZE, 0x19);
    fill_bytes(data_pages[1], PAGE_SIZE, 0xb1);
    stack_page[0] = 0xb2;
    fill_bytes(cross_pages + PAGE_SIZE - 4, CROSS_BYTES, 0xb3);
    yield();
    reap(pid, pid);

    /* Child writes completed; none may have changed the parent's originals. */
    expect_bytes(data_pages[0], PAGE_SIZE, 0x19);
    expect_bytes(data_pages[1], PAGE_SIZE, 0xb1);
    assert(stack_page[0] == 0xb2 && stack_page[16] == 0x37);
    expect_bytes(cross_pages + PAGE_SIZE - 4, CROSS_BYTES, 0xb3);
    expect_bytes(cross_pages + 2 * PAGE_SIZE - 4, CROSS_BYTES, 0x28);
}

/* Multiple siblings and grandchildren write snapshots of the same two pages. */
static void
test_fork_tree(void) {
    int pids[TREE_CHILDREN];
    int parent_pid = getpid();
    int i;

    assert((uintptr_t)tree_pages % PAGE_SIZE == 0);
    fill_bytes(tree_pages[0], PAGE_SIZE, 0x49);
    fill_bytes(tree_pages[1], PAGE_SIZE, 0x49);
    for (i = 0; i < TREE_CHILDREN; i ++) {
        int pid = fork();
        if (pid == 0) {
            int child_pid = getpid();
            int grandchild;
            unsigned char mine = 0x60 + i;
            unsigned char theirs = 0x70 + i;
            expect_child(parent_pid);
            expect_bytes(tree_pages[0], PAGE_SIZE, 0x49);
            expect_bytes(tree_pages[1], PAGE_SIZE, 0x49);
            grandchild = fork();
            if (grandchild == 0) {
                expect_child(child_pid);
                expect_bytes(tree_pages[0], PAGE_SIZE, 0x49);
                expect_bytes(tree_pages[1], PAGE_SIZE, 0x49);
                fill_bytes(tree_pages[0], PAGE_SIZE, theirs);
                fill_bytes(tree_pages[1], PAGE_SIZE, theirs + 8);
                yield();
                expect_bytes(tree_pages[0], PAGE_SIZE, theirs);
                expect_bytes(tree_pages[1], PAGE_SIZE, theirs + 8);
                exit(0x100 + i);
            }
            assert(grandchild > 0);
            reap(grandchild, 0x100 + i);
            /* Grandchild writes must not have changed this intermediate copy. */
            expect_bytes(tree_pages[0], PAGE_SIZE, 0x49);
            expect_bytes(tree_pages[1], PAGE_SIZE, 0x49);
            fill_bytes(tree_pages[0], PAGE_SIZE, mine);
            fill_bytes(tree_pages[1], PAGE_SIZE, mine + 8);
            yield();
            expect_bytes(tree_pages[0], PAGE_SIZE, mine);
            expect_bytes(tree_pages[1], PAGE_SIZE, mine + 8);
            assert(wait() != 0);
            exit(0x200 + i);
        }
        assert(pid > 0 && pid != parent_pid);
        pids[i] = pid;
    }
    for (i = 0; i < TREE_CHILDREN; i ++) {
        reap(pids[i], 0x200 + i);
        expect_bytes(tree_pages[0], PAGE_SIZE, 0x49);
        expect_bytes(tree_pages[1], PAGE_SIZE, 0x49);
    }
    /* The surviving parent must still be able to write after all exits. */
    fill_bytes(tree_pages[0], PAGE_SIZE, 0x81);
    fill_bytes(tree_pages[1], PAGE_SIZE, 0x82);
    expect_bytes(tree_pages[0], PAGE_SIZE, 0x81);
    expect_bytes(tree_pages[1], PAGE_SIZE, 0x82);
}

static void
expect_status_page(int first) {
    unsigned int i;
    assert(status_page[0] == first);
    for (i = 1; i < PAGE_SIZE / sizeof(int); i ++) {
        assert(status_page[i] == STATUS_ORIGINAL);
    }
}

/*
 * The outer parent stays alive with an untouched original status page.
 * Its child becomes a parent and waits for a grandchild, writing the status
 * directly to that shared page. No user store touches it after either fork.
 * Waiting for the intermediate child makes the outer observation deterministic:
 * bypassing COW in the kernel's waitpid writeback would corrupt the outer copy.
 */
static void
test_waitpid_writeback(void) {
    int parent_pid = getpid();
    int pid;
    unsigned int i;

    assert((uintptr_t)status_page % PAGE_SIZE == 0);
    for (i = 0; i < PAGE_SIZE / sizeof(int); i ++) {
        status_page[i] = STATUS_ORIGINAL;
    }
    pid = fork();
    if (pid == 0) {
        int child_pid = getpid();
        int grandchild;
        expect_child(parent_pid);
        expect_status_page(STATUS_ORIGINAL);
        grandchild = fork();
        if (grandchild == 0) {
            expect_child(child_pid);
            expect_status_page(STATUS_ORIGINAL);
            yield();
            exit(STATUS_EXIT);
        }
        assert(grandchild > 0);
        expect_status_page(STATUS_ORIGINAL);
        assert(waitpid(grandchild, (int *)(void *)&status_page[0]) == 0);
        expect_status_page(STATUS_EXIT);
        assert(waitpid(grandchild, NULL) != 0);
        assert(wait() != 0);
        exit(0x301);
    }
    assert(pid > 0);
    reap(pid, 0x301);
    expect_status_page(STATUS_ORIGINAL);
    status_page[0] = STATUS_EXIT + 1;
    expect_status_page(STATUS_EXIT + 1);
}

/* Its address forces a real .text object; unlike writable data, it is not COW. */
static int __attribute__((noinline))
readonly_target(void) {
    return 0x2412819;
}

static void
test_readonly_and_reuse(void) {
    volatile unsigned char *text =
        (volatile unsigned char *)(uintptr_t)readonly_target;
    unsigned char original = *text;
    int parent_pid = getpid();
    int round;

    assert((uintptr_t)fault_page % PAGE_SIZE == 0);
    fill_bytes(fault_page, PAGE_SIZE, 0x91);
    for (round = 0; round < FAULT_ROUNDS; round ++) {
        unsigned char before = fault_page[0];
        int pid = fork();
        if (pid == 0) {
            expect_child(parent_pid);
            assert(fault_page[0] == before);
            fault_page[0] = before ^ 0xff;
            assert(fault_page[0] == (unsigned char)(before ^ 0xff));
            yield();
            /* Must fault as -E_FAULT, not become a writable private text page. */
            *text = original ^ 1;
            exit(0x401);               /* Reaching here is a test failure. */
        }
        assert(pid > 0);
        reap(pid, -E_FAULT);
        assert(*text == original);
        assert(readonly_target() == 0x2412819);
        assert(fault_page[0] == before);
        expect_bytes(fault_page + 1, PAGE_SIZE - 1, 0x91);
        /* Exercise writing the surviving mapping before the next fork. */
        fault_page[0] = before + 1;
        assert(fault_page[0] == (unsigned char)(before + 1));
    }
    {
        unsigned char before = fault_page[0];
        int pid = fork();
        if (pid == 0) {
            expect_child(parent_pid);
            assert(fault_page[0] == before);
            fault_page[0] = 0xe1;
            assert(fault_page[0] == 0xe1);
            exit(0x402);
        }
        assert(pid > 0);
        reap(pid, 0x402);
        assert(fault_page[0] == before);
        fault_page[0] = 0xe2;
        assert(fault_page[0] == 0xe2);
    }
}

int
main(void) {
    test_data_stack_cross_page();
    test_fork_tree();
    test_waitpid_writeback();
    test_readonly_and_reuse();
    assert(wait() != 0);
    /* User observations cannot prove PTE flags, actual physical-page sharing,
     * reference counts, exact allocation/release counts, or OOM rollback.
     * Those require kernel-level inspection and fault-injection self-tests.
     * This environment also has no mmap/filesystem for an original Dirty COW
     * reproduction; waitpid above tests the available kernel-to-user writer.
     */
    cprintf("cowtest pass.\n");
    return 0;
}
