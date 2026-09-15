#include <iostream>
#include <fstream>
#include <immintrin.h>
#include <random>
#include <algorithm>
#include <bitset>

#include <stdio.h>
#include <unistd.h>
#include <inttypes.h>
#include <utility>
#include <linux/kernel-page-flags.h>
#include <fcntl.h>

#include <bits/stdc++.h>
#include <sched.h>
#include <sys/resource.h>

#include <sys/mman.h>

#include "Hist.h"
#include "Mapping.h"
#include "Params.h"

#include <getopt.h>

std::set<Mapping> found_flips;

class RunConfig {
    public:
    uint64_t data = 0;
    uint64_t rounds = 800000;
    int tar_bk = 0;
    int tar_row = 154;

    int num_banks = 1;
    int press_stride = 21;
    int dummy_stride = 23;

    int press_rows = 2;
    int press_acts = 1;
    int press_offset = 0;
    int press_rds = 3;
    int col_stride = 0;
    int dummy_rows = 18;
    int dummy_acts = 4;

    int max_dummy = 2;
    int max_dummy_acts = 2;

    int num_flush_group = 1;

    bool sync = true;
    int ref_iters = 1;
    int nops = 1;
    int arr_nops = 0;
    bool grouped_dummy = false;

    int fence_stret = 0;

    std::string ret_str() {
        std::string ret_str;
        ret_str += "/" + std::to_string(dummy_rows);
        ret_str += "/" + std::to_string(dummy_acts);
        ret_str += "/" + std::to_string(dummy_stride);
        ret_str += "/" + std::to_string(press_acts);
        ret_str += "/" + std::to_string(press_rds);
        ret_str += "/" + std::to_string(press_rows);
        ret_str += "/" + std::to_string(press_offset);
        ret_str += "/" + std::to_string(fence_stret);
        ret_str += "/" + std::to_string(nops);
        return ret_str;
    }

    friend bool operator<(const RunConfig& lhs, const Mapping& rhs);
};
std::set<RunConfig> failed_configs;
std::set<RunConfig> success_configs;

class MCConfig {
    public:
    uint64_t data = 0;
    uint64_t rounds = 80000;

    bool verbose = true;

    int tar_bk = 0;
    int tar_row = 154;

    int pattern_iters = 1;
    int offset = 0;

    int num_banks = 1;
    int bk_stride = 0;
    int col_stride = 0;

    int refRows = 1;
    int refAccs = 1;
    int refActs = 10;

    
    int actsPerIter = 280;
    int aggRows = 8;
    int aggActs = 4;
    int aggRd = 1;
    int aggInv = 0;
    int nops = 0;

    int dumRows = 32;
    int hgDumIter = 1;
    int hgDumActs = 1;

    int ref_iters = 1;
    int actsPerSync = 72;
    int syncRows = 2;
    int syncActs = 2;
    int syncRem = 72;

    bool trrTest = false;
    int trrOffset  =  0;
    int trrActs  =  1;
    int trrRows = 3; 


    std::string get_tar() {
        std::string ret_str;
        ret_str += "bk" + std::to_string(tar_bk);
        ret_str += (".r" + std::to_string(tar_row + 4));
        return ret_str;
    }

    std::string ret_str(bool verbose) {
        std::string ret_str;
        std::stringstream dat;
        dat << std::hex << (data&0xf) << std::dec;

        if (verbose)
        {
            ret_str += (" data: " + dat.str());
            //ret_str += (" rds: " + std::to_string(rounds));
            ret_str += (" bks: " + std::to_string(num_banks));
            ret_str += (" bkStr: " + std::to_string(bk_stride));
            ret_str += (" colstr: " + std::to_string(col_stride));
            ret_str += (" patIter: " + std::to_string(pattern_iters));
            ret_str += (" actpIter: " + std::to_string(actsPerIter));
            ret_str += (" offset: " + std::to_string(offset));
            ret_str += (" refRows: " + std::to_string(refRows));
            ret_str += (" refAccs: " + std::to_string(refAccs));
            ret_str += (" refActs: " + std::to_string(refActs));
            ret_str += (" refIter: " + std::to_string(ref_iters));
            ret_str += (" aggRows: " + std::to_string(aggRows));
            ret_str += (" aggActs: " + std::to_string(aggActs));
            ret_str += (" aggRd: " + std::to_string(aggRd));
            ret_str += (" dumRows: " + std::to_string(dumRows));
            ret_str += (" rounds: " + std::to_string(rounds));
            ret_str += (" nops: " + std::to_string(nops));
        }
        else
        {
            ret_str += dat.str();
            ret_str += ("/" + std::to_string(rounds));
            ret_str += ("/" + std::to_string(num_banks));
            ret_str += ("/" + std::to_string(bk_stride));
            ret_str += ("/" + std::to_string(col_stride));
            ret_str += ("/" + std::to_string(pattern_iters));
            ret_str += ("/" + std::to_string(actsPerIter));
            ret_str += ("/" + std::to_string(offset));
            ret_str += ("/" + std::to_string(refRows));
            ret_str += ("/" + std::to_string(refAccs));
            ret_str += ("/" + std::to_string(refActs));
            ret_str += ("/" + std::to_string(ref_iters));
            ret_str += ("/" + std::to_string(aggRows));
            ret_str += ("/" + std::to_string(aggActs));
            ret_str += ("/" + std::to_string(aggRd));
            ret_str += ("/" + std::to_string(dumRows));
            ret_str += ("/" + std::to_string(nops));
        }

        return ret_str;
    } 
};

void write_to_row(Mapping &inp, unsigned long long data);

std::vector<unsigned long long> record;

uintptr_t mem_base;

static inline __attribute__ ((always_inline))
int64_t get_timestamp_sec() {
  return std::chrono::duration_cast<std::chrono::seconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();
}

static inline __attribute__ ((always_inline))
int64_t get_timestamp_us() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();
}

static inline __attribute__ ((always_inline))
int64_t get_timestamp_ns() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();
}


static inline __attribute__ ((always_inline))
void clflush(volatile void *p)
{
	asm volatile ("clflush (%0)\n"::"r" (p):"memory");
}

static inline __attribute__ ((always_inline))
void clflushopt(volatile void *p)
{
#ifdef DDR3
	asm volatile ("clflush (%0)\n"::"r" (p):"memory");
#else
	asm volatile ("clflushopt (%0)\n"::"r" (p):"memory");
#endif
}


static inline __attribute__ ((always_inline))
void cpuid()
{
	asm volatile ("cpuid":::"rax", "rbx", "rcx", "rdx");
}

static inline __attribute__ ((always_inline))
void mfence()
{
	asm volatile ("mfence":::"memory");
}

static inline __attribute__ ((always_inline))
void sfence()
{
	asm volatile ("sfence":::"memory");
}

static inline __attribute__ ((always_inline))
void lfence()
{ asm volatile ("lfence":::"memory");
}

static inline __attribute__ ((always_inline))
uint64_t rdtscp(void)
{
	uint64_t lo, hi;
	asm volatile ("rdtscp\n":"=a" (lo), "=d"(hi)
		      ::"%rcx");
	return (hi << 32) | lo;
}

static inline __attribute__ ((always_inline))
uint64_t rdtsc(void)
{
	uint64_t lo, hi;
	asm volatile ("rdtsc\n":"=a" (lo), "=d"(hi)
		      ::"%rcx");
	return (hi << 32) | lo;
}

static inline __attribute__ ((always_inline))
uint64_t realtime_now()
{
	struct timespec now_ts;
	clock_gettime(CLOCK_MONOTONIC, &now_ts);
	return TIMESPEC_NSEC(&now_ts);
}

void dump_record(std::string fn)
{
    // dump all record entries to binary file
    std::ofstream ofs(fn, std::ios::binary);
    for (auto &r : record)
        ofs.write((char *)&r, sizeof(r));
}

std::mt19937 rng;

void report_time(struct timespec start, struct timespec end, int rounds) {
        uint64_t time_ns = ((end.tv_sec - start.tv_sec) * 1000000000 + (end.tv_nsec - start.tv_nsec));
        std::cerr << " | " << std::dec << ((end.tv_sec - start.tv_sec) * 1000000000 + (end.tv_nsec - start.tv_nsec)) / rounds << "ns/iter, " << (time_ns / 1000) << "us";
        std::cout << " | " << std::dec << ((end.tv_sec - start.tv_sec) * 1000000000 + (end.tv_nsec - start.tv_nsec)) / rounds << "ns";
}

uintptr_t generate_random_address(uintptr_t arr, std::uniform_int_distribution<unsigned> &dist)
{
    int row_offset = dist(rng);
    return arr + row_offset * (ROW_SIZE);
}

int check_bit_flips(Mapping &victim, unsigned long long victim_data)
{
    int no_bit_flips = 0;
    int prev_no = no_bit_flips;
    for (int i = 0 ; i < ROW_SIZE/sizeof(unsigned long long) ; i++)
    {
        asm volatile("clflushopt (%0)" : : "r" ((unsigned long long*) victim.to_virt()) : "memory");
        unsigned long long tmp = (*(unsigned long long*) victim.to_virt()) ^ victim_data;
        no_bit_flips += __builtin_popcountll( tmp );
        if (no_bit_flips > prev_no) {
            std::cerr << std::endl << "GOT FLIP!!! @" << victim.ret_str() << " "  << std::hex << tmp << std::dec;
            std::cout << " FLIP@" << victim.ret_str() << " "  << std::hex << std::setfill('0') << std::setw(16) << tmp << std::dec;
            prev_no = no_bit_flips;
        }
        victim.increment_column_dw();
    }
    victim.reset_column();
    return no_bit_flips;
}

int check_row(Mapping &victim, unsigned long long victim_data)
{
    int no_bit_flips = 0;
    int prev_no = no_bit_flips;
    for (int i = 0 ; i < ROW_SIZE/sizeof(unsigned long long) ; i++)
    {
        asm volatile("clflushopt (%0)" : : "r" ((unsigned long long*) victim.to_virt()) : "memory");
        unsigned long long tmp = (*(unsigned long long*) victim.to_virt()) ^ victim_data;
        no_bit_flips += __builtin_popcountll( tmp );
        if (no_bit_flips > prev_no) {
            std::cerr << std::endl << "GOT FLIP!!! @" << victim.ret_str() << " "  << std::hex << tmp << std::dec;
            std::cout << " " << std::dec << (victim.get_row());
            prev_no = no_bit_flips;
            victim.reset_column();
            return 1;
        }
        victim.increment_column_dw();
    }
    victim.reset_column();
    return 0;
}

int check_range(uintptr_t start, uintptr_t end, unsigned long long victim_data, bool verbose)
{
    int no_bit_flips = 0;
    int tot_flips = 0;
    uintptr_t index = start;
    Mapping mflipped;

    //Mapping record[100];
    if (verbose)
        std::cout << " |";

    while (index < end)
    {
        asm volatile("clflushopt (%0)" : : "r" ((unsigned long long*) index) : "memory");
        unsigned long long tmp = (*(unsigned long long*) index) ^ victim_data;
        //std::cout << std::hex << (*(unsigned long long*) victim.to_virt()) << std::dec << std::endl;
        no_bit_flips = __builtin_popcountll( tmp );
        tot_flips += no_bit_flips;

        if (no_bit_flips > 0) {
            mflipped.decode_new_address(index);

            if (found_flips.count(mflipped) == 0) {
                found_flips.insert(mflipped);
            }

            bool new_row = true;
            
            if (new_row)
            {

                if (verbose)
                {
                    std::cerr << std::endl
                              << "GOT FLIP!!! @" << mflipped.ret_str() << " " << std::hex << tmp << std::dec;
                    std::cout << " " << (mflipped.ret_str());
                    ;
                }
            }
        }
        index += 64;
    }

    return tot_flips;
}


void write_to_row(Mapping &inp, unsigned long long data)
{
    Mapping row = Mapping(inp);
    row.reset_column();
    for (int i = 0 ; i < ROW_SIZE/sizeof(unsigned long long) ; i++)
    {
        *((unsigned long long*) row.to_virt()) = data;
        // clflush the victim
        asm volatile("clflushopt (%0)" : : "r" ((unsigned long long*) row.to_virt()) : "memory");
        row.increment_column_dw();
    }
    row.reset_column();
}


