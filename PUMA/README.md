# PUMA

This tool can be used to reverse engineer the Physical to DRAM address mapping.

## Prerequisite
Load 1 GB hugepage by running `sudo ./hugepage.sh`.  
AMD PMUs are not loaded by default. Load by running `sudo load_amd_uncore.sh`.  
Compile by running `make`.

## Usage

```
./obj/tester  [-h] [-s num bank bits] [-c num column bits] [-b test specific bits] [-f run forever] [-v]  
          -h                     = this help message
          -s num_bank_bits       = number of expected bank bits       (default: 6)
          -c num_col_bits        = number of expected column bits     (default: 12)
          -b bit0,bit1,...       = measures the activations with the bits set
          -f                     = Runs the for loop forever. Only use with -b set. For LA testing
          -v                     = verbose
```

The code should work with incorrect number of bank bits. However, wrong column bits will return incorrect results. Consult the JEDEC memory specification for you DIMM's column bits.
`-b` and `-f` are used for unit tests and for use with logic analyzers.

**This code is written on top of the DRAMA code from [TRRESPASS](https://github.com/vusec/trrespass?tab=readme-ov-file#trrespass).**