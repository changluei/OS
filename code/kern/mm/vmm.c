#include <vmm.h>
#include <sync.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <error.h>
#include <pmm.h>
#include <riscv.h>
#include <kmalloc.h>

/*
  vmm design include two parts: mm_struct (mm) & vma_struct (vma)
  mm is the memory manager for the set of continuous virtual memory
  area which have the same PDT. vma is a continuous virtual memory area.
  There a linear link list for vma & a redblack link list for vma in mm.
---------------
  mm related functions:
   golbal functions
     struct mm_struct * mm_create(void)
     void mm_destroy(struct mm_struct *mm)
     int do_pgfault(struct mm_struct *mm, uint32_t error_code, uintptr_t addr)
--------------
  vma related functions:
   global functions
     struct vma_struct * vma_create (uintptr_t vm_start, uintptr_t vm_end,...)
     void insert_vma_struct(struct mm_struct *mm, struct vma_struct *vma)
     struct vma_struct * find_vma(struct mm_struct *mm, uintptr_t addr)
   local functions
     inline void check_vma_overlap(struct vma_struct *prev, struct vma_struct *next)
---------------
   check correctness functions
     void check_vmm(void);
     void check_vma_struct(void);
     void check_pgfault(void);
*/

static void check_vmm(void);
static void check_vma_struct(void);
#ifdef LAB5_COW_CHECK
// lab5 2412819: opt-in tests; the normal boot test sequence is unchanged.
static void check_cow(void);
#endif

// mm_create -  alloc a mm_struct & initialize it.
struct mm_struct *
mm_create(void)
{
    struct mm_struct *mm = kmalloc(sizeof(struct mm_struct));

    if (mm != NULL)
    {
        list_init(&(mm->mmap_list));
        mm->mmap_cache = NULL;
        mm->pgdir = NULL;
        mm->map_count = 0;

        mm->sm_priv = NULL;

        set_mm_count(mm, 0);
        lock_init(&(mm->mm_lock));
    }
    return mm;
}

// vma_create - alloc a vma_struct & initialize it. (addr range: vm_start~vm_end)
struct vma_struct *
vma_create(uintptr_t vm_start, uintptr_t vm_end, uint32_t vm_flags)
{
    struct vma_struct *vma = kmalloc(sizeof(struct vma_struct));

    if (vma != NULL)
    {
        vma->vm_start = vm_start;
        vma->vm_end = vm_end;
        vma->vm_flags = vm_flags;
    }
    return vma;
}

// find_vma - find a vma  (vma->vm_start <= addr <= vma_vm_end)
struct vma_struct *
find_vma(struct mm_struct *mm, uintptr_t addr)
{
    struct vma_struct *vma = NULL;
    if (mm != NULL)
    {
        vma = mm->mmap_cache;
        if (!(vma != NULL && vma->vm_start <= addr && vma->vm_end > addr))
        {
            bool found = 0;
            list_entry_t *list = &(mm->mmap_list), *le = list;
            while ((le = list_next(le)) != list)
            {
                vma = le2vma(le, list_link);
                if (vma->vm_start <= addr && addr < vma->vm_end)
                {
                    found = 1;
                    break;
                }
            }
            if (!found)
            {
                vma = NULL;
            }
        }
        if (vma != NULL)
        {
            mm->mmap_cache = vma;
        }
    }
    return vma;
}

// check_vma_overlap - check if vma1 overlaps vma2 ?
static inline void
check_vma_overlap(struct vma_struct *prev, struct vma_struct *next)
{
    assert(prev->vm_start < prev->vm_end);
    assert(prev->vm_end <= next->vm_start);
    assert(next->vm_start < next->vm_end);
}

// insert_vma_struct -insert vma in mm's list link
void insert_vma_struct(struct mm_struct *mm, struct vma_struct *vma)
{
    assert(vma->vm_start < vma->vm_end);
    list_entry_t *list = &(mm->mmap_list);
    list_entry_t *le_prev = list, *le_next;

    list_entry_t *le = list;
    while ((le = list_next(le)) != list)
    {
        struct vma_struct *mmap_prev = le2vma(le, list_link);
        if (mmap_prev->vm_start > vma->vm_start)
        {
            break;
        }
        le_prev = le;
    }

    le_next = list_next(le_prev);

    /* check overlap */
    if (le_prev != list)
    {
        check_vma_overlap(le2vma(le_prev, list_link), vma);
    }
    if (le_next != list)
    {
        check_vma_overlap(vma, le2vma(le_next, list_link));
    }

    vma->vm_mm = mm;
    list_add_after(le_prev, &(vma->list_link));

    mm->map_count++;
}