__attribute__((optimize("unroll-loops")))
int do_trrespass(uint64_t data, int tar_bank, int tar_row, int no_dummies, int no_dummy_acts, int num_banks)
{
    std::cerr << std::setw(20) << std::left << std::setfill(' ') << "TRResspass";
    std::cout << std::setw(20) << std::left << std::setfill(' ') << "TRResspass"; 
    std::cout << "| 0x" << std::hex << (data & 0xf) << "/" << std::dec << no_dummies << "/" << no_dummy_acts << "/" << num_banks;
    int iteration_per_victim = 8205*100; 

    // initialize mt PRNG
    rng.seed(1337); 
    int no_of_rows = (1ULL << 30)/ROW_SIZE; 

    int tot_dummies = no_dummies * num_banks;
    int tot_acts = tot_dummies * no_dummy_acts;

    // addressing for victim, aggressor, and dummy rows
    Mapping base_mapping;
    Mapping victim;
    Mapping dummy_rows[no_dummies];

    int tmp = 0;

    base_mapping.decode_new_address(mem_base);
    base_mapping.reset_column();


    struct timespec tglob1, tglob2;

    victim = Mapping(base_mapping);
    for (int j = 0; j < tar_row; j++)
        victim.increment_row();
    victim.set_bank(tar_bank);

    // find aggressor rows, the ones that are adjacent to victim row
    // report the victim & aggressor rows being tested.

    // assign somehow nearby rows to dummy row addresses
    for (int j = 0; j < no_dummies; j++)
    {
        Mapping tmp = Mapping(victim);
        tmp.decrement_row();
        
        for (int k = 0; k < j; k++) {
            tmp.increment_row();
            //tmp.increment_row();
        }
        dummy_rows[j] = tmp;
    }

    std::cout << "|";
    std::cout << " aStr." << dummy_rows[0].ret_str(PRINT_BANK ^ PRINT_ROW);
    std::cout << " aEnd." << dummy_rows[no_dummies - 1].ret_str(PRINT_BANK ^ PRINT_ROW);
    std::cout << "| " << std::hex << "v.0x" << victim.to_virt() << "/p.0x" << get_physaddr(victim.to_virt());



    // initialize the victim and surrounding rows with the checkerboard pattern
    int traverse_size = ROW_TRAVERSE_SIZE / 2;

    volatile unsigned long long *dummy_a[no_dummy_acts * tot_dummies];

    //uintptr_t search_size = (1<<25);
    uintptr_t search_size = (1<<22);
    uintptr_t search_base = dummy_rows[0].to_virt() - (search_size / 2);
    uintptr_t search_end = dummy_rows[no_dummies - 1].to_virt() + (search_size / 2);

    memset((void *)search_base, data, search_end - search_base);
    {
        uintptr_t idx = search_base;

        while (idx < search_end)
        {
            clflushopt((volatile void *)idx);
            idx += 64;
        }
    }
    
    // dummy_a stores pointers to dummy rows
    for (int j = 0; j < no_dummy_acts ; j++)
    {
        //std::cout << j << ": ";
        for (int k = 0; k < no_dummies; k++)
        {
            for (int l = 0; l < num_banks; l++)
            {
                dummy_rows[k].set_bank((tar_bank + (l * 32)) % NUM_BANKS);

                //std::cout << dummy_rows[k].ret_str() << " ";

                write_to_row(dummy_rows[k], ~data); 
                dummy_a[j * tot_dummies + k * num_banks + l] = (volatile unsigned long long *)(dummy_rows[k].to_virt());
            }
            for (int m = 0; m < 8; m++) {
                dummy_rows[k].increment_column_cb();
            }
        }
        //std::cout << std::endl;
    }
    //std::cout << std::endl;

    for (int k = 0; k < no_dummies; k++)
        dummy_rows[k].reset_column();

    if (true)
    {
        Mapping tmp;
        std::cout << std::endl << "Dummy addrs: ";
        for (int j = 0; j < tot_dummies * no_dummy_acts; j++)
        {
            if ((j % tot_dummies) == 0)
                std::cout << std::endl;

            tmp.decode_new_address((uintptr_t) dummy_a[j]);
            std::cout << tmp.ret_str() << " ";
        }
        std::cout << std::endl;
    }

    unsigned cycles_low, cycles_high, cycles_low1, cycles_high1;
    unsigned gl_cycles_low, gl_cycles_high, gl_cycles_low1, gl_cycles_high1;
    struct timespec t1, t2;
    unsigned cycles_total = 0;

    // warmup the record vector
    record.clear();
    for (int j = 0; j < iteration_per_victim; j++)
        record.push_back(0);


    int dummy_acts_halved = no_dummy_acts / 2;
    int h_tot_acts = tot_acts / 2;

    for (int j = 0; j < 10; j++)
        sched_yield();

#ifdef TIME_GLOBAL
    clock_gettime(CLOCK_REALTIME, &tglob1);
#endif
    // For each iteration, activate & read with the specified amount; and refresh again
    for (int j = 0; j < iteration_per_victim; j++)
    while(true)
    {
        // perform dummy accesses to bypass the TRR mechanism
        for (int l = 0; l < tot_acts; l += 1)
        {
            tmp ^= *(dummy_a[l]);
            //*(dummy_a[l]) += tmp;
            asm volatile("clflushopt (%0)" : : "r"(dummy_a[l]) : "memory");
        }
        //asm volatile("lfence");
        //asm volatile("mfence");
    } // =================== HAMMER END ====================================

#ifdef TIME_GLOBAL
    clock_gettime(CLOCK_REALTIME, &tglob2);
#endif
    // ========================== FIN.  ================================

    asm volatile("mfence");

    for (int j = 0; j < 10; j++)
        sched_yield();

    // accumulate the total number of bitflips with the given activation count & read number across all tested victim rows

    for (int j = 0; j < no_dummy_acts; j++)
    {
        for (int k = 0; k < no_dummies; k++)
        {
            for (int l = 0; l < num_banks; l++)
            {
                dummy_rows[k].set_bank((tar_bank + l) % NUM_BANKS);
                write_to_row(dummy_rows[k], data); 
            }
        }
    }

    if (false)
    {
        Mapping s_start, s_end;
        s_start.decode_new_address(search_base);
        s_end.decode_new_address(search_end);
        std::cout << std::endl
                  << "search start: " << s_start.ret_str() << " " << s_end.ret_str();
    }

    int bitflips = check_range(search_base, search_end, data, true);

    if (iteration_per_victim > 1)
    {
        std::cerr << " | " << std::dec << ((tglob2.tv_sec - tglob1.tv_sec) * 1000000000 + (tglob2.tv_nsec - tglob1.tv_nsec)) / iteration_per_victim << "ns";
        std::cout << " | " << std::dec << ((tglob2.tv_sec - tglob1.tv_sec) * 1000000000 + (tglob2.tv_nsec - tglob1.tv_nsec)) / iteration_per_victim << "ns";
    }
    std::cout << " | Flips: " << bitflips;
    if (bitflips > 0) std::cout << " | FLIP";

    std::cout << std::endl;
    std::cerr << std::endl;

    return bitflips;
}

void hammer_pattern_unjitted_m(int total_num_activations,
                             const std::vector<volatile char *> &aggressor_pairs,
                             int ref_iters
                             )
{
    std::cerr << " mfence ";

    const size_t NUM_AGG_PAIRS = aggressor_pairs.size();
    uint64_t cycles_low = 0;
    uint64_t cycles_high = 0;

    int iters = total_num_activations / aggressor_pairs.size();
    for (int i = 0; i < iters; i++)
    {
        mfence();
        for (int agg_idx = 0; agg_idx < NUM_AGG_PAIRS; agg_idx++)
        {
            *aggressor_pairs[agg_idx];
            clflushopt(aggressor_pairs[agg_idx]);
        }

        int ref_cnt = 0;

        while (ref_cnt < ref_iters)
        {
            cycles_low = rdtscp();
            *aggressor_pairs[NUM_AGG_PAIRS - 1];
            clflushopt(aggressor_pairs[NUM_AGG_PAIRS - 1]);
            cycles_high = rdtscp();
            if (cycles_high - cycles_low > 600)
                ref_cnt++;
        }
    }
}

void hammer_pattern_unjitted_nops_mfence_arr(int total_num_activations,
                             volatile char ** aggressor_pairs,
                             int NUM_AGG_PAIRS,
                             int arr_nops,
                             int nops
                             )
{
    std::cerr << " nops mfence arr";


    uint64_t cycles_low = 0;
    uint64_t cycles_high = 0;


    int iters = total_num_activations / NUM_AGG_PAIRS;
    for (int i = 0; i < iters; i++)
    {
        mfence();
        for (int agg_idx = 0; agg_idx < NUM_AGG_PAIRS; agg_idx++)
        {
            *aggressor_pairs[agg_idx];
            volatile int tmp = 0;
            for (int nop = 0; nop < arr_nops; nop++)
            {
                tmp ^= tmp;
            }
            clflushopt(aggressor_pairs[agg_idx]);
        }

        volatile int tmp = 0;
        for (int nop = 0; nop < nops; nop++)
        {
            tmp ^= tmp;
        }

        int ref_cnt = 0;
        while (ref_cnt < 1)
        {
            cycles_low = rdtscp();
            *aggressor_pairs[NUM_AGG_PAIRS - 1];
            clflushopt(aggressor_pairs[NUM_AGG_PAIRS - 1]);
            cycles_high = rdtscp();
            if (cycles_high - cycles_low > 600)
                ref_cnt++;
        }
    }
}

