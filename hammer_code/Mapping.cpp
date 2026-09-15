#include "Mapping.h"
#include "string"
#include "fcntl.h"
#include "unistd.h"

//#include "assert.h"

uintptr_t Mapping::base_address;
std::map<size_t, MemConfiguration> Mapping::Configs;

MemConfiguration Mapping::MemConfig;
size_t Mapping::base_msb;

void Mapping::decode_new_address(uintptr_t addr)
{
    //auto p = addr;
    auto p = addr - this->base_address;
    int res = 0;
    for (unsigned long i : MemConfig.DRAM_MTX) {
        res <<= 1ULL;
        res |= (int) __builtin_parityl(p & i);
    }
    bank = (res >> MemConfig.BK_SHIFT) & MemConfig.BK_MASK;
    row = (res >> MemConfig.ROW_SHIFT) & MemConfig.ROW_MASK;
    column = (res >> MemConfig.COL_SHIFT) & MemConfig.COL_MASK;
}

uintptr_t Mapping::linearize() {
  if (!((this->bank & ~(MemConfig.BK_MASK)) == 0)) {
    std::cerr << "Bank: " << this->bank << " " << (this->bank & ~(MemConfig.BK_MASK)) << std::endl;
    assert(false);
  };
  assert((this->row & ~(MemConfig.ROW_MASK)) == 0);

  if (!((this->column & ~(MemConfig.COL_MASK)) == 0)) {
    std::cerr << "Col: " << this->column << " " << (this->column & ~(MemConfig.COL_MASK)) << std::endl;
    assert(false);
  };
  return (this->bank << MemConfig.BK_SHIFT) 
        | (this->row << MemConfig.ROW_SHIFT) 
        | (this->column << MemConfig.COL_SHIFT);
}

uintptr_t Mapping::linearize() const {
  if (!((this->bank & ~(MemConfig.BK_MASK)) == 0)) {
    std::cerr << "Bank: " << this->bank << " " << (this->bank & ~(MemConfig.BK_MASK)) << std::endl;
    assert(false);
  };
  assert((this->row & ~(MemConfig.ROW_MASK)) == 0);

  if (!((this->column & ~(MemConfig.COL_MASK)) == 0)) {
    std::cerr << "Col: " << this->column << " " << (this->column & ~(MemConfig.COL_MASK)) << std::endl;
    assert(false);
  };
  return (this->bank << MemConfig.BK_SHIFT) 
        | (this->row << MemConfig.ROW_SHIFT) 
        | (this->column << MemConfig.COL_SHIFT);
}

uintptr_t Mapping::to_virt() {
  uintptr_t res = 0;
  uintptr_t l = this->linearize();

  // ret linearlize and test
  uintptr_t l_bk = (l >> MemConfig.BK_SHIFT) & MemConfig.BK_MASK;
  uintptr_t l_row = (l >> MemConfig.ROW_SHIFT) & MemConfig.ROW_MASK;
  uintptr_t l_col = (l >> MemConfig.COL_SHIFT) & MemConfig.COL_MASK;
  if (!(l_bk == this->bank && l_row == this->row && l_col == this->column)) {
    std::cout << std::endl << std::hex << "og. " << this->bank << "/" << this->row << "/" << this->column << " got. " << l_bk << "/" << l_row << "/" << l_col << std::dec << std::endl;
    assert(false);
  }

  for (unsigned long i : MemConfig.ADDR_MTX) {
    res <<= 1ULL;
    res |= (int) __builtin_parityl(l & i);
  }
  

  ////////// test ret addr /////////
  //auto p = res + this->base_address;
  uintptr_t p = res;
  unsigned long tmp = 0;
  for (unsigned long i : MemConfig.DRAM_MTX)
  {
    tmp <<= 1ULL;
    tmp |= (int)__builtin_parityl(p & i);
    //cnt++;
  }
  uintptr_t tmp_bank = (tmp >> MemConfig.BK_SHIFT) & MemConfig.BK_MASK;
  uintptr_t tmp_row = (tmp >> MemConfig.ROW_SHIFT) & MemConfig.ROW_MASK;
  uintptr_t tmp_column = (tmp >> MemConfig.COL_SHIFT) & MemConfig.COL_MASK;

  if(!(tmp_bank == this->bank && tmp_row == this->row && tmp_column == this->column)) {
    std::cout << std::hex << " og: " << l << " got: " << p << " og: " << this->bank << "/" << this->row << "/" 
    << this->column << " got: " << tmp_bank << "/" << tmp_row << "/" << tmp_column << std::dec << std::endl;
    assert(false);
  }
  //////////////////////////////////

  return res + this->base_address;
}

void Mapping::set_row(int row)
{
  this->row = row;
}

void Mapping::increment_row()
{
  this->row++;
  assert(this->row < NUM_ROWS);
}

void Mapping::set_bank(int bank)
{
  this->bank = bank;
  assert(this->bank < NUM_BANKS);
}

void Mapping::increment_bank()
{
  int bank = this->bank;
  bank++;
  this->bank = bank % NUM_BANKS;
  assert(this->bank < NUM_BANKS);
}

void Mapping::decrement_row()
{
  this->row--;
}

void Mapping::set_column(int col) {
  this->column = col;
}

void Mapping::increment_column_dw()
{
  this->column+=8;
}

void Mapping::increment_column_cb()
{
  this->column+=64;
  this->column = this->column % ROW_SIZE;
}

void Mapping::reset_column()
{
  this->column = 0;
}

int Mapping::get_bank()
{
    return bank;
}

int Mapping::get_row()
{
    return row;
}

int Mapping::get_column()
{
    return column;
}

std::string Mapping::ret_str(int flag) {
  std::string ret_str;
  
  if (flag & PRINT_BANK) ret_str = ret_str + std::to_string(bank);
  if (flag & PRINT_ROW) ret_str = ret_str + ((flag & PRINT_BANK) != 0?"/":"") + std::to_string(row);
  if (flag & PRINT_COL) ret_str = ret_str + ((flag & (PRINT_BANK | PRINT_ROW)) != 0?"/":"") + std::to_string(column);
  return ret_str;
}