// mm_destroy - free mm and mm internal fields
void mm_destroy(struct mm_struct *mm)
{
    assert(mm_count(mm) == 0);

    list_entry_t *list = &(mm->mmap_list), *le;
    while ((le = list_next(list)) != list)
    {
        list_del(le);
        kfree(le2vma(le, list_link)); // kfree vma
    }
    kfree(mm); // kfree mm
    mm = NULL;
}

int mm_map(struct mm_struct *mm, uintptr_t addr, size_t len, uint32_t vm_flags,
           struct vma_struct **vma_store)
{
    uintptr_t start = ROUNDDOWN(addr, PGSIZE), end = ROUNDUP(addr + len, PGSIZE);
    if (!USER_ACCESS(start, end))
    {
        return -E_INVAL;
    }

    assert(mm != NULL);

    int ret = -E_INVAL;

    struct vma_struct *vma;
    if ((vma = find_vma(mm, start)) != NULL && end > vma->vm_start)
    {
        goto out;
    }
    ret = -E_NO_MEM;

    if ((vma = vma_create(start, end, vm_flags)) == NULL)
    {
        goto out;
    }
    insert_vma_struct(mm, vma);
    if (vma_store != NULL)
    {
        *vma_store = vma;
    }
    ret = 0;

out:
    return ret;
}

//lab5 function3 / COW Challenge 2412819
int dup_mmap(struct mm_struct *to, struct mm_struct *from)
{
    assert(to != NULL && from != NULL && to != from);
    assert(to->pgdir != NULL && from->pgdir != NULL);

    list_entry_t *list = &from->mmap_list;
    for (list_entry_t *le = list_next(list); le != list; le = list_next(le))
    {
        struct vma_struct *vma = le2vma(le, list_link);
        struct vma_struct *copy = vma_create(vma->vm_start, vma->vm_end,
                                           vma->vm_flags);
        if (copy == NULL)
        {
            return -E_NO_MEM;
        }
        // Record even a partially copied interval for exit_mmap cleanup.
        insert_vma_struct(to, copy);
        int ret = copy_range(to->pgdir, from->pgdir, vma->vm_start,
                             vma->vm_end, 1);
        if (ret != 0)
        {
            return ret;
        }
    }
    return 0;
}

//lab5 COW Challenge 2412819
int do_pgfault(struct mm_struct *mm, uint32_t cause, uintptr_t addr)
{
    if (mm == NULL || mm->pgdir == NULL || cause != CAUSE_STORE_PAGE_FAULT)
    {
        return -E_INVAL;
    }

    int ret = -E_INVAL;
    bool intr_flag;
    local_intr_save(intr_flag);
    // Includes VMA write permission, user bounds and the stack guard page.
    if (!user_mem_check(mm, addr, 1, 1))
    {
        goto out;
    }
    uintptr_t la = ROUNDDOWN(addr, PGSIZE);
    pte_t *ptep = get_pte(mm->pgdir, la, 0);
    if (ptep == NULL ||
        (*ptep & (PTE_V | PTE_U | PTE_R | PTE_COW)) !=
            (PTE_V | PTE_U | PTE_R | PTE_COW) || (*ptep & PTE_W))
    {
        goto out;
    }

    struct Page *page = pte2page(*ptep);
    uint32_t perm = ((*ptep & 0x3FF) | PTE_W) & ~PTE_COW;
    if (page_ref(page) == 1)
    {
        *ptep = (*ptep | PTE_W) & ~PTE_COW;
        tlb_invalidate(mm->pgdir, la);
        ret = 0;
    }
    else if (page_ref(page) > 1)
    {
        struct Page *copy = alloc_page();
        if (copy == NULL)
        {
            ret = -E_NO_MEM;
            goto out;
        }
        memcpy(page2kva(copy), page2kva(page), PGSIZE);
        // Existing page tables make replacement allocation-free. The old
        // reference is dropped by page_insert, not by a second free path.
        ret = page_insert(mm->pgdir, copy, la, perm);
        if (ret != 0)
        {
            free_page(copy);
        }
    }
out:
    // Refcount decisions, PTE updates and TLB invalidation are indivisible
    // with respect to scheduling on this single-core kernel.
    local_intr_restore(intr_flag);
    return ret;
}

void exit_mmap(struct mm_struct *mm)
{
    assert(mm != NULL && mm_count(mm) == 0);
    pde_t *pgdir = mm->pgdir;
    list_entry_t *list = &(mm->mmap_list), *le = list;
    while ((le = list_next(le)) != list)
    {
        struct vma_struct *vma = le2vma(le, list_link);
        unmap_range(pgdir, vma->vm_start, vma->vm_end);
    }
    while ((le = list_next(le)) != list)
    {
        struct vma_struct *vma = le2vma(le, list_link);
        exit_range(pgdir, vma->vm_start, vma->vm_end);
    }
}