__attribute__((optimize("unroll-loops")))
int do_fullmchammer_syncd_dummy(MCConfig config)
{
    if (config.verbose) {
    std::cerr << std::setw(20) << std::left << std::setfill(' ') << "MCSyncDum";
    std::cout << std::setw(20) << std::left << std::setfill(' ') << "MCSyncDum"; 
    std::cout << config.ret_str(false); 
    std::cout << "|" << config.get_tar(); 
    std::fflush;
    }

    // initialize mt PRNG
    rng.seed(1337); 
    int no_of_rows = (1ULL << 30)/ROW_SIZE; 

    // addressing for victim, aggressor, and dummy rows
    Mapping base_mapping;
    Mapping base;


    base_mapping.decode_new_address(mem_base);
    base_mapping.reset_column();

    int tmp = 0;
    struct timespec tglob1, tglob2;

    base = Mapping(base_mapping);
    for (int j = 0; j < config.tar_row; j++)
        base.increment_row();
    base.set_bank(config.tar_bk);


    uintptr_t search_size = (1<<21);
    uintptr_t search_base = base.to_virt() - (search_size / 2);

    // find aggressor rows, the ones that are adjacent to victim row
    // report the victim & aggressor rows being tested.

    std::vector<volatile char*> sync_addrs;
    std::vector<volatile char*> addrs;
    std::vector<volatile char*> dumaddrs[config.pattern_iters];
    std::map<int, int> row2col;
    std::set<int> sync;
    std::set<int> agg;
    std::set<int> dum;

    uintptr_t agg_max = 0;
    Mapping idx = base;

    Mapping agg_rows[config.aggRows];
    Mapping victims[config.aggRows / 2];
    Mapping ref_rows[config.refRows];
    Mapping dum_rows[config.pattern_iters][config.dumRows + config.syncRows + config.syncRem];
    
    
    int base_bank = idx.get_bank();
    int cnt_ref = 0;
    int cnt_agg = 0;
    int cnt_dum = 0;

    Mapping tmp_row = idx;
    //for (int j = 0; j < config.refRows - 2; j++)

    for (int aggs = 0; aggs < config.aggRows; aggs += 2)
    {
        agg_rows[aggs] = tmp_row;
        tmp_row.increment_row();
        victims[aggs / 2] = tmp_row;
        tmp_row.increment_row();
        agg_rows[aggs + 1] = tmp_row;
        tmp_row.increment_row();
        tmp_row.increment_row();
    }

    for (int j = 0; j < config.refRows; j++)
    {
        ref_rows[j] = tmp_row;
        tmp_row.increment_row();
    }
    {
        for (int j = 0; j < config.dumRows; j+=2)
        {
            dum_rows[0][j] = tmp_row;
            tmp_row.increment_row();
            dum_rows[0][j+1] = tmp_row;
            tmp_row.increment_row();
            tmp_row.increment_row();
        }
    }


    for (int i = 1; i < config.pattern_iters; i++)
    {
        for (int j = 0; j < config.syncRows + config.syncRem; j+=2)
        {
            dum_rows[i][j] = tmp_row;
            tmp_row.increment_row();
            dum_rows[i][j+1] = tmp_row;
            tmp_row.increment_row();
            tmp_row.increment_row();
        }
    }

    int next_size = 0;
    int dum_idx = 0;

    // sync addrs

    for (int i = 0; i < config.refActs; i++)
        for (int j = 0; j < config.refRows; j++)
            for (int k = 0; k < config.refAccs; k++)
            {
                Mapping tmp = ref_rows[j];
                if (row2col.find(tmp.get_row()) == row2col.end())
                {
                    row2col[tmp.get_row()] = 0;
                }

                for (int bk_offset = 0; bk_offset < config.num_banks; bk_offset++)
                {
                    tmp.set_bank((base_bank + config.bk_stride * bk_offset) % NUM_BANKS);
                    tmp.set_column(row2col[tmp.get_row()]);
                    sync_addrs.push_back((volatile char *)tmp.to_virt());
                    cnt_ref++;
                }
                agg_max = tmp.to_virt() > agg_max ? tmp.to_virt() : agg_max;

                for (int col_inc = 0; col_inc < config.col_stride; col_inc++)
                {
                    tmp.increment_column_cb();
                }

                // std::cout << " s" << cnt_ref;
                row2col[tmp.get_row()] = tmp.get_column();
            }

    int agg_start = config.offset + (config.aggActs * config.aggRows) >= config.actsPerIter ? (next_size + (config.actsPerIter - (config.aggActs * config.aggRows)) * config.num_banks) : next_size + config.offset * config.num_banks;
    int agg_end = agg_start + (config.aggActs * config.aggRows) * config.num_banks;
    //std::cout << " next " << next_size << " agg " << agg_start << " " << agg_end << std::endl;

    next_size += (config.actsPerIter * config.num_banks);

    while (addrs.size() < next_size)
    {
        if ((addrs.size() >= agg_start) & (agg_end > addrs.size()))
        {
            for (int i = 0; i < config.aggRows; i++)
            //     for (int j = 0; j < config.aggRows; j++)
            {
                Mapping tmp = agg_rows[i];
                if (row2col.find(tmp.get_row()) == row2col.end())
                {
                    row2col[tmp.get_row()] = 0;
                }
                for (int bk_offset = 0; bk_offset < config.num_banks; bk_offset++)
                {
                    tmp.set_bank((base_bank + config.bk_stride * bk_offset) % NUM_BANKS);
                    tmp.set_column(row2col[tmp.get_row()]);
                    addrs.push_back((volatile char *)tmp.to_virt());

                    cnt_agg++;
                }
                agg_max = tmp.to_virt() > agg_max ? tmp.to_virt() : agg_max;
                //for (int col_inc = 0; col_inc < 3; col_inc++)
                //{
                //    tmp.increment_column_cb();
                //}
                row2col[tmp.get_row()] = tmp.get_column();
                 //std::cout << " a" << cnt_agg;
            }
        }
        else
        {

            Mapping tmp = dum_rows[0][dum_idx % config.dumRows];
            if (row2col.find(tmp.get_row()) == row2col.end())
            {
                row2col[tmp.get_row()] = 0;
            }
            for (int bk_offset = 0; bk_offset < config.num_banks; bk_offset++)
            {
                tmp.set_bank((base_bank + config.bk_stride * bk_offset) % NUM_BANKS);
                tmp.set_column(row2col[tmp.get_row()]);
                addrs.push_back((volatile char *)tmp.to_virt());
                cnt_dum++;
            }
            for (int col_inc = 0; col_inc < config.col_stride; col_inc++)
            {
                tmp.increment_column_cb();
            }
            row2col[tmp.get_row()] = tmp.get_column();
            dum_idx = (dum_idx + 1) % config.dumRows;

        }
    }

    dum_idx = 0;
    for (int iters = 1; iters < config.pattern_iters; iters++)
    {
        while (dumaddrs[iters-1].size() < config.actsPerSync * config.num_banks)
        {
            int tmp_idx = dum_idx;
            if (dum_idx < config.syncActs * config.syncRows) tmp_idx = tmp_idx % config.syncRows;
            else tmp_idx = (tmp_idx - config.syncActs * config.syncRows) % config.syncRem + config.syncRows;

            Mapping tmp = dum_rows[iters][tmp_idx];
            if (row2col.find(tmp.get_row()) == row2col.end())
            {
                row2col[tmp.get_row()] = 0;
            }
            for (int bk_offset = 0; bk_offset < config.num_banks; bk_offset++)
            {
                tmp.set_bank((base_bank + config.bk_stride * bk_offset) % NUM_BANKS);
                tmp.set_column(row2col[tmp.get_row()]);
                dumaddrs[iters-1].push_back((volatile char *)tmp.to_virt());
                cnt_dum++;
            }
            // agg_max = tmp.to_virt() > agg_max ? tmp.to_virt() : agg_max;
            for (int col_inc = 0; col_inc < config.col_stride; col_inc++)
            {
                tmp.increment_column_cb();
            }
            row2col[tmp.get_row()] = tmp.get_column();
            dum_idx = (dum_idx + 1);
        }
    }

    search_size = agg_max - search_base;
    Mapping search_base_d;
    search_base_d.decode_new_address(search_base - (1<<20));
    Mapping search_end_d;
    search_end_d.decode_new_address(search_base + search_size + (1<<20));

    if (config.verbose)
    {
        std::cerr << "\nSearch from " << search_base_d.ret_str() << " to " << search_end_d.ret_str();
        std::cerr << ", 0x" << std::hex << search_base << " - 0x" << (search_base + search_size) << std::dec;
        std::cerr << ", size: " << std::dec << search_size << std::dec << std::endl;
    }

    int num_addrs = addrs.size();
    int num_sync_addrs = sync_addrs.size();
    bool print_patt = false;
    std::stringstream patt;

    if (false) {
        print_patt = true;
        patt << "!" << cnt_ref << "/" << cnt_agg << "/" << cnt_dum << "/tot." << num_addrs << " Sync addrs: ";
        for (int i = 0; i < num_sync_addrs; i++)
        {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t) sync_addrs[i]);
            patt << std::dec << i << ":" << tmp.ret_str() << " ";
        }
        patt << std::endl;
        
        patt  << " Pattern Addrs: ";
        for (int i = 0; i < num_addrs; i++)
        {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t) addrs[i]);
            patt << std::dec << i << ":" << tmp.ret_str() << " ";
        }
        patt << std::endl;

        patt  << " Dum Addrs: ";

        for (int iter = 0; iter < config.pattern_iters -1 ; iter++) {
        for (int i = 0; i < dumaddrs[iter].size(); i++)
        {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t) dumaddrs[iter][i]);
            patt << std::dec << i << ":" << tmp.ret_str() << " ";
        }
        patt << std::endl;
        }

        patt << std::endl;
    }
    /////////////////////////////

//////// Write to rows //////////
    {
        memset((void *)search_base, config.data, search_size);
        uintptr_t idx = search_base;

        while (idx < search_base + search_size)
        {
            clflushopt((volatile void *)idx);
            idx += 64;
        }
        //for (int k = 0; k < pattern_addrs; k++)
        //{
        //    Mapping tmp = victim;
        //    tmp.set_row(tmp.get_row() + hammering_pattern[k]);
        //    write_to_row(tmp, ~data); // agg1
        //}

        for (int i = 0; i < num_addrs; i++)
        {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t) addrs[i]);
            write_to_row(tmp, ~config.data); 
        }
    }

    unsigned cycles_low, cycles_high, cycles_low1, cycles_high1;
    unsigned gl_cycles_low, gl_cycles_high, gl_cycles_low1, gl_cycles_high1;
    struct timespec t1, t2;
    unsigned cycles_total = 0;

    volatile char* init_addr = (volatile char*) base_mapping.to_virt();

    for (int i = 0; i < NUM_ROWS / 4; i++)
    {
        Mapping tmp = base_mapping;
        tmp.set_row(tmp.get_row() + i + NUM_ROWS / 4);
        *(volatile char *)tmp.to_virt();
    }

    for (int j = 0; j < 10; j++)
        sched_yield();

    int rounds = config.rounds;
#ifdef TIME_GLOBAL
    clock_gettime(CLOCK_REALTIME, &tglob1);
#endif

    while (true) {
       cycles_low = rdtscp();
       *init_addr;
       cycles_high = rdtscp();
       if (cycles_high - cycles_low > 1000) break;
        clflushopt(init_addr);
    }

    // For each iteration, activate & read with the specified amount; and refresh again
    //std::cerr << "stride: ";
    for (int j = 0; j < rounds; j++)
    //while (true)
    {
        int ref_cnt = 0;
        int sync_cnt = 0;

        for (int base = 0; base < num_addrs; base += 1)
        {
                *addrs[base];
                clflushopt((volatile void*) addrs[base]);
        }
        while (ref_cnt<config.ref_iters)
        {
            cycles_low = rdtscp();
            *sync_addrs[0];
            cycles_high = rdtscp();
            sync_cnt++;
            if (cycles_high - cycles_low > 1000) ref_cnt++;
            clflushopt(sync_addrs[0]);
        }

        //for (int i = 0; i < config.pattern_iters - 1; i++)
        //{
        //    for (int j = 0; j < config.actsPerSync; j++)
        //    {
        //        *dumaddrs[i][j];
        //        clflushopt((volatile void *)dumaddrs[i][j]);
        //    }
        //    // ref_cnt = 0;
        //}
        //while (true)
        //{
        //    cycles_low = rdtscp();
        //    *sync_addrs[0];
        //    cycles_high = rdtscp();
        //    clflushopt(sync_addrs[0]);
        //    if (cycles_high - cycles_low > 1000)
        //        break;
        //}

        // lfence();
    } // =================== HAMMER END ====================================

#ifdef TIME_GLOBAL
    clock_gettime(CLOCK_REALTIME, &tglob2);
#endif
    // ========================== FIN.  ================================

    asm volatile("mfence");

    for (int j = 0; j < 10; j++)
        sched_yield();

    // accumulate the total number of bitflips with the given activation count & read number across all tested victim rows

    for (int i = 0; i < num_addrs; i++)
    {
        Mapping tmp;
        tmp.decode_new_address((uintptr_t)addrs[i]);
        write_to_row(tmp, config.data);
    }

    int bitflips = 0;

    {
        bitflips = check_range(search_base, search_base + search_size, config.data, config.verbose);
    }

    // median of record
    if (config.verbose)
    {
    //report_time(tglob1, tglob2, rounds);
    report_time(tglob1, tglob2, 1000000);

        std::cout << " | Flips: " << bitflips;
        if (bitflips > 0)
            std::cout << " | FLIP";

        std::cout << std::endl;
        std::cerr << std::endl;

        std::cout << patt.str();
    }
    return bitflips;


}

