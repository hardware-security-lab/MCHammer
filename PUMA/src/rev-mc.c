#include <stdbool.h>
#include <time.h>
#include <stdlib.h>
#include <sched.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <assert.h>
#include <inttypes.h>
#include <string.h>
#include <glob.h>

#include <stdint.h>   // For uint64_t
#include <string.h>   // For memset
#include <unistd.h>   // For syscall, close, read
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <linux/perf_event.h> // Includes necessary perf definitions


#include <vector>
#include <functional>
#include <algorithm>
#include <bitset>  

#include "rev-mc.h"


#define BOOL_XOR(a,b) ((a) != (b))
#define O_HEADER "base,probe,time\n"
#define ALIGN_TO(X, Y) ((X) & (~((1LL<<(Y))-1LL))) // Mask out the lower Y bits
#define LS_BITMASK(X)  ((1LL<<(X))-1LL) // Mask only the lower X bits

#define SET_SIZE 40 // elements per set 
#define VALID_THRESH    0.75f
#define SET_THRESH      0.95f
#define BITSET_SIZE 256  // bitset used to exploit bitwise operations 
#define ROW_SET_CNT 5

bool verbose = false;
bool use_time = false;

// from https://stackoverflow.com/questions/1644868/define-macro-for-debug-printing-in-c
#define verbose_printerr(fmt, ...) \
	do { if (verbose) { fprintf(stderr, fmt, ##__VA_ARGS__); } } while(0)


//bool is_amd = false;
typedef std::vector<addr_tuple> set_t; 
std::vector<uint32_t> perf_types;

typedef struct {
    uint32_t *data;
    size_t size;
} U32Vector;

//-------------------------------------------
bool is_in(char* val, std::vector<char*> arr);

static long perf_event_open(struct perf_event_attr *hw_event, pid_t pid,
                            int cpu, int group_fd, unsigned long flags)
{
    return syscall(__NR_perf_event_open, hw_event, pid, cpu, group_fd, flags);
}

uint64_t ret_cnt(volatile char *a1, volatile char *a2, size_t rounds)
{
    uint64_t min_count = ~0ULL;
    for (int i = 0; i < 250; i++)
    {
        struct perf_event_attr pe;
        uint64_t count = 0;
        int fd[perf_types.size()];

        memset(&pe, 0, sizeof(pe));
        pe.size = sizeof(pe);

        if (is_amd)
            //pe.config = 0x05; // act all
            pe.config = 0x105; // act rd
        else
            pe.config = 0x26;

        for (int i = 0; i < perf_types.size(); i++)
        {
            pe.type = perf_types[i];
            fd[i] = perf_event_open(&pe, -1, 0, -1, 0);

            if (fd[i] == -1)
            {
                perror("Error opening perf_event_open");
                exit(EXIT_FAILURE);
            }
            ioctl(fd[i], PERF_EVENT_IOC_RESET, 0);
        }

        for (int i = 0; i < perf_types.size(); i++)
        {
            ioctl(fd[i], PERF_EVENT_IOC_ENABLE, 0);
        }

        for (size_t i = 0; i < rounds; i++)
        {
            lfence();
            *(a1) ;
            clflush(a1);
            lfence();
            *(a2) ;
            clflush(a2);
        }

        for (int i = 0; i < perf_types.size(); i++)
        {
            ioctl(fd[i], PERF_EVENT_IOC_DISABLE, 0);
        }

        for (int i = 0; i < perf_types.size(); i++)
        {
            uint64_t part_cnt;
            if (read(fd[i], &part_cnt, sizeof(part_cnt)) == -1)
            {
                perror("Error reading counter");
                close(fd[i]);
                exit(EXIT_FAILURE);
            }

            close(fd[i]);

            count += part_cnt;
        }
        min_count = min_count < count ? min_count : count;
    }

    return min_count;
}

uint64_t ret_lat(volatile char *a1, volatile char *a2, size_t rounds)
{
    int time_samples[rounds];
    unsigned cycles_low, cycles_high, cycles_low1, cycles_high1, prev_val;
    volatile unsigned long long *vaddr1 = (volatile unsigned long long *)a1;
    volatile unsigned long long *vaddr2 = (volatile unsigned long long *)a2;
    asm volatile("RDTSCP\n\t"
                 "mov %%edx, %0\n\t"
                 "mov %%eax, %1\n\t" : "=r"(cycles_high), "=r"(cycles_low)::"%rax", "%rbx", "%rcx", "%rdx");
    for (int i = 0; i < rounds; i++)
    {
        asm volatile("mfence");

        asm volatile("RDTSCP\n\t"
                     "mov %%edx, %0\n\t"
                     "mov %%eax, %1\n\t" : "=r"(cycles_high1), "=r"(cycles_low1)::"%rax", "%rbx", "%rcx", "%rdx");

        {
            *(vaddr1);
            *(vaddr2);
        }
        asm volatile("mfence");

        asm volatile("RDTSCP\n\t"
                     "mov %%edx, %0\n\t"
                     "mov %%eax, %1\n\t" : "=r"(cycles_high), "=r"(cycles_low)::"%rax", "%rbx", "%rcx", "%rdx");

        asm volatile("clflushopt (%0)" : : "r"(vaddr1) : "memory");
        asm volatile("clflushopt (%0)" : : "r"(vaddr2) : "memory");
        time_samples[i] = cycles_low - cycles_low1;
    }

    std::sort(time_samples, time_samples + (sizeof(time_samples) / sizeof(time_samples[0])));


    return time_samples[rounds / 2];
}


uint64_t time_tuple(volatile char *a1, volatile char *a2, size_t rounds)
{
    if (use_time) return ret_lat(a1,a2,10000);
    return ret_cnt(a1, a2, rounds);
}

//----------------------------------------------------------
char* get_rnd_addr(char* base, size_t m_size, size_t align) {
        return (char*) ALIGN_TO((uint64_t) base, (uint64_t) align) + ALIGN_TO(rand() % m_size, (uint64_t) align);
}



//----------------------------------------------------------
uint64_t get_pfn(uint64_t entry) {
    return ((entry) & 0x3fffffffffffff);
}

//----------------------------------------------------------
uint64_t get_phys_addr(uint64_t v_addr) 
{
    uint64_t entry; 
    uint64_t offset = (v_addr/4096) * sizeof(entry);
    uint64_t pfn; 
    int fd = open("/proc/self/pagemap", O_RDONLY);
    assert(fd >= 0);
    int bytes_read = pread(fd, &entry, sizeof(entry), offset);
    close(fd);
    assert(bytes_read == 8);

    if (!(entry & (1ULL << 63))) {
        fprintf(stderr, "ERROR!!! Addr: 0x%lx \n", v_addr);
        assert(false);
    }
    pfn = get_pfn(entry);
    assert(pfn != 0);
    return (pfn*4096) | (v_addr & 4095); 
}


//----------------------------------------------------------
addr_tuple gen_addr_tuple(char* v_addr) {
    return (addr_tuple) { v_addr, get_phys_addr((uint64_t) v_addr)};
}


size_t init_key(int num_bits, bool inv = false) {
    size_t key = 0ULL;
    if (inv) {
        for (int cnt = 0; cnt < num_bits; cnt++)
        {
            key ^= (1 << (cnt));
        }
        return key;
    }
    for (int cnt = 0; cnt < num_bits; cnt++) {
        key ^= (1 << ((MAX_BIT)-cnt));
    }
    return key;
}

size_t next_key(size_t cur_key, bool inv = false) {
    if (inv)
    {
        {
            size_t lowest_bit = cur_key & -cur_key;
            size_t left_bit = cur_key + lowest_bit;
            return (((cur_key ^ left_bit) >> 2) / lowest_bit) | left_bit;
        }
    }
    int lo_1 = 0;
    while (((cur_key >> lo_1) & 1UL) == 1) {
        lo_1++;
    }

    int hi_1 = lo_1 + 1;
    while ((((cur_key >> hi_1) & 1UL) == 0) & (hi_1 < 30)) {
        hi_1++;
    }
    if (hi_1 == 30) return 0;

    size_t next_key = cur_key ^ (1 << hi_1) ^ (1 << (hi_1 - 1));
    if (lo_1 > 0) {
        next_key ^= ((1 << lo_1) - 1);
        
        for (int i = 0; i < lo_1; i++) {
            next_key ^= (1 << (hi_1 - i - 2));
        }
    }

    return next_key;
}

void get_perf_types () {
    glob_t glob_result;

    const char* pattern = is_amd? "/sys/devices/amd_umc_*/type": "/sys/devices/uncore_imc_?/type";

    if (glob(pattern, 0, NULL, &glob_result) == 0) {

        for (size_t i = 0; i < glob_result.gl_pathc; i++) {
            FILE *f = fopen(glob_result.gl_pathv[i], "r");
            if (f) {
                uint32_t val;
                if (fscanf(f, "%u", &val) == 1) {
                    perf_types.push_back(val);
                }
                fclose(f);
            }
        }
    }
    if (perf_types.size() == 0)
    {
        fprintf(stderr, "ERROR - Memory controller PMU not found. Please load.\n");
        assert(false);
    }

        globfree(&glob_result);
}


void huge_2row(size_t bk_bit_cnt, size_t col_bit_cnt, size_t rounds, size_t m_size, char *o_file, uint64_t flags, bool time_f)
{
    verbose = flags & F_VERBOSE;
    if (time_f) use_time = true;
    verbose_printerr("is_amd: %s\n", is_amd ? "True" : "False");

    get_perf_types();

    verbose_printerr("Found %zu UMC types:\n", perf_types.size());
    for (size_t i = 0; i < perf_types.size(); i++) {
        verbose_printerr("UMC [%zu]: %u\n", i, perf_types[i]);
    }

    int o_fd = 0;

    std::vector<uint64_t> row_bits;
    std::vector<uint64_t> col_bits;
    uint64_t skip_bits = 0ULL;

    if (flags & F_EXPORT)
    {
        if (o_file == NULL)
        {
            fprintf(stderr, "[ERROR] - Missing export file name\n");
            exit(1);
        }
        if ((o_fd = open(o_file, O_CREAT | O_RDWR)) == -1)
        {
            perror("[ERROR] - Unable to create export file");
            exit(1);
        }
        dprintf(o_fd, O_HEADER);
    }

    mem_buff_t mem = {
        .buffer = NULL,
        .size = m_size,
        .flags = flags,
    };

    alloc_1GB(&mem);

    size_t init_addr = (size_t)mem.buffer;
    addr_tuple memstart = gen_addr_tuple((char *)init_addr);
    size_t end_addr = (size_t)mem.buffer + (1 << 30);
    uint64_t base_time = time_tuple((volatile char *)memstart.v_addr, (volatile char *)((uint64_t)memstart.v_addr ^ 1ULL), rounds);
 
    uint64_t threshold = base_time + 90;
    uint64_t conf_time = 0;

    // Get the min. number of bits that creates a row buffer conflict
    uint64_t key = 0ULL;
    std::vector<uint64_t> keys;
    std::vector<uint64_t> time;
    std::vector<uint64_t> keybits;
    {
        verbose_printerr("[LOG] - Find init row conflict Addr: \n");
        verbose_printerr("base_time: %lu\n", base_time);

        uint64_t time_min = 0;

        {
            key = init_key(1);
            while (key != 0)
            {
                size_t idx_addr = init_addr ^ key;

                time_min = time_tuple((volatile char *)init_addr, (volatile char *)idx_addr, rounds);
                verbose_printerr("key: %lx Conflict: %lu\n", key, time_min);

                if (time_min > threshold)
                {
                    keys.push_back(key);
                    time.push_back(time_min);

                    for (uint64_t i = 0; i < MAX_BIT; i++) {
                        if (key & (1ULL << i)) {
                            row_bits.push_back(i);
                        }
                    }
                }
                key = next_key(key);
            }
        }
        if (keys.size() == 1)
            goto found_key;

        for (int num_bits = 2; num_bits <= 5; num_bits++)
        {
            key = init_key(num_bits);
            while (key != 0)
            {
                size_t idx_addr = init_addr ^ key;

                time_min = time_tuple((volatile char *)init_addr, (volatile char *)idx_addr, rounds);
                verbose_printerr("key: %lx Conflict: %lu\n", key, time_min);

                if (time_min > threshold)
                {
                    keys.push_back(key);
                    time.push_back(time_min);
                    key = key >> 1;
                    if (keys.size() == 1)
                        goto found_key;
                }

                key = next_key(key);
            }
        }
    found_key:
        key = keys[0];
        conf_time = time_min;
        printf("Got Init key: 0x%lx time: %lu ", key, time[0]);

        for (int i = 0; i < keys.size(); i++) {
        for (int j = 0; j < 30; j++)
        {
            if (((keys[i] >> j) & 1ULL) == 1)
            {
                printf("%d ", j);
                if (i == 0)
                    keybits.push_back(j);
            }
        }
        printf("\n");
        }
    }
    printf("\n");

    ////// Flip 1bit, creates sets that affects the same bk bit
    std::vector<uint64_t> bk_chg_bits;
    volatile char *baseline = (volatile char *)(init_addr ^ key);

    uint64_t min_time = ~0ULL;
    for (int i = 0; i < 10; i++) {
        uint64_t new_time = time_tuple((volatile char*) init_addr, baseline, rounds);
        min_time = min_time < new_time? min_time: new_time;
    }
    threshold = (min_time * 9) / 10 + (base_time) /10;

    {
        verbose_printerr("[LOG] - Test other bits against key: \n");
        verbose_printerr("Base_time: %lu Conf_time: %lu Threshold: %lu diff: %f\n", base_time, conf_time, threshold, ((float)conf_time/(float)base_time));

        for (int shift = 0; shift < 30; shift++)
        {
            bool is_key = false;
            for (uint64_t i : keybits)
            {
                if (shift == i)
                    is_key = true;
            }
            if (is_key & flags & F_VERBOSE){
                printf("Skip %d\n", shift);
                continue;
            }

            volatile char *shift_addr = (volatile char *)(init_addr ^ (1 << shift));

            uint64_t time_min = time_tuple(baseline, shift_addr, rounds);

            verbose_printerr("bit %d, time %lu\n", shift, time_min);

            if (time_min < threshold)
            {
                bk_chg_bits.push_back(shift);
            }
            else
            {
                col_bits.push_back(shift);
            }
        }

        for (uint64_t keybit : keybits) {
            bk_chg_bits.push_back(keybit);
        }

        verbose_printerr("Bank changing bits: ");
        for (uint64_t i : bk_chg_bits)
        {
            verbose_printerr("%lu ", i);
        }
        verbose_printerr("\nCol Only bits: ");
        for (uint64_t i : col_bits)
        {
            verbose_printerr("%lu ", i);
            skip_bits ^= (1ULL<<i);
        }
        verbose_printerr(" Tot. %ld \n", col_bits.size());
    }
    verbose_printerr("\n");

    // Pick 2 bits, creates sets of bits that affect the same bits
    // Can probably be iterative with the 3+ code, but left as is.

    std::vector<std::vector<uint64_t>> bank_func;
    int num_bk_sets = 0;
    {
        uint64_t bit_flag = 0ULL;
        int idx_hi = -1;
        for (int lo = 0; lo < bk_chg_bits.size(); lo++)
        {
            if ((bit_flag & (1 << bk_chg_bits[lo])) != 0)
                continue;
            uint64_t bit_lo = bk_chg_bits[lo];
            std::vector<uint64_t> new_func;
            new_func.push_back(bit_lo);
            bank_func.push_back(new_func);
            bit_flag |= (1 << bit_lo);

            for (int hi = lo + 1; hi < bk_chg_bits.size(); hi++)
            {
                if ((bit_flag & (1 << bk_chg_bits[hi])) != 0)
                {
                    continue;
                }
                uint64_t bit_hi = bk_chg_bits[hi];
                volatile char *shift_addr = (volatile char *)(init_addr ^ (1 << bit_lo) ^ (1 << bit_hi));
                uint64_t time_min = time_tuple(baseline, shift_addr, rounds);

                if (time_min > threshold)
                {
                    verbose_printerr("Over thresh, bit %lu, %lu: %lu/%lu \n", bit_lo, bit_hi, time_min, threshold);
                    bit_flag |= (1 << bk_chg_bits[hi]);
                    bank_func[num_bk_sets].push_back(bit_hi);
                    if (hi == bk_chg_bits.size() - 1)
                    {
                        idx_hi = num_bk_sets;
                    }
                }
            }
            num_bk_sets++;
        }
    }
    uint64_t test_bits = 0ULL;
    uint64_t new_key = 0ULL;
    verbose_printerr("Bank_func after 2 bit test: \n");
    for (int i = 0; i < bank_func.size(); i++)
    {
        verbose_printerr("%d: ", i);
        for (int j = 0; j < bank_func[i].size(); j++)
        {
            if (j!=0) {
                skip_bits ^= (1ULL << bank_func[i][j]);
            }
            else {
                test_bits ^= (1ULL << bank_func[i][j]);
            }
            verbose_printerr("%lu ", bank_func[i][j]);
        }
        verbose_printerr("\n");
        
    }
    verbose_printerr("\n");
    ////////////////
    verbose_printerr("Skips: ");
    for (uint64_t i = 0; i <= MAX_BIT; i++) {
        if (skip_bits & (1ULL << i))
        verbose_printerr(" %lu", i);
    }
    verbose_printerr("\n");
    verbose_printerr("Test: ");
    for (uint64_t i = 0; i <= MAX_BIT; i++) {
        if (test_bits & (1ULL << i))
            verbose_printerr(" %lu", i);
    }
    verbose_printerr("\n");
    assert((skip_bits & test_bits) == 0);
    verbose_printerr("\n");

    if (bank_func.size() > bk_bit_cnt)
    {
        verbose_printerr("3+ bits permute: \n");
        uint64_t time_min = 0;
        std::vector<uint64_t> new_keys;
        for (int num_bits = 3; num_bits <= bank_func.size(); num_bits++)
        {
            key = init_key(num_bits, true);
            uint64_t end = init_key(num_bits, false);
            while (key <= end)
            {

                if (key & skip_bits)
                    goto skip;
                {
                    size_t idx_addr = init_addr ^ key;

                    time_min = time_tuple((volatile char *)baseline, (volatile char *)idx_addr, rounds);

                    if (time_min > threshold)
                    {
                        new_keys.push_back(key);

                        verbose_printerr("%lu %2ld: 0x%09lx, bit ", time_min, new_keys.size(), key);
                        std::vector<uint64_t> tmp;
                        for (uint64_t j = 0; j < 30; j++)
                        {
                            if (((key >> j) & 1ULL) == 1)
                            {
                                verbose_printerr("%lu ", j);
                                tmp.push_back(j);
                            }
                        }
                        verbose_printerr("\n");

                        int from = -1;
                        for (int i = 0; i < bank_func.size(); i++)
                        {
                            if (bank_func[i][0] == tmp[tmp.size() - 1])
                            {
                                from = i;
                                break;
                            }
                        }
                        if (from == -1)
                        {
                            fprintf(stderr, "Merge idx search eror!!!\n");
                            assert(false);
                        }
                        verbose_printerr("Merging Func %d to ", from);
                        for (int i = 0; i < tmp.size() - 1; i++)
                        {
                            int to = -1;
                            for (int j = 0; j < bank_func.size(); j++)
                            {
                                if (bank_func[j][0] == tmp[i])
                                {
                                    to = j;
                                    break;
                                }
                            }
                            verbose_printerr("%d ", to);

                            for (int j = 0; j < bank_func[from].size(); j++)
                            {
                                bank_func[to].push_back(bank_func[from][j]);
                            }
                        }
                        verbose_printerr("\n");
                        skip_bits ^= (1ULL << tmp[tmp.size() - 1]);
                        test_bits ^= (1ULL << tmp[tmp.size() - 1]);
                        bank_func.erase(bank_func.begin() + from);
                    }
                }
            skip:
                key = next_key(key, true);
            }

            if (verbose)
            {
                printf("\n");
                verbose_printerr("Bank_func after %d bit test: \n", num_bits);
                for (int i = 0; i < bank_func.size(); i++)
                {
                    std::sort(bank_func[i].begin(), bank_func[i].end());
                    printf("%d: ", i);
                    for (int j = 0; j < bank_func[i].size(); j++)
                    {
                        printf("%lu ", bank_func[i][j]);
                    }
                    printf("\n");
                }
            }

            if (bank_func.size() == bk_bit_cnt) break;
        }
    }
    printf("\n");

    uint64_t used_bits = 0ULL;
    for (int i = 0; i < col_bits.size(); i++) {
        used_bits ^= (1ULL << col_bits[i]);
    }
    for (int i = 0; i < row_bits.size(); i++) {
        used_bits ^= (1ULL << row_bits[i]);
    }
    for (int i = 0; i < bank_func.size(); i++) {
        used_bits ^= (1ULL << bank_func[i][0]);
    }

    for (uint64_t bit = 0; bit <= MAX_BIT; bit++) {
        if ((1ULL << bit) & used_bits)
            continue;

        if (col_bits.size() < col_bit_cnt) {
            col_bits.push_back(bit);
        }
        else {
            row_bits.push_back(bit);
        }
        used_bits ^= (1ULL << bit);
    }
    

    printf("Bank Func: \n");
    for (int i = 0; i < bank_func.size(); i++)
    {
        uint64_t func = 0ULL;
        std::sort(bank_func[i].begin(), bank_func[i].end());
        printf("%d: ", i);
        for (int j = 0; j < bank_func[i].size(); j++)
        {
            func ^= (1ULL << bank_func[i][j]);
        }
        printf(" 0x%08lx ", func);
        for (int j = 0; j < bank_func[i].size(); j++)
        {
            printf("%2lu ", bank_func[i][j]);
            func ^= bank_func[i][j];
        }
        printf("\n");
    }
    printf("\n");

    printf("Row bits: \n");
    uint64_t mask = 0ULL;
    for (int j = 0; j < row_bits.size(); j++)
    {
        mask ^= (1ULL << row_bits[j]);
    }
    printf(" 0x%08lx ", mask);

    for (int i = 0; i < row_bits.size(); i++)
    {
        printf(" %ld", row_bits[i]);
    }
    printf("\n");
    printf("\n");
    mask = 0;
    printf("Col bits: \n");
    for (int j = 0; j < col_bits.size(); j++)
    {
        mask ^= (1ULL << col_bits[j]);
    }
    printf(" 0x%08lx ", mask);

    for (int i = 0; i < col_bits.size(); i++)
    {
        printf(" %ld", col_bits[i]);
    }
    printf("\n");

    free_buffer(&mem);
    exit(1);
}

void bit_test(int size, int* bits, int rounds, uint64_t flags, bool forever, bool time_f) {
    verbose = flags & F_VERBOSE;
    if (time_f) use_time = true;

    verbose_printerr("is_amd: %s \n", is_amd? "True": "False");

    get_perf_types();

    mem_buff_t mem = {
        .buffer = NULL,
        .size = (1 << 30),
        .flags = flags,
    };

    alloc_1GB(&mem);

    uintptr_t base = (uintptr_t)mem.buffer;
    uintptr_t test = base;
    for (int i = 0; i < size; i++) {
        test ^= (1ULL << bits[i]);
    }
    volatile char* a1 = (volatile char*) base;
    volatile char* a2 = (volatile char*) test;
    printf("Testing 0x%08lx / 0x%08lx\n", (uint64_t) a1, (uint64_t) a2);

    if (forever)
    {
        while (true)
        {
            lfence();
            *a1;
            *a2;
            clflush(a1);
            clflush(a2);
        }
    }
    else
    {
        printf("Time: %lu\n", time_tuple(a1, a2, rounds));
        exit(0);
    }
}

