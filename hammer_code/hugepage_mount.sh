# https://github.com/comsec-group/blacksmith/issues/2#issuecomment-971810211

gbFile="/sys/kernel/mm/hugepages/hugepages-1048576kB/nr_hugepages"

mkdir -p /mnt/huge
mount -t hugetlbfs  -o pagesize=1G none /mnt/huge
su -c 'echo 4 >'$gbFile
cat $gbFile