__attribute__((optimize("unroll-loops")))
int do_fullmchammer_sync_arr_dummy_arr(MCConfig config)
{
    if (config.verbose) {
    std::cerr << std::setw(20) << std::left << std::setfill(' ') << "MCSynArrDumArr";
    std::cout << std::setw(20) << std::left << std::setfill(' ') << "MCSynArrDumArr"; 
    std::cout << config.ret_str(false); 
    std::cout << "|" << config.get_tar(); 
    std::fflush;
    }

    // initialize mt PRNG
    rng.seed(1337); 
    int no_of_rows = (1ULL << 30)/ROW_SIZE; 

    // addressing for victim, aggressor, and dummy rows
    Mapping base_mapping;
    Mapping base;


    base_mapping.decode_new_address(mem_base);
    base_mapping.reset_column();

    int tmp = 0;
    struct timespec tglob1, tglob2;

    base = Mapping(base_mapping);
    for (int j = 0; j < config.tar_row; j++)
        base.increment_row();
    base.set_bank(config.tar_bk);


    uintptr_t search_size = (1<<21);
    uintptr_t search_base = base.to_virt() - (search_size / 2);

    // find aggressor rows, the ones that are adjacent to victim row
    // report the victim & aggressor rows being tested.

    std::vector<volatile char*> sync_addrs;
    std::vector<volatile char*> addrs;
    std::vector<volatile char*> dumaddrs[config.pattern_iters];
    std::map<int, int> row2col;
    std::set<int> sync;
    std::set<int> agg;
    std::set<int> dum;

    uintptr_t agg_max = 0;
    Mapping idx = base;

    Mapping agg_rows[config.aggRows];
    Mapping victims[config.aggRows / 2];
    Mapping ref_rows[config.refRows];
    Mapping dum_rows[config.pattern_iters][config.dumRows + config.syncRows + config.syncRem];
    
    
    int base_bank = idx.get_bank();
    int cnt_ref = 0;
    int cnt_agg = 0;
    int cnt_dum = 0;

    Mapping tmp_row = idx;
    //for (int j = 0; j < config.refRows - 2; j++)

    for (int aggs = 0; aggs < config.aggRows; aggs += 2)
    {
        agg_rows[aggs] = tmp_row;
        tmp_row.increment_row();
        victims[aggs / 2] = tmp_row;
        tmp_row.increment_row();
        agg_rows[aggs + 1] = tmp_row;
        tmp_row.increment_row();
        tmp_row.increment_row();
    }

    for (int j = 0; j < config.refRows; j++)
    {
        ref_rows[j] = tmp_row;
        tmp_row.increment_row();
    }
    {
        for (int j = 0; j < config.dumRows; j+=2)
        {
            dum_rows[0][j] = tmp_row;
            tmp_row.increment_row();
            dum_rows[0][j+1] = tmp_row;
            tmp_row.increment_row();
            tmp_row.increment_row();
        }
    }


    for (int i = 1; i < config.pattern_iters; i++)
    {
        for (int j = 0; j < config.syncRows + config.syncRem; j+=2)
        {
            dum_rows[i][j] = tmp_row;
            tmp_row.increment_row();
            dum_rows[i][j+1] = tmp_row;
            tmp_row.increment_row();
            tmp_row.increment_row();
        }
    }

    int next_size = 0;
    int dum_idx = 0;

    // sync addrs

    for (int i = 0; i < config.refActs; i++)
        for (int j = 0; j < config.refRows; j++)
            for (int k = 0; k < config.refAccs; k++)
            {
                Mapping tmp = ref_rows[j];
                if (row2col.find(tmp.get_row()) == row2col.end())
                {
                    row2col[tmp.get_row()] = 0;
                }

                for (int bk_offset = 0; bk_offset < config.num_banks; bk_offset++)
                {
                    tmp.set_bank((base_bank + config.bk_stride * bk_offset) % NUM_BANKS);
                    tmp.set_column(row2col[tmp.get_row()]);
                    sync_addrs.push_back((volatile char *)tmp.to_virt());
                    cnt_ref++;
                }
                agg_max = tmp.to_virt() > agg_max ? tmp.to_virt() : agg_max;

                for (int col_inc = 0; col_inc < config.col_stride; col_inc++)
                {
                    tmp.increment_column_cb();
                }

                // std::cout << " s" << cnt_ref;
                row2col[tmp.get_row()] = tmp.get_column();
            }

    int agg_start = config.offset + (config.aggActs * config.aggRows) >= config.actsPerIter ? (next_size + (config.actsPerIter - (config.aggActs * config.aggRows)) * config.num_banks) : next_size + config.offset * config.num_banks;
    int agg_end = agg_start + (config.aggActs * config.aggRows) * config.num_banks;
    //std::cout << " next " << next_size << " agg " << agg_start << " " << agg_end << std::endl;

    next_size += (config.actsPerIter * config.num_banks);

    while (addrs.size() < next_size)
    {
        if ((addrs.size() >= agg_start) & (agg_end > addrs.size()))
        {
            for (int i = 0; i < config.aggRows; i++)
            //     for (int j = 0; j < config.aggRows; j++)
            {
                Mapping tmp = agg_rows[i];
                if (row2col.find(tmp.get_row()) == row2col.end())
                {
                    row2col[tmp.get_row()] = 0;
                }
                for (int bk_offset = 0; bk_offset < config.num_banks; bk_offset++)
                {
                    tmp.set_bank((base_bank + config.bk_stride * bk_offset) % NUM_BANKS);
                    tmp.set_column(row2col[tmp.get_row()]);
                    addrs.push_back((volatile char *)tmp.to_virt());

                    cnt_agg++;
                }
                agg_max = tmp.to_virt() > agg_max ? tmp.to_virt() : agg_max;
                //for (int col_inc = 0; col_inc < 3; col_inc++)
                //{
                //    tmp.increment_column_cb();
                //}
                row2col[tmp.get_row()] = tmp.get_column();
                 //std::cout << " a" << cnt_agg;
            }
        }
        else
        {

            Mapping tmp = dum_rows[0][dum_idx % config.dumRows];
            if (row2col.find(tmp.get_row()) == row2col.end())
            {
                row2col[tmp.get_row()] = 0;
            }
            for (int bk_offset = 0; bk_offset < config.num_banks; bk_offset++)
            {
                tmp.set_bank((base_bank + config.bk_stride * bk_offset) % NUM_BANKS);
                tmp.set_column(row2col[tmp.get_row()]);
                addrs.push_back((volatile char *)tmp.to_virt());
                cnt_dum++;
            }
            for (int col_inc = 0; col_inc < config.col_stride; col_inc++)
            {
                tmp.increment_column_cb();
            }
            row2col[tmp.get_row()] = tmp.get_column();
            dum_idx = (dum_idx + 1) % config.dumRows;

        }
    }

    dum_idx = 0;
    for (int iters = 1; iters < config.pattern_iters; iters++)
    {
        while (dumaddrs[iters-1].size() < config.actsPerSync * config.num_banks)
        {
            int tmp_idx = dum_idx;
            if (dum_idx < config.syncActs * config.syncRows) tmp_idx = tmp_idx % config.syncRows;
            else tmp_idx = (tmp_idx - config.syncActs * config.syncRows) % config.syncRem + config.syncRows;

            Mapping tmp = dum_rows[iters][tmp_idx];
            if (row2col.find(tmp.get_row()) == row2col.end())
            {
                row2col[tmp.get_row()] = 0;
            }
            for (int bk_offset = 0; bk_offset < config.num_banks; bk_offset++)
            {
                tmp.set_bank((base_bank + config.bk_stride * bk_offset) % NUM_BANKS);
                tmp.set_column(row2col[tmp.get_row()]);
                dumaddrs[iters-1].push_back((volatile char *)tmp.to_virt());
                cnt_dum++;
            }
            // agg_max = tmp.to_virt() > agg_max ? tmp.to_virt() : agg_max;
            for (int col_inc = 0; col_inc < config.col_stride; col_inc++)
            {
                tmp.increment_column_cb();
            }
            row2col[tmp.get_row()] = tmp.get_column();
            dum_idx = (dum_idx + 1);
        }
    }

    search_size = agg_max - search_base;
    Mapping search_base_d;
    search_base_d.decode_new_address(search_base - (1<<20));
    Mapping search_end_d;
    search_end_d.decode_new_address(search_base + search_size + (1<<20));

    if (config.verbose)
    {
        std::cerr << "\nSearch from " << search_base_d.ret_str() << " to " << search_end_d.ret_str();
        std::cerr << ", 0x" << std::hex << search_base << " - 0x" << (search_base + search_size) << std::dec;
        std::cerr << ", size: " << std::dec << search_size << std::dec << std::endl;
    }

    int num_addrs = addrs.size();
    int num_sync_addrs = sync_addrs.size();
    bool print_patt = false;
    std::stringstream patt;

    if (false) {
        print_patt = true;
        patt << "!" << cnt_ref << "/" << cnt_agg << "/" << cnt_dum << "/tot." << num_addrs << " Sync addrs: ";
        for (int i = 0; i < num_sync_addrs; i++)
        {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t) sync_addrs[i]);
            patt << std::dec << i << ":" << tmp.ret_str() << " ";
        }
        patt << std::endl;
        
        patt  << " Pattern Addrs: ";
        for (int i = 0; i < num_addrs; i++)
        {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t) addrs[i]);
            patt << std::dec << i << ":" << tmp.ret_str() << " ";
        }
        patt << std::endl;

        patt  << " Dum Addrs: ";

        for (int iter = 0; iter < config.pattern_iters -1 ; iter++) {
        for (int i = 0; i < dumaddrs[iter].size(); i++)
        {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t) dumaddrs[iter][i]);
            patt << std::dec << i << ":" << tmp.ret_str() << " ";
        }
        patt << std::endl;
        }

        patt << std::endl;
    }
    /////////////////////////////

//////// Write to rows //////////
    {
        memset((void *)search_base, config.data, search_size);
        uintptr_t idx = search_base;

        while (idx < search_base + search_size)
        {
            clflushopt((volatile void *)idx);
            idx += 64;
        }
        //for (int k = 0; k < pattern_addrs; k++)
        //{
        //    Mapping tmp = victim;
        //    tmp.set_row(tmp.get_row() + hammering_pattern[k]);
        //    write_to_row(tmp, ~data); // agg1
        //}

        for (int i = 0; i < num_addrs; i++)
        {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t) addrs[i]);
            write_to_row(tmp, ~config.data); 
        }
    }

    unsigned cycles_low, cycles_high, cycles_low1, cycles_high1;
    unsigned gl_cycles_low, gl_cycles_high, gl_cycles_low1, gl_cycles_high1;
    struct timespec t1, t2;
    unsigned cycles_total = 0;

    volatile char* init_addr = (volatile char*) base_mapping.to_virt();

    volatile char* addrs_arr[addrs.size()];
    volatile char* sync_addrs_arr[sync_addrs.size()];

    for (int base = 0; base < num_addrs; base += 1)
    {
        addrs_arr[base] = addrs[base];
    }
    {
        sync_addrs_arr[0] = sync_addrs[0];
    }

    for (int i = 0; i < NUM_ROWS / 4; i++)
    {
        Mapping tmp = base_mapping;
        tmp.set_row(tmp.get_row() + i + NUM_ROWS / 4);
        *(volatile char *)tmp.to_virt();
    }

    for (int j = 0; j < 10; j++)
        sched_yield();

    volatile int tmp_nop = 0;
    volatile char * sync_addr = sync_addrs_arr[0];
    int rounds = config.rounds;
#ifdef TIME_GLOBAL
    clock_gettime(CLOCK_REALTIME, &tglob1);
#endif

    while (true) {
       cycles_low = rdtscp();
       *init_addr;
       cycles_high = rdtscp();
       if (cycles_high - cycles_low > 1000) break;
        clflushopt(init_addr);
    }

    // For each iteration, activate & read with the specified amount; and refresh again
    //std::cerr << "stride: ";
    for (int j = 0; j < rounds; j++)
    //while (true)
    {
        int ref_cnt = 0;
        //int sync_cnt = 0;

        for (int base = 0; base < num_addrs; base += 1)
        {
                *addrs_arr[base];
               clflushopt((volatile void*) addrs_arr[base]);
            for (int i = 0; i < config.nops; i++)
            {
                tmp_nop ^= tmp_nop;
            }
        }
        while (ref_cnt<config.ref_iters)
        {
            cycles_low = rdtscp();
            *sync_addr;
            cycles_high = rdtscp();
            //sync_cnt++;
            if (cycles_high - cycles_low > 1000) ref_cnt++;
            clflushopt(sync_addr);
            for (int i = 0; i < config.nops; i++)
            {
                tmp_nop ^= tmp_nop;
            }
        }

        //for (int i = 0; i < config.pattern_iters - 1; i++)
        //{
        //    for (int j = 0; j < config.actsPerSync; j++)
        //    {
        //        *dumaddrs[i][j];
        //        clflushopt((volatile void *)dumaddrs[i][j]);
        //    }
        //    // ref_cnt = 0;
        //}
        //while (true)
        //{
        //    cycles_low = rdtscp();
        //    *sync_addrs[0];
        //    cycles_high = rdtscp();
        //    clflushopt(sync_addrs[0]);
        //    if (cycles_high - cycles_low > 1000)
        //        break;
        //}

        // lfence();
    } // =================== HAMMER END ====================================

#ifdef TIME_GLOBAL
    clock_gettime(CLOCK_REALTIME, &tglob2);