bool copy_from_user(struct mm_struct *mm, void *dst, const void *src, size_t len, bool writable)
{
    if (!user_mem_check(mm, (uintptr_t)src, len, writable))
    {
        return 0;
    }
    memcpy(dst, src, len);
    return 1;
}

bool copy_to_user(struct mm_struct *mm, void *dst, const void *src, size_t len)
{
    //lab5 COW Challenge 2412819
    uintptr_t addr = (uintptr_t)dst;
    if (len > ~(uintptr_t)0 - addr || !user_mem_check(mm, addr, len, 1))
    {
        return 0;
    }
    if (mm == NULL)
    {
        // Keep the original KERN_ACCESS validation for kernel-only callers.
        memcpy(dst, src, len);
        return 1;
    }
    if (mm->pgdir == NULL)
    {
        return 0;
    }

    const char *source = src;
    while (len != 0)
    {
        size_t chunk = PGSIZE - PGOFF(addr);
        if (chunk > len)
        {
            chunk = len;
        }
        bool intr_flag;
        local_intr_save(intr_flag);
        pte_t *ptep = get_pte(mm->pgdir, addr, 0);
        if (ptep == NULL ||
            (*ptep & (PTE_V | PTE_U | PTE_R)) != (PTE_V | PTE_U | PTE_R))
        {
            local_intr_restore(intr_flag);
            return 0;
        }
        if (*ptep & PTE_COW)
        {
            if (do_pgfault(mm, CAUSE_STORE_PAGE_FAULT, addr) != 0)
            {
                local_intr_restore(intr_flag);
                return 0;
            }
            ptep = get_pte(mm->pgdir, addr, 0);
        }
        if (!(*ptep & PTE_W))
        {
            local_intr_restore(intr_flag);
            return 0;
        }
        // Never write through a stale user translation or bypass COW via
        // the old page's direct mapping. Multi-page writes are not atomic.
        memcpy((char *)page2kva(pte2page(*ptep)) + PGOFF(addr), source, chunk);
        local_intr_restore(intr_flag);
        addr += chunk;
        source += chunk;
        len -= chunk;
    }
    return 1;
}

// vmm_init - initialize virtual memory management
//          - now just call check_vmm to check correctness of vmm
void vmm_init(void)
{
    check_vmm();
}

// check_vmm - check correctness of vmm
static void
check_vmm(void)
{
    // size_t nr_free_pages_store = nr_free_pages();

    check_vma_struct();
    // check_pgfault();
#ifdef LAB5_COW_CHECK
    check_cow();
#endif

    cprintf("check_vmm() succeeded.\n");
}

static void
check_vma_struct(void)
{
    // size_t nr_free_pages_store = nr_free_pages();

    struct mm_struct *mm = mm_create();
    assert(mm != NULL);

    int step1 = 10, step2 = step1 * 10;

    int i;
    for (i = step1; i >= 1; i--)
    {
        struct vma_struct *vma = vma_create(i * 5, i * 5 + 2, 0);
        assert(vma != NULL);
        insert_vma_struct(mm, vma);
    }

    for (i = step1 + 1; i <= step2; i++)
    {
        struct vma_struct *vma = vma_create(i * 5, i * 5 + 2, 0);
        assert(vma != NULL);
        insert_vma_struct(mm, vma);
    }

    list_entry_t *le = list_next(&(mm->mmap_list));

    for (i = 1; i <= step2; i++)
    {
        assert(le != &(mm->mmap_list));
        struct vma_struct *mmap = le2vma(le, list_link);
        assert(mmap->vm_start == i * 5 && mmap->vm_end == i * 5 + 2);
        le = list_next(le);
    }

    for (i = 5; i <= 5 * step2; i += 5)
    {
        struct vma_struct *vma1 = find_vma(mm, i);
        assert(vma1 != NULL);
        struct vma_struct *vma2 = find_vma(mm, i + 1);
        assert(vma2 != NULL);
        struct vma_struct *vma3 = find_vma(mm, i + 2);
        assert(vma3 == NULL);
        struct vma_struct *vma4 = find_vma(mm, i + 3);
        assert(vma4 == NULL);
        struct vma_struct *vma5 = find_vma(mm, i + 4);
        assert(vma5 == NULL);

        assert(vma1->vm_start == i && vma1->vm_end == i + 2);
        assert(vma2->vm_start == i && vma2->vm_end == i + 2);
    }

    for (i = 4; i >= 0; i--)
    {
        struct vma_struct *vma_below_5 = find_vma(mm, i);
        if (vma_below_5 != NULL)
        {
            cprintf("vma_below_5: i %x, start %x, end %x\n", i, vma_below_5->vm_start, vma_below_5->vm_end);
        }
        assert(vma_below_5 == NULL);
    }

    mm_destroy(mm);

    cprintf("check_vma_struct() succeeded!\n");
}
bool user_mem_check(struct mm_struct *mm, uintptr_t addr, size_t len, bool write)
{
    if (mm != NULL)
    {
        if (!USER_ACCESS(addr, addr + len))
        {
            return 0;
        }
        struct vma_struct *vma;
        uintptr_t start = addr, end = addr + len;
        while (start < end)
        {
            if ((vma = find_vma(mm, start)) == NULL || start < vma->vm_start)
            {
                return 0;
            }
            if (!(vma->vm_flags & ((write) ? VM_WRITE : VM_READ)))
            {
                return 0;
            }
            if (write && (vma->vm_flags & VM_STACK))
            {
                if (start < vma->vm_start + PGSIZE)
                { // check stack start & size
                    return 0;
                }
            }
            start = vma->vm_end;
        }
        return 1;
    }
    return KERN_ACCESS(addr, addr + len);
}

