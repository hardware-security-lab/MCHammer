#include "utils.h"
#include "unistd.h"

//bool is_amd = false;
typedef struct {
	char* 		v_addr; 
	uint64_t 	p_addr;
} addr_tuple;

//----------------------------------------------------------
// 			Functions


void huge_2row(size_t sets_cnt, size_t col_cnt, size_t rounds, size_t m_size, char *o_file, uint64_t flags, bool use_time);
void bit_test(int size, int* bits, int rounds, uint64_t flags, bool forever, bool use_time);