size_t get_pfn(uint64_t entry)
{
	return ((entry) & 0x7fffffffffffffff);
}

physaddr_t get_physaddr(uint64_t v_addr)
{
	uint64_t entry;
	uint64_t offset = (v_addr / 4096) * sizeof(entry);
	uint64_t pfn;
	bool to_open = false;
	// assert(fd >= 0);
	if (pmap_fd == NOT_OPENED) {
		pmap_fd = open("/proc/self/pagemap", O_RDONLY);
		assert(pmap_fd >= 0);
		to_open = true;
	}
	// int rd = fread(&entry, sizeof(entry), 1 ,fp);
	int bytes_read = pread(pmap_fd, &entry, sizeof(entry), offset);

	if(bytes_read != 8) {
		fprintf(stderr, "FAILURE!!! Addr. not present in pagemap\n");
		assert(false);
	}

	assert(entry & (1ULL << 63));

	pfn = get_pfn(entry);
	assert(pfn != 0);
	return (pfn << 12) | (v_addr & 4095);
}

void Mapping::initialize_configs() {
  struct MemConfiguration cfg_zen4_1ch_1d_1rk_8bg_4bk = {
    .NAME = "cfg_zen4_1ch_1d_1rk_8bg_4bk",
    .IDENTIFIER = (unsigned long)((CHANS(1UL) | DIMMS(1UL) | RANKS(1UL) | BANKGROUPS(8UL) | BANKS(4UL))),

    .BK_SHIFT = 24,
    .BK_MASK = (0b111111),
    .ROW_SHIFT = 12,
    .ROW_MASK = (0b111111111111),
    .COL_SHIFT = 0,
    .COL_MASK = (0b111111111111),

    // maps physical addr -> DRAM addr (subch | rank | bankgroup | bank | row | col)
    .DRAM_MTX = {
      0b111111111111000000000001000000,  /*  subch_b0 = addr b29 b28 b27 b26 b25 b24 b23 b22 b21 b20 b19 b18 b6 */
      0b001000010000000001000000000000,  /*  bg_b2 = addr b27 b22 b12 */
      0b000100001000000000001000000000,  /*  bg_b1 = addr b26 b21 b9 */
      0b000010000100000000000100000000,  /*  bg_b0 = addr b25 b20 b8 */
      0b100001000010000000100000000000,  /*  bk_b1 = addr b29 b24 b19 b11 */
      0b010000100001000000010000000000,  /*  bk_b0 = addr b28 b23 b18 b10 */
      0b100000000000000000000000000000,  /*  row_b11 = addr b29 */
      0b010000000000000000000000000000,  /*  row_b10 = addr b28 */
      0b001000000000000000000000000000,  /*  row_b9 = addr b27 */
      0b000100000000000000000000000000,  /*  row_b8 = addr b26 */
      0b000010000000000000000000000000,  /*  row_b7 = addr b25 */
      0b000001000000000000000000000000,  /*  row_b6 = addr b24 */
      0b000000100000000000000000000000,  /*  row_b5 = addr b23 */
      0b000000010000000000000000000000,  /*  row_b4 = addr b22 */
      0b000000001000000000000000000000,  /*  row_b3 = addr b21 */
      0b000000000100000000000000000000,  /*  row_b2 = addr b20 */
      0b000000000010000000000000000000,  /*  row_b1 = addr b19 */
      0b000000000001000000000000000000,  /*  row_b0 = addr b18 */
      0b000000000000100000000000000000,  /*  col_b11 = addr b17 */
      0b000000000000010000000000000000,  /*  col_b10 = addr b16 */
      0b000000000000001000000000000000,  /*  col_b9 = addr b15 */
      0b000000000000000100000000000000,  /*  col_b8 = addr b14 */
      0b000000000000000010000000000000,  /*  col_b7 = addr b13 */
      0b000000000000000000000010000000,  /*  col_b6 = addr b7 */
      0b000000000000000000000000100000,  /*  col_b5 = addr b5 */
      0b000000000000000000000000010000,  /*  col_b4 = addr b4 */
      0b000000000000000000000000001000,  /*  col_b3 = addr b3 */
      0b000000000000000000000000000100,  /*  col_b2 = addr b2 */
      0b000000000000000000000000000010,  /*  col_b1 = addr b1 */
      0b000000000000000000000000000001,  /*  col_b0 = addr b0 */
    },

    // maps DRAM addr (subch | rank | bankgroup | bank | row | col) -> physical addr
    .ADDR_MTX = {
      0b000000100000000000000000000000,  /*  addr b29 = row_b11 */
      0b000000010000000000000000000000,  /*  addr b28 = row_b10 */
      0b000000001000000000000000000000,  /*  addr b27 = row_b9 */
      0b000000000100000000000000000000,  /*  addr b26 = row_b8 */
      0b000000000010000000000000000000,  /*  addr b25 = row_b7 */
      0b000000000001000000000000000000,  /*  addr b24 = row_b6 */
      0b000000000000100000000000000000,  /*  addr b23 = row_b5 */
      0b000000000000010000000000000000,  /*  addr b22 = row_b4 */
      0b000000000000001000000000000000,  /*  addr b21 = row_b3 */
      0b000000000000000100000000000000,  /*  addr b20 = row_b2 */
      0b000000000000000010000000000000,  /*  addr b19 = row_b1 */
      0b000000000000000001000000000000,  /*  addr b18 = row_b0 */
      0b000000000000000000100000000000,  /*  addr b17 = col_b11 */
      0b000000000000000000010000000000,  /*  addr b16 = col_b10 */
      0b000000000000000000001000000000,  /*  addr b15 = col_b9 */
      0b000000000000000000000100000000,  /*  addr b14 = col_b8 */
      0b000000000000000000000010000000,  /*  addr b13 = col_b7 */
      0b010000001000010000000000000000,  /*  addr b12 = bg_b2 row_b9 row_b4 */
      0b000010100001000010000000000000,  /*  addr b11 = bk_b1 row_b11 row_b6 row_b1 */
      0b000001010000100001000000000000,  /*  addr b10 = bk_b0 row_b10 row_b5 row_b0 */
      0b001000000100001000000000000000,  /*  addr b9 = bg_b1 row_b8 row_b3 */
      0b000100000010000100000000000000,  /*  addr b8 = bg_b0 row_b7 row_b2 */
      0b000000000000000000000001000000,  /*  addr b7 = col_b6 */
      0b100000111111111111000000000000,  /*  addr b6 = subch_b0 row_b11 row_b10 row_b9 row_b8 row_b7 row_b6 row_b5 row_b4 row_b3 row_b2 row_b1 row_b0 */
      0b000000000000000000000000100000,  /*  addr b5 = col_b5 */
      0b000000000000000000000000010000,  /*  addr b4 = col_b4 */
      0b000000000000000000000000001000,  /*  addr b3 = col_b3 */
      0b000000000000000000000000000100,  /*  addr b2 = col_b2 */
      0b000000000000000000000000000010,  /*  addr b1 = col_b1 */
      0b000000000000000000000000000001,  /*  addr b0 = col_b0 */
    }
  };

  struct MemConfiguration cfg_zen4_1ch_1d_1rk_4bg_4bk = {
    .NAME = "cfg_zen4_1ch_1d_1rk_4bg_4bk",
    .IDENTIFIER = (unsigned long)((CHANS(1UL) | DIMMS(1UL) | RANKS(1UL) | BANKGROUPS(4UL) | BANKS(4UL))),

    .BK_SHIFT = 25,
    .BK_MASK = (0b11111),
    .ROW_SHIFT = 12,
    .ROW_MASK = (0b1111111111111),
    .COL_SHIFT = 0,
    .COL_MASK = (0b111111111111),

    // maps physical addr -> DRAM addr (subch | rank | bankgroup | bank | row | col)
    .DRAM_MTX = {
      0b111111111111100000000001000000,  /*  subch_b0 = addr b29 b28 b27 b26 b25 b24 b23 b22 b21 b20 b19 b18 b17 b6 */
      0b001000100010000000000100000000,  /*  bg_b1 = addr b27 b23 b19 b8 */
      0b010001000100000000001000000000,  /*  bg_b0 = addr b28 b24 b20 b9 */
      0b100010001000100000010000000000,  /*  bk_b1 = addr b29 b25 b21 b17 b10 */
      0b000100010001000000100000000000,  /*  bk_b0 = addr b26 b22 b18 b11 */
      0b100000000000000000000000000000,  /*  row_b12 = addr b29 */
      0b010000000000000000000000000000,  /*  row_b11 = addr b28 */
      0b001000000000000000000000000000,  /*  row_b10 = addr b27 */
      0b000100000000000000000000000000,  /*  row_b9 = addr b26 */
      0b000010000000000000000000000000,  /*  row_b8 = addr b25 */
      0b000001000000000000000000000000,  /*  row_b7 = addr b24 */
      0b000000100000000000000000000000,  /*  row_b6 = addr b23 */
      0b000000010000000000000000000000,  /*  row_b5 = addr b22 */
      0b000000001000000000000000000000,  /*  row_b4 = addr b21 */
      0b000000000100000000000000000000,  /*  row_b3 = addr b20 */
      0b000000000010000000000000000000,  /*  row_b2 = addr b19 */
      0b000000000001000000000000000000,  /*  row_b1 = addr b18 */
      0b000000000000100000000000000000,  /*  row_b0 = addr b17 */
      0b000000000000010000000000000000,  /*  col_b11 = addr b16 */
      0b000000000000001000000000000000,  /*  col_b10 = addr b15 */
      0b000000000000000100000000000000,  /*  col_b9 = addr b14 */
      0b000000000000000010000000000000,  /*  col_b8 = addr b13 */
      0b000000000000000001000000000000,  /*  col_b7 = addr b12 */
      0b000000000000000000000010000000,  /*  col_b6 = addr b7 */
      0b000000000000000000000000100000,  /*  col_b5 = addr b5 */
      0b000000000000000000000000010000,  /*  col_b4 = addr b4 */
      0b000000000000000000000000001000,  /*  col_b3 = addr b3 */
      0b000000000000000000000000000100,  /*  col_b2 = addr b2 */
      0b000000000000000000000000000010,  /*  col_b1 = addr b1 */
      0b000000000000000000000000000001,  /*  col_b0 = addr b0 */
    },

    // maps DRAM addr (subch | rank | bankgroup | bank | row | col) -> physical addr
    .ADDR_MTX = {
      0b000001000000000000000000000000,  /*  addr b29 = row_b12 */
      0b000000100000000000000000000000,  /*  addr b28 = row_b11 */
      0b000000010000000000000000000000,  /*  addr b27 = row_b10 */
      0b000000001000000000000000000000,  /*  addr b26 = row_b9 */
      0b000000000100000000000000000000,  /*  addr b25 = row_b8 */
      0b000000000010000000000000000000,  /*  addr b24 = row_b7 */
      0b000000000001000000000000000000,  /*  addr b23 = row_b6 */
      0b000000000000100000000000000000,  /*  addr b22 = row_b5 */
      0b000000000000010000000000000000,  /*  addr b21 = row_b4 */
      0b000000000000001000000000000000,  /*  addr b20 = row_b3 */
      0b000000000000000100000000000000,  /*  addr b19 = row_b2 */
      0b000000000000000010000000000000,  /*  addr b18 = row_b1 */
      0b000000000000000001000000000000,  /*  addr b17 = row_b0 */
      0b000000000000000000100000000000,  /*  addr b16 = col_b11 */
      0b000000000000000000010000000000,  /*  addr b15 = col_b10 */
      0b000000000000000000001000000000,  /*  addr b14 = col_b9 */
      0b000000000000000000000100000000,  /*  addr b13 = col_b8 */
      0b000000000000000000000010000000,  /*  addr b12 = col_b7 */
      0b000010001000100010000000000000,  /*  addr b11 = bk_b0 row_b9 row_b5 row_b1 */
      0b000101000100010001000000000000,  /*  addr b10 = bk_b1 row_b12 row_b8 row_b4 row_b0 */
      0b001000100010001000000000000000,  /*  addr b9 = bg_b0 row_b11 row_b7 row_b3 */
      0b010000010001000100000000000000,  /*  addr b8 = bg_b1 row_b10 row_b6 row_b2 */
      0b000000000000000000000001000000,  /*  addr b7 = col_b6 */
      0b100001111111111111000000000000,  /*  addr b6 = subch_b0 row_b12 row_b11 row_b10 row_b9 row_b8 row_b7 row_b6 row_b5 row_b4 row_b3 row_b2 row_b1 row_b0 */
      0b000000000000000000000000100000,  /*  addr b5 = col_b5 */
      0b000000000000000000000000010000,  /*  addr b4 = col_b4 */
      0b000000000000000000000000001000,  /*  addr b3 = col_b3 */
      0b000000000000000000000000000100,  /*  addr b2 = col_b2 */
      0b000000000000000000000000000010,  /*  addr b1 = col_b1 */
      0b000000000000000000000000000001,  /*  addr b0 = col_b0 */
    }

  };

  struct MemConfiguration cfg_zen4_1ch_1d_2rk_8bg_4bk = {
    .NAME = "cfg_zen4_1ch_1d_2rk_8bg_4bk",
    .IDENTIFIER = (unsigned long)((CHANS(1UL) | DIMMS(1UL) | RANKS(2UL) | BANKGROUPS(8UL) | BANKS(4UL))),

    .BK_SHIFT = 23,
    .BK_MASK = (0b1111111),
    .ROW_SHIFT = 12,
    .ROW_MASK = (0b11111111111),
    .COL_SHIFT = 0,
    .COL_MASK = (0b111111111111),

    // maps physical addr -> DRAM addr (subch | rank | bankgroup | bank | row | col)
    .DRAM_MTX = {
      0b111111111110000000000001000000,  /*  subch_b0 = addr b29 b28 b27 b26 b25 b24 b23 b22 b21 b20 b19 b6 */
      0b000000000001000000000000000000,  /*  rank_b0 = addr b18 */
      0b000100001000000000000100000000,  /*  bg_b2 = addr b26 b21 b8 */
      0b001000010000000000001000000000,  /*  bg_b1 = addr b27 b22 b9 */
      0b010000100000000001000000000000,  /*  bg_b0 = addr b28 b23 b12 */
      0b100001000010000000010000000000,  /*  bk_b1 = addr b29 b24 b19 b10 */
      0b000010000100000000100000000000,  /*  bk_b0 = addr b25 b20 b11 */
      0b100000000000000000000000000000,  /*  row_b10 = addr b29 */
      0b010000000000000000000000000000,  /*  row_b9 = addr b28 */
      0b001000000000000000000000000000,  /*  row_b8 = addr b27 */
      0b000100000000000000000000000000,  /*  row_b7 = addr b26 */
      0b000010000000000000000000000000,  /*  row_b6 = addr b25 */
      0b000001000000000000000000000000,  /*  row_b5 = addr b24 */
      0b000000100000000000000000000000,  /*  row_b4 = addr b23 */
      0b000000010000000000000000000000,  /*  row_b3 = addr b22 */
      0b000000001000000000000000000000,  /*  row_b2 = addr b21 */
      0b000000000100000000000000000000,  /*  row_b1 = addr b20 */
      0b000000000010000000000000000000,  /*  row_b0 = addr b19 */
      0b000000000000100000000000000000,  /*  col_b11 = addr b17 */
      0b000000000000010000000000000000,  /*  col_b10 = addr b16 */
      0b000000000000001000000000000000,  /*  col_b9 = addr b15 */
      0b000000000000000100000000000000,  /*  col_b8 = addr b14 */
      0b000000000000000010000000000000,  /*  col_b7 = addr b13 */
      0b000000000000000000000010000000,  /*  col_b6 = addr b7 */
      0b000000000000000000000000100000,  /*  col_b5 = addr b5 */
      0b000000000000000000000000010000,  /*  col_b4 = addr b4 */
      0b000000000000000000000000001000,  /*  col_b3 = addr b3 */
      0b000000000000000000000000000100,  /*  col_b2 = addr b2 */
      0b000000000000000000000000000010,  /*  col_b1 = addr b1 */
      0b000000000000000000000000000001,  /*  col_b0 = addr b0 */
    },

    // maps DRAM addr (subch | rank | bankgroup | bank | row | col) -> physical addr
    .ADDR_MTX = {
      0b000000010000000000000000000000,  /*  addr b29 = row_b10 */
      0b000000001000000000000000000000,  /*  addr b28 = row_b9 */
      0b000000000100000000000000000000,  /*  addr b27 = row_b8 */
      0b000000000010000000000000000000,  /*  addr b26 = row_b7 */
      0b000000000001000000000000000000,  /*  addr b25 = row_b6 */
      0b000000000000100000000000000000,  /*  addr b24 = row_b5 */
      0b000000000000010000000000000000,  /*  addr b23 = row_b4 */
      0b000000000000001000000000000000,  /*  addr b22 = row_b3 */
      0b000000000000000100000000000000,  /*  addr b21 = row_b2 */
      0b000000000000000010000000000000,  /*  addr b20 = row_b1 */
      0b000000000000000001000000000000,  /*  addr b19 = row_b0 */
      0b010000000000000000000000000000,  /*  addr b18 = rank_b0 */
      0b000000000000000000100000000000,  /*  addr b17 = col_b11 */
      0b000000000000000000010000000000,  /*  addr b16 = col_b10 */
      0b000000000000000000001000000000,  /*  addr b15 = col_b9 */
      0b000000000000000000000100000000,  /*  addr b14 = col_b8 */
      0b000000000000000000000010000000,  /*  addr b13 = col_b7 */
      0b000010001000010000000000000000,  /*  addr b12 = bg_b0 row_b9 row_b4 */
      0b000000100001000010000000000000,  /*  addr b11 = bk_b0 row_b6 row_b1 */
      0b000001010000100001000000000000,  /*  addr b10 = bk_b1 row_b10 row_b5 row_b0 */
      0b000100000100001000000000000000,  /*  addr b9 = bg_b1 row_b8 row_b3 */
      0b001000000010000100000000000000,  /*  addr b8 = bg_b2 row_b7 row_b2 */
      0b000000000000000000000001000000,  /*  addr b7 = col_b6 */
      0b100000011111111111000000000000,  /*  addr b6 = subch_b0 row_b10 row_b9 row_b8 row_b7 row_b6 row_b5 row_b4 row_b3 row_b2 row_b1 row_b0 */
      0b000000000000000000000000100000,  /*  addr b5 = col_b5 */
      0b000000000000000000000000010000,  /*  addr b4 = col_b4 */
      0b000000000000000000000000001000,  /*  addr b3 = col_b3 */
      0b000000000000000000000000000100,  /*  addr b2 = col_b2 */
      0b000000000000000000000000000010,  /*  addr b1 = col_b1 */
      0b000000000000000000000000000001,  /*  addr b0 = col_b0 */
    }
  };

  struct MemConfiguration cfg_zen4_1ch_1d_1rk_8bg_4bk_samsung = {
    .NAME = "cfg_zen4_1ch_1d_1rk_8bg_4bk_samsung",
    .IDENTIFIER = (unsigned long)((CHANS(1UL) | DIMMS(1UL) | RANKS(1UL) | BANKGROUPS(8UL) | BANKS(4UL) | SAMSUNG(true))),

    .BK_SHIFT = 24,
    .BK_MASK = (0b111111),
    .ROW_SHIFT = 12,
    .ROW_MASK = (0b111111111111),
    .COL_SHIFT = 0,
    .COL_MASK = (0b111111111111),

    .DRAM_MTX = {
      0b111111111111000000000001000000,  // sc_b0 = addr b29 b28 b27 b26 b25 b24 b23 b22 b21 b20 b19 b18 b6
      0b001000010000000001000000000000,  // bg_b2 = addr b27 b22 b12
      0b000100001000000000001000000000,  // bg_b1 = addr b26 b21 b9
      0b000010000100000000000100000000,  // bg_b0 = addr b25 b20 b8
      0b100001000010000000100000000000,  // ba_b1 = addr b29 b24 b19 b11
      0b010000100001000000010000000000,  // ba_b0 = addr b28 b23 b18 b10
      0b100000000000000000000000000000,  // row_b11 = addr b29
      0b010000000000000000000000000000,  // row_b10 = addr b28
      0b001000000000000000000000000000,  // row_b9 = addr b27
      0b000100000000000000000000000000,  // row_b8 = addr b26
      0b000010000000000000000000000000,  // row_b7 = addr b25
      0b000001000000000000000000000000,  // row_b6 = addr b24
      0b000000100000000000000000000000,  // row_b5 = addr b23
      0b000000010000000000000000000000,  // row_b4 = addr b22
      0b000000001000000000000000000000,  // row_b3 = addr b21
      0b000000001100000000000000000000,  // row_b2 = addr b21 b20
      0b000000001010000000000000000000,  // row_b1 = addr b21 b19
      0b000000000001000000000000000000,  // row_b0 = addr b18
      0b000000000000100000000000000000,  // col_b11 = addr b17
      0b000000000000010000000000000000,  // col_b10 = addr b16
      0b000000000000001000000000000000,  // col_b9 = addr b15
      0b000000000000000100000000000000,  // col_b8 = addr b14
      0b000000000000000010000000000000,  // col_b7 = addr b13
      0b000000000000000000000010000000,  // col_b6 = addr b7
      0b000000000000000000000000100000,  // col_b5 = addr b5
      0b000000000000000000000000010000,  // col_b4 = addr b4
      0b000000000000000000000000001000,  // col_b3 = addr b3
      0b000000000000000000000000000100,  // col_b2 = addr b2
      0b000000000000000000000000000010,  // col_b1 = addr b1
      0b000000000000000000000000000001,  // col_b0 = addr b0
    },

    .ADDR_MTX = {
      0b000000100000000000000000000000,  // addr b29 = row_b11
      0b000000010000000000000000000000,  // addr b28 = row_b10
      0b000000001000000000000000000000,  // addr b27 = row_b9
      0b000000000100000000000000000000,  // addr b26 = row_b8
      0b000000000010000000000000000000,  // addr b25 = row_b7
      0b000000000001000000000000000000,  // addr b24 = row_b6
      0b000000000000100000000000000000,  // addr b23 = row_b5
      0b000000000000010000000000000000,  // addr b22 = row_b4
      0b000000000000001000000000000000,  // addr b21 = row_b3
      0b000000000000001100000000000000,  // addr b20 = row_b3 row_b2
      0b000000000000001010000000000000,  // addr b19 = row_b3 row_b1
      0b000000000000000001000000000000,  // addr b18 = row_b0
      0b000000000000000000100000000000,  // addr b17 = col_b11
      0b000000000000000000010000000000,  // addr b16 = col_b10
      0b000000000000000000001000000000,  // addr b15 = col_b9
      0b000000000000000000000100000000,  // addr b14 = col_b8
      0b000000000000000000000010000000,  // addr b13 = col_b7
      0b010000001000010000000000000000,  // addr b12 = bg_b2 row_b9 row_b4
      0b000010100001001010000000000000,  // addr b11 = ba_b1 row_b11 row_b6 row_b3 row_b1
      0b000001010000100001000000000000,  // addr b10 = ba_b0 row_b10 row_b5 row_b0
      0b001000000100001000000000000000,  // addr b9 = bg_b1 row_b8 row_b3
      0b000100000010001100000000000000,  // addr b8 = bg_b0 row_b7 row_b3 row_b2
      0b000000000000000000000001000000,  // addr b7 = col_b6
      0b100000111111111111000000000000,  // addr b6 = sc_b0 row_b11 row_b10 row_b9 row_b8 row_b7 row_b6 row_b5 row_b4 row_b3 row_b2 row_b1 row_b0
      0b000000000000000000000000100000,  // addr b5 = col_b5
      0b000000000000000000000000010000,  // addr b4 = col_b4
      0b000000000000000000000000001000,  // addr b3 = col_b3
      0b000000000000000000000000000100,  // addr b2 = col_b2
      0b000000000000000000000000000010,  // addr b1 = col_b1
      0b000000000000000000000000000001,  // addr b0 = col_b0
    },
  };

  struct MemConfiguration cfg_zen4_1ch_1d_1rk_4bg_4bk_samsung = {
    .NAME = "cfg_zen4_1ch_1d_1rk_4bg_4bk_samsung",
    .IDENTIFIER = (unsigned long)((CHANS(1UL) | DIMMS(1UL) | RANKS(1UL) | BANKGROUPS(4UL) | BANKS(4UL) | SAMSUNG(true))),

    .BK_SHIFT = 25,
    .BK_MASK = (0b11111),
    .ROW_SHIFT = 12,
    .ROW_MASK = (0b1111111111111),
    .COL_SHIFT = 0,
    .COL_MASK = (0b111111111111),

    .DRAM_MTX = {
      0b111111111111100000000001000000,  // sc_b0 = addr b29 b28 b27 b26 b25 b24 b23 b22 b21 b20 b19 b18 b17 b6
      0b010001000100000000001000000000,  // bg_b1 = addr b28 b24 b20 b9
      0b001000100010000000000100000000,  // bg_b0 = addr b27 b23 b19 b8
      0b000100010001000000100000000000,  // ba_b1 = addr b26 b22 b18 b11
      0b100010001000100000010000000000,  // ba_b0 = addr b29 b25 b21 b17 b10
      0b100000000000000000000000000000,  // row_b12 = addr b29
      0b010000000000000000000000000000,  // row_b11 = addr b28
      0b001000000000000000000000000000,  // row_b10 = addr b27
      0b000100000000000000000000000000,  // row_b9 = addr b26
      0b000010000000000000000000000000,  // row_b8 = addr b25
      0b000001000000000000000000000000,  // row_b7 = addr b24
      0b000000100000000000000000000000,  // row_b6 = addr b23
      0b000000010000000000000000000000,  // row_b5 = addr b22
      0b000000001000000000000000000000,  // row_b4 = addr b21
      0b000000000100000000000000000000,  // row_b3 = addr b20
      0b000000000110000000000000000000,  // row_b2 = addr b20 b19
      0b000000000101000000000000000000,  // row_b1 = addr b20 b18
      0b000000000000100000000000000000,  // row_b0 = addr b17
      0b000000000000010000000000000000,  // col_b11 = addr b16
      0b000000000000001000000000000000,  // col_b10 = addr b15
      0b000000000000000100000000000000,  // col_b9 = addr b14
      0b000000000000000010000000000000,  // col_b8 = addr b13
      0b000000000000000001000000000000,  // col_b7 = addr b12
      0b000000000000000000000010000000,  // col_b6 = addr b7
      0b000000000000000000000000100000,  // col_b5 = addr b5
      0b000000000000000000000000010000,  // col_b4 = addr b4
      0b000000000000000000000000001000,  // col_b3 = addr b3
      0b000000000000000000000000000100,  // col_b2 = addr b2
      0b000000000000000000000000000010,  // col_b1 = addr b1
      0b000000000000000000000000000001,  // col_b0 = addr b0
    },

    .ADDR_MTX = {
      0b000001000000000000000000000000,  // addr b29 = row_b12
      0b000000100000000000000000000000,  // addr b28 = row_b11
      0b000000010000000000000000000000,  // addr b27 = row_b10
      0b000000001000000000000000000000,  // addr b26 = row_b9
      0b000000000100000000000000000000,  // addr b25 = row_b8
      0b000000000010000000000000000000,  // addr b24 = row_b7
      0b000000000001000000000000000000,  // addr b23 = row_b6
      0b000000000000100000000000000000,  // addr b22 = row_b5
      0b000000000000010000000000000000,  // addr b21 = row_b4
      0b000000000000001000000000000000,  // addr b20 = row_b3
      0b000000000000001100000000000000,  // addr b19 = row_b3 row_b2
      0b000000000000001010000000000000,  // addr b18 = row_b3 row_b1
      0b000000000000000001000000000000,  // addr b17 = row_b0
      0b000000000000000000100000000000,  // addr b16 = col_b11
      0b000000000000000000010000000000,  // addr b15 = col_b10
      0b000000000000000000001000000000,  // addr b14 = col_b9
      0b000000000000000000000100000000,  // addr b13 = col_b8
      0b000000000000000000000010000000,  // addr b12 = col_b7
      0b000100001000101010000000000000,  // addr b11 = ba_b1 row_b9 row_b5 row_b3 row_b1
      0b000011000100010001000000000000,  // addr b10 = ba_b0 row_b12 row_b8 row_b4 row_b0
      0b010000100010001000000000000000,  // addr b9 = bg_b1 row_b11 row_b7 row_b3
      0b001000010001001100000000000000,  // addr b8 = bg_b0 row_b10 row_b6 row_b3 row_b2
      0b000000000000000000000001000000,  // addr b7 = col_b6
      0b100001111111111111000000000000,  // addr b6 = sc_b0 row_b12 row_b11 row_b10 row_b9 row_b8 row_b7 row_b6 row_b5 row_b4 row_b3 row_b2 row_b1 row_b0
      0b000000000000000000000000100000,  // addr b5 = col_b5
      0b000000000000000000000000010000,  // addr b4 = col_b4
      0b000000000000000000000000001000,  // addr b3 = col_b3
      0b000000000000000000000000000100,  // addr b2 = col_b2
      0b000000000000000000000000000010,  // addr b1 = col_b1
      0b000000000000000000000000000001,  // addr b0 = col_b0
    }

  };

  struct MemConfiguration cfg_zen4_1ch_1d_2rk_8bg_4bk_samsung = {
    .NAME = "cfg_zen4_1ch_1d_2rk_8bg_4bk_samsung",
    .IDENTIFIER = (unsigned long)((CHANS(1UL) | DIMMS(1UL) | RANKS(2UL) | BANKGROUPS(8UL) | BANKS(4UL) | SAMSUNG(true))),

    .BK_SHIFT = 23,
    .BK_MASK = (0b1111111),
    .ROW_SHIFT = 12,
    .ROW_MASK = (0b11111111111),
    .COL_SHIFT = 0,
    .COL_MASK = (0b111111111111),

    .DRAM_MTX = {
      0b111111111110000000000001000000,  // sc_b0 = addr b29 b28 b27 b26 b25 b24 b23 b22 b21 b20 b19 b6
      0b000000000001000000000000000000,  // rk_b0 = addr b18
      0b010000100000000001000000000000,  // bg_b2 = addr b28 b23 b12
      0b001000010000000000001000000000,  // bg_b1 = addr b27 b22 b9
      0b000100001000000000000100000000,  // bg_b0 = addr b26 b21 b8
      0b000010000100000000100000000000,  // ba_b1 = addr b25 b20 b11
      0b100001000010000000010000000000,  // ba_b0 = addr b29 b24 b19 b10
      0b100000000000000000000000000000,  // row_b10 = addr b29
      0b010000000000000000000000000000,  // row_b9 = addr b28
      0b001000000000000000000000000000,  // row_b8 = addr b27
      0b000100000000000000000000000000,  // row_b7 = addr b26
      0b000010000000000000000000000000,  // row_b6 = addr b25
      0b000001000000000000000000000000,  // row_b5 = addr b24
      0b000000100000000000000000000000,  // row_b4 = addr b23
      0b000000010000000000000000000000,  // row_b3 = addr b22
      0b000000011000000000000000000000,  // row_b2 = addr b22 b21
      0b000000010100000000000000000000,  // row_b1 = addr b22 b20
      0b000000000010000000000000000000,  // row_b0 = addr b19
      0b000000000000100000000000000000,  // col_b11 = addr b17
      0b000000000000010000000000000000,  // col_b10 = addr b16
      0b000000000000001000000000000000,  // col_b9 = addr b15
      0b000000000000000100000000000000,  // col_b8 = addr b14
      0b000000000000000010000000000000,  // col_b7 = addr b13
      0b000000000000000000000010000000,  // col_b6 = addr b7
      0b000000000000000000000000100000,  // col_b5 = addr b5
      0b000000000000000000000000010000,  // col_b4 = addr b4
      0b000000000000000000000000001000,  // col_b3 = addr b3
      0b000000000000000000000000000100,  // col_b2 = addr b2
      0b000000000000000000000000000010,  // col_b1 = addr b1
      0b000000000000000000000000000001,  // col_b0 = addr b0
    },

    .ADDR_MTX = {
      0b000000010000000000000000000000,  // addr b29 = row_b10
      0b000000001000000000000000000000,  // addr b28 = row_b9
      0b000000000100000000000000000000,  // addr b27 = row_b8
      0b000000000010000000000000000000,  // addr b26 = row_b7
      0b000000000001000000000000000000,  // addr b25 = row_b6
      0b000000000000100000000000000000,  // addr b24 = row_b5
      0b000000000000010000000000000000,  // addr b23 = row_b4
      0b000000000000001000000000000000,  // addr b22 = row_b3
      0b000000000000001100000000000000,  // addr b21 = row_b3 row_b2
      0b000000000000001010000000000000,  // addr b20 = row_b3 row_b1
      0b000000000000000001000000000000,  // addr b19 = row_b0
      0b010000000000000000000000000000,  // addr b18 = rk_b0
      0b000000000000000000100000000000,  // addr b17 = col_b11
      0b000000000000000000010000000000,  // addr b16 = col_b10
      0b000000000000000000001000000000,  // addr b15 = col_b9
      0b000000000000000000000100000000,  // addr b14 = col_b8
      0b000000000000000000000010000000,  // addr b13 = col_b7
      0b001000001000010000000000000000,  // addr b12 = bg_b2 row_b9 row_b4
      0b000001000001001010000000000000,  // addr b11 = ba_b1 row_b6 row_b3 row_b1
      0b000000110000100001000000000000,  // addr b10 = ba_b0 row_b10 row_b5 row_b0
      0b000100000100001000000000000000,  // addr b9 = bg_b1 row_b8 row_b3
      0b000010000010001100000000000000,  // addr b8 = bg_b0 row_b7 row_b3 row_b2
      0b000000000000000000000001000000,  // addr b7 = col_b6
      0b100000011111111111000000000000,  // addr b6 = sc_b0 row_b10 row_b9 row_b8 row_b7 row_b6 row_b5 row_b4 row_b3 row_b2 row_b1 row_b0
      0b000000000000000000000000100000,  // addr b5 = col_b5
      0b000000000000000000000000010000,  // addr b4 = col_b4
      0b000000000000000000000000001000,  // addr b3 = col_b3
      0b000000000000000000000000000100,  // addr b2 = col_b2
      0b000000000000000000000000000010,  // addr b1 = col_b1
      0b000000000000000000000000000001,  // addr b0 = col_b0
    },
  };

  struct MemConfiguration cfg_int_1ch_1d_1rk_8bg_4bk_samsung = {
      .NAME = "cfg_int_1ch_1d_1rk_8bg_4bk_samsung",
      .IDENTIFIER = (unsigned long)((CHANS(1UL) | DIMMS(1UL) | RANKS(1UL) | BANKGROUPS(8UL) | BANKS(4UL) | SAMSUNG(true) | INTEL(true))),

      .BK_SHIFT = 24,
      .BK_MASK = (0b111111),

      .ROW_SHIFT = 0,
      .ROW_MASK = (0b111111111111),
      .COL_SHIFT = 12,
      .COL_MASK = (0b111111111111),

      .DRAM_MTX = {
          0b000000000010000001000100000000, // 29
          0b000000000011000011001000000000, // 28
          0b001000100001000100000000000000, // 27
          0b010001000100001000000000000000, // 26
          0b100010001000010000000000000000, // 25
          0b000100010000100000000000000000, // 24
          0b000000000000000010000000000000,
          0b000000000000000001000000000000,
          0b000000000000000000100000000000,
          0b000000000000000000010000000000,
          0b000000000000000000000010000000,
          0b000000000000000000000001000000,
          0b000000000000000000000000100000,
          0b000000000000000000000000010000,
          0b000000000000000000000000001000,
          0b000000000000000000000000000100,
          0b000000000000000000000000000010,
          0b000000000000000000000000000001,
          0b100000000000000000000000000000,
          0b010000000000000000000000000000,
          0b001000000000000000000000000000,
          0b000100000000000000000000000000,
          0b000010000000000000000000000000,
          0b000001000000000000000000000000,
          0b000000100000000000000000000000,
          0b000000010000000000000000000000,
          0b000000001000000000000000000000,
          0b000000001100000000000000000000,
          0b000000001010000000000000000000,
          0b000000000001000000000000000000,
      },
      .ADDR_MTX = {
          0b000000000000000000100000000000,
          0b000000000000000000010000000000,
          0b000000000000000000001000000000,
          0b000000000000000000000100000000,
          0b000000000000000000000010000000,
          0b000000000000000000000001000000,
          0b000000000000000000000000100000,
          0b000000000000000000000000010000,
          0b000000000000000000000000001000,
          0b000000000000000000000000001100,
          0b000000000000000000000000001010,
          0b000000000000000000000000000001,
          0b000001000000000000000100010000,
          0b000010000000000000100010001000,
          0b000100000000000000010001001100,
          0b001000000000000000001000100001,
          0b000000100000000000000000000000,
          0b000000010000000000000000000000,
          0b000000001000000000000000000000,
          0b000000000100000000000000000000,
          0b010000110000000000000000001011,
          0b100000010000000000000000001010,
          0b000000000010000000000000000000,
          0b000000000001000000000000000000,
          0b000000000000100000000000000000,
          0b000000000000010000000000000000,
          0b000000000000001000000000000000,
          0b000000000000000100000000000000,
          0b000000000000000010000000000000,
          0b000000000000000001000000000000,
      }

  };

  Mapping::Configs = {
    { (CHANS(1UL) | DIMMS(1UL) | RANKS(1UL) | BANKGROUPS(8UL) | BANKS(4UL)), cfg_zen4_1ch_1d_1rk_8bg_4bk },
    { (CHANS(1UL) | DIMMS(1UL) | RANKS(1UL) | BANKGROUPS(4UL) | BANKS(4UL)) , cfg_zen4_1ch_1d_1rk_4bg_4bk },
    { (CHANS(1UL) | DIMMS(1UL) | RANKS(2UL) | BANKGROUPS(8UL) | BANKS(4UL)) , cfg_zen4_1ch_1d_2rk_8bg_4bk },
    { (CHANS(1UL) | DIMMS(1UL) | RANKS(1UL) | BANKGROUPS(8UL) | BANKS(4UL) | SAMSUNG(true)), cfg_zen4_1ch_1d_1rk_8bg_4bk_samsung },
    { (CHANS(1UL) | DIMMS(1UL) | RANKS(1UL) | BANKGROUPS(4UL) | BANKS(4UL) | SAMSUNG(true)), cfg_zen4_1ch_1d_1rk_4bg_4bk_samsung },
    { (CHANS(1UL) | DIMMS(1UL) | RANKS(2UL) | BANKGROUPS(8UL) | BANKS(4UL) | SAMSUNG(true)), cfg_zen4_1ch_1d_2rk_8bg_4bk_samsung },
    { (CHANS(1UL) | DIMMS(1UL) | RANKS(1UL) | BANKGROUPS(8UL) | BANKS(4UL) | SAMSUNG(true) | INTEL(true)), cfg_int_1ch_1d_1rk_8bg_4bk_samsung},
  };
}