#ifdef LAB5_COW_CHECK
/*
 * lab5 2412819
 * Run only during vmm_init, before user processes exist.  These tests never
 * install a test pgdir or access a test user VA directly: page2kva is used for
 * observation, and copy_to_user must translate through its explicit mm.
 * PTEs and public page references are the only MM implementation state read.
 */
static struct mm_struct *
cow_check_new_mm(void)
{
    struct mm_struct *mm = mm_create();
    assert(mm != NULL);
    struct Page *root = alloc_page();
    assert(root != NULL);
    mm->pgdir = page2kva(root);
    memcpy(mm->pgdir, boot_pgdir_va, PGSIZE);
    return mm;
}

static void
cow_check_drop_mm(struct mm_struct *mm)
{
    struct Page *root = kva2page(mm->pgdir);
    exit_mmap(mm);
    /* No private user subtree may survive, including a partial get_pte. */
    for (size_t i = 0; i < NPDEENTRY; i++)
        assert(mm->pgdir[i] == boot_pgdir_va[i]);
    free_page(root);
    mm->pgdir = NULL;
    mm_destroy(mm);
}

static pte_t *
cow_check_pte(struct mm_struct *mm, uintptr_t addr)
{
    pte_t *ptep = get_pte(mm->pgdir, addr, 0);
    assert(ptep != NULL && (*ptep & PTE_V));
    return ptep;
}

static struct Page *
cow_check_page(struct mm_struct *mm, uintptr_t addr)
{
    return pte2page(*cow_check_pte(mm, addr));
}

static void
cow_check_absent(struct mm_struct *mm, uintptr_t addr)
{
    pte_t *ptep = get_pte(mm->pgdir, addr, 0);
    assert(ptep == NULL || *ptep == 0);
}

static unsigned char
cow_check_pattern(size_t offset, unsigned int seed)
{
    return (unsigned char)(offset * 37 + seed);
}

static void
cow_check_data(struct Page *page, unsigned int seed)
{
    const unsigned char *data = page2kva(page);
    for (size_t i = 0; i < PGSIZE; i++)
        assert(data[i] == cow_check_pattern(i, seed));
}

static void
cow_check_equal(struct Page *a, struct Page *b)
{
    const unsigned char *da = page2kva(a), *db = page2kva(b);
    for (size_t i = 0; i < PGSIZE; i++)
        assert(da[i] == db[i]);
}

static struct Page *
cow_check_map(struct mm_struct *mm, uintptr_t addr, uint32_t perm,
              unsigned int seed)
{
    /* Boot kernel mappings must never be shared with a test user subtree. */
    assert(boot_pgdir_va[PDX1(addr)] == 0);
    struct Page *page = alloc_page();
    assert(page != NULL);
    unsigned char *data = page2kva(page);
    for (size_t i = 0; i < PGSIZE; i++)
        data[i] = cow_check_pattern(i, seed);
    assert(page_insert(mm->pgdir, page, addr, perm) == 0);
    assert(page_ref(page) == 1);
    return page;
}

