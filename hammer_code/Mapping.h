#include <inttypes.h>
#include <iostream>
#include "assert.h"
#include "Params.h"
#include <string>
#include <map>

/**
 * Stateful class to decode address mappings
 * Yanks a lot of code from Blacksmith: https://github.com/comsec-group/blacksmith
 */


// no. of channels on the system (NOT subchannels per DIMM, we always assume 2)
#define CHANS(x) ((x) << (4UL * 4UL))
#define CHANS_INV(x) (((x) >> (4UL * 4UL)) && 0b11111)

// no. of DIMMs
#define DIMMS(x) ((x) << (4UL * 3UL))
#define DIMMS_INV(x) (((x) >> (4UL * 3UL)) && 0b11111)

// no. of ranks
#define RANKS(x) ((x) << (4UL * 2UL))
#define RANKS_INV(x) (((x) >> (4UL * 2UL)) && 0b11111)

// no. of bankgroups
#define BANKGROUPS(x) ((x) << (4UL * 1UL))
#define BANKGROUPS_INV(x) (((x) >> (4UL * 1UL)) && 0b11111)

// no. of banks per bankgroup
#define BANKS(x) ((x) << (4UL * 0UL))
#define BANKS_INV(x) (((x) >> (4UL * 0UL)) && 0b11111)

// Samsung row swizzling
#define SAMSUNG(x) ((x) << (4UL * 5UL))
#define SAMSUNG_INV(x) (((x) >> (4UL * 5UL)) & 0b1)

// Intel 
#define INTEL(x) ((x) << (4UL * 6UL))
#define INTEL_INV(x) (((x) >> (4UL * 6UL)) & 0b1)


#define PRINT_BANK (1U << 2)
#define PRINT_ROW (1U << 1)
#define PRINT_COL (1U << 0)
#define PRINT_ALL (0b111)
#define NOT_OPENED -1
static int pmap_fd = NOT_OPENED;
typedef size_t physaddr_t;

typedef uint64_t mem_config_t;

static const int MTX_SIZE = 30;

struct MemConfiguration {
  char NAME[50];
  uint64_t IDENTIFIER;
  uint64_t BK_SHIFT;
  uint64_t BK_MASK;
  uint64_t ROW_SHIFT;
  uint64_t ROW_MASK;
  uint64_t COL_SHIFT;
  uint64_t COL_MASK;
  uint64_t DRAM_MTX[MTX_SIZE];
  uint64_t ADDR_MTX[MTX_SIZE];
};


class Mapping
{
private:
    int bank;
    int row;
    int column;
    static std::map<size_t, MemConfiguration> Configs;
    static MemConfiguration MemConfig;
    static uint64_t base_msb;


  public:
    Mapping() {};

    // copy constructor for mapping
    Mapping (const Mapping &m)
    {
        this->bank = m.bank;
        this->row = m.row;
        this->column = m.column;
    }

    static void initialize(volatile char *start_address, size_t num_ranks, size_t num_bankgroups, size_t num_banks, bool samsung_row_swizzling, bool intel);
    static void load_mem_config(mem_config_t cfg);
    static void set_base_msb(void *buff);

    static void initialize_configs();

    static uintptr_t base_address;
    
    int get_column();
    int get_bank();
    int get_row();

    uintptr_t linearize();
    uintptr_t linearize() const;

    void set_row(int row);
    void increment_row();

    void set_column(int col);
    void increment_column_dw();
    void increment_column_cb();
    void reset_column();

    void set_bank(int bank);
    void increment_bank();
    void decrement_row();

    uintptr_t to_virt();

    void decode_new_address(uintptr_t addr);
    
    std::string ret_str(int flag = PRINT_ALL);
    friend bool operator<(const Mapping &lhs, const Mapping &rhs);
};

physaddr_t get_physaddr(uint64_t v_addr);