#endif
    // ========================== FIN.  ================================

    asm volatile("mfence");

    for (int j = 0; j < 10; j++)
        sched_yield();

    // accumulate the total number of bitflips with the given activation count & read number across all tested victim rows

    for (int i = 0; i < num_addrs; i++)
    {
        Mapping tmp;
        tmp.decode_new_address((uintptr_t)addrs[i]);
        write_to_row(tmp, config.data);
    }

    int bitflips = 0;

    {
        bitflips = check_range(search_base, search_base + search_size, config.data, config.verbose);
    }

    // median of record
    if (config.verbose)
    {
    //report_time(tglob1, tglob2, rounds);
    report_time(tglob1, tglob2, 1000000);

        std::cout << " | Flips: " << bitflips;
        if (bitflips > 0)
            std::cout << " | FLIP";

        std::cout << std::endl;
        std::cerr << std::endl;

        std::cout << patt.str();
    }
    return bitflips;


}


__attribute__((optimize("unroll-loops")))
int do_fullmchammer_syncd_arr_dummy_vec(MCConfig config)
{
    if (config.verbose) {
    std::cerr << std::setw(20) << std::left << std::setfill(' ') << "MCSynArrDumVec";
    std::cout << std::setw(20) << std::left << std::setfill(' ') << "MCSynArrDumVec"; 
    std::cout << config.ret_str(false); 
    std::cout << "|" << config.get_tar(); 
    std::fflush;
    }

    // initialize mt PRNG
    rng.seed(1337); 
    int no_of_rows = (1ULL << 30)/ROW_SIZE; 

    // addressing for victim, aggressor, and dummy rows
    Mapping base_mapping;
    Mapping base;


    base_mapping.decode_new_address(mem_base);
    base_mapping.reset_column();

    int tmp = 0;
    struct timespec tglob1, tglob2;

    base = Mapping(base_mapping);
    for (int j = 0; j < config.tar_row; j++)
        base.increment_row();
    base.set_bank(config.tar_bk);


    uintptr_t search_size = (1<<21);
    uintptr_t search_base = base.to_virt() - (search_size / 2);

    // find aggressor rows, the ones that are adjacent to victim row
    // report the victim & aggressor rows being tested.

    std::vector<volatile char*> sync_addrs;
    std::vector<volatile char*> addrs;
    std::vector<volatile char*> dumaddrs[config.pattern_iters];
    std::map<int, int> row2col;
    std::set<int> sync;
    std::set<int> agg;
    std::set<int> dum;

    uintptr_t agg_max = 0;
    Mapping idx = base;

    Mapping agg_rows[config.aggRows];
    Mapping victims[config.aggRows / 2];
    Mapping ref_rows[config.refRows];
    Mapping dum_rows[config.pattern_iters][config.dumRows + config.syncRows + config.syncRem];
    
    
    int base_bank = idx.get_bank();
    int cnt_ref = 0;
    int cnt_agg = 0;
    int cnt_dum = 0;

    Mapping tmp_row = idx;
    //for (int j = 0; j < config.refRows - 2; j++)

    for (int aggs = 0; aggs < config.aggRows; aggs += 2)
    {
        agg_rows[aggs] = tmp_row;
        tmp_row.increment_row();
        tmp_row.increment_row();
        tmp_row.increment_row();
        tmp_row.increment_row();
        tmp_row.increment_row();
        tmp_row.increment_row();
        tmp_row.increment_row();
        victims[aggs / 2] = tmp_row;
        tmp_row.increment_row();
        agg_rows[aggs + 1] = tmp_row;
        tmp_row.increment_row();
        tmp_row.increment_row();
    }

    for (int j = 0; j < config.refRows; j++)
    {
        ref_rows[j] = tmp_row;
        tmp_row.increment_row();
    }
    {
        for (int j = 0; j < config.dumRows; j+=2)
        {
            dum_rows[0][j] = tmp_row;
            tmp_row.increment_row();
            dum_rows[0][j+1] = tmp_row;
            tmp_row.increment_row();
            tmp_row.increment_row();
        }
    }


    for (int i = 1; i < config.pattern_iters; i++)
    {
        for (int j = 0; j < config.syncRows + config.syncRem; j+=2)
        {
            dum_rows[i][j] = tmp_row;
            tmp_row.increment_row();
            dum_rows[i][j+1] = tmp_row;
            tmp_row.increment_row();
            tmp_row.increment_row();
        }
    }

    int next_size = 0;
    int dum_idx = 0;

    // sync addrs

    for (int i = 0; i < config.refActs; i++)
        for (int j = 0; j < config.refRows; j++)
            for (int k = 0; k < config.refAccs; k++)
            {
                Mapping tmp = ref_rows[j];
                if (row2col.find(tmp.get_row()) == row2col.end())
                {
                    row2col[tmp.get_row()] = 0;
                }

                for (int bk_offset = 0; bk_offset < config.num_banks; bk_offset++)
                {
                    tmp.set_bank((base_bank + config.bk_stride * bk_offset) % NUM_BANKS);
                    tmp.set_column(row2col[tmp.get_row()]);
                    sync_addrs.push_back((volatile char *)tmp.to_virt());
                    cnt_ref++;
                }
                agg_max = tmp.to_virt() > agg_max ? tmp.to_virt() : agg_max;

                for (int col_inc = 0; col_inc < config.col_stride; col_inc++)
                {
                    tmp.increment_column_cb();
                }

                // std::cout << " s" << cnt_ref;
                row2col[tmp.get_row()] = tmp.get_column();
            }

    int agg_start = config.offset + (config.aggActs * config.aggRows) >= config.actsPerIter ? (next_size + (config.actsPerIter - (config.aggActs * config.aggRows)) * config.num_banks) : next_size + config.offset * config.num_banks;
    int agg_end = agg_start + (config.aggActs * config.aggRows) * config.num_banks;
    //std::cout << " next " << next_size << " agg " << agg_start << " " << agg_end << std::endl;

    next_size += (config.actsPerIter * config.num_banks);

    while (addrs.size() < next_size)
    {
        if ((addrs.size() >= agg_start) & (agg_end > addrs.size()))
        {
            for (int i = 0; i < config.aggRows; i++)
            //     for (int j = 0; j < config.aggRows; j++)
            {
                Mapping tmp = agg_rows[i];
                if (row2col.find(tmp.get_row()) == row2col.end())
                {
                    row2col[tmp.get_row()] = 0;
                }
                for (int bk_offset = 0; bk_offset < config.num_banks; bk_offset++)
                {
                    tmp.set_bank((base_bank + config.bk_stride * bk_offset) % NUM_BANKS);
                    tmp.set_column(row2col[tmp.get_row()]);
                    addrs.push_back((volatile char *)tmp.to_virt());

                    cnt_agg++;
                }
                agg_max = tmp.to_virt() > agg_max ? tmp.to_virt() : agg_max;
                //for (int col_inc = 0; col_inc < 3; col_inc++)
                //{
                //    tmp.increment_column_cb();
                //}
                row2col[tmp.get_row()] = tmp.get_column();
                 //std::cout << " a" << cnt_agg;
            }
        }
        else
        {

            Mapping tmp = dum_rows[0][dum_idx % config.dumRows];
            if (row2col.find(tmp.get_row()) == row2col.end())
            {
                row2col[tmp.get_row()] = 0;
            }
            for (int bk_offset = 0; bk_offset < config.num_banks; bk_offset++)
            {
                tmp.set_bank((base_bank + config.bk_stride * bk_offset) % NUM_BANKS);
                tmp.set_column(row2col[tmp.get_row()]);
                addrs.push_back((volatile char *)tmp.to_virt());
                cnt_dum++;
            }
            for (int col_inc = 0; col_inc < config.col_stride; col_inc++)
            {
                tmp.increment_column_cb();
            }
            row2col[tmp.get_row()] = tmp.get_column();
            dum_idx = (dum_idx + 1) % config.dumRows;

        }
    }

    dum_idx = 0;
    for (int iters = 1; iters < config.pattern_iters; iters++)
    {
        while (dumaddrs[iters-1].size() < config.actsPerSync * config.num_banks)
        {
            int tmp_idx = dum_idx;
            if (dum_idx < config.syncActs * config.syncRows) tmp_idx = tmp_idx % config.syncRows;
            else tmp_idx = (tmp_idx - config.syncActs * config.syncRows) % config.syncRem + config.syncRows;

            Mapping tmp = dum_rows[iters][tmp_idx];
            if (row2col.find(tmp.get_row()) == row2col.end())
            {
                row2col[tmp.get_row()] = 0;
            }
            for (int bk_offset = 0; bk_offset < config.num_banks; bk_offset++)
            {
                tmp.set_bank((base_bank + config.bk_stride * bk_offset) % NUM_BANKS);
                tmp.set_column(row2col[tmp.get_row()]);
                dumaddrs[iters-1].push_back((volatile char *)tmp.to_virt());
                cnt_dum++;
            }
            // agg_max = tmp.to_virt() > agg_max ? tmp.to_virt() : agg_max;
            for (int col_inc = 0; col_inc < config.col_stride; col_inc++)
            {
                tmp.increment_column_cb();
            }
            row2col[tmp.get_row()] = tmp.get_column();
            dum_idx = (dum_idx + 1);
        }
    }

    search_size = agg_max - search_base;
    Mapping search_base_d;
    search_base_d.decode_new_address(search_base - (1<<20));
    Mapping search_end_d;
    search_end_d.decode_new_address(search_base + search_size + (1<<20));

    if (config.verbose)
    {
        std::cerr << "\nSearch from " << search_base_d.ret_str() << " to " << search_end_d.ret_str();
        std::cerr << ", 0x" << std::hex << search_base << " - 0x" << (search_base + search_size) << std::dec;
        std::cerr << ", size: " << std::dec << search_size << std::dec << std::endl;
    }

    int num_addrs = addrs.size();
    int num_sync_addrs = sync_addrs.size();
    bool print_patt = false;
    std::stringstream patt;

    if (false) {
        print_patt = true;
        patt << "!" << cnt_ref << "/" << cnt_agg << "/" << cnt_dum << "/tot." << num_addrs << " Sync addrs: ";
        for (int i = 0; i < num_sync_addrs; i++)
        {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t) sync_addrs[i]);
            patt << std::dec << i << ":" << tmp.ret_str() << " ";
        }
        patt << std::endl;
        
        patt  << " Pattern Addrs: ";
        for (int i = 0; i < num_addrs; i++)
        {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t) addrs[i]);
            patt << std::dec << i << ":" << tmp.ret_str() << " ";
        }
        patt << std::endl;

        patt  << " Dum Addrs: ";

        for (int iter = 0; iter < config.pattern_iters -1 ; iter++) {
        for (int i = 0; i < dumaddrs[iter].size(); i++)
        {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t) dumaddrs[iter][i]);
            patt << std::dec << i << ":" << tmp.ret_str() << " ";
        }
        patt << std::endl;
        }

        patt << std::endl;
    }
    /////////////////////////////

//////// Write to rows //////////
    {
        memset((void *)search_base, config.data, search_size);
        uintptr_t idx = search_base;

        while (idx < search_base + search_size)
        {
            clflushopt((volatile void *)idx);
            idx += 64;
        }
        //for (int k = 0; k < pattern_addrs; k++)
        //{
        //    Mapping tmp = victim;
        //    tmp.set_row(tmp.get_row() + hammering_pattern[k]);
        //    write_to_row(tmp, ~data); // agg1
        //}

        for (int i = 0; i < num_addrs; i++)
        {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t) addrs[i]);
            write_to_row(tmp, ~config.data); 
        }
    }

    unsigned cycles_low, cycles_high, cycles_low1, cycles_high1;
    unsigned gl_cycles_low, gl_cycles_high, gl_cycles_low1, gl_cycles_high1;
    struct timespec t1, t2;
    unsigned cycles_total = 0;

    volatile char* init_addr = (volatile char*) base_mapping.to_virt();

    volatile char* addrs_arr[addrs.size()];
    volatile char* sync_addrs_arr[sync_addrs.size()];

    for (int base = 0; base < num_addrs; base += 1)
    {
        addrs_arr[base] = addrs[base];
    }
    {
        sync_addrs_arr[0] = sync_addrs[0];
    }

    for (int i = 0; i < NUM_ROWS / 4; i++)
    {
        Mapping tmp = base_mapping;
        tmp.set_row(tmp.get_row() + i + NUM_ROWS / 4);
        *(volatile char *)tmp.to_virt();
    }


    for (int j = 0; j < 10; j++)
        sched_yield();

    int rounds = config.rounds;