static void
cow_check_shared(struct mm_struct *a, struct mm_struct *b, uintptr_t addr,
                 bool cow, int refs)
{
    pte_t pa = *cow_check_pte(a, addr), pb = *cow_check_pte(b, addr);
    assert(PTE_ADDR(pa) == PTE_ADDR(pb));
    assert(page_ref(pte2page(pa)) == refs);
    assert((pa & (PTE_U | PTE_R)) == (PTE_U | PTE_R));
    assert((pb & (PTE_U | PTE_R)) == (PTE_U | PTE_R));
    assert((pa & (PTE_W | PTE_COW)) == (cow ? PTE_COW : 0));
    assert((pb & (PTE_W | PTE_COW)) == (cow ? PTE_COW : 0));
}

static void
cow_check_reject_fault(struct mm_struct *mm, uint32_t cause, uintptr_t addr)
{
    pte_t *ptep = get_pte(mm->pgdir, addr, 0);
    pte_t saved = ptep == NULL ? 0 : *ptep;
    struct Page *page = (saved & PTE_V) ? pte2page(saved) : NULL;
    int refs = page == NULL ? 0 : page_ref(page);
    size_t available = nr_free_pages();
    assert(do_pgfault(mm, cause, addr) != 0);
    ptep = get_pte(mm->pgdir, addr, 0);
    assert((ptep == NULL ? 0 : *ptep) == saved);
    assert(page == NULL || page_ref(page) == refs);
    assert(nr_free_pages() == available);
}

/* Case 1: VMA cloning, demand holes, distinct page-table branches, real refs. */
static void
cow_check_clone(void)
{
    const uintptr_t base = UTEXT, ro = base + 2 * PTSIZE;
    const uintptr_t remote = base + PDSIZE;
    const uintptr_t addr[] = {base, base + 2 * PGSIZE, ro, remote};
    struct mm_struct *parent = cow_check_new_mm(), *child = cow_check_new_mm();
    assert(mm_map(parent, base, 3 * PGSIZE, VM_READ | VM_WRITE, NULL) == 0);
    assert(mm_map(parent, ro, PGSIZE, VM_READ, NULL) == 0);
    assert(mm_map(parent, remote, PGSIZE, VM_READ | VM_WRITE, NULL) == 0);
    for (size_t i = 0; i < 4; i++)
        cow_check_map(parent, addr[i], PTE_U | PTE_R | (i == 2 ? 0 : PTE_W),
                      19 + i);
    assert(dup_mmap(child, parent) == 0);
    assert(child->map_count == 3 && parent->map_count == 3);
    list_entry_t *a = list_next(&parent->mmap_list);
    list_entry_t *b = list_next(&child->mmap_list);
    while (a != &parent->mmap_list)
    {
        assert(b != &child->mmap_list);
        struct vma_struct *va = le2vma(a, list_link), *vb = le2vma(b, list_link);
        assert(va != vb && va->vm_mm == parent && vb->vm_mm == child);
        assert(va->vm_start == vb->vm_start && va->vm_end == vb->vm_end);
        assert(va->vm_flags == vb->vm_flags);
        a = list_next(a);
        b = list_next(b);
    }
    assert(b == &child->mmap_list);
    for (size_t i = 0; i < 4; i++)
    {
        cow_check_shared(parent, child, addr[i], i != 2, 2);
        cow_check_data(cow_check_page(child, addr[i]), 19 + i);
    }
    cow_check_absent(parent, base + PGSIZE);
    cow_check_absent(child, base + PGSIZE);
    cow_check_absent(parent, base + 3 * PGSIZE);
    cow_check_absent(child, base + 3 * PGSIZE);
    assert(find_vma(child, base + PGSIZE) != NULL);
    assert(find_vma(child, base + 3 * PGSIZE) == NULL);
    cow_check_drop_mm(child);
    for (size_t i = 0; i < 4; i++)
        assert(page_ref(cow_check_page(parent, addr[i])) == 1);
    cow_check_drop_mm(parent);
}

