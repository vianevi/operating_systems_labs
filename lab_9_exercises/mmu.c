#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>

#define PT_FILE "/tmp/ex2/pagetable"

struct PTE {
    bool valid;
    int frame;
    bool dirty;
    int referenced;
    bool r;
    int counter;
    unsigned char age;
};

struct TLB_entry {
    int page, frame;
};

static struct TLB_entry *tlb;
static int tlb_size, tlb_next = 0;

static int tlb_lookup(int page)
{
    for (int i = 0; i < tlb_size; i++)
        if (tlb[i].page == page) {
            return tlb[i].frame;
        }
    return -1;
}

static void tlb_insert(int page, int frame)
{
    tlb[tlb_next] = (struct TLB_entry){page, frame };
    tlb_next = (tlb_next + 1) % tlb_size;
}

static struct PTE *pt;
static int P;
static volatile sig_atomic_t resumed = 0;

static void on_sigcont(int signum) {
    (void)signum; resumed = 1;
}


static void tlb_invalidate_stale(struct PTE *table)
{
    for (int i = 0; i < tlb_size; i++)
        if (tlb[i].page != -1 && (!table[tlb[i].page].valid || table[tlb[i].page].frame != tlb[i].frame))
            tlb[i].page = -1;
}


static void clock_tick(struct PTE *table)
{
    for (int p = 0; p < P; p++) {
        if (!table[p].valid) {
            continue;
        }

        table[p].counter += table[p].r;
        table[p].age = (unsigned char)((table[p].age >> 1) | (table[p].r << 7));
        table[p].r = false;
    }
}

static void print_page_table(void)
{
    printf("Page table\n");
    for (int p = 0; p < P; p++)
        printf("Page %d ---> valid=%d, frame=%d, dirty=%d, referenced=%d, R=%d, nfu=%d, age=%u\n", p, pt[p].valid, pt[p].frame, pt[p].dirty, pt[p].referenced, pt[p].r, pt[p].counter, pt[p].age);
}

int main(int argc, char *argv[])
{
    if (argc < 4) {
        fprintf(stderr, "Usage: %s pages refs, pager_pid\n", argv[0]);
        return 1;
    }
    P = atoi(argv[1]);
    pid_t pager = (pid_t)atoi(argv[argc - 1]);
    setvbuf(stdout, NULL, _IOLBF, 0);

    int fd = open(PT_FILE, O_RDWR);
    if (fd == -1) {
        perror(PT_FILE " start the pager");
        return 1;
    }
    size_t pt_size = (size_t)P * sizeof(struct PTE);
    pt = mmap(NULL, pt_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);

    if (pt == MAP_FAILED) {
        perror("mmap");
        return 1;
    }

    struct sigaction sa = {0};
    sa.sa_handler = on_sigcont;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGCONT, &sa, NULL);
    sigset_t block, old;
    sigemptyset(&block);
    sigaddset(&block, SIGCONT);
    sigprocmask(SIG_BLOCK, &block, &old);

    tlb_size = P / 5 > 0 ? P / 5 : 1;
    tlb = malloc((size_t)tlb_size * sizeof(struct TLB_entry));
    for (int i = 0; i < tlb_size; i++) {
        tlb[i].page = -1;
    }

    int hits = 0, misses = 0, tlb_hits = 0, tlb_misses = 0;

    printf("-------------------------\nInitialized page table\n");
    print_page_table();

    for (int i = 2; i < argc - 1; i++) {
        char mode = argv[i][0];
        int page = atoi(argv[i] + 1);

        if ((mode != 'R' && mode != 'W') || page < 0 || page >= P) {
            printf("Skipping invalid request \"%s\"\n", argv[i]);
            continue;
        }
        printf("-------------------------\n%s Request for page %d\n", mode == 'W' ? "Write" : "Read", page);

        if (tlb_lookup(page) != -1) {
            tlb_hits++;
        } else {
            tlb_misses++;
        }

        if (!pt[page].valid) {
            misses++;
            printf("It is not a valid page --> page fault\n");
            printf("Ask pager to load it from disk (SIGUSR1 signal) and wait\n");
            pt[page].referenced = getpid();
            resumed = 0;
            kill(pager, SIGUSR1);
            while (!resumed)
                sigsuspend(&old);
            printf("MMU resumed by SIGCONT signal from pager\n");
            tlb_invalidate_stale(pt);
        } else {
            hits++;
            printf("It is a valid page\n");
        }
        if (tlb_lookup(page) == -1)
            tlb_insert(page, pt[page].frame);

        pt[page].r = true;

        if (mode == 'W') {
            printf("It is a write request then set the dirty field\n");
            pt[page].dirty = true;
        }
        clock_tick(pt);
        print_page_table();
    }

    int total = hits + misses;

    printf("Done all requests.\n");
    printf("Hits = %d, misses page faults = %d, hit ratio = %.4f\n", hits, misses, total ? (double)hits / total : 0.0);
    printf("TLB size = %d, TLB misses = %d, TLB miss ratio = %.4f\n", tlb_size, tlb_misses, total ? (double)tlb_misses / total : 0.0);
    free(tlb);
    printf("MMU sends SIGUSR1 to the pager.\n");
    munmap(pt, pt_size);
    close(fd);
    kill(pager, SIGUSR1);
    printf("MMU terminates.\n");
    return 0;
}
