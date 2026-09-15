
//#include "stdio.h"
// #include <x86intrin.h> /* for rdtsc, rdtscp, clflush */
#include <stdint.h>
#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <sched.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdbool.h>
#include <getopt.h>
#include "cpuid.h"

#include "utils.h"
#include "rev-mc.h"


#define SETS_std        (6) // 64 banks (8 banks, 4 bank groups, 2 sub channels)
#define COLS_std        (12) // 4 KB
#define ROUNDS_std      100
#define THRESHOLD_std   250
#define MEM_SIZE_std    GB(5L)
#define O_FILE_std      "access.csv"


#define FIELDS "base,probe,rounds,time"


//-----------------------------------------------
//                  GLOBALS



//-----------------------------------------------
void print_usage() {
    fprintf(stderr, "[ LOG ] - Usage ./test [-h] [-s num bank bits] [-c num column bits] [-b test specific bits] [-f run forever] [-v] \n");
    fprintf(stderr, "          -h                     = this help message\n");
    fprintf(stderr, "          -s num_bank_bits       = number of expected bank bits       (default: %d)\n", SETS_std);
    fprintf(stderr, "          -c num_col_bits        = number of expected column bits     (default: %d)\n", COLS_std);
    fprintf(stderr, "          -b bit0,bit1,...       = measures the activations with the bits set\n"                  );
    fprintf(stderr, "          -f                     = Runs the for loop forever. Only use with -b set. For LA testing\n");
    fprintf(stderr, "          -v                     = verbose\n\n");
}





int* parseAndFilterInts(const char* s, int* count_ptr) {
    int MAX_VALUE = 30;
    if (s == NULL || count_ptr == NULL) {
        *count_ptr = 0;
        return NULL;
    }

    char* str = strdup(s); 
    if (str == NULL) {
        perror("Memory allocation failed for string duplication");
        *count_ptr = 0;
        return NULL;
    }

    int capacity = 30;
    int count = 0;
    int* numbers = (int*)malloc(capacity * sizeof(int));
    
    if (numbers == NULL) {
        perror("Initial memory allocation failed for numbers array");
        free(str);
        *count_ptr = 0;
        return NULL;
    }

    char* saveptr;
    char* token = strtok_r(str, ",", &saveptr);
    
    while (token != NULL) {
        if (strlen(token) > 0) {
            char* endptr;
            long val = strtol(token, &endptr, 10); 

            if (*endptr == '\0') {
                if (val < 30) {
                    if (count >= capacity) {
                        capacity *= 2;
                        int* new_numbers = (int*)realloc(numbers, capacity * sizeof(int));
                        if (new_numbers == NULL) {
                            perror("Memory reallocation failed");
                            free(str);
                            free(numbers); 
                            *count_ptr = count;
                            return NULL; 
                        }
                        numbers = new_numbers;
                    }
                    
                    numbers[count++] = (int)val;
                } else {
                    fprintf(stderr, "Rejected: %ld is not less than %d. Skipping.\n", val, MAX_VALUE);
                }
            } else {
                fprintf(stderr, "Warning: Could not parse '%s' as a valid integer. Skipping.\n", token);
            }
        }

        token = strtok_r(NULL, ",", &saveptr);
    }

    free(str);
    *count_ptr = count;
    return numbers;
}

int is_amd_processor() {
    unsigned int eax, ebx, ecx, edx;
    char vendor[13]; 

    if (__get_cpuid(0, &eax, &ebx, &ecx, &edx)) {
        memcpy(vendor, &ebx, 4);
        memcpy(vendor + 4, &edx, 4);
        memcpy(vendor + 8, &ecx, 4);
        vendor[12] = '\0';

        printf("Detected Vendor ID: %s\n", vendor);

        if (strcmp(vendor, "AuthenticAMD") == 0) {
            return 1; 
        }
    }
    return 0; 
}


//-----------------------------------------------
int main(int argc, char** argv) {

    uint64_t    flags       = 0ULL;
    size_t      sets_cnt    = SETS_std;
    size_t      col_cnt     = COLS_std;
    size_t      rounds      = ROUNDS_std;
    size_t      m_size      = MEM_SIZE_std;
    size_t      threshold   = THRESHOLD_std;
    char*       o_file      = (char*) O_FILE_std;
    bool        test_bits   = false;
    bool        forever     = false;
    bool        use_time    = false;
    int         num_bk_bits       = 6;

    flags |= F_POPULATE;

    int cnt;
    int *nums;


    if(geteuid() != 0) {
    	fprintf(stderr, "[ERROR] - You need to run as root to access pagemap!\n\n");
        print_usage();
        exit(1);
    }

    if (is_amd_processor() == 1)
    {
        is_amd = true;
    }

    while (1) {
        int this_option_optind = optind ? optind : 1;
                      int option_index = 0;
        static struct option long_options[] =
            {
              /* These options set a flag. */
              {"mem",   required_argument,       0, 0},
              {0, 0, 0, 0}
            };
        int arg = getopt_long (argc, argv, "afb:o:s:c:r:thv",
                       long_options, &option_index);

        if (arg == -1) 
            break;

        switch(arg) {
            case 'b':
                test_bits = true;
                nums = parseAndFilterInts(optarg, &cnt);
                break;
            case 't':
                use_time = true;
                break;
            case 'f':
                forever = true;
                break;
            case 's':
                sets_cnt = atoi(optarg); 
                break;  
            case 'c':
                col_cnt = atoi(optarg); 
                break;  
            case 'v':
                flags |= F_VERBOSE;
                break;
            case 'h':
            default:
                print_usage();
                return 0;   
            
        }
    }

    if (test_bits) {
        bit_test(cnt, nums, rounds, flags, forever, use_time);
    }
    huge_2row(sets_cnt, col_cnt, rounds, m_size, o_file, flags, use_time);
    return 0;

}