/* Case 2: shared split, single-owner fast path, another fork and deep copy. */
static void
cow_check_faults(void)
{
    const uintptr_t base = UTEXT;
    struct mm_struct *parent = cow_check_new_mm(), *child = cow_check_new_mm();
    assert(mm_map(parent, base, 2 * PGSIZE, VM_READ | VM_WRITE, NULL) == 0);
    struct Page *original = cow_check_map(parent, base, PTE_U | PTE_R | PTE_W, 31);
    cow_check_map(parent, base + PGSIZE, PTE_U | PTE_R | PTE_W, 32);
    assert(dup_mmap(child, parent) == 0);
    pte_t saved_parent = *cow_check_pte(parent, base);
    size_t available = nr_free_pages();
    assert(do_pgfault(child, 15, base + 17) == 0);
    struct Page *private = cow_check_page(child, base);
    assert(private != original && page_ref(private) == 1 && page_ref(original) == 1);
    assert(nr_free_pages() + 1 == available);
    assert(*cow_check_pte(parent, base) == saved_parent);
    assert((*cow_check_pte(child, base) & (PTE_W | PTE_COW)) == PTE_W);
    cow_check_equal(original, private);
    ((unsigned char *)page2kva(private))[17] ^= 0x5a;
    cow_check_data(original, 31);
    available = nr_free_pages();
    assert(do_pgfault(parent, 15, base) == 0);
    assert(cow_check_page(parent, base) == original && page_ref(original) == 1);
    assert(nr_free_pages() == available);
    assert((*cow_check_pte(parent, base) & (PTE_W | PTE_COW)) == PTE_W);
    struct mm_struct *again = cow_check_new_mm(), *deep = cow_check_new_mm();
    assert(dup_mmap(again, child) == 0);
    cow_check_shared(child, again, base, 1, 2);
    cow_check_shared(child, again, base + PGSIZE, 1, 3);
    assert(mm_map(deep, base, 2 * PGSIZE, VM_READ | VM_WRITE, NULL) == 0);
    pte_t source[2] = {*cow_check_pte(child, base),
                       *cow_check_pte(child, base + PGSIZE)};
    assert(copy_range(deep->pgdir, child->pgdir, base, base + 2 * PGSIZE, 0) == 0);
    for (size_t i = 0; i < 2; i++)
    {
        uintptr_t addr = base + i * PGSIZE;
        struct Page *src = cow_check_page(child, addr), *dst = cow_check_page(deep, addr);
        assert(src != dst && page_ref(dst) == 1);
        assert(page_ref(src) == (i == 0 ? 2 : 3));
        assert(*cow_check_pte(child, addr) == source[i]);
        assert((*cow_check_pte(deep, addr) & (PTE_W | PTE_COW)) == PTE_W);
        cow_check_equal(src, dst);
    }
    ((unsigned char *)page2kva(cow_check_page(deep, base)))[18] ^= 0xa5;
    assert(((unsigned char *)page2kva(private))[18] == cow_check_pattern(18, 31));
    cow_check_drop_mm(deep);
    cow_check_drop_mm(again);
    cow_check_drop_mm(child);
    cow_check_data(original, 31);
    cow_check_drop_mm(parent);
}

/* Case 3: explicit-mm cross-page copies and rejected permission upgrades. */
static void
cow_check_user_copy(void)
{
    const uintptr_t base = UTEXT, ro = base + 4 * PGSIZE;
    static const unsigned char payload[] = "lab5 2412819 cross-page COW copy";
    const uintptr_t start = base + PGSIZE - 13;
    struct mm_struct *parent = cow_check_new_mm(), *child = cow_check_new_mm();
    assert(mm_map(parent, base, 2 * PGSIZE, VM_READ | VM_WRITE, NULL) == 0);
    assert(mm_map(parent, ro, PGSIZE, VM_READ, NULL) == 0);
    cow_check_map(parent, base, PTE_U | PTE_R | PTE_W, 51);
    cow_check_map(parent, base + PGSIZE, PTE_U | PTE_R | PTE_W, 52);
    cow_check_map(parent, ro, PTE_U | PTE_R, 53);
    assert(dup_mmap(child, parent) == 0);
    /* Sv39 scause 13/12 are load/instruction faults, not COW writes. */
    cow_check_reject_fault(child, 13, base);
    cow_check_reject_fault(child, 12, base);
    cow_check_shared(parent, child, base, 1, 2);
    assert(copy_to_user(child, (void *)start, payload, sizeof(payload)));
    for (size_t n = 0; n < 2; n++)
    {
        uintptr_t addr = base + n * PGSIZE;
        struct Page *p = cow_check_page(parent, addr), *c = cow_check_page(child, addr);
        assert(p != c && page_ref(p) == 1 && page_ref(c) == 1);
        assert((*cow_check_pte(child, addr) & (PTE_W | PTE_COW)) == PTE_W);
        assert((*cow_check_pte(parent, addr) & (PTE_W | PTE_COW)) == PTE_COW);
        cow_check_data(p, 51 + n);
        const unsigned char *data = page2kva(c);
        for (size_t i = 0; i < PGSIZE; i++)
        {
            uintptr_t va = addr + i;
            unsigned char expected = (va >= start && va - start < sizeof(payload))
                                         ? payload[va - start] : cow_check_pattern(i, 51 + n);
            assert(data[i] == expected);
        }
    }
    pte_t *ptep = cow_check_pte(child, ro), saved = *ptep;
    assert(!copy_to_user(child, (void *)ro, payload, sizeof(payload)));
    cow_check_reject_fault(child, 15, ro);
    assert(*ptep == saved);
    /* A software bit does not turn a read-only VMA into a writable VMA. */
    *ptep = saved | PTE_COW;
    cow_check_reject_fault(child, 15, ro);
    assert(!copy_to_user(child, (void *)ro, payload, sizeof(payload)));
    assert(*ptep == (saved | PTE_COW));
    *ptep = saved;
    cow_check_shared(parent, child, ro, 0, 2);
    cow_check_data(cow_check_page(child, ro), 53);
    /* Nor may a forged supervisor-only COW leaf grant user write access. */
    ptep = cow_check_pte(child, base);
    saved = *ptep;
    *ptep = (saved | PTE_COW) & ~(PTE_U | PTE_W);
    cow_check_reject_fault(child, 15, base);
    assert(!copy_to_user(child, (void *)base, payload, sizeof(payload)));
    assert(*ptep == ((saved | PTE_COW) & ~(PTE_U | PTE_W)));
    *ptep = saved;
    cow_check_reject_fault(child, 15, 0);
    cow_check_reject_fault(child, 15, USERTOP);
    cow_check_reject_fault(child, 15, base + 3 * PGSIZE);
    assert(!copy_to_user(child, (void *)0, payload, sizeof(payload)));
    assert(!copy_to_user(child, (void *)USERTOP, payload, sizeof(payload)));
    for (size_t n = 0; n < 2; n++)
    {
        const unsigned char *data = page2kva(cow_check_page(child, base + n * PGSIZE));
        for (size_t i = 0; i < PGSIZE; i++)
        {
            uintptr_t va = base + n * PGSIZE + i;
            unsigned char expected = (va >= start && va - start < sizeof(payload))
                                         ? payload[va - start] : cow_check_pattern(i, 51 + n);
            assert(data[i] == expected);
        }
        cow_check_data(cow_check_page(parent, base + n * PGSIZE), 51 + n);
        assert(page_ref(cow_check_page(child, base + n * PGSIZE)) == 1);
    }
    cow_check_drop_mm(child);
    cow_check_drop_mm(parent);
}