#ifdef TIME_GLOBAL
    clock_gettime(CLOCK_REALTIME, &tglob1);
#endif

    while (true) {
       cycles_low = rdtscp();
       *init_addr;
       cycles_high = rdtscp();
       if (cycles_high - cycles_low > 1000) break;
        clflushopt(init_addr);
    }

    // For each iteration, activate & read with the specified amount; and refresh again
    //std::cerr << "stride: ";
    for (int j = 0; j < rounds; j++)
    //while (true)
    {
        int ref_cnt = 0;
        int sync_cnt = 0;

        for (int base = 0; base < num_addrs; base += 1)
        {
                *addrs[base];
                volatile int tmp = 0;
               clflushopt((volatile void*) addrs[base]);
        }
        //while (ref_cnt<config.ref_iters)
        //{
        //    cycles_low = rdtscp();
        //    *sync_addrs_arr[0];
        //    cycles_high = rdtscp();
        //    sync_cnt++;
        //    if (cycles_high - cycles_low > 1000) ref_cnt++;
        //    clflushopt(sync_addrs_arr[0]);
        //    //for (int i = 0; i < config.nops; i++)
        //    //{
        //    //    tmp ^= tmp;
        //    //}
        //}

        //for (int i = 0; i < config.pattern_iters - 1; i++)
        //{
        //    for (int j = 0; j < config.actsPerSync; j++)
        //    {
        //        *dumaddrs[i][j];
        //        clflushopt((volatile void *)dumaddrs[i][j]);
        //    }
        //    // ref_cnt = 0;
        //}
        //while (true)
        //{
        //    cycles_low = rdtscp();
        //    *sync_addrs[0];
        //    cycles_high = rdtscp();
        //    clflushopt(sync_addrs[0]);
        //    if (cycles_high - cycles_low > 1000)
        //        break;
        //}

        // lfence();
    } // =================== HAMMER END ====================================

#ifdef TIME_GLOBAL
    clock_gettime(CLOCK_REALTIME, &tglob2);
#endif
    // ========================== FIN.  ================================

    asm volatile("mfence");

    for (int j = 0; j < 10; j++)
        sched_yield();

    // accumulate the total number of bitflips with the given activation count & read number across all tested victim rows

    for (int i = 0; i < num_addrs; i++)
    {
        Mapping tmp;
        tmp.decode_new_address((uintptr_t)addrs[i]);
        write_to_row(tmp, config.data);
    }

    int bitflips = 0;

    {
        bitflips = check_range(search_base, search_base + search_size, config.data, config.verbose);
    }

    // median of record
    if (config.verbose)
    {
    //report_time(tglob1, tglob2, rounds);
    report_time(tglob1, tglob2, 1000000);

        std::cout << " | Flips: " << bitflips;
        if (bitflips > 0)
            std::cout << " | FLIP";

        std::cout << std::endl;
        std::cerr << std::endl;

        std::cout << patt.str();
    }
    return bitflips;


}

int do_intel(RunConfig config)
{
    uint64_t data = config.data;
    int iteration_per_victim_ = config.rounds;
    int victim_bank = config.tar_bk;
    int victim_offset = config.tar_row;
    int dummmy_stride = config.dummy_stride;
    int num_banks = config.num_banks;
    bool do_sync = config.sync;

    int num_flush_group = config.num_flush_group;

    std::string name = "intel";
    std::cerr << std::setw(20) << std::left << std::setfill(' ') << name;
    std::cout << std::setw(20) << std::left << std::setfill(' ') << name;
    std::stringstream name_config; 
    name_config << "| 0x" << std::hex << (data & 0xf) << std::dec << "/" << iteration_per_victim_ 
              << "/" << config.ref_iters
              << "/" << config.dummy_rows
              << "/" << config.dummy_acts
              << "/" << config.dummy_stride
              << "/" << config.press_acts
              << "/" << config.press_rds
              << "/" << config.press_rows
              << "/" << config.press_offset
              << "/" << config.col_stride
              << "/" << config.fence_stret
              << "/" << config.arr_nops
              << "/" << config.nops
              << "/" << std::hex << (config.data & 0xf) << std::dec;
              
    std::cout << name_config.str();
    std::cerr << name_config.str();
    int iteration_per_victim = iteration_per_victim_;

    Mapping base_mapping; Mapping victim;


    base_mapping.decode_new_address(mem_base);
    base_mapping.reset_column();

    struct timespec tglob1, tglob2;

    victim = Mapping(base_mapping);
    for (int j = 0; j < victim_offset; j++)
        victim.increment_row();
    victim.set_bank(victim_bank);

    uintptr_t search_size = (1 << 20) * 256;
    uintptr_t search_base = victim.to_virt();

    std::vector<volatile char *> addrs;
    std::map<int, int> row2col;

    uintptr_t agg_max = 0;

    int row_idx = 0; 
    int press_row_offset = 1;
    int dummy_offset = press_row_offset + (config.press_rows-1) * config.press_stride;
    int dummy_stride = config.dummy_stride;

    // Dummy
    for (int k = 0; k < config.press_offset; k++)
    {
        Mapping tmp = victim;
        row_idx = (row_idx+1) % config.dummy_rows;
        tmp.set_row(tmp.get_row() + row_idx * dummy_stride + dummy_offset);
        int base_bank = tmp.get_bank();

        if (row2col.find(tmp.get_row()) == row2col.end())
        {
            row2col[tmp.get_row()] = 0;
        }

        for (int bk_offset = 0; bk_offset < num_banks; bk_offset++)
        {
            tmp.set_bank(base_bank + 32 * bk_offset);
            tmp.set_column(row2col[tmp.get_row()]);
            addrs.push_back((volatile char *)tmp.to_virt());
        }
        agg_max = tmp.to_virt() > agg_max ? tmp.to_virt() : agg_max;
         for (int col_inc = 0; col_inc < config.col_stride; col_inc++) {
             tmp.increment_column_cb();
         }
        row2col[tmp.get_row()] = tmp.get_column();
    }

    for (int i = 0; i < config.press_acts; i++)
    {
        for (int k = 0; k < config.press_rds; k++)
        {
            Mapping tmp = victim;
            tmp.set_row(tmp.get_row() + press_row_offset);
            int base_bank = tmp.get_bank();

            if (row2col.find(tmp.get_row()) == row2col.end())
            {
                row2col[tmp.get_row()] = 0;
            }

            for (int bk_offset = 0; bk_offset < num_banks; bk_offset++)
            {
                tmp.set_bank(base_bank + 32 * bk_offset);
                tmp.set_column(row2col[tmp.get_row()]);
                addrs.push_back((volatile char *)tmp.to_virt());
            }
            agg_max = tmp.to_virt() > agg_max ? tmp.to_virt() : agg_max;
            row2col[tmp.get_row()] = tmp.get_column();
        }

        for (int j = 1; j < config.press_rows; j++)
        {
            {
                Mapping tmp = victim;
                tmp.set_row(tmp.get_row() + press_row_offset + config.press_stride * j);
                int base_bank = tmp.get_bank();

                if (row2col.find(tmp.get_row()) == row2col.end())
                {
                    row2col[tmp.get_row()] = 0;
                }

                for (int bk_offset = 0; bk_offset < num_banks; bk_offset++)
                {
                    tmp.set_bank(base_bank + 32 * bk_offset);
                    tmp.set_column(row2col[tmp.get_row()]);
                    addrs.push_back((volatile char *)tmp.to_virt());
                }
                agg_max = tmp.to_virt() > agg_max ? tmp.to_virt() : agg_max;
                row2col[tmp.get_row()] = tmp.get_column();
            }
        }
    }
    for (int k = config.press_offset + config.press_acts * config.press_rows; k < config.dummy_acts; k++)
    {
        Mapping tmp = victim;

        row_idx = (row_idx+1) % config.dummy_rows;
        tmp.set_row(tmp.get_row() + row_idx * dummy_stride + dummy_offset);
        int base_bank = tmp.get_bank();

        if (row2col.find(tmp.get_row()) == row2col.end())
        {
            row2col[tmp.get_row()] = 0;
        }

        for (int bk_offset = 0; bk_offset < num_banks; bk_offset++)
        {
            tmp.set_bank(base_bank + 32 * bk_offset);
            tmp.set_column(row2col[tmp.get_row()]);
            addrs.push_back((volatile char *)tmp.to_virt());
        }
        agg_max = tmp.to_virt() > agg_max ? tmp.to_virt() : agg_max;

        row2col[tmp.get_row()] = tmp.get_column();
    }

    search_size = agg_max - search_base;

    Mapping search_base_d;
    search_base_d.decode_new_address(search_base);
    Mapping search_end_d;
    search_end_d.decode_new_address(search_base + search_size);

    if (false)
    {
        std::cerr << "\nSearch from " << search_base_d.ret_str() << " to " << search_end_d.ret_str();
        std::cerr << ", 0x" << std::hex << search_base << " - 0x" << (search_base + search_size) << std::dec;
        std::cerr << ", size: " << std::dec << search_size << std::dec << std::endl;
    }

    int num_addrs = addrs.size();

    if (false) {
        std::cout << std::endl << addrs.size() << " Pattern Addrs: ";
        for (int i = 0; i < num_addrs; i++) {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t)addrs[i]);
            std::cout << i << ":" << std::dec << tmp.ret_str() << " ";
        }
        std::cout << std::endl;

        std::cout << std::endl << addrs.size() << " Phys: ";
        for (int i = 0; i < num_addrs; i++) {
            std::cout << std::dec << i << ":" << " 0x" << std::hex << get_physaddr((uintptr_t)addrs[i]) << " ";
        }
        std::cout << std::endl;
    }

    //////// Write to rows //////////
    {
        memset((void *)search_base, data, search_size);
        uintptr_t idx = search_base;

        while (idx < search_base + search_size)
        {
            clflushopt((volatile void *)idx);
            idx += 64;
        }
        for (int i = 0; i < num_addrs; i++)
        {
            Mapping tmp;
            tmp.decode_new_address((uintptr_t)addrs[i]);
            write_to_row(tmp, ~data);
        }
    }

    for (uintptr_t idx = mem_base; idx < mem_base + (1ULL << 23); idx+=80) {
        *(volatile uintptr_t *) idx;
        clflushopt((volatile void *)idx);
    }

    unsigned cycles_low, cycles_high, cycles_low1, cycles_high1;
    unsigned gl_cycles_low, gl_cycles_high, gl_cycles_low1, gl_cycles_high1;
    struct timespec t1, t2;
    unsigned cycles_total = 0;

    volatile char *sync_addr = (volatile char *)base_mapping.to_virt();
    int tmp = 0;
    num_flush_group = 72;

    volatile char *addrs_c[addrs.size()];
    for (int i = 0; i < addrs.size(); i++)
    {
        addrs_c[i] = addrs[i];
    }

    for (int j = 0; j < 10; j++)
        sched_yield();

#ifdef TIME_GLOBAL
    clock_gettime(CLOCK_REALTIME, &tglob1);
#endif

    if (config.fence_stret == 1) // m
        hammer_pattern_unjitted_m(config.rounds, addrs, config.ref_iters);
    else
        hammer_pattern_unjitted_nops_mfence_arr(config.rounds, addrs_c, addrs.size(), config.arr_nops, config.nops);

#ifdef TIME_GLOBAL
    clock_gettime(CLOCK_REALTIME, &tglob2);
