import sys
import numpy as np


# | bank | col | row | - linearized

###Scratchpad###
phys_2_dram = [
            0b000100010000100000000000000000,
            0b001000100001000100000000000000,
            0b000000000010000001000100000000,
            0b000000000011000011001000000000,
            0b010001000100001000000000000000,
            0b100010001000010000000000000000,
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

]


dram_2_phys = [
]

def generateD2P():
    for i in range(29, -1, -1):
        found = False
        for key in range(0, 1 << 30):
            keycopy = key
            ret = 0
            tmp = 0
            for j in range(0, 30):
                if keycopy & 0b1 == 1:
                    idx = 30 - 1 - j
                    ret ^= phys_2_dram[idx]
                    #print (str(j) + " " + str(key & 0b1) + " " + str(bin(phys_2_dram[idx])) + " " + str(bin(ret)))
                keycopy = keycopy >> 1
                if keycopy == 0: break
            if ret == (1 << i):
                #print(key)
                dram_2_phys.append(key)
                found = True
                break
        if not found:
            print("Failed to dram2phys for bit ", i, "...")
            exit()
        else:
            print("Found key for bit ", i, "!", " ", dram_2_phys[-1])
            
def numpygen():
    p2d = np.zeros((30, 30))
    for i in range(30):
        for j in range(30):
            p2d[i][29 - j] = (phys_2_dram[i] >> j) & 1

    inv = np.linalg.inv(p2d)

    for i in range(30):
        tmp = 0
        for j in range(30):
            tmp = tmp <<1
            tmp += (int) (inv[i][j] % 2)
        dram_2_phys.append(tmp)



def main(argv):
    ret_list = []
    

    numpygen()
    d_size = phys_2_dram.__len__()
    p_size = dram_2_phys.__len__()

    print("Phys to DRAM")
    for i in range(d_size): 
        print("0b" + "{0:b}".format(phys_2_dram[i]).zfill(dram_2_phys.__len__()) + ",")
    print("\nDRAM to Phys")
    for i in range(p_size): 
       print("0b" + "{0:b}".format(dram_2_phys[i]).zfill(dram_2_phys.__len__()) + ",")
    print("\n====================================================\n")


    for i in range(0, p_size):
        key = dram_2_phys[i]
        ret = 0
        for j in range(0, d_size):
            if key & 0b1 == 1:
                idx = d_size - 1 - j
                ret ^= phys_2_dram[idx]
            key = key >> 1
        ret_list.append(ret)

    all_correct = True
    for i in range(ret_list.__len__()):
        unity_bit = d_size - 1 - i
        for j in range(d_size):
            bit = ret_list[i] >> j & 0b1
            if j != unity_bit:
                if bit != 0:
                    all_correct = False
            else:
                if bit != 1:
                    all_correct = False

    if all_correct:
        print("Addr map checks out")
    else:
        print("Error found with addr map")

    
if __name__ == "__main__":
    main(sys.argv)