void Mapping::initialize(volatile char *start_address, size_t num_ranks, size_t num_bankgroups, size_t num_banks, bool samsung_row_swizzling, bool intel) {
  Mapping::load_mem_config((CHANS(1) | DIMMS(1) | RANKS(num_ranks) | BANKGROUPS(num_bankgroups) | BANKS(num_banks) | SAMSUNG(samsung_row_swizzling) | INTEL(intel)));
  Mapping::set_base_msb((void *) start_address);

  NUM_BANKS = (1 << (__builtin_popcount(MemConfig.BK_MASK)));
  ROW_SIZE = (1 << (__builtin_popcount(MemConfig.COL_MASK)));
  ROW_TRAVERSE_SIZE = ROW_SIZE / 64;
  NUM_ROWS = ((1<<30) / ROW_SIZE / NUM_BANKS);
}

void Mapping::set_base_msb(void *buff) {
  base_msb = (uint64_t) buff & (~((uint64_t) (1ULL << 30UL) - 1UL));  // get higher order bits above the super page
}

void Mapping::load_mem_config(mem_config_t cfg) {
  Mapping::initialize_configs();
  if (Configs.find(cfg) == Configs.end()) {
    std::cerr << "Could not find suitable memory configuration idx: " << cfg << "! Exiting." << std::endl;
    exit(EXIT_FAILURE);
  }
  MemConfig = Configs[cfg];
  std::cerr << "Loaded id: " << MemConfig.IDENTIFIER << " config: " << MemConfig.NAME << std::endl;
}

bool operator<(const Mapping& lhs, const Mapping& rhs) {
    return lhs.linearize() < rhs.linearize() ;
}