/* Held-page records live in their own payload, not in allocator list links. */
static void
cow_check_return_one(struct Page **held, size_t *count)
{
    assert(*held != NULL && *count != 0);
    struct Page *page = *held;
    *held = *(struct Page **)page2kva(page);
    (*count)--;
    free_page(page);
}

static void
cow_check_oom_source(struct mm_struct *parent, struct mm_struct *child,
                     uintptr_t base, const pte_t *source, const pte_t *child_pte)
{
    for (size_t i = 0; i < 2; i++)
    {
        uintptr_t addr = base + i * PGSIZE;
        assert(*cow_check_pte(parent, addr) == source[i]);
        assert(*cow_check_pte(child, addr) == child_pte[i]);
        cow_check_shared(parent, child, addr, 1, 2);
        cow_check_data(cow_check_page(parent, addr), 71 + i);
    }
}

/* Case 4: genuine OOM, partial intermediate tables and partial deep copies. */
static void
cow_check_oom(void)
{
    const uintptr_t base = UTEXT;
    struct mm_struct *parent = cow_check_new_mm(), *child = cow_check_new_mm();
    struct mm_struct *empty = cow_check_new_mm(), *partial = cow_check_new_mm();
    assert(mm_map(parent, base, 2 * PGSIZE, VM_READ | VM_WRITE, NULL) == 0);
    assert(mm_map(empty, base, 2 * PGSIZE, VM_READ | VM_WRITE, NULL) == 0);
    assert(mm_map(partial, base, 2 * PGSIZE, VM_READ | VM_WRITE, NULL) == 0);
    cow_check_map(parent, base, PTE_U | PTE_R | PTE_W, 71);
    cow_check_map(parent, base + PGSIZE, PTE_U | PTE_R | PTE_W, 72);
    assert(dup_mmap(child, parent) == 0);
    assert(get_pte(partial->pgdir, base, 1) != NULL);
    assert(get_pte(partial->pgdir, base + PGSIZE, 1) != NULL);
    pte_t source[2] = {*cow_check_pte(parent, base),
                       *cow_check_pte(parent, base + PGSIZE)};
    pte_t child_pte[2] = {*cow_check_pte(child, base),
                          *cow_check_pte(child, base + PGSIZE)};
    size_t available = nr_free_pages(), count = 0;
    struct Page *held = NULL, *page;
    assert(available >= 2);
    while ((page = alloc_page()) != NULL)
    {
        assert(count < available && page_ref(page) == 0);
        *(struct Page **)page2kva(page) = held;
        held = page;
        count++;
    }
    assert(count == available && nr_free_pages() == 0);
    /* No logging, VMA allocation or other unrelated allocation while empty. */
    assert(do_pgfault(child, 15, base) == -E_NO_MEM);
    assert(nr_free_pages() == 0);
    cow_check_oom_source(parent, child, base, source, child_pte);
    assert(copy_range(empty->pgdir, parent->pgdir, base, base + 2 * PGSIZE, 1) == -E_NO_MEM);
    assert(empty->pgdir[PDX1(base)] == 0);
    cow_check_oom_source(parent, child, base, source, child_pte);
    cow_check_return_one(&held, &count);
    assert(nr_free_pages() == 1);
    /* One page can create pd0, but cannot create the leaf table. */
    assert(copy_range(empty->pgdir, parent->pgdir, base, base + 2 * PGSIZE, 1) == -E_NO_MEM);
    assert(empty->pgdir[PDX1(base)] & PTE_V);
    assert(get_pte(empty->pgdir, base, 0) == NULL);
    assert(nr_free_pages() == 0);
    cow_check_oom_source(parent, child, base, source, child_pte);
    cow_check_return_one(&held, &count);
    assert(nr_free_pages() == 1);
    /* Leaf tables already exist: one deep page succeeds, the second fails. */
    assert(copy_range(partial->pgdir, parent->pgdir, base, base + 2 * PGSIZE, 0) == -E_NO_MEM);
    assert(nr_free_pages() == 0);
    struct Page *copied = cow_check_page(partial, base);
    assert(copied != cow_check_page(parent, base) && page_ref(copied) == 1);
    assert((*cow_check_pte(partial, base) & (PTE_W | PTE_COW)) == PTE_W);
    cow_check_data(copied, 71);
    cow_check_absent(partial, base + PGSIZE);
    cow_check_absent(empty, base);
    cow_check_absent(empty, base + PGSIZE);
    cow_check_oom_source(parent, child, base, source, child_pte);
    while (held != NULL)
        cow_check_return_one(&held, &count);
    assert(count == 0 && nr_free_pages() == available - 2);
    cow_check_drop_mm(partial);
    cow_check_drop_mm(empty);
    cow_check_drop_mm(child);
    cow_check_drop_mm(parent);
}

