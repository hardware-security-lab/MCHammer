## Getting Started

### Prerequisites
This code requires **hugepage access** to function correctly. This ensures the tool can manage contiguous physical memory mappings. Before running the main executable, initialize the environment by running:

```bash
sudo ./hugepage_mount.sh
```

### Parameters

-r: # ranks

-g: # bank groups

-b: # banks

-s: Samsung remap

-i: Intel machines

### Tweaks

Modify the physical_address_hammer() section of main.cpp to tweak the hammering pattern.


**This code is written on top of [Rowpress](https://github.com/CMU-SAFARI/RowPress) and [Zenhammer](https://github.com/comsec-group/zenhammer/tree/ddr5_zen4_pub).**