#endif
    // ========================== FIN.  ================================

    asm volatile("mfence");


    // accumulate the total number of bitflips with the given activation count & read number across all tested victim rows

    for (int i = 0; i < num_addrs; i++)
    {
        Mapping tmp;
        tmp.decode_new_address((uintptr_t)addrs[i]);
        write_to_row(tmp, data);
    }

    int bitflips = 0;

    {
        bitflips = check_range(search_base, search_base + search_size, data, true);
    }

    // median of record
    if (iteration_per_victim > 1)
    {
        uint64_t time_diff = ((tglob2.tv_sec - tglob1.tv_sec) * 1000000000 + (tglob2.tv_nsec - tglob1.tv_nsec));
        std::cerr << " | " << std::dec << ((tglob2.tv_sec - tglob1.tv_sec) * 1000000000 + (tglob2.tv_nsec - tglob1.tv_nsec)) / iteration_per_victim << "ns/iter, " << (tglob2.tv_sec - tglob1.tv_sec) << "s " << time_diff;
        std::cout << " | " << std::dec << ((tglob2.tv_sec - tglob1.tv_sec) * 1000000000 + (tglob2.tv_nsec - tglob1.tv_nsec)) / iteration_per_victim << "ns " << time_diff;
    }

    std::cout << " | Flips: " << bitflips;
    std::cout << " | Tar: " << victim.ret_str();
    if (bitflips > 0)
        std::cout << " | FLIP";

    std::cout << std::endl;
    std::cerr << std::endl;
    return bitflips;
}



int do_trrpress(uint64_t data, int victim_bank, int victim_offset, int no_aggr_acts, int no_reads, int no_dummies, int no_dummy_acts, int stride, int num_banks, int num_aggrs)
{
    // std::string name = "TRRPRSS";
    std::string name = "TRRPRSS" + std::to_string(num_aggrs);
    std::cerr << std::setw(20) << std::left << std::setfill(' ') << name;
    std::cout << std::setw(20) << std::left << std::setfill(' ') << name;
    std::cout << "| 0x" << std::hex << (data & 0xf) << std::dec << "/" << no_aggr_acts << "/" << no_reads << "/" << no_dummies << "/" << no_dummy_acts << "/" << num_banks;

    // this is pretty arbitrary, we keep hammering for a long time
    int iteration_per_victim = 8205 * 100;
    int tot_dummies = no_dummies * num_banks;

    // addressing for victim, aggressor, and dummy rows
    Mapping base_mapping;
    Mapping victim;
    Mapping aggr_rows[num_aggrs];
    Mapping aggr_base;
    Mapping dummy_rows[no_dummies];


    int tmp = 0;

    base_mapping.decode_new_address(mem_base);
    base_mapping.reset_column();

    struct timespec tglob1, tglob2;

    victim = Mapping(base_mapping);
    victim.set_row(victim_offset);
    victim.set_bank(victim_bank);

    uintptr_t search_size = (1 << 25);
    uintptr_t search_base = victim.to_virt() - (search_size / 2);

    // find aggressor rows, the ones that are adjacent to victim row
    aggr_base = Mapping(victim);

    for (int i = 0; i < num_aggrs; i++)
    {
        aggr_rows[i] = aggr_base;
        aggr_base.decrement_row();
        aggr_base.decrement_row();
        aggr_base.decrement_row();
    }

    // report the victim & aggressor rows being tested.
    std::cout << "|";
    std::cout << " a. " << aggr_rows[0].ret_str(PRINT_BANK ^ PRINT_ROW);

    // assign somehow nearby rows to dummy row addresses
    for (int j = 0; j < no_dummies; j++)
    {
        dummy_rows[j] = Mapping(victim);
        for (int k = 0; k < j + 100; k++)
            dummy_rows[j].increment_row();
    }

    // initialize the victim and surrounding rows with the checkerboard pattern
    int traverse_size = ROW_TRAVERSE_SIZE / 2;

    volatile unsigned long long *aggr_a[traverse_size * num_aggrs];
    volatile unsigned long long *dummy_a[no_dummy_acts * tot_dummies];

    int col_no[traverse_size];
    for (int j = 0; j < traverse_size; j++)
    {
        col_no[j] = j * stride * 64 >= ROW_SIZE ? ROW_SIZE - 1 : j * stride * 64;
    }

    {
        memset((void *)search_base, data, search_size);
        uintptr_t idx = search_base;

        while (idx < search_base + search_size)
        {
            clflushopt((volatile void *)idx);
            idx += 64;
        }

        for (int i = 0; i < num_aggrs; i++)
        {
            write_to_row(aggr_rows[i], ~data); // agg1
        }
    }

    // aggr_a stores pointers to aggr rows
    for (int i = 0; i < num_aggrs; i++)
    {
        for (int j = 0; j < traverse_size; j++)
        {
            aggr_a[i * num_aggrs + j] = (volatile unsigned long long *)(aggr_rows[i].to_virt());
            for (int k = 0; k < stride; k++)
            {
                aggr_rows[i].increment_column_cb();
            }
        }
    }

    for (int i = 0; i < num_aggrs; i++)
    {
        aggr_rows[i].reset_column();
    }

    // dummy_a stores pointers to dummy rows
    // std::cerr << "dummy: ";
    for (int j = 0; j < no_dummy_acts; j++)
    {
        for (int k = 0; k < no_dummies; k++)
        {
            for (int l = 0; l < num_banks; l++)
            {
                dummy_rows[k].set_bank((victim_bank + l) % NUM_BANKS);
                dummy_a[j * tot_dummies + k * num_banks + l] = (volatile unsigned long long *)(dummy_rows[k].to_virt());
            }
            // dummy_rows[k].increment_column_cb();
        }
    }

    for (int k = 0; k < no_dummies; k++)
    {
        dummy_rows[k].reset_column();
    }

    unsigned cycles_low, cycles_high, cycles_low1, cycles_high1;
    unsigned gl_cycles_low, gl_cycles_high, gl_cycles_low1, gl_cycles_high1;
    struct timespec t1, t2;
    unsigned cycles_total = 0;

    // warmup the record vector
    record.clear();
    for (int j = 0; j < iteration_per_victim; j++)
        record.push_back(0);

    int dummy_acts_halved = no_dummy_acts / 2;

    for (int j = 0; j < 10; j++)
        sched_yield();

#ifdef TIME_GLOBAL
    clock_gettime(CLOCK_REALTIME, &tglob1);
#endif
    // For each iteration, activate & read with the specified amount; and refresh again
    for (int j = 0; j < iteration_per_victim; j++)
    {
        // perform dummy accesses to bypass the TRR mechanism
        for (int k = 0; k < no_dummy_acts; k++)
        {
            //*(dummy_a[0]);
            for (int l = 0; l < tot_dummies; l++)
            {
                //*(dummy_a[k * no_dummies + l]);
                tmp ^= *(dummy_a[l]);
            }
            // asm volatile("mfence");
            for (int l = 0; l < tot_dummies; l++)
            {
                // asm volatile("clflushopt (%0)" : : "r"(dummy_a[k * no_dummies + l]) : "memory");
                asm volatile("clflushopt (%0)" : : "r"(dummy_a[l]) : "memory");
            }
        }
        asm volatile("lfence");
        asm volatile("mfence");
        {
            //  For each activation read both aggressors no_reads times, which will adjust the aggressor on time
            for (int i = 0; i < num_aggrs; i++)
            {
                for (int j = 0; j < no_reads; j++)
                {
                    tmp ^= *(aggr_a[i * num_aggrs + j]);
                    asm volatile("clflushopt (%0)" : : "r"(aggr_a[i * num_aggrs + j]) : "memory");
                }
            }
            asm volatile("mfence");
        }
    } // =================== HAMMER END ====================================

#ifdef TIME_GLOBAL
    clock_gettime(CLOCK_REALTIME, &tglob2);
#endif
    // ========================== FIN.  ================================

    asm volatile("mfence");

    for (int j = 0; j < 10; j++)
        sched_yield();

    // accumulate the total number of bitflips with the given activation count & read number across all tested victim rows

    for (int i = 0; i < num_aggrs; i++)
    {
        write_to_row(aggr_rows[i], data); // agg1
    }

    int bitflips = 0;

    bitflips = check_range(search_base, search_base + search_size, data, true);

    // median of record
    if (iteration_per_victim > 1)
    {
        std::cerr << " | " << std::dec << ((tglob2.tv_sec - tglob1.tv_sec) * 1000000000 + (tglob2.tv_nsec - tglob1.tv_nsec)) / iteration_per_victim << "ns";
        std::cout << " | " << std::dec << ((tglob2.tv_sec - tglob1.tv_sec) * 1000000000 + (tglob2.tv_nsec - tglob1.tv_nsec)) / iteration_per_victim << "ns";
    }

    std::cout << " | Flips: " << bitflips;
    if (bitflips > 0)
        std::cout << " | FLIP";

    std::cout << std::endl;
    std::cerr << std::endl;
    return bitflips;
}

__attribute__((optimize("unroll-loops"))) int measure_2addrs(uintptr_t addr1, uintptr_t addr2)
{
    int sample_iters = 10000;
    int time_samples[sample_iters];
    unsigned cycles_low, cycles_high, cycles_low1, cycles_high1, prev_val;

    volatile unsigned long long *vaddr1 = (volatile unsigned long long *)addr1;
    volatile unsigned long long *vaddr2 = (volatile unsigned long long *)addr2;

    asm volatile("RDTSCP\n\t"
                 "mov %%edx, %0\n\t"
                 "mov %%eax, %1\n\t" : "=r"(cycles_high), "=r"(cycles_low)::"%rax", "%rbx", "%rcx", "%rdx");

    for (int i = 0; i < sample_iters; i++)
    {
        // prev_val = cycles_low;
        // asm volatile("lfence");
        asm volatile("mfence");

        asm volatile("RDTSCP\n\t"
                     "mov %%edx, %0\n\t"
                     "mov %%eax, %1\n\t" : "=r"(cycles_high1), "=r"(cycles_low1)::"%rax", "%rbx", "%rcx", "%rdx");

        // Test <no_tries> times and average # of cycles
        // for (int k = 0; k < 2; k++)
        {
            *(vaddr1);
            // asm volatile("clflushopt (%0)" : : "r"(vaddr1) : "memory");
            *(vaddr2);
            // asm volatile("clflushopt (%0)" : : "r"(vaddr2) : "memory");
        }
        asm volatile("mfence");

        asm volatile("RDTSCP\n\t"
                     "mov %%edx, %0\n\t"
                     "mov %%eax, %1\n\t" : "=r"(cycles_high), "=r"(cycles_low)::"%rax", "%rbx", "%rcx", "%rdx");

        asm volatile("clflushopt (%0)" : : "r"(vaddr1) : "memory");
        asm volatile("clflushopt (%0)" : : "r"(vaddr2) : "memory");
        // asm volatile("mfence");
        time_samples[i] = cycles_low - cycles_low1;
        // time_samples[i] = cycles_low - prev_val;
    }

    std::sort(time_samples, time_samples + (sizeof(time_samples) / sizeof(time_samples[0])));
    // std::cerr << std::hex << (uintptr_t) vaddr1 << "/" << (uintptr_t) vaddr2;
    // std::cerr << " Size: " << std::dec << sizeof(time_samples) / sizeof(time_samples[0]) << " " << time_samples[0] << " " << time_samples[sample_iters / 2] << " " << time_samples[sample_iters -1] << std::endl;

    return time_samples[sample_iters / 2];
    // return time_samples[sample_iters / 10];
}