/*
 * Case 5: controlled Dirty-COW-like permission-bypass model, NOT the Linux
 * race.  Only dedicated test pages are modified, then restored.  It shows
 * why a kernel direct-map write must not replace copy_to_user validation.
 */
static void
cow_check_bypass_model(void)
{
    const uintptr_t addr = UTEXT;
    struct mm_struct *parent = cow_check_new_mm(), *child = cow_check_new_mm();
    assert(mm_map(parent, addr, PGSIZE, VM_READ, NULL) == 0);
    struct Page *page = cow_check_map(parent, addr, PTE_U | PTE_R, 91);
    assert(dup_mmap(child, parent) == 0);
    cow_check_shared(parent, child, addr, 0, 2);
    pte_t pa = *cow_check_pte(parent, addr), pb = *cow_check_pte(child, addr);
    unsigned char *direct = page2kva(page), saved = direct[17];
    unsigned char replacement = saved ^ 0xff;
    assert(!copy_to_user(child, (void *)(addr + 17), &replacement, 1));
    assert(direct[17] == saved);
    /* Intentionally wrong kernel behavior, confined to this test fixture. */
    direct[17] = replacement;
    assert(((unsigned char *)page2kva(cow_check_page(parent, addr)))[17] == replacement);
    assert(((unsigned char *)page2kva(cow_check_page(child, addr)))[17] == replacement);
    assert(*cow_check_pte(parent, addr) == pa && *cow_check_pte(child, addr) == pb);
    direct[17] = saved;
    assert(!copy_to_user(child, (void *)(addr + 17), &replacement, 1));
    assert(*cow_check_pte(parent, addr) == pa && *cow_check_pte(child, addr) == pb);
    cow_check_data(page, 91);
    cow_check_shared(parent, child, addr, 0, 2);
    cow_check_drop_mm(child);
    cow_check_drop_mm(parent);
}

static void
check_cow(void)
{
    bool intr_flag;
    local_intr_save(intr_flag);
    const size_t baseline = nr_free_pages();
    cow_check_clone();
    assert(nr_free_pages() == baseline);
    cow_check_faults();
    assert(nr_free_pages() == baseline);
    cow_check_user_copy();
    assert(nr_free_pages() == baseline);
    cow_check_oom();
    assert(nr_free_pages() == baseline);
    cow_check_bypass_model();
    assert(nr_free_pages() == baseline);
    local_intr_restore(intr_flag);
    cprintf("check_cow() succeeded!\n");
}
#endif /* LAB5_COW_CHECK */