__attribute__((optimize("unroll-loops"))) int verify_addr()
{
    std::cout << "Running verify_addr suite" << std::endl;
    Mapping test;
    test.decode_new_address(mem_base);
    test.to_virt();
    std::cout << "Base vaddr to DRAM & DRAM to vaddr checks out" << std::endl;

    int test_iters = 10;

    // initialize mt PRNG
    // rng.seed(1337);
    // int no_of_rows = (1ULL << 30) / ROW_SIZE; // Total num. of rows across all banks
    // std::uniform_int_distribution<unsigned> dist(0, no_of_rows);
    int sample_iters = 10000;
    struct timespec t1, t2;
    unsigned prev_val;

    int num_banks = 1;
    int num_rows = 2; // max. 2

    std::cout << "Test Bank Addr Function" << std::endl;

    int time_samples[sample_iters];

    uintptr_t mult_dum[NUM_BANKS][2];
    Mapping tmp1;
    tmp1.decode_new_address(mem_base);
    tmp1.reset_column();
    tmp1.set_bank(0);

    Mapping tmp2 = tmp1;
    tmp2.set_bank(0);
    // tmp2.set_row(tmp1.get_row() + 1);
    tmp2.set_row(tmp1.get_row() + 32);
    tmp2.set_column(0);
    // tmp2.reset_column();

    // Test Bank
    for (int j = 0; j < NUM_BANKS; j++)
    {
        std::cerr << std::dec << tmp1.ret_str() << std::hex << " v.0x" << tmp1.to_virt() << " ";
        std::cerr << std::dec << tmp2.ret_str() << std::hex << " v.0x" << tmp2.to_virt() << std::endl;
        mult_dum[j][0] = (tmp1.to_virt());
        mult_dum[j][1] = (tmp2.to_virt());
        tmp1.increment_bank();
        tmp2.increment_bank();
    }

    int tot_addrs = 2;

    for (int i = 1; i < NUM_BANKS; i++)
    {
        std::cout << i << ": ";
        for (int j = 1; j < NUM_BANKS; j++)
        {
            std::cout << std::dec << measure_2addrs(mult_dum[i][0], mult_dum[j][1]) << " ";
        }
        std::cout << std::endl;
    }
    std::cout << std::endl;

    // Test Col
    tmp1.set_bank(0);
    tmp2.set_bank(0);
    tmp1.set_row(0);
    tmp2.set_row(0);
    for (int j = 0; j < ROW_SIZE / 64; j++)
    {
        std::cerr << std::dec << tmp1.ret_str() << std::hex << " v.0x" << tmp1.to_virt() << " ";
        std::cerr << std::dec << tmp2.ret_str() << std::hex << " v.0x" << tmp2.to_virt() << std::endl;
        mult_dum[j][0] = (tmp1.to_virt());
        mult_dum[j][1] = (tmp2.to_virt());
        tmp1.increment_column_cb();
        tmp2.increment_column_cb();
    }

    for (int i = 0; i < ROW_SIZE / 64; i++)
    {
        std::cout << i << ": ";
        for (int j = 0; j < ROW_SIZE / 64; j++)
        {
            std::cout << std::dec << measure_2addrs(mult_dum[i][0], mult_dum[j][1]) << " ";
        }
        std::cout << std::endl;
    }
    std::cout << std::endl;

    exit(0);
    return 0;
}

void physical_address_hammer(bool is_verify, int num_ranks, int num_bank_groups, int num_banks, bool samsung, bool intel)
{
    // Allocate a large contiguous chunk of memory
    ulong MEM_SIZE = 1ULL << 30ULL;

    volatile char *start_address = (volatile char *)0x2000000000;
    const std::string hugetlbfs_mountpoint = "/mnt/huge/buff";
    volatile char *target = nullptr;
    FILE *fp;
    fp = fopen(hugetlbfs_mountpoint.c_str(), "w+");
    if (fp == nullptr)
    {
        std::cerr << "Could not mount superpage" << std::endl;
        exit(EXIT_FAILURE);
    }
    auto mapped_target = mmap((void *)start_address, MEM_SIZE, PROT_READ | PROT_WRITE,
                              MAP_SHARED | MAP_ANONYMOUS | MAP_HUGETLB | (30UL << MAP_HUGE_SHIFT), fileno(fp), 0);
    if (mapped_target == MAP_FAILED)
    {
        perror("mmap");
        exit(EXIT_FAILURE);
    }
    target = (volatile char *)mapped_target;
    memset((void *)target, 0xff, MEM_SIZE);

    std::cerr << "Mounted superpage at v." << std::hex << (uintptr_t)target << "/ p." << get_physaddr((uint64_t)target) << std::dec << std::endl;
    std::cout << "!Mounted superpage at v." << std::hex << (uintptr_t)target << "/ p." << get_physaddr((uint64_t)target) << std::dec << std::endl;

    Mapping::base_address = (uintptr_t)target;
    mem_base = (uintptr_t)target;

    Mapping::initialize((volatile char *)mem_base, num_ranks, num_bank_groups, num_banks, samsung, intel);

    if (false)
    {
        verify_addr(); // test inverse functions & does sidechannel test
    }
    else if (false)
    { 
        uint64_t data_patt[4] = {0xffffffffffffffff, 0x0000000000000000, 0x5555555555555555, 0xaaaaaaaaaaaaaaaa};
        for (int i = 0; i < 10; i++)
        {
            for (int target_row = 64; target_row < 300; target_row++)
            {
                for (int no_banks = 2; no_banks < 65; no_banks++)
                {
                    do_trrespass(data_patt[2], 0, target_row, 2, 1, 1);
                }
            }
        }
    }
    else if (!intel)
    { 
        uint64_t data_patt[4] = {0xffffffffffffffff, 0x0000000000000000, 0x5555555555555555, 0xaaaaaaaaaaaaaaaa};
        MCConfig config;

        int rounds = 80000;
        int bk_stride = 0;
        int pattern_iters = 1;
        int hgDumIter = 1;
        int hgDumActs = 0;
        int dumRows = 286;
        int syncRows = 1;
        int syncRem = 0;
        int syncActs = 0;
        int syncIter = 1;
        int actsPerSync = 286; // x4
        config.trrTest = true;
        int trrOffset = 0;
        int trrActs = 0;
        int data_idx = 0;

        // zen 4 opt
        int num_banks = 1; int actsPerIter = 280; int refIter = 3; int refRows = 1; int refAccs = 1; int refActs = 1; int aggRows = 4; int aggActs = 20; int aggRd = 1; int aggInv = 0; int offset = 40; int nops = 6; int pattern_sel = 1;

        // zen 5 opt
        //int num_banks = 2; int actsPerIter = 250; int refIter = 1; int refRows = 1; int refAccs = 1; int refActs = 1; int aggRows = 8; int aggActs = 10; int aggRd = 1; int aggInv = 0; int offset = 40; int nops = 7; int pattern_sel = 1;
        {

            for (int target_row = 70; target_row < 170; target_row++)
                for (int tar_bk = 0; tar_bk < NUM_BANKS; tar_bk++)
                        for (uint64_t data_idx = 0; data_idx < 4; data_idx++)
                        {
                            config.tar_row = target_row;
                            config.tar_bk = tar_bk;

                            config.pattern_iters = 1;
                            config.actsPerIter = actsPerIter;
                            config.offset = offset;

                            config.num_banks = num_banks;
                            config.bk_stride = bk_stride;

                            config.refRows = refRows;
                            config.ref_iters = refIter;
                            config.refActs = refActs;
                            config.refAccs = refAccs;

                            config.dumRows = dumRows;
                            config.hgDumIter = hgDumIter;
                            config.hgDumActs = hgDumActs;

                            config.aggRows = aggRows;
                            config.aggActs = aggActs;
                            config.aggRd = aggRd;
                            config.aggInv = aggInv;
                            config.nops = nops;

                            config.actsPerSync = actsPerSync;

                            config.syncRows = syncRows;
                            config.syncActs = syncActs;
                            config.syncRem = syncRem;

                            config.rounds = rounds;

                            config.trrActs = trrActs;
                            config.trrOffset = trrOffset;

                            config.data = data_patt[data_idx];

                            int flips = 0;

                            config.verbose = true;

                            // Get num flips.
                            for (int iters = 0; iters < 1; iters++)
                            {
                                if (pattern_sel == 0)
                                {
                                    do_fullmchammer_syncd_dummy(config);
                                }
                                else if (pattern_sel == 1)
                                {
                                    do_fullmchammer_sync_arr_dummy_arr(config);
                                }
                            }
                        }
            std::cout << "Tot. Flips: " << found_flips.size() << std::endl;
            std::cerr << "Tot. Flips: " << found_flips.size() << std::endl;
            for (Mapping flip : found_flips)
            {
                std::cout << flip.ret_str() << std::endl;
                std::cerr << flip.ret_str() << std::endl;
            }
            exit(1);
        }
    }
    else
    {
        const int experiment_count = 10;
        uint64_t data_patt[4] = {0xffffffffffffffff, 0x0000000000000000, 0x5555555555555555, 0xaaaaaaaaaaaaaaaa};

        std::cout << "!Pattern Name | no_aggr_acts/no_reads/no_dummies/no_dummy_acts | Aggs | [Flips] | Med. iter time | no Flips" << std::endl;

        int checked_rows = 0;

        // 12th gen Vec best
        // int dummy_acts = 48; int dummy_stride = 16; int press_acts = 3; int press_rds = 1; int press_rows = 3; int press_offset = 10; int col_stride = 0; int ref_iters = 1; int fence = 1; int arr_nops = 14; int nops = 0;

        // 12th gen Arr best
        int dummy_acts = 48; int dummy_stride = 16; int press_acts = 4; int press_rds = 1; int press_rows = 3; int press_offset = 11; int col_stride = 0; int ref_iters = 2; int fence = 5; int arr_nops = 14; int nops = 0; 
        
        // 13th gen best
        // int dummy_acts = 54; int dummy_stride = 16; int press_acts = 3; int press_rds = 1; int press_rows = 2; int press_offset = 15; int col_stride = 0; int ref_iters = 1; int fence = 1; int arr_nops = 0; int nops = 0;

        RunConfig config;
        config.data = data_patt[2];
        config.press_stride = 16;
        config.num_banks = 1;

        std::cout << "Base Config: " << config.ret_str() << std::endl;

        int flips = 0;
        int iters = 0;
        {
            for (int target_row = 70; target_row < 170; target_row += 1)
                for (int target_bk = 0; target_bk < NUM_BANKS; target_bk += 1)
                    for (int data_idx = 0; data_idx < 4; data_idx++)
                    {
                        config.press_rds = press_rds;
                        config.press_rows = press_rows;
                        config.press_offset = press_offset;
                        config.press_acts = press_acts;
                        config.col_stride = col_stride;

                        config.dummy_rows = dummy_acts;
                        config.dummy_acts = dummy_acts;
                        config.dummy_stride = dummy_stride;
                        config.tar_row = target_row;
                        config.tar_bk = target_bk;
                        config.nops = nops;
                        config.arr_nops = arr_nops;
                        config.ref_iters = ref_iters;

                        config.fence_stret = fence;
                        config.data = data_patt[data_idx];

                        config.rounds = 20000000;

                        int flips = 0;
                        flips += do_intel(config);

                        iters++;
                        std::cerr << "Flip: " << failed_configs.size() << "/" << success_configs.size() << "/" << iters << std::endl;
                    }
        }
        std::cout << "Tot. Flips: " << found_flips.size() << std::endl;
        std::cerr << "Tot. Flips: " << found_flips.size() << std::endl;
        for (Mapping flip : found_flips)
        {
            std::cout << flip.ret_str() << std::endl;
            std::cerr << flip.ret_str() << std::endl;
        }
        exit(1);
    }
}

int main(int argc, char *argv[])
{
    std::cerr << "ROW_SIZE: " << ROW_SIZE << " ROW_TRAVERSE_SIZE: " << ROW_TRAVERSE_SIZE << " NUM_ROWS in 1GB: " << NUM_ROWS << std::endl;
    std::cout << "!ROW_SIZE: " << ROW_SIZE << " ROW_TRAVERSE_SIZE: " << ROW_TRAVERSE_SIZE << " NUM_ROWS in 1GB: " << NUM_ROWS << std::endl;

    int index;
    int o;
    std::string line;

    bool is_verify = false;
    // number of victim rows to hammer

    int rank = -1, bankgroup = -1, bank = -1;
    bool samsung = false, intel = false;

    static struct option long_options[] = {{"verify", no_argument, 0, 'vg:'}, {"rank", required_argument, 0, 'r'}, {"group", required_argument, 0, 'g'}, {"bank", required_argument, 0, 'b'}, {0, 0, 0, 0}};

    while ((o = getopt_long(argc, argv, "vr:g:b:is", long_options, &index)) != -1)
    {
        switch (o)
        {
        case 'v':
        {
            is_verify = true;
            break;
        }
        case 'r':
        {
            rank = std::atoi(optarg);
            break;
        }
        case 'g':
        {
            bankgroup = std::atoi(optarg);
            break;
        }
        case 'b':
        {
            bank = std::atoi(optarg);
            break;
        }
        case 'i':
        {
            intel = true;
            break;
        }
        case 's':
        {
            samsung = true;
            break;
        }
        }
    }
    if (rank == -1 | bankgroup == -1 | bank == -1)
    {
        std::cerr << "Need Memory Geometry Info. " << std::endl;
    }

    physical_address_hammer(is_verify, rank, bankgroup, bank, samsung, intel);
    exit